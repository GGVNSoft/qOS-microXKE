#pragma once
#include "TYPES.H"

#define FAT32_SECTOR_SIZE 512
#define FAT32_MAX_NAME 256
#define FAT32_MAX_PATH 256

#define FAT_ATTR_READ_ONLY 0x01
#define FAT_ATTR_HIDDEN    0x02
#define FAT_ATTR_SYSTEM    0x04
#define FAT_ATTR_VOLUME_ID 0x08
#define FAT_ATTR_DIRECTORY 0x10
#define FAT_ATTR_ARCHIVE   0x20
#define FAT_ATTR_LFN       0x0F

typedef struct {
    char name[FAT32_MAX_NAME];
    u32  size;
    u32  first_cluster;
    u8   attr;
    int  is_dir;
} FAT32_DIRENT;

typedef void (*fat32_list_cb)(const FAT32_DIRENT *e, void *ctx);

int  fat32_init(void);
int  fat32_mounted(void);
void fat32_info(void);

int  fat32_list(const char *path, fat32_list_cb cb, void *ctx);
int  fat32_stat(const char *path, FAT32_DIRENT *out);
int  fat32_read_file(const char *path, u8 *buf, u32 max_len, u32 *out_len);
int  fat32_read_file_at(const char *path, u32 offset, u8 *buf, u32 len, u32 *out_read);

u32  fat32_cluster_count(void);
u32  fat32_part_lba(void);

int  fat32_write_file(const char *path, const u8 *buf, u32 len);
int  fat32_append_file(const char *path, const u8 *buf, u32 len);
int  fat32_mkdir(const char *path);
int  fat32_remove(const char *path);
int  fat32_rmdir(const char *path);
int  fat32_rename(const char *oldpath, const char *newname);
int  fat32_touch(const char *path);
int  fat32_truncate(const char *path, u32 size);
int  fat32_cp(const char *src, const char *dst);
int  fat32_move(const char *oldpath, const char *newpath);
void fat32_set_block(int (*rd)(u32,u32,void*), int (*wr)(u32,u32,const void*), int (*fl)(void));
