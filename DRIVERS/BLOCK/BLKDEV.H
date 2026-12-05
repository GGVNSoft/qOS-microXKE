#pragma once
#include "TYPES.H"

 

typedef struct {
    const char *name;
    const char *desc;
    u32 blocks;         
    u32 bsize;          
    int (*read)(u32 lba, u32 count, void *buf);
    int (*write)(u32 lba, u32 count, const void *buf);
    int (*flush)(void);
} BLKDEV;

void blkdev_reset(void);
int  blkdev_register(const char *name, const char *desc, u32 blocks, u32 bsize,
                     int (*rd)(u32, u32, void *),
                     int (*wr)(u32, u32, const void *),
                     int (*fl)(void));

int  blkdev_count(void);
const BLKDEV *blkdev_get(int i);
const BLKDEV *blkdev_find(const char *name);

int  blkdev_select(const BLKDEV *d);    
int  blkdev_mount(const char *name);    
int  blkdev_mount_auto(void);           
void blkdev_list(void);
