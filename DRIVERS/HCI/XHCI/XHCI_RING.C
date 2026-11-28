#include "XHCI_RING.H"
#include "XHCI.H"
#include "SERIAL.H"
#include "PRINTF.H"
#include "LOGGER.H"
#include "STRING.H"
#include "IO.H"

 
typedef struct {
    u32 drop_flags;
    u32 add_flags;
    u32 rsvd[6];
} __packed ICC;

typedef struct {
    u32 dword0;  u32 dword1;  u32 dword2;  u32 dword3;
    u32 dword4;  u32 dword5;  u32 dword6;  u32 dword7;
} __packed SLOT_CONTEXT;

typedef struct {
    u32 dword0;  u32 dword1;  u32 dword2;  u32 dword3;
    u32 dword4;  u32 dword5;  u32 dword6;  u32 dword7;
} __packed EP_CONTEXT;

typedef struct {
    ICC          icc;
    SLOT_CONTEXT slot;
    EP_CONTEXT   ep[31];
} __packed INPUT_CONTEXT;

typedef struct {
    SLOT_CONTEXT slot;
    EP_CONTEXT   ep[31];
} __packed DEVICE_CONTEXT;

 
static u64 dcbAA[DCBAA_SIZE]       __aligned(64);
static TRB cmd_ring[CMD_RING_TRBS] __aligned(64);
static TRB evt_ring[EVT_RING_TRBS] __aligned(64);
static u64 erst[2]                 __aligned(64);
static TRB ep0_ring[EP0_RING_TRBS] __aligned(64);

static INPUT_CONTEXT  input_ctx              __aligned(64);
static DEVICE_CONTEXT device_ctx[DCBAA_SIZE] __aligned(64);

static u32 cmd_ring_idx = 0;
static u32 evt_ring_idx = 0;
static u8  cmd_ring_cycle = 1;
static u8  evt_ring_cycle = 1;

static u32 ep0_idx = 0;
static u8  ep0_cycle = 1;

static u32 op_base = 0;
u16 xhci_scan_ports_result = 0;

u32 xhci_op_base(void) { return op_base; }

 
static inline u32 rd32(u32 off) {
    return *(volatile u32 *)((u8 *)(u64)xhci_get_base() + off);
}
static inline void wr32(u32 off, u32 v) {
    *(volatile u32 *)((u8 *)(u64)xhci_get_base() + off) = v;
}
static inline void wr64(u32 off, u64 v) {
    *(volatile u64 *)((u8 *)(u64)xhci_get_base() + off) = v;
}

static int wait_bits_clear(u32 off, u32 mask, int ms) {
    for (int i = 0; i < ms * 100; i++) {
        if (!(rd32(off) & mask)) return 0;
        cpu_relax();
    }
    return -1;
}

 
static int xhci_send_command(u8 type, u8 slot_id,
                             u32 param_lo, u32 param_hi, u32 status)
{
    if (cmd_ring_idx >= CMD_RING_TRBS - 1) {
        cmd_ring_idx = 0;
        cmd_ring_cycle ^= 1;
        cmd_ring[CMD_RING_TRBS - 1].control =
            (u32)cmd_ring_cycle | (1u << 1) | (TRB_LINK << 10);
    }
    TRB *trb = &cmd_ring[cmd_ring_idx];
    trb->param   = (u64)param_lo | ((u64)param_hi << 32);
    trb->status  = status;
    trb->control = ((u32)type << 10) | (1u << 5)
                 | (u32)cmd_ring_cycle
                 | ((u32)slot_id << 24);
    cmd_ring_idx++;

    u32 dboff = xhci_get_dboff();
    *(volatile u32 *)((u8 *)(u64)xhci_get_base() + dboff + 0) = 0;
    mb();
    return 0;
}

int xhci_poll_event(TRB *out) {
    volatile u32 ctrl = evt_ring[evt_ring_idx].control;
    if ((ctrl & 1) == evt_ring_cycle) {
        out->param   = evt_ring[evt_ring_idx].param;
        out->status  = evt_ring[evt_ring_idx].status;
        out->control = ctrl;

        evt_ring_idx++;
        if (evt_ring_idx >= EVT_RING_TRBS) {
            evt_ring_idx = 0;
            evt_ring_cycle ^= 1;
        }
        u32 ir0 = xhci_get_rtsoff() + 0x20;
        u64 erdp = (u64)(u64)&evt_ring[evt_ring_idx] | (1u << 3);
        wr64(ir0 + 0x18, erdp);
        mb();
        return 0;
    }
    return -1;
}

int xhci_wait_event(TRB *out) {
    for (u32 i = 0; i < 2000000; i++) {
        if (xhci_poll_event(out) == 0) return 0;
        cpu_relax();
    }
    return -1;
}

 
static int xhci_ep0_transfer(u8 slot_id, u8 *setup, void *data, u16 len) {
    TRB *trb = &ep0_ring[ep0_idx];
    trb->param   = *(u64 *)setup;
    trb->status  = 8;
    trb->control = (TRB_SETUP << 10) | (1u << 6) | (3u << 16) | (u32)ep0_cycle;
    ep0_idx++;

    trb = &ep0_ring[ep0_idx];
    trb->param   = (u64)(u64)data;
    trb->status  = len;
    trb->control = (TRB_DATA << 10) | (1u << 5) | (1u << 16) | (u32)ep0_cycle;
    ep0_idx++;

    trb = &ep0_ring[ep0_idx];
    trb->param   = 0;
    trb->status  = 0;
    trb->control = (TRB_STATUS << 10) | (1u << 5) | (u32)ep0_cycle;
    ep0_idx++;

    if (ep0_idx >= EP0_RING_TRBS - 1) {
        ep0_idx = 0;
        ep0_cycle ^= 1;
        ep0_ring[EP0_RING_TRBS - 1].control =
            (u32)ep0_cycle | (1u << 1) | (TRB_LINK << 10);
    }

    u32 dboff = xhci_get_dboff();
    *(volatile u32 *)((u8 *)(u64)xhci_get_base() + dboff + 4 * slot_id) = 1;
    mb();

    TRB evt;
    if (xhci_wait_event(&evt) != 0)                return -1;
    if (((evt.control >> 10) & 0x3F) != TRB_TRANSFER_EVENT) return -2;
    if (((evt.status >> 24) & 0xFF) != XHCI_CC_SUCCESS)     return -3;
    return 0;
}

int xhci_ep0_no_data(u8 slot_id, u8 *setup) {
    TRB *trb = &ep0_ring[ep0_idx];
    trb->param   = *(u64 *)setup;
    trb->status  = 8;
    trb->control = (TRB_SETUP << 10) | (1u << 6) | (0u << 16) | (u32)ep0_cycle;
    ep0_idx++;

    trb = &ep0_ring[ep0_idx];
    trb->param   = 0;
    trb->status  = 0;
    trb->control = (TRB_STATUS << 10) | (1u << 5) | (1u << 16) | (u32)ep0_cycle;
    ep0_idx++;

    if (ep0_idx >= EP0_RING_TRBS - 1) {
        ep0_idx = 0;
        ep0_cycle ^= 1;
        ep0_ring[EP0_RING_TRBS - 1].control =
            (u32)ep0_cycle | (1u << 1) | (TRB_LINK << 10);
    }

    u32 dboff = xhci_get_dboff();
    *(volatile u32 *)((u8 *)(u64)xhci_get_base() + dboff + 4 * slot_id) = 1;
    mb();

    TRB evt;
    if (xhci_wait_event(&evt) != 0)                         return -1;
    if (((evt.control >> 10) & 0x3F) != TRB_TRANSFER_EVENT) return -2;
    if (((evt.status >> 24) & 0xFF) != XHCI_CC_SUCCESS)     return -3;
    return 0;
}

 
int xhci_enable_slot(u8 *slot_id) {
    log_progress_start("xhci enable slot");
    xhci_send_command(TRB_ENABLE_SLOT, 0, 0, 0, 0);
    log_progress_tick();

    TRB evt;
    if (xhci_wait_event(&evt) != 0) {
        log_progress_fail("xhci enable slot", "timeout");
        return -1;
    }
    if (((evt.control >> 10) & 0x3F) != TRB_CMD_COMPLETION) {
        log_progress_fail("xhci enable slot", "not cmd completion");
        return -2;
    }
    if (((evt.status >> 24) & 0xFF) != XHCI_CC_SUCCESS) {
        log_progress_fail("xhci enable slot", "controller error");
        return -3;
    }
    *slot_id = (u8)((evt.control >> 24) & 0xFF);
    log_progress_ok("xhci enable slot");
    return 0;
}

 
int xhci_address_device(u8 slot_id, u8 port_id, u8 speed) {
    log_progress_start("xhci address device");

    for (int i = 0; i < EP0_RING_TRBS; i++)
        ep0_ring[i].param = ep0_ring[i].status = ep0_ring[i].control = 0;
    ep0_ring[EP0_RING_TRBS - 1].param   = (u64)&ep0_ring[0];
    ep0_ring[EP0_RING_TRBS - 1].control = 1u | (1u << 1) | (TRB_LINK << 10);
    ep0_idx = 0;
    ep0_cycle = 1;

    memset(&input_ctx, 0, sizeof(input_ctx));
    input_ctx.icc.add_flags = (1u << 0) | (1u << 1);

     
    input_ctx.slot.dword0  = (1u << 27);
    input_ctx.slot.dword0 |= ((u32)speed << 20);
    input_ctx.slot.dword1  = ((u32)port_id << 16);

     
    u32 mps = (speed == 3) ? 512 : 64;
    input_ctx.ep[0].dword1 = (mps << 16) | (3u << 1) | (4u << 3);
    input_ctx.ep[0].dword2 = (u32)(u64)&ep0_ring[0] | 1;    
    input_ctx.ep[0].dword3 = (u32)((u64)&ep0_ring[0] >> 32);
    input_ctx.ep[0].dword4 = 8;

    dcbAA[slot_id] = (u64)&device_ctx[slot_id];

    xhci_send_command(TRB_ADDRESS_DEVICE, slot_id,
                      (u32)(u64)&input_ctx,
                      (u32)((u64)&input_ctx >> 32), 0);
    log_progress_tick();

    TRB evt;
    if (xhci_wait_event(&evt) != 0) {
        log_progress_fail("xhci address device", "timeout");
        return -1;
    }
    if (((evt.control >> 10) & 0x3F) != TRB_CMD_COMPLETION) {
        log_progress_fail("xhci address device", "not cmd completion");
        return -2;
    }
    u8 cc = (u8)((evt.status >> 24) & 0xFF);
    if (cc != XHCI_CC_SUCCESS) {
        kprintf("  Address Device CC = %u\n", (unsigned)cc);
        log_progress_fail("xhci address device", "controller error");
        return -3;
    }
    log_progress_ok("xhci address device");
    return 0;
}

 
int xhci_get_device_descriptor(u8 slot_id, u8 *buf, u16 len) {
    log_progress_start("xhci get descriptor");
    u8 setup[8] = { 0x80, 0x06, 0x00, 0x01, 0x00, 0x00,
                    (u8)(len & 0xFF), (u8)(len >> 8) };
    if (xhci_ep0_transfer(slot_id, setup, buf, len) != 0) {
        log_progress_fail("xhci get descriptor", "transfer failed");
        return -1;
    }
    log_progress_ok("xhci get descriptor");
    return 0;
}

int xhci_get_config_descriptor(u8 slot_id, u8 *buf, u16 len) {
    log_progress_start("xhci get config");
    u8 setup[8] = { 0x80, 0x06, 0x00, 0x02, 0x00, 0x00,
                    (u8)(len & 0xFF), (u8)(len >> 8) };
    if (xhci_ep0_transfer(slot_id, setup, buf, len) != 0) {
        log_progress_fail("xhci get config", "transfer failed");
        return -1;
    }
    log_progress_ok("xhci get config");
    return 0;
}

int xhci_set_configuration(u8 slot_id, u8 config_value) {
    log_progress_start("xhci set config");
    u8 setup[8] = { 0x00, 0x09, config_value, 0x00, 0x00, 0x00, 0x00, 0x00 };
    if (xhci_ep0_no_data(slot_id, setup) != 0) {
        log_progress_fail("xhci set config", "transfer failed");
        return -1;
    }
    log_progress_ok("xhci set config");
    return 0;
}

 
int xhci_configure_endpoint_in(u8 slot_id, u8 dci, u8 ep_type,
                               u16 maxpacket, void *ring_ptr, u8 interval)
{
    memset(&input_ctx, 0, sizeof(input_ctx));
    input_ctx.icc.add_flags = (1u << 0) | (1u << dci);

     
    input_ctx.slot = device_ctx[slot_id].slot;
    u32 entries = dci / 2;
    if (entries > 31) entries = 31;
    input_ctx.slot.dword0 = (input_ctx.slot.dword0 & ~(0x1Fu << 27)) | (entries << 27);

    int ep_idx = dci - 1;
    input_ctx.ep[ep_idx].dword0 = ((u32)interval << 16);
    input_ctx.ep[ep_idx].dword1 = ((u32)maxpacket << 16)
                                | (3u << 1)
                                | ((u32)ep_type << 3);
    input_ctx.ep[ep_idx].dword2 = (u32)(u64)ring_ptr | 1;   
    input_ctx.ep[ep_idx].dword3 = (u32)((u64)ring_ptr >> 32);
    input_ctx.ep[ep_idx].dword4 = maxpacket;

    return xhci_send_command(TRB_CONFIGURE_EP, slot_id,
                             (u32)(u64)&input_ctx,
                             (u32)((u64)&input_ctx >> 32), 0);
}

 
void xhci_scan_ports(void) {
    serial_puts("  scanning ports...\n");
    u8 max_ports = xhci_get_max_ports();
    for (u8 i = 1; i <= max_ports; i++) {
        u32 portsc = rd32(op_base + 0x400 + (i - 1) * 0x10);
        if (portsc & 1) {
            u32 speed = (portsc >> 10) & 0xF;
            kprintf("  port %u connected, speed=%u\n", (unsigned)i, (unsigned)speed);
            xhci_scan_ports_result = (u16)((speed << 8) | i);
            return;
        }
    }
    serial_puts("  no device connected\n");
}

void xhci_dump_event(TRB *evt) {
    kprintf("  evt.param  = 0x%016lx\n", evt->param);
    kprintf("  evt.status = 0x%08x\n", evt->status);
    kprintf("  evt.ctrl   = 0x%08x\n", evt->control);
}

 
static int xhci_reset(void) {
    op_base = xhci_get_caplength();
    log_progress_start("xhci reset");
    wr32(op_base + 0x00, rd32(op_base + 0x00) | (1u << 1));
    log_progress_tick();
    if (wait_bits_clear(op_base + 0x00, 1u << 1, 100) != 0) {
        log_progress_fail("xhci reset", "HCRST stuck"); return -1;
    }
    if (wait_bits_clear(op_base + 0x04, 1u << 11, 100) != 0) {
        log_progress_fail("xhci reset", "CNR stuck"); return -1;
    }
    log_progress_ok("xhci reset");
    return 0;
}

static void xhci_setup_dcbaa(void) {
    log_progress_start("xhci dcbaa");
    for (int i = 0; i < DCBAA_SIZE; i++) dcbAA[i] = 0;
    wr64(op_base + 0x30, (u64)(u64)dcbAA);
    log_progress_tick();
    log_progress_ok("xhci dcbaa");
}

static void xhci_setup_command_ring(void) {
    log_progress_start("xhci cmd ring");
    for (int i = 0; i < CMD_RING_TRBS; i++)
        cmd_ring[i].param = cmd_ring[i].status = cmd_ring[i].control = 0;
    cmd_ring[CMD_RING_TRBS - 1].param   = (u64)&cmd_ring[0];
    cmd_ring[CMD_RING_TRBS - 1].control = 1u | (1u << 1) | (TRB_LINK << 10);
    wr64(op_base + 0x18, (u64)(u64)&cmd_ring[0] | 1u);
    cmd_ring_idx = 0;
    cmd_ring_cycle = 1;
    log_progress_tick();
    log_progress_ok("xhci cmd ring");
}

static void xhci_setup_event_ring(void) {
    log_progress_start("xhci evt ring");
    for (int i = 0; i < EVT_RING_TRBS; i++)
        evt_ring[i].param = evt_ring[i].status = evt_ring[i].control = 0;
    erst[0] = (u64)&evt_ring[0];
    erst[1] = EVT_RING_TRBS;
    u32 ir0 = xhci_get_rtsoff() + 0x20;
    wr32(ir0 + 0x08, 1);
    wr64(ir0 + 0x10, (u64)(u64)&erst[0]);
    wr64(ir0 + 0x18, (u64)(u64)&evt_ring[0]);
    wr32(op_base + 0x00, rd32(op_base + 0x00) | (1u << 2));   
    evt_ring_idx = 0;
    evt_ring_cycle = 1;
    log_progress_tick();
    log_progress_ok("xhci evt ring");
}

static void xhci_config(void) {
    log_progress_start("xhci config");
    wr32(op_base + 0x38, xhci_get_max_slots());
    log_progress_ok("xhci config");
}

static void xhci_run(void) {
    log_progress_start("xhci run");
    wr32(op_base + 0x00, rd32(op_base + 0x00) | 1u);
    if (wait_bits_clear(op_base + 0x04, 1u << 0, 100) != 0) {
        log_progress_fail("xhci run", "HCH stuck"); return;
    }
    log_progress_ok("xhci run");
}

int xhci_rings_init(void) {
    if (xhci_reset() != 0) return -1;
    xhci_setup_dcbaa();
    xhci_setup_command_ring();
    xhci_setup_event_ring();
    xhci_config();
    xhci_run();
    return 0;
}

void xhci_rings_dump(void) {
    kprintf("  dcbAA     = 0x%p\n", (void *)dcbAA);
    kprintf("  cmd_ring  = 0x%p\n", (void *)cmd_ring);
    kprintf("  evt_ring  = 0x%p\n", (void *)evt_ring);
    kprintf("  erst      = 0x%p\n", (void *)erst);
}