#include "BLKDEV.H"
#include "FAT32.H"
#include "CONSOLE.H"
#include "STRING.H"

#define BLK_MAX 8

static BLKDEV devs[BLK_MAX];
static int    ndev = 0;

void blkdev_reset(void) { ndev = 0; }

int blkdev_register(const char *name, const char *desc, u32 blocks, u32 bsize,
                    int (*rd)(u32, u32, void *),
                    int (*wr)(u32, u32, const void *),
                    int (*fl)(void)) {
    if (ndev >= BLK_MAX) return -1;
    BLKDEV *d = &devs[ndev++];
    d->name  = name;
    d->desc  = desc;
    d->blocks = blocks;
    d->bsize = bsize;
    d->read  = rd;
    d->write = wr;
    d->flush = fl;
    return 0;
}

int blkdev_count(void) { return ndev; }
const BLKDEV *blkdev_get(int i) { return (i >= 0 && i < ndev) ? &devs[i] : 0; }

static int streq(const char *a, const char *b) { return strcmp(a, b) == 0; }

const BLKDEV *blkdev_find(const char *name) {
    for (int i = 0; i < ndev; i++)
        if (streq(devs[i].name, name)) return &devs[i];
    return 0;
}

int blkdev_select(const BLKDEV *d) {
    if (!d) return -1;
    fat32_set_block(d->read, d->write, d->flush);
    return 0;
}

int blkdev_mount(const char *name) {
    const BLKDEV *d = blkdev_find(name);
    if (!d) {
        console_printf("mount: no device '%s' (try 'disks')\n", name);
        return -1;
    }
    blkdev_select(d);
    int rc = fat32_init();
    if (rc == 0) {
        console_printf("mounted %s: FAT32\n", d->name);
        return 0;
    }
    console_printf("mount: %s has no usable FAT32 (err %d)\n", d->name, rc);
    return rc;
}

int blkdev_mount_auto(void) {
    for (int i = 0; i < ndev; i++) {
        blkdev_select(&devs[i]);
        if (fat32_init() == 0) {
            console_printf("mounted %s: FAT32\n", devs[i].name);
            return 0;
        }
    }
    return -1;
}

void blkdev_list(void) {
    if (ndev == 0) {
        console_print_markup("No block devices found\n");
        return;
    }
    console_printf("%-6s %-24s %10s %8s\n", "DEV", "DESC", "SECTORS", "SIZE");
    for (int i = 0; i < ndev; i++) {
        u64 mb = ((u64)devs[i].blocks * 512) / (1024 * 1024);
        console_printf("%-6s %-24s %10u %6u MB\n",
                       devs[i].name, devs[i].desc,
                       (unsigned)devs[i].blocks, (unsigned)mb);
    }
}
