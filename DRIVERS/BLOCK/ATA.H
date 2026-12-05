#pragma once
#include "TYPES.H"

int  ata_init(void);
int  ata_read_sectors(u32 lba, u32 count, void *buf);
int  ata_present(void);
int  ata_write_sectors(u32 lba, u32 count, const void *buf);
int  ata_flush(void);
u32  ata_block_count(void);
