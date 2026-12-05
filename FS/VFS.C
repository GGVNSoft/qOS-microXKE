#include "VFS.H"
#include "RAMFS.H"
#include "FAT32.H"
#include "STRING.H"

typedef struct {
    char path[VFS_MAX_PATH];
    const VFS_FS *fs;
    void *ctx;
    int used;
} VFS_MOUNT;

static VFS_MOUNT mounts[VFS_MAX_MOUNTS];

static void copy_name(char *dst, const char *src, int cap) {
    int i = 0;
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void norm_mount(char *out, const char *in) {
    if (!in || !*in) { copy_name(out, "/", VFS_MAX_PATH); return; }
    int n = 0;
    if (in[0] != '/') out[n++] = '/';
    for (int i = 0; in[i] && n < VFS_MAX_PATH - 1; i++) {
        if (in[i] == '/' && n > 0 && out[n - 1] == '/') continue;
        out[n++] = in[i];
    }
    while (n > 1 && out[n - 1] == '/') n--;
    out[n] = 0;
    if (n == 0) { out[0] = '/'; out[1] = 0; }
}

static void fat_abs(const char *rel, char *out) {
    int n = 0;
    out[n++] = '/';
    for (int i = 0; rel[i] && n < VFS_MAX_PATH - 1; i++) out[n++] = rel[i];
    out[n] = 0;
}

static int fat_stat(void *ctx, const char *rel, VFS_DIRENT *out) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    FAT32_DIRENT d;
    if (fat32_stat(abs, &d) != 0) return -1;
    copy_name(out->name, d.name, VFS_MAX_NAME);
    out->size = d.size;
    out->first_cluster = d.first_cluster;
    out->attr = d.attr;
    out->is_dir = d.is_dir;
    return 0;
}

typedef struct {
    vfs_list_cb cb;
    void *ctx;
} FAT_LS;

static void fat_ls_cb(const FAT32_DIRENT *e, void *ctx) {
    FAT_LS *c = (FAT_LS *)ctx;
    VFS_DIRENT v;
    copy_name(v.name, e->name, VFS_MAX_NAME);
    v.size = e->size;
    v.first_cluster = e->first_cluster;
    v.attr = e->attr;
    v.is_dir = e->is_dir;
    c->cb(&v, c->ctx);
}

static int fat_list(void *ctx, const char *rel, vfs_list_cb cb, void *arg) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    FAT_LS c = { cb, arg };
    return fat32_list(abs, fat_ls_cb, &c);
}

static int fat_read_at(void *ctx, const char *rel, u32 off, u8 *buf, u32 len, u32 *out) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return fat32_read_file_at(abs, off, buf, len, out);
}

static int fat_write(void *ctx, const char *rel, const u8 *buf, u32 len, int append) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return append ? fat32_append_file(abs, buf, len) : fat32_write_file(abs, buf, len);
}

static int fat_mkdir(void *ctx, const char *rel) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return fat32_mkdir(abs);
}

static int fat_remove(void *ctx, const char *rel) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return fat32_remove(abs);
}

static int fat_rmdir(void *ctx, const char *rel) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return fat32_rmdir(abs);
}

static int fat_touch(void *ctx, const char *rel) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return fat32_touch(abs);
}

static int fat_truncate(void *ctx, const char *rel, u32 size) {
    (void)ctx;
    char abs[VFS_MAX_PATH];
    fat_abs(rel, abs);
    return fat32_truncate(abs, size);
}

static int fat_rename(void *ctx, const char *oldrel, const char *newrel) {
    (void)ctx;
    char ao[VFS_MAX_PATH], an[VFS_MAX_PATH];
    fat_abs(oldrel, ao);
    fat_abs(newrel, an);
    return fat32_move(ao, an);
}

static const VFS_FS fat32_vfs = {
    "fat32",
    fat_stat,
    fat_list,
    fat_read_at,
    fat_write,
    fat_mkdir,
    fat_remove,
    fat_rmdir,
    fat_touch,
    fat_truncate,
    fat_rename
};

int vfs_init(void) {
    memset(mounts, 0, sizeof(mounts));
    ramfs_reset();
    vfs_mount("/", &fat32_vfs, 0);
    vfs_mount("/tmp", ramfs_fs(), 0);
    return 0;
}

int vfs_mount(const char *path, const VFS_FS *fs, void *ctx) {
    if (!fs) return -1;
    char np[VFS_MAX_PATH];
    norm_mount(np, path);
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && strcmp(mounts[i].path, np) == 0) {
            mounts[i].fs = fs;
            mounts[i].ctx = ctx;
            return 0;
        }
    }
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used) continue;
        copy_name(mounts[i].path, np, VFS_MAX_PATH);
        mounts[i].fs = fs;
        mounts[i].ctx = ctx;
        mounts[i].used = 1;
        return 0;
    }
    return -1;
}

int vfs_umount(const char *path) {
    char np[VFS_MAX_PATH];
    norm_mount(np, path);
    if (strcmp(np, "/") == 0) return -1;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (mounts[i].used && strcmp(mounts[i].path, np) == 0) {
            mounts[i].used = 0;
            return 0;
        }
    }
    return -1;
}

static VFS_MOUNT *vfs_resolve(const char *path, const char **rel_out) {
    if (!path) path = "/";
    VFS_MOUNT *best = 0;
    int bestlen = -1;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!mounts[i].used) continue;
        int n = (int)strlen(mounts[i].path);
        if (n == 1 && mounts[i].path[0] == '/') {
            if (path[0] != '/') continue;
        } else {
            if (strncmp(path, mounts[i].path, n) != 0) continue;
            if (path[n] != 0 && path[n] != '/') continue;
        }
        if (n > bestlen) { best = &mounts[i]; bestlen = n; }
    }
    if (!best) return 0;
    const char *rel = path + bestlen;
    while (*rel == '/') rel++;
    *rel_out = rel;
    return best;
}

int vfs_mount_count(void) {
    int n = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) if (mounts[i].used) n++;
    return n;
}

const char *vfs_mount_path(int i) {
    int n = 0;
    for (int k = 0; k < VFS_MAX_MOUNTS; k++) {
        if (!mounts[k].used) continue;
        if (n++ == i) return mounts[k].path;
    }
    return 0;
}

const char *vfs_mount_name(int i) {
    int n = 0;
    for (int k = 0; k < VFS_MAX_MOUNTS; k++) {
        if (!mounts[k].used) continue;
        if (n++ == i) return mounts[k].fs->name;
    }
    return 0;
}

const char *vfs_mount_of(const char *path) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    return m ? m->path : 0;
}

int vfs_stat(const char *path, VFS_DIRENT *out) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->stat) return -1;
    return m->fs->stat(m->ctx, rel, out);
}

int vfs_list(const char *path, vfs_list_cb cb, void *ctx) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->list) return -1;
    return m->fs->list(m->ctx, rel, cb, ctx);
}

int vfs_read_file_at(const char *path, u32 offset, u8 *buf, u32 len, u32 *out_read) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->read_at) return -1;
    return m->fs->read_at(m->ctx, rel, offset, buf, len, out_read);
}

int vfs_read_file(const char *path, u8 *buf, u32 max_len, u32 *out_len) {
    VFS_DIRENT d;
    if (vfs_stat(path, &d) != 0 || d.is_dir) return -1;
    if (d.size == 0) { *out_len = 0; return 0; }
    u32 n = d.size;
    if (n > max_len) n = max_len;
    u32 got = 0;
    if (vfs_read_file_at(path, 0, buf, n, &got) != 0) return -1;
    *out_len = got;
    return 0;
}

int vfs_write_file(const char *path, const u8 *buf, u32 len) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->write) return -1;
    return m->fs->write(m->ctx, rel, buf, len, 0);
}

int vfs_append_file(const char *path, const u8 *buf, u32 len) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->write) return -1;
    return m->fs->write(m->ctx, rel, buf, len, 1);
}

int vfs_mkdir(const char *path) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->mkdir) return -1;
    return m->fs->mkdir(m->ctx, rel);
}

int vfs_remove(const char *path) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->remove) return -1;
    return m->fs->remove(m->ctx, rel);
}

int vfs_rmdir(const char *path) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->rmdir) return -1;
    return m->fs->rmdir(m->ctx, rel);
}

int vfs_touch(const char *path) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->touch) return -1;
    return m->fs->touch(m->ctx, rel);
}

int vfs_truncate(const char *path, u32 size) {
    const char *rel;
    VFS_MOUNT *m = vfs_resolve(path, &rel);
    if (!m || !m->fs->truncate) return -1;
    return m->fs->truncate(m->ctx, rel, size);
}

int vfs_cp(const char *src, const char *dst) {
    VFS_DIRENT d;
    if (vfs_stat(src, &d) != 0 || d.is_dir) return -1;
    static u8 buf[1024];
    u32 off = 0;
    int first = 1;
    while (off < d.size) {
        u32 want = d.size - off;
        if (want > sizeof(buf)) want = sizeof(buf);
        u32 got = 0;
        if (vfs_read_file_at(src, off, buf, want, &got) != 0 || got == 0) return -1;
        int rc = first ? vfs_write_file(dst, buf, got) : vfs_append_file(dst, buf, got);
        if (rc != 0) return -1;
        first = 0;
        off += got;
    }
    if (d.size == 0) return vfs_write_file(dst, 0, 0);
    return 0;
}

int vfs_move(const char *oldpath, const char *newpath) {
    const char *r1, *r2;
    VFS_MOUNT *m1 = vfs_resolve(oldpath, &r1);
    VFS_MOUNT *m2 = vfs_resolve(newpath, &r2);
    if (!m1 || !m2) return -1;
    if (m1 == m2 && m1->fs->rename)
        return m1->fs->rename(m1->ctx, r1, r2);
    if (vfs_cp(oldpath, newpath) != 0) return -1;
    VFS_DIRENT d;
    if (vfs_stat(oldpath, &d) != 0) return -1;
    return d.is_dir ? vfs_rmdir(oldpath) : vfs_remove(oldpath);
}
