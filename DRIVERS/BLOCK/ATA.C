#include "ATA.H"
#include "IO.H"

#define ATA_PRIMARY 0x1F0

#define ATA_REG_DATA   (ATA_PRIMARY + 0)
#define ATA_REG_ERROR  (ATA_PRIMARY + 1)
#define ATA_REG_COUNT  (ATA_PRIMARY + 2)
#define ATA_REG_LBA0   (ATA_PRIMARY + 3)
#define ATA_REG_LBA1   (ATA_PRIMARY + 4)
#define ATA_REG_LBA2   (ATA_PRIMARY + 5)
#define ATA_REG_LBA3   (ATA_PRIMARY + 6)
#define ATA_REG_STATUS (ATA_PRIMARY + 7)
#define ATA_REG_CMD    (ATA_PRIMARY + 7)

#define ATA_SR_BSY 0x80
#define ATA_SR_DRQ 0x08
#define ATA_SR_ERR 0x01

#define ATA_CMD_READ_PIO 0x20

static int present = 0;
static u32 ata_sectors = 0;

u32 ata_block_count(void) { return ata_sectors; }

static int wait_not_bsy(void) {
    int timeout = 1000000;
    while (timeout--) {
        u8 st = inb(ATA_REG_STATUS);
        if (!(st & ATA_SR_BSY)) return st;
        io_wait();
    }
    return -1;
}

static int wait_drq(void) {
    int timeout = 1000000;
    while (timeout--) {
        u8 st = inb(ATA_REG_STATUS);
        if (st & ATA_SR_ERR) return -1;
        if (!(st & ATA_SR_BSY) && (st & ATA_SR_DRQ)) return 0;
        io_wait();
    }
    return -1;
}

int ata_present(void) { return present; }

int ata_init(void) {
    outb(ATA_REG_LBA3, 0xE0);
    outb(ATA_REG_COUNT, 0);
    u8 st = inb(ATA_REG_STATUS);
    present = (st != 0xFF);
    if (!present) return -1;

     

    if (wait_not_bsy() >= 0) {
        outb(ATA_REG_LBA3, 0xA0);
        outb(ATA_REG_COUNT, 0);
        outb(ATA_REG_LBA0, 0);
        outb(ATA_REG_LBA1, 0);
        outb(ATA_REG_LBA2, 0);
        outb(ATA_REG_CMD, 0xEC);
        if (wait_drq() == 0) {
            u16 id[256];
            for (int i = 0; i < 256; i++) id[i] = inw(ATA_REG_DATA);
            ata_sectors = (u32)id[60] | ((u32)id[61] << 16);
            if (ata_sectors == 0) ata_sectors = 0x0FFFFFFFu;
        }
    }
    return 0;
}

int ata_read_sectors(u32 lba, u32 count, void *buf) {
    u16 *out = (u16 *)buf;
    if (count == 0) return 0;

    for (u32 s = 0; s < count; s++) {
        u32 cur = lba + s;

        if (wait_not_bsy() < 0) return -1;

        outb(ATA_REG_LBA3, (u8)(0xE0 | ((cur >> 24) & 0x0F)));
        outb(ATA_REG_COUNT, 1);
        outb(ATA_REG_LBA0, (u8)(cur & 0xFF));
        outb(ATA_REG_LBA1, (u8)((cur >> 8) & 0xFF));
        outb(ATA_REG_LBA2, (u8)((cur >> 16) & 0xFF));
        outb(ATA_REG_CMD, ATA_CMD_READ_PIO);

        if (wait_drq() != 0) return -1;

        for (int i = 0; i < 256; i++) out[i] = inw(ATA_REG_DATA);
        out += 256;

        (void)inb(ATA_REG_STATUS);
    }
    return 0;
}

#define ATA_CMD_WRITE_PIO 0x30
#define ATA_CMD_FLUSH     0xE7

int ata_write_sectors(u32 lba, u32 count, const void *buf) {
    const u16 *in = (const u16 *)buf;
    if (count == 0) return 0;

    for (u32 s = 0; s < count; s++) {
        u32 cur = lba + s;

        if (wait_not_bsy() < 0) return -1;

        outb(ATA_REG_LBA3, (u8)(0xE0 | ((cur >> 24) & 0x0F)));
        outb(ATA_REG_COUNT, 1);
        outb(ATA_REG_LBA0, (u8)(cur & 0xFF));
        outb(ATA_REG_LBA1, (u8)((cur >> 8) & 0xFF));
        outb(ATA_REG_LBA2, (u8)((cur >> 16) & 0xFF));
        outb(ATA_REG_CMD, ATA_CMD_WRITE_PIO);

        if (wait_drq() != 0) return -1;

        for (int i = 0; i < 256; i++) outw(ATA_REG_DATA, in[i]);
        in += 256;

        (void)inb(ATA_REG_STATUS);
        if (wait_not_bsy() < 0) return -1;
        if (inb(ATA_REG_STATUS) & ATA_SR_ERR) return -1;
    }
    return 0;
}

int ata_flush(void) {
    if (wait_not_bsy() < 0) return -1;
    outb(ATA_REG_CMD, ATA_CMD_FLUSH);
    if (wait_not_bsy() < 0) return -1;
    return (inb(ATA_REG_STATUS) & ATA_SR_ERR) ? -1 : 0;
}
