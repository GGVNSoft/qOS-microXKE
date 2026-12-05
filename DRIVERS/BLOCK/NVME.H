#pragma once
#include "TYPES.H"

 



int  nvme_init(void);
int  nvme_present(void);

int  nvme_read_sectors(u32 lba, u32 count, void *buf);
int  nvme_write_sectors(u32 lba, u32 count, const void *buf);
int  nvme_flush(void);

u32  nvme_block_count(void);    
u32  nvme_block_size(void);     
u32  nvme_lba_size(void);       
u32  nvme_nsid(void);
const char *nvme_model(void);
void nvme_info(void);
