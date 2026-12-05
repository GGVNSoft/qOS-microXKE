#pragma once
#include "VFS.H"

const VFS_FS *ramfs_fs(void);
void ramfs_reset(void);

u32 ramfs_used_bytes(void);
u32 ramfs_total_bytes(void);
u32 ramfs_file_count(void);
u32 ramfs_node_count(void);
