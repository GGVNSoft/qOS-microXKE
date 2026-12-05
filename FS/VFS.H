#pragma once
#include "TYPES.H"

#define VFS_MAX_PATH 256
#define VFS_MAX_NAME 256
#define VFS_MAX_MOUNTS 8

typedef struct {
    char name[VFS_MAX_NAME];
    u32  size;
    u32  first_cluster;
    u8   attr;
    int  is_dir;
} VFS_DIRENT;

typedef void (*vfs_list_cb)(const VFS_DIRENT *e, void *ctx);

struct VFS_FS;

int  vfs_init(void);
int  vfs_mount(const char *path, const struct VFS_FS *fs, void *ctx);
int  vfs_umount(const char *path);

int  vfs_stat(const char *path, VFS_DIRENT *out);
int  vfs_list(const char *path, vfs_list_cb cb, void *ctx);
int  vfs_read_file(const char *path, u8 *buf, u32 max_len, u32 *out_len);
int  vfs_read_file_at(const char *path, u32 offset, u8 *buf, u32 len, u32 *out_read);
int  vfs_write_file(const char *path, const u8 *buf, u32 len);
int  vfs_append_file(const char *path, const u8 *buf, u32 len);
int  vfs_mkdir(const char *path);
int  vfs_remove(const char *path);
int  vfs_rmdir(const char *path);
int  vfs_touch(const char *path);
int  vfs_truncate(const char *path, u32 size);
int  vfs_cp(const char *src, const char *dst);
int  vfs_move(const char *oldpath, const char *newpath);

int  vfs_mount_count(void);
const char *vfs_mount_path(int i);
const char *vfs_mount_name(int i);
const char *vfs_mount_of(const char *path);

typedef struct VFS_FS {
    const char *name;
    int (*stat)(void *ctx, const char *rel, VFS_DIRENT *out);
    int (*list)(void *ctx, const char *rel, vfs_list_cb cb, void *arg);
    int (*read_at)(void *ctx, const char *rel, u32 off, u8 *buf, u32 len, u32 *out);
    int (*write)(void *ctx, const char *rel, const u8 *buf, u32 len, int append);
    int (*mkdir)(void *ctx, const char *rel);
    int (*remove)(void *ctx, const char *rel);
    int (*rmdir)(void *ctx, const char *rel);
    int (*touch)(void *ctx, const char *rel);
    int (*truncate)(void *ctx, const char *rel, u32 size);
    int (*rename)(void *ctx, const char *oldrel, const char *newrel);
} VFS_FS;
