#include "RAMFS.H"
#include "STRING.H"

#define RAMFS_MAX_NODES  64
#define RAMFS_NAME_MAX   32
#define RAMFS_POOL_ADDR  0x600000ULL
#define RAMFS_POOL_SIZE  (1024u * 1024u)

typedef struct {
    char name[RAMFS_NAME_MAX];
    int  parent;
    int  used;
    int  is_dir;
    u32  size;
    u32  cap;
    u32  off;
} RAMFS_NODE;

static RAMFS_NODE nodes[RAMFS_MAX_NODES];
static u32 pool_used;
static u8 *const pool = (u8 *)(u64)RAMFS_POOL_ADDR;

static void name_copy(char *dst, const char *src, int cap) {
    int i = 0;
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

void ramfs_reset(void) {
    memset(nodes, 0, sizeof(nodes));
    pool_used = 0;
    nodes[0].used = 1;
    nodes[0].is_dir = 1;
    nodes[0].parent = -1;
    nodes[0].name[0] = 0;
}

static int find_child(int parent, const char *name) {
    for (int i = 1; i < RAMFS_MAX_NODES; i++) {
        if (!nodes[i].used || nodes[i].parent != parent) continue;
        if (strcmp(nodes[i].name, name) == 0) return i;
    }
    return -1;
}

static int find_node(const char *rel) {
    int cur = 0;
    if (!rel || !*rel) return 0;
    const char *p = rel;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        char name[RAMFS_NAME_MAX];
        int n = 0;
        while (*p && *p != '/') {
            if (n < RAMFS_NAME_MAX - 1) name[n++] = *p;
            p++;
        }
        name[n] = 0;
        int next = find_child(cur, name);
        if (next < 0) return -1;
        cur = next;
    }
    return cur;
}

static int split_last(const char *rel, char *parent, char *name) {
    int len = (int)strlen(rel);
    if (len == 0) return -1;
    int slash = -1;
    for (int i = 0; i < len; i++) if (rel[i] == '/') slash = i;
    int nl = len - (slash + 1);
    if (nl <= 0 || nl >= RAMFS_NAME_MAX) return -1;
    for (int i = 0; i < nl; i++) name[i] = rel[slash + 1 + i];
    name[nl] = 0;
    if (slash < 0) {
        parent[0] = 0;
    } else {
        for (int i = 0; i < slash; i++) parent[i] = rel[i];
        parent[slash] = 0;
    }
    return 0;
}

static int new_node(int parent, const char *name, int is_dir) {
    for (int i = 1; i < RAMFS_MAX_NODES; i++) {
        if (nodes[i].used) continue;
        memset(&nodes[i], 0, sizeof(nodes[i]));
        nodes[i].used = 1;
        nodes[i].parent = parent;
        nodes[i].is_dir = is_dir;
        name_copy(nodes[i].name, name, RAMFS_NAME_MAX);
        return i;
    }
    return -1;
}

static int ensure_cap(int idx, u32 need) {
    if (nodes[idx].cap >= need) return 0;
    if (pool_used + need > RAMFS_POOL_SIZE) return -1;
    u32 noff = pool_used;
    pool_used += need;
    if (nodes[idx].size) memcpy(pool + noff, pool + nodes[idx].off, nodes[idx].size);
    nodes[idx].off = noff;
    nodes[idx].cap = need;
    return 0;
}

static void fill_dirent(int idx, VFS_DIRENT *out) {
    memset(out, 0, sizeof(*out));
    if (idx == 0) name_copy(out->name, "/", VFS_MAX_NAME);
    else name_copy(out->name, nodes[idx].name, VFS_MAX_NAME);
    out->size = nodes[idx].size;
    out->is_dir = nodes[idx].is_dir;
    out->attr = nodes[idx].is_dir ? 0x10 : 0x20;
}

static int ramfs_stat(void *ctx, const char *rel, VFS_DIRENT *out) {
    (void)ctx;
    int idx = find_node(rel);
    if (idx < 0) return -1;
    fill_dirent(idx, out);
    return 0;
}

static int ramfs_list(void *ctx, const char *rel, vfs_list_cb cb, void *arg) {
    (void)ctx;
    int idx = find_node(rel);
    if (idx < 0 || !nodes[idx].is_dir) return -1;
    for (int i = 1; i < RAMFS_MAX_NODES; i++) {
        if (!nodes[i].used || nodes[i].parent != idx) continue;
        VFS_DIRENT e;
        fill_dirent(i, &e);
        cb(&e, arg);
    }
    return 0;
}

static int ramfs_read_at(void *ctx, const char *rel, u32 off, u8 *buf, u32 len, u32 *out) {
    (void)ctx;
    int idx = find_node(rel);
    if (idx < 0 || nodes[idx].is_dir) return -1;
    if (off >= nodes[idx].size) { *out = 0; return 0; }
    u32 n = nodes[idx].size - off;
    if (n > len) n = len;
    memcpy(buf, pool + nodes[idx].off + off, n);
    *out = n;
    return 0;
}

static int ramfs_write(void *ctx, const char *rel, const u8 *buf, u32 len, int append) {
    (void)ctx;
    if (!rel || !*rel) return -1;
    int idx = find_node(rel);
    if (idx < 0) {
        char parent[VFS_MAX_PATH], name[RAMFS_NAME_MAX];
        if (split_last(rel, parent, name) != 0) return -1;
        int pidx = find_node(parent);
        if (pidx < 0 || !nodes[pidx].is_dir) return -1;
        idx = new_node(pidx, name, 0);
        if (idx < 0) return -1;
    }
    if (nodes[idx].is_dir) return -1;
    u32 off = append ? nodes[idx].size : 0;
    u32 need = off + len;
    if (ensure_cap(idx, need) != 0) return -1;
    if (len) memcpy(pool + nodes[idx].off + off, buf, len);
    nodes[idx].size = need;
    return 0;
}

static int ramfs_mkdir(void *ctx, const char *rel) {
    (void)ctx;
    if (!rel || !*rel) return -1;
    if (find_node(rel) >= 0) return -1;
    char parent[VFS_MAX_PATH], name[RAMFS_NAME_MAX];
    if (split_last(rel, parent, name) != 0) return -1;
    int pidx = find_node(parent);
    if (pidx < 0 || !nodes[pidx].is_dir) return -1;
    return new_node(pidx, name, 1) >= 0 ? 0 : -1;
}

static int ramfs_remove(void *ctx, const char *rel) {
    (void)ctx;
    int idx = find_node(rel);
    if (idx <= 0 || nodes[idx].is_dir) return -1;
    nodes[idx].used = 0;
    return 0;
}

static int ramfs_rmdir(void *ctx, const char *rel) {
    (void)ctx;
    int idx = find_node(rel);
    if (idx <= 0 || !nodes[idx].is_dir) return -1;
    for (int i = 1; i < RAMFS_MAX_NODES; i++)
        if (nodes[i].used && nodes[i].parent == idx) return -1;
    nodes[idx].used = 0;
    return 0;
}

static int ramfs_touch(void *ctx, const char *rel) {
    (void)ctx;
    if (!rel || !*rel) return -1;
    if (find_node(rel) >= 0) return 0;
    return ramfs_write(ctx, rel, 0, 0, 0);
}

static int ramfs_truncate(void *ctx, const char *rel, u32 size) {
    (void)ctx;
    int idx = find_node(rel);
    if (idx < 0 || nodes[idx].is_dir) return -1;
    if (ensure_cap(idx, size) != 0) return -1;
    nodes[idx].size = size;
    return 0;
}

static int ramfs_rename(void *ctx, const char *oldrel, const char *newrel) {
    (void)ctx;
    int idx = find_node(oldrel);
    if (idx <= 0) return -1;
    char parent[VFS_MAX_PATH], name[RAMFS_NAME_MAX];
    if (split_last(newrel, parent, name) != 0) return -1;
    int pidx = find_node(parent);
    if (pidx < 0 || !nodes[pidx].is_dir) return -1;
    int other = find_child(pidx, name);
    if (other >= 0 && other != idx) return -1;
    nodes[idx].parent = pidx;
    name_copy(nodes[idx].name, name, RAMFS_NAME_MAX);
    return 0;
}

static const VFS_FS ramfs = {
    "ramfs",
    ramfs_stat,
    ramfs_list,
    ramfs_read_at,
    ramfs_write,
    ramfs_mkdir,
    ramfs_remove,
    ramfs_rmdir,
    ramfs_touch,
    ramfs_truncate,
    ramfs_rename
};

const VFS_FS *ramfs_fs(void) { return &ramfs; }

u32 ramfs_used_bytes(void) { return pool_used; }
u32 ramfs_total_bytes(void) { return RAMFS_POOL_SIZE; }

u32 ramfs_file_count(void) {
    u32 n = 0;
    for (int i = 1; i < RAMFS_MAX_NODES; i++)
        if (nodes[i].used && !nodes[i].is_dir) n++;
    return n;
}

u32 ramfs_node_count(void) {
    u32 n = 0;
    for (int i = 0; i < RAMFS_MAX_NODES; i++) if (nodes[i].used) n++;
    return n;
}
