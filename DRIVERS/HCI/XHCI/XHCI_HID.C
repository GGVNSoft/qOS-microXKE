#include "XHCI_HID.H"
#include "XHCI_RING.H"
#include "XHCI.H"
#include "SERIAL.H"
#include "PRINTF.H"
#include "LOGGER.H"
#include "STRING.H"
#include "PIT.H"
#include "IO.H"

 
static TRB *hid_ring   = (TRB *)(u64)HID_RING_ADDR;
static u32  hid_producer = 0;
static u32  hid_pending  = 0;
static u8   hid_cycle    = 1;
static u8   hid_buf[8]   __aligned(64);

static u8 hid_slot = 0;
static u8 hid_dci  = 0;

 
static u8  key_down[256]     = {0};
static u64 key_down_at[256]  = {0};
static u64 key_last_rep[256] = {0};
static int shift_held = 0;
static int ctrl_held  = 0;
static int caps_lock  = 0;

#define REPEAT_DELAY_MS  400
#define REPEAT_RATE_MS    40

 
#define KEYQ_SIZE 64
static int keyq[KEYQ_SIZE];
static int kq_head = 0, kq_tail = 0;

static void keyq_push(int k) {
    int next = (kq_head + 1) % KEYQ_SIZE;
    if (next == kq_tail) return;          
    keyq[kq_head] = k;
    kq_head = next;
}

static int keyq_pop(void) {
    if (kq_tail == kq_head) return 0;
    int k = keyq[kq_tail];
    kq_tail = (kq_tail + 1) % KEYQ_SIZE;
    return k;
}

 
static const char hid_map[256] = {
    [0x04]='a',[0x05]='b',[0x06]='c',[0x07]='d',[0x08]='e',
    [0x09]='f',[0x0A]='g',[0x0B]='h',[0x0C]='i',[0x0D]='j',
    [0x0E]='k',[0x0F]='l',[0x10]='m',[0x11]='n',[0x12]='o',
    [0x13]='p',[0x14]='q',[0x15]='r',[0x16]='s',[0x17]='t',
    [0x18]='u',[0x19]='v',[0x1A]='w',[0x1B]='x',[0x1C]='y',
    [0x1D]='z',
    [0x1E]='1',[0x1F]='2',[0x20]='3',[0x21]='4',[0x22]='5',
    [0x23]='6',[0x24]='7',[0x25]='8',[0x26]='9',[0x27]='0',
    [0x28]='\n',[0x29]=0x1B,[0x2A]='\b',[0x2B]='\t',[0x2C]=' ',
    [0x2D]='-',[0x2E]='=',[0x2F]='[',[0x30]=']',[0x31]='\\',
    [0x33]=';',[0x34]='\'',[0x35]='`',[0x36]=',',[0x37]='.',
    [0x38]='/',
};

static const char hid_map_shift[256] = {
    [0x04]='A',[0x05]='B',[0x06]='C',[0x07]='D',[0x08]='E',
    [0x09]='F',[0x0A]='G',[0x0B]='H',[0x0C]='I',[0x0D]='J',
    [0x0E]='K',[0x0F]='L',[0x10]='M',[0x11]='N',[0x12]='O',
    [0x13]='P',[0x14]='Q',[0x15]='R',[0x16]='S',[0x17]='T',
    [0x18]='U',[0x19]='V',[0x1A]='W',[0x1B]='X',[0x1C]='Y',
    [0x1D]='Z',
    [0x1E]='!',[0x1F]='@',[0x20]='#',[0x21]='$',[0x22]='%',
    [0x23]='^',[0x24]='&',[0x25]='*',[0x26]='(',[0x27]=')',
    [0x2D]='_',[0x2E]='+',[0x2F]='{',[0x30]='}',[0x31]='|',
    [0x33]=':',[0x34]='"',[0x35]='~',[0x36]='<',[0x37]='>',
    [0x38]='?',
};

static u8 key_to_ascii(u8 key) {
    if (key >= 0x04 && key <= 0x1D) {
        int upper = shift_held ^ caps_lock;
        return (u8)(upper ? hid_map_shift[key] : hid_map[key]);
    }
    return (u8)(shift_held ? hid_map_shift[key] : hid_map[key]);
}

static int key_special(u8 key) {
    switch (key) {
        case 0x4F: return KEY_RIGHT;
        case 0x50: return KEY_LEFT;
        case 0x51: return KEY_DOWN;
        case 0x52: return KEY_UP;
        case 0x4A: return KEY_HOME;
        case 0x4D: return KEY_END;
        case 0x4C: return KEY_DEL;
        case 0x4B: return KEY_PGUP;
        case 0x4E: return KEY_PGDN;
        default:   return 0;
    }
}

 
static void hid_send_in(void) {
    if (hid_pending >= HID_RING_TRBS - 2) return;

    if (hid_producer >= HID_RING_TRBS - 1) {
        if (hid_pending > 0) return;

         
        volatile u32 dummy = *(volatile u32 *)((u8 *)(u64)xhci_get_base()
                                               + (u32)xhci_get_caplength() + 0x04);
        (void)dummy;
        for (volatile int i = 0; i < 100000; i++) cpu_relax();

        hid_producer = 0;
        hid_cycle   ^= 1;
        hid_ring[HID_RING_TRBS - 1].control =
            (u32)hid_cycle | (1u << 1) | (TRB_LINK << 10);
    }

    TRB *trb = &hid_ring[hid_producer];
    trb->param   = (u64)&hid_buf;
    trb->status  = sizeof(hid_buf);
    trb->control = (TRB_NORMAL << 10) | (1u << 5) | (u32)hid_cycle;
    hid_producer++;
    hid_pending++;

    u32 dboff = xhci_get_dboff();
    *(volatile u32 *)((u8 *)(u64)xhci_get_base() + dboff + 4 * hid_slot) = hid_dci;
    mb();
}

static void hid_reset_ring(void) {
    for (u32 i = 0; i < HID_RING_TRBS; i++)
        hid_ring[i].param = hid_ring[i].status = hid_ring[i].control = 0;
    hid_ring[HID_RING_TRBS - 1].param   = (u64)&hid_ring[0];
    hid_ring[HID_RING_TRBS - 1].control = 1u | (1u << 1) | (TRB_LINK << 10);
    hid_producer = hid_pending = 0;
    hid_cycle = 1;
}

 
int xhci_hid_init(u8 slot_id, u8 dci, u8 interval, u16 maxpacket) {
    hid_slot = slot_id;
    hid_dci  = dci;
    for (int i = 0; i < 256; i++) {
        key_down[i] = 0;
        key_down_at[i] = key_last_rep[i] = 0;
    }
    shift_held = ctrl_held = caps_lock = 0;
    kq_head = kq_tail = 0;

    hid_reset_ring();

    log_progress_start("xhci configure ep1");
    if (xhci_configure_endpoint_in(slot_id, dci, 7, maxpacket,
                                   &hid_ring[0], interval) != 0) {
        log_progress_fail("xhci configure ep1", "cmd failed");
        return -1;
    }
    TRB evt;
    if (xhci_wait_event(&evt) != 0) {
        log_progress_fail("xhci configure ep1", "timeout");
        return -2;
    }
    if (((evt.status >> 24) & 0xFF) != XHCI_CC_SUCCESS) {
        log_progress_fail("xhci configure ep1", "controller error");
        return -3;
    }
    log_progress_ok("xhci configure ep1");

     
    u8 setup[8] = { 0x21, 0x0B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    log_progress_start("xhci set protocol");
    if (xhci_ep0_no_data(slot_id, setup) != 0)
        log_progress_fail("xhci set protocol", "failed");
    else
        log_progress_ok("xhci set protocol");

     
    setup[1] = 0x0A;
    log_progress_start("xhci set idle");
    if (xhci_ep0_no_data(slot_id, setup) != 0)
        log_progress_fail("xhci set idle", "failed");
    else
        log_progress_ok("xhci set idle");

    hid_send_in();
    return 0;
}

 
static void process_keys(u64 now) {
    u8 cur[6] = { hid_buf[2], hid_buf[3], hid_buf[4],
                  hid_buf[5], hid_buf[6], hid_buf[7] };
    u8 mod = hid_buf[0];
    shift_held = (mod & 0x22) ? 1 : 0;
    ctrl_held  = (mod & 0x11) ? 1 : 0;

     
    for (int i = 0; i < 6; i++) {
        u8 key = cur[i];
        if (key == 0) continue;
        if (key_down[key]) continue;

        key_down[key] = 1;
        key_down_at[key] = now;
        key_last_rep[key] = now;

        if (key == 0x39) { caps_lock = !caps_lock; continue; }
        if (key == 0x53 || key == 0x47) continue;     

        if (ctrl_held) {
            if (key == 0x06) { keyq_push(KEY_CTRL_C); continue; }
            if (key == 0x0F) { keyq_push(KEY_CTRL_L); continue; }
            continue;
        }

        int sp = key_special(key);
        if (sp) { keyq_push(sp); continue; }

        u8 c = key_to_ascii(key);
        if (c) keyq_push(c);
    }

     
    for (int k = 0; k < 256; k++) {
        if (!key_down[k]) continue;
        int still = 0;
        for (int i = 0; i < 6; i++) if (cur[i] == k) { still = 1; break; }
        if (!still) key_down[k] = 0;
    }
}

static void process_repeat(u64 now) {
    for (int k = 0; k < 256; k++) {
        if (!key_down[k]) continue;
        if (k == 0x39 || k == 0x53 || k == 0x47) continue;
        if (ctrl_held) continue;

        if (now - key_down_at[k] < REPEAT_DELAY_MS) continue;
        if (now - key_last_rep[k] < REPEAT_RATE_MS) continue;

        key_last_rep[k] = now;

        int sp = key_special((u8)k);
        if (sp) { keyq_push(sp); continue; }
        u8 c = key_to_ascii((u8)k);
        if (c) keyq_push(c);
    }
}

 
int xhci_hid_poll(void) {
    u64 now = pit_ticks();
    TRB evt;

    while (xhci_poll_event(&evt) == 0) {
        u8 evt_type = (u8)((evt.control >> 10) & 0x3F);
        u8 ep_id    = (u8)((evt.control >> 16) & 0x1F);
        u8 cc       = (u8)((evt.status >> 24) & 0xFF);

        if (evt_type != TRB_TRANSFER_EVENT || ep_id != hid_dci) continue;

        if (hid_pending > 0) hid_pending--;
        if (cc != XHCI_CC_SUCCESS) { hid_send_in(); continue; }

        process_keys(now);
        hid_send_in();
    }

    process_repeat(now);

    return keyq_pop();
}