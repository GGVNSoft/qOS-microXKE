#include "USBMSC.H"
#include "XHCI.H"
#include "XHCI_RING.H"
#include "SERIAL.H"
#include "PRINTF.H"
#include "STRING.H"
#include "IO.H"
#include "PIT.H"

#define CBW_SIG 0x43425355u
#define CSW_SIG 0x53425355u

#define SCSI_TEST_UNIT_READY 0x00
#define SCSI_REQUEST_SENSE   0x03
#define SCSI_INQUIRY         0x12
#define SCSI_READ_CAPACITY10 0x25
#define SCSI_READ10          0x28
#define SCSI_WRITE10         0x2A
#define SCSI_SYNC_CACHE      0x35

#define MSC_CLASS    8
#define MSC_SUBCLASS 6
#define MSC_PROTO_BOT 0x50

#define BULK_RING_TRBS TRB_BULK_RING_TRBS

typedef struct {
    u32 sig;
    u32 tag;
    u32 data_len;
    u8  flags;
    u8  lun;
    u8  cb_len;
    u8  cb[16];
} __packed CBW;

typedef struct {
    u32 sig;
    u32 tag;
    u32 residue;
    u8  status;
} __packed CSW;

static int   ready = 0;
static u8    slot = 0;
static u8    in_dci = 0, out_dci = 0;
static u16   in_mps = 512, out_mps = 512;
static u32   tag = 1;
static u32   block_count = 0, block_size = 512;

static TRB   in_ring[BULK_RING_TRBS] __aligned(64);
static TRB   out_ring[BULK_RING_TRBS] __aligned(64);
static u32   in_idx = 0, out_idx = 0;
static u8    in_cycle = 1, out_cycle = 1;

static u8    cbw_buf[64] __aligned(64);
static u8    csw_buf[64] __aligned(64);
static u8    data_buf[512] __aligned(64);

int  msc_ready(void)      { return ready; }
u32  msc_block_count(void){ return block_count; }
u32  msc_block_size(void) { return block_size; }

static int bulk_out(void *buf, u32 len) {
    return xhci_bulk_transfer(slot, out_dci, buf, len, 0, out_ring, BULK_RING_TRBS, &out_idx, &out_cycle);
}
static int bulk_in(void *buf, u32 len) {
    return xhci_bulk_transfer(slot, in_dci, buf, len, 1, in_ring, BULK_RING_TRBS, &in_idx, &in_cycle);
}

static int scsi_cmd(const u8 *cb, u8 cb_len, void *data, u32 data_len, int dir_in, u8 lun) {
    CBW *cbw = (CBW *)cbw_buf;
    memset(cbw, 0, sizeof(CBW));
    cbw->sig = CBW_SIG;
    cbw->tag = tag++;
    cbw->data_len = data_len;
    cbw->flags = dir_in ? 0x80 : 0x00;
    cbw->lun = lun;
    cbw->cb_len = cb_len;
    for (int i = 0; i < cb_len && i < 16; i++) cbw->cb[i] = cb[i];

    if (bulk_out(cbw, sizeof(CBW)) != 0) return -1;

    if (data_len > 0) {
        int rc = dir_in ? bulk_in(data, data_len) : bulk_out(data, data_len);
        if (rc != 0) return -2;
    }

    memset(csw_buf, 0, sizeof(CSW));
    if (bulk_in(csw_buf, sizeof(CSW)) != 0) return -3;
    CSW *csw = (CSW *)csw_buf;
    if (csw->sig != CSW_SIG) return -4;
    if (csw->tag != cbw->tag) return -5;
    if (csw->status != 0) return -6;
    return 0;
}

static int scsi_test_unit_ready(u8 lun) {
    u8 cb[6] = { SCSI_TEST_UNIT_READY, lun,0,0,0,0 };
    return scsi_cmd(cb, 6, 0, 0, 0, lun);
}

static int scsi_request_sense(u8 lun) {
    u8 cb[6] = { SCSI_REQUEST_SENSE, lun,0,0,18,0 };
    u8 sense[18]; memset(sense,0,sizeof(sense));
    return scsi_cmd(cb, 6, sense, 18, 1, lun);
}

static int scsi_inquiry(u8 lun) {
    u8 cb[6] = { SCSI_INQUIRY, lun,0,0,36,0 };
    memset(data_buf,0,36);
    return scsi_cmd(cb, 6, data_buf, 36, 1, lun);
}

static int scsi_read_capacity(u8 lun) {
    u8 cb[10] = { SCSI_READ_CAPACITY10, lun,0,0,0,0,0,0,0,0 };
    u8 resp[8]; memset(resp,0,sizeof(resp));
    int rc = scsi_cmd(cb, 10, resp, 8, 1, lun);
    if (rc != 0) return rc;
    u32 last = ((u32)resp[0]<<24)|((u32)resp[1]<<16)|((u32)resp[2]<<8)|resp[3];
    u32 bsize= ((u32)resp[4]<<24)|((u32)resp[5]<<16)|((u32)resp[6]<<8)|resp[7];
    block_count = last + 1;
    block_size = bsize ? bsize : 512;
    return 0;
}

int msc_read_sectors(u32 lba, u32 count, void *buf) {
    if (!ready) return -1;
    u8 *out = (u8 *)buf;
    for (u32 s = 0; s < count; s++) {
        u32 cur = lba + s;
        u8 cb[10] = { SCSI_READ10, 0,
            (u8)(cur>>24),(u8)(cur>>16),(u8)(cur>>8),(u8)cur,
            0,0,1,0 };
        int rc = scsi_cmd(cb, 10, out + s * block_size, block_size, 1, 0);
        if (rc != 0) return rc;
    }
    return 0;
}

int msc_write_sectors(u32 lba, u32 count, const void *buf) {
    if (!ready) return -1;
    const u8 *in = (const u8 *)buf;
    for (u32 s = 0; s < count; s++) {
        u32 cur = lba + s;
        u8 cb[10] = { SCSI_WRITE10, 0,
            (u8)(cur>>24),(u8)(cur>>16),(u8)(cur>>8),(u8)cur,
            0,0,1,0 };
        int rc = scsi_cmd(cb, 10, (void *)(in + s * block_size), block_size, 0, 0);
        if (rc != 0) return rc;
    }
    return 0;
}

int msc_flush(void) {
    if (!ready) return 0;
    u8 cb[10] = { SCSI_SYNC_CACHE, 0,0,0,0,0,0,0,0,0 };
    return scsi_cmd(cb, 10, 0, 0, 0, 0);
}

int msc_init(u8 skip_port) {
    ready = 0;
    u8 max_ports = xhci_get_max_ports();
    u32 op_base = xhci_op_base();

    for (u8 port = 1; port <= max_ports; port++) {
        if (port == skip_port) continue;
        u32 portsc = *(volatile u32 *)((u8 *)(u64)xhci_get_base() + op_base + 0x400 + (port - 1) * 0x10);
        if (!(portsc & 1)) continue;
        u8 speed = (u8)((portsc >> 10) & 0xF);

        u8 s = 0;
        if (xhci_enable_slot(&s) != 0) { serial_puts("  MSC enable_slot fail\n"); continue; }
        if (xhci_address_device(s, port, speed) != 0) { xhci_disable_slot(s); serial_puts("  MSC address fail\n"); continue; }

        u8 cfg[256]; u8 desc[18];
        int gdf = -1;
        for (int gdi = 0; gdi < 3; gdi++) {
            if (xhci_get_device_descriptor(s, desc, 18) == 0) { gdf = 0; break; }
            pit_msleep(500);
        }
        if (gdf != 0) { xhci_disable_slot(s); serial_puts("  MSC get desc fail\n"); continue; }

        u8 cfg9[9];
        if (xhci_get_config_descriptor(s, cfg9, 9) != 0) { xhci_disable_slot(s); serial_puts("  MSC get cfg9 fail\n"); continue; }
        u16 total = (u16)(cfg9[2] | (cfg9[3] << 8));
        u8  cfg_val = cfg9[5];
        u16 want = total > sizeof(cfg) ? sizeof(cfg) : total;
        if (xhci_get_config_descriptor(s, cfg, want) != 0) { xhci_disable_slot(s); serial_puts("  MSC get cfg fail\n"); continue; }

        int is_msc = 0;
        u8  in_d = 0, out_d = 0; u16 in_m = 512, out_m = 512;
        u8 *p = cfg; u8 *end = cfg + want;
        while (p + 2 <= end) {
            u8 dlen = p[0], dtype = p[1];
            if (dlen == 0 || p + dlen > end) break;
            if (dtype == 4) { is_msc = (p[5] == MSC_CLASS && p[6] == MSC_SUBCLASS && p[7] == MSC_PROTO_BOT); }
            else if (dtype == 5) {
                u8 ea = p[2]; u8 attr = p[3] & 0x03; u16 mps = (u16)(p[4] | (p[5] << 8)) & 0x7FF;
                u8 dci = (u8)((ea & 0x0F) * 2 + ((ea & 0x80) ? 1 : 0));
                if (is_msc && attr == 2) {
                    if (ea & 0x80) { in_d = dci; in_m = mps; }
                    else { out_d = dci; out_m = mps; }
                }
            }
            p += dlen;
        }

        if (!is_msc || !in_d || !out_d) { xhci_disable_slot(s); continue; }
        if (xhci_set_configuration(s, cfg_val) != 0) { xhci_disable_slot(s); continue; }

        slot = s; in_dci = in_d; out_dci = out_d; in_mps = in_m; out_mps = out_m;
        in_idx = out_idx = 0; in_cycle = out_cycle = 1;

        for (int i = 0; i < BULK_RING_TRBS; i++) { in_ring[i].param=in_ring[i].status=in_ring[i].control=0; out_ring[i].param=out_ring[i].status=out_ring[i].control=0; }
        in_ring[BULK_RING_TRBS-1].param = (u64)&in_ring[0]; in_ring[BULK_RING_TRBS-1].control = 1u|(1u<<1)|(6u<<10);
        out_ring[BULK_RING_TRBS-1].param = (u64)&out_ring[0]; out_ring[BULK_RING_TRBS-1].control = 1u|(1u<<1)|(6u<<10);

        if (xhci_configure_bulk(slot, in_dci, in_mps, in_ring, out_dci, out_mps, out_ring) != 0) { serial_puts("  MSC configure_bulk fail\n"); xhci_disable_slot(slot); continue; }

        for (int i = 0; i < 5; i++) { if (scsi_test_unit_ready(0) == 0) break; scsi_request_sense(0); }
        scsi_inquiry(0);
        scsi_request_sense(0);
        if (scsi_read_capacity(0) != 0) { scsi_request_sense(0); scsi_read_capacity(0); }

        ready = 1;
        serial_puts("  USB-MSC ready  blocks="); serial_dec(block_count); serial_puts(" size="); serial_dec(block_size); serial_puts("\n");
        return 0;
    }
    return -1;
}
