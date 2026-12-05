#include "NVME.H"
#include "PCI.H"
#include "STRING.H"
#include "CONSOLE.H"
#include "PRINTF.H"
#include "IO.H"

 
#define NVME_REG_CAP    0x00
#define NVME_REG_VS     0x08
#define NVME_REG_CC     0x14
#define NVME_REG_CSTS   0x1C
#define NVME_REG_AQA    0x24
#define NVME_REG_ASQ    0x28
#define NVME_REG_ACQ    0x30
#define NVME_DOORBELL   0x1000

 
#define NVME_MEM_BASE   0x400000ULL
#define NVME_ASQ        (NVME_MEM_BASE + 0x0000)
#define NVME_ACQ        (NVME_MEM_BASE + 0x1000)
#define NVME_IOQ        (NVME_MEM_BASE + 0x2000)
#define NVME_IOCQ       (NVME_MEM_BASE + 0x3000)
#define NVME_ID         (NVME_MEM_BASE + 0x4000)
#define NVME_BUF        (NVME_MEM_BASE + 0x5000)
#define NVME_MEM_SIZE   0x6000

#define NVME_QD         64           

 
#define NVME_ADMIN_CREATE_SQ   0x01
#define NVME_ADMIN_CREATE_CQ   0x05
#define NVME_ADMIN_IDENTIFY    0x06

 
#define NVME_CMD_FLUSH         0x00
#define NVME_CMD_WRITE         0x01
#define NVME_CMD_READ          0x02

static volatile u8 *base = 0;
static u64 cap = 0;
static int present = 0;

static u32 admin_head = 0, admin_tail = 0, admin_phase = 1;
static u32 io_head = 0, io_tail = 0, io_phase = 1;

static u32 g_nsid = 1;
static u64 g_nsze = 0;
static u32 lba_size = 512;
static u32 block_count = 0;          
static u16 g_cid = 1;
static char model[41];

static inline u32 rd32(u32 off) {
    return *(volatile u32 *)(base + off);
}
static inline void wr32(u32 off, u32 v) {
    *(volatile u32 *)(base + off) = v;
    mb();
}
static u64 rd64(u32 off) {
    u32 lo = rd32(off);
    u32 hi = rd32(off + 4);
    return ((u64)hi << 32) | lo;
}

static void doorbell(u32 qid, u32 val, int cq) {
    u32 stride = 4u << ((u32)(cap >> 32) & 0xF);
    u32 off = NVME_DOORBELL + (2u * qid + (cq ? 1u : 0u)) * stride;
    wr32(off, val);
}

 
static int submit(u32 qid, const u32 *cmd, int admin) {
    volatile u32 *sq = (volatile u32 *)(admin ? NVME_ASQ : NVME_IOQ);
    u32 idx = admin ? admin_tail : io_tail;
    for (int i = 0; i < 16; i++) sq[idx * 16 + i] = cmd[i];
    if (admin) admin_tail = (idx + 1) % NVME_QD;
    else       io_tail    = (idx + 1) % NVME_QD;
    mb();
    doorbell(qid, admin ? admin_tail : io_tail, 0);
    return 0;
}

static int wait_cq(u32 qid, int admin, u16 cid) {
    volatile u32 *cq = (volatile u32 *)(admin ? NVME_ACQ : NVME_IOCQ);
    u32 *head  = admin ? &admin_head  : &io_head;
    u32 *phase = admin ? &admin_phase : &io_phase;

    for (u32 spins = 0; spins < 60000000u; spins++) {
        u32 d3 = cq[(*head) * 4 + 3];
        if (((d3 >> 16) & 1u) == *phase) {
            u16 ecid = (u16)(d3 & 0xFFFF);
            u16 sc   = (u16)((d3 >> 17) & 0x7FFF);
            *head = (*head + 1) % NVME_QD;
            if (*head == 0) *phase ^= 1;
            doorbell(qid, *head, 1);
            if (ecid != cid) continue;
            return sc ? -2 : 0;
        }
        cpu_relax();
    }
    return -1;
}

static int admin_cmd(u32 *cmd) {
    u16 cid = g_cid++;
    cmd[0] = (cmd[0] & 0xFFFFu) | ((u32)cid << 16);
    submit(0, cmd, 1);
    return wait_cq(0, 1, cid);
}

static int io_cmd(u32 *cmd) {
    u16 cid = g_cid++;
    cmd[0] = (cmd[0] & 0xFFFFu) | ((u32)cid << 16);
    submit(1, cmd, 0);
    return wait_cq(1, 0, cid);
}

static int identify(u32 nsid, u32 cns, void *buf) {
    u32 cmd[16];
    memset(cmd, 0, sizeof(cmd));
    cmd[0]  = NVME_ADMIN_IDENTIFY;
    cmd[1]  = nsid;
    cmd[6]  = (u32)(u64)buf;
    cmd[7]  = (u32)((u64)buf >> 32);
    cmd[10] = cns;
    return admin_cmd(cmd);
}

static int wait_ready(int ready) {
    for (u32 i = 0; i < 5000000u; i++) {
        u32 st = rd32(NVME_REG_CSTS) & 1u;
        if (ready ? st : !st) return 0;
        cpu_relax();
    }
    return -1;
}

static int controller_reset(void) {
    u32 cc = rd32(NVME_REG_CC);
    wr32(NVME_REG_CC, cc & ~1u);
    if (wait_ready(0) != 0) return -1;
    return 0;
}

static int create_io_cq(void) {
    u32 cmd[16];
    memset(cmd, 0, sizeof(cmd));
    cmd[0]  = NVME_ADMIN_CREATE_CQ;
    cmd[6]  = (u32)NVME_IOCQ;                
    cmd[7]  = (u32)(NVME_IOCQ >> 32);
    cmd[10] = 1u | ((u32)(NVME_QD - 1) << 16);   
    cmd[11] = 1u;                            
    return admin_cmd(cmd);
}

static int create_io_sq(void) {
    u32 cmd[16];
    memset(cmd, 0, sizeof(cmd));
    cmd[0]  = NVME_ADMIN_CREATE_SQ;
    cmd[6]  = (u32)NVME_IOQ;                 
    cmd[7]  = (u32)(NVME_IOQ >> 32);
    cmd[10] = 1u | ((u32)(NVME_QD - 1) << 16);   
    cmd[11] = 1u | (1u << 16);               
    return admin_cmd(cmd);
}

static int rw(int write, u64 slba, u32 nlb, void *buf) {
    u32 cmd[16];
    memset(cmd, 0, sizeof(cmd));
    cmd[0]  = write ? NVME_CMD_WRITE : NVME_CMD_READ;
    cmd[1]  = g_nsid;
    cmd[6]  = (u32)(u64)buf;
    cmd[7]  = (u32)((u64)buf >> 32);
    cmd[10] = (u32)slba;
    cmd[11] = (u32)(slba >> 32);
    cmd[12] = (nlb - 1) & 0xFFFF;
    return io_cmd(cmd);
}

 
int nvme_present(void) { return present; }
u32 nvme_block_count(void) { return block_count; }
u32 nvme_block_size(void) { return 512; }
u32 nvme_lba_size(void) { return lba_size; }
u32 nvme_nsid(void) { return g_nsid; }
const char *nvme_model(void) { return model; }

int nvme_init(void) {
    present = 0;
    u64 bar = pci_find_nvme();
    if (!bar) return -1;
    if (bar >= 0x100000000ULL) return -2;
    base = (volatile u8 *)(u64)bar;

    cap = rd64(NVME_REG_CAP);
    if ((u32)(cap & 0xFFFF) == 0) return -3;

    memset((void *)NVME_MEM_BASE, 0, NVME_MEM_SIZE);
    admin_head = admin_tail = io_head = io_tail = 0;
    admin_phase = io_phase = 1;
    g_cid = 1;

    if (controller_reset() != 0) return -4;

    wr32(NVME_REG_AQA, ((NVME_QD - 1) << 16) | (NVME_QD - 1));
    wr32(NVME_REG_ASQ, (u32)NVME_ASQ);
    wr32(NVME_REG_ASQ + 4, (u32)(NVME_ASQ >> 32));
    wr32(NVME_REG_ACQ, (u32)NVME_ACQ);
    wr32(NVME_REG_ACQ + 4, (u32)(NVME_ACQ >> 32));

     
    wr32(NVME_REG_CC, (1u << 0) | (6u << 16) | (4u << 20));
    if (wait_ready(1) != 0) return -5;

    if (identify(0, 1, (void *)NVME_ID) != 0) return -6;
    for (int i = 0; i < 40; i++) model[i] = *(char *)(NVME_ID + 24 + i);
    model[40] = 0;
    for (int i = 39; i >= 0 && (model[i] == ' ' || model[i] == 0); i--) model[i] = 0;

    if (identify(1, 0, (void *)NVME_ID) != 0) {
         
        if (identify(0, 2, (void *)NVME_ID) != 0) return -7;
        u32 nsid = *(u32 *)NVME_ID;
        if (!nsid) return -7;
        g_nsid = nsid;
        if (identify(g_nsid, 0, (void *)NVME_ID) != 0) return -7;
    } else {
        g_nsid = 1;
    }

    g_nsze = *(u64 *)NVME_ID;
    if (!g_nsze) return -8;

    u8 flbas = *(u8 *)(NVME_ID + 26) & 0x0F;
    u32 lbaf = *(u32 *)(NVME_ID + 128 + flbas * 4);
    u8 lbads = (u8)((lbaf >> 16) & 0xFF);
    lba_size = 1u << lbads;
    if (lba_size < 512 || lba_size > 4096) return -9;

    u64 sectors = g_nsze * (lba_size / 512);
    block_count = (sectors > 0xFFFFFFFFULL) ? 0xFFFFFFFFu : (u32)sectors;

    if (create_io_cq() != 0) return -10;
    if (create_io_sq() != 0) return -11;

    present = 1;
    return 0;
}

int nvme_read_sectors(u32 lba, u32 count, void *buf) {
    if (!present) return -1;
    u8 *out = (u8 *)buf;
    u32 spb = lba_size / 512;
    while (count) {
        u64 dlba = (u64)lba / spb;
        u32 off  = (lba % spb) * 512;
        u32 chunk = spb - (lba % spb);
        if (chunk > count) chunk = count;

        if (rw(0, dlba, 1, (void *)NVME_BUF) != 0) return -2;
        memcpy(out, (u8 *)NVME_BUF + off, chunk * 512);

        out += chunk * 512;
        lba += chunk;
        count -= chunk;
    }
    return 0;
}

int nvme_write_sectors(u32 lba, u32 count, const void *buf) {
    if (!present) return -1;
    const u8 *in = (const u8 *)buf;
    u32 spb = lba_size / 512;
    while (count) {
        u64 dlba = (u64)lba / spb;
        u32 off  = (lba % spb) * 512;
        u32 chunk = spb - (lba % spb);
        if (chunk > count) chunk = count;

        if (off != 0 || chunk != spb) {
            if (rw(0, dlba, 1, (void *)NVME_BUF) != 0) return -2;
        }
        memcpy((u8 *)NVME_BUF + off, in, chunk * 512);
        if (rw(1, dlba, 1, (void *)NVME_BUF) != 0) return -3;

        in += chunk * 512;
        lba += chunk;
        count -= chunk;
    }
    return 0;
}

int nvme_flush(void) {
    if (!present) return -1;
    u32 cmd[16];
    memset(cmd, 0, sizeof(cmd));
    cmd[0] = NVME_CMD_FLUSH;
    cmd[1] = g_nsid;
    return io_cmd(cmd);
}

void nvme_info(void) {
    if (!present) {
        console_print_markup("NVMe: not found\n");
        return;
    }
    console_printf("NVMe: %s\n", model);
    console_printf("  nsid=%u  LBA=%u B  sectors=%u (512B)\n",
                   (unsigned)g_nsid, (unsigned)lba_size, (unsigned)block_count);
    console_printf("  capacity: %u MB\n",
                   (unsigned)(((u64)block_count * 512) / (1024 * 1024)));
}
