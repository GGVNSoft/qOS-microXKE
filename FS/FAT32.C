#include "FAT32.H"
#include "ATA.H"
#include "USBMSC.H"
#include "STRING.H"
#include "PRINTF.H"

#define SEC FAT32_SECTOR_SIZE
#define CLUS_MAX (512u * 128u)

static int  mounted = 0;
static u32  part_lba = 0;
static u32  bytes_per_sec = SEC;
static u32  sec_per_clus = 1;
static u32  reserved = 0;
static u32  num_fats = 0;
static u32  fat_size = 0;
static u32  root_cluster = 2;
static u32  fat_start = 0;
static u32  data_start = 0;
static u32  total_clusters = 0;

static int (*blk_read)(u32 lba, u32 count, void *buf) = 0;
static int (*blk_write)(u32 lba, u32 count, const void *buf) = 0;
static int (*blk_flush_fn)(void) = 0;

static int blk_read_sec(u32 lba, u32 count, void *buf) {
    if (blk_read) return blk_read(lba, count, buf);
    return ata_read_sectors(lba, count, buf);
}
static int blk_write_sec(u32 lba, u32 count, const void *buf) {
    if (blk_write) return blk_write(lba, count, buf);
    return ata_write_sectors(lba, count, buf);
}
static void blk_flush(void) { if (blk_flush_fn) blk_flush_fn(); else ata_flush(); }

void fat32_set_block(int (*rd)(u32,u32,void*), int (*wr)(u32,u32,const void*), int (*fl)(void)) {
    blk_read = rd; blk_write = wr; blk_flush_fn = fl;
}

static u8 sec_buf[SEC];
static u8 clus_buf[CLUS_MAX];

static u16 rd16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static u32 rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }

u32 fat32_cluster_count(void) { return total_clusters; }
u32 fat32_part_lba(void)      { return part_lba; }
int fat32_mounted(void)       { return mounted; }

static int read_sec(u32 lba, void *buf) { return blk_read_sec(lba, 1, buf); }

static u32 cluster_to_lba(u32 clus) { return data_start + (clus - 2u) * sec_per_clus; }

static u32 fat_next_cluster(u32 clus) {
    u32 off = clus * 4u;
    u32 sec_num = fat_start + off / bytes_per_sec;
    u32 idx = off % bytes_per_sec;
    if (read_sec(sec_num, sec_buf) != 0) return 0x0FFFFFFF;
    u32 val = rd32(sec_buf + idx) & 0x0FFFFFFFu;
    return val;
}

static int cluster_chain_end(u32 c) { return c >= 0x0FFFFFF8u || c == 0x0FFFFFF7u || c < 2u; }

int fat32_init(void) {
    mounted = 0;
    if (!blk_read) ata_init();

    if (read_sec(0, sec_buf) != 0) return -1;

    u32 start = 0;
    if (sec_buf[510] == 0x55 && sec_buf[511] == 0xAA) {
        u8 *pe = sec_buf + 446;
        for (int i = 0; i < 4; i++, pe += 16) {
            u8 type = pe[4];
            u32 lba = rd32(pe + 8);
            if (type == 0x0B || type == 0x0C || type == 0x0E || type == 0x06 || type == 0x04) { start = lba; break; }
            if (type == 0xEE) { start = lba ? lba : 2048; break; }
        }
    }
    part_lba = start;

    if (read_sec(part_lba, sec_buf) != 0) return -2;
    if (sec_buf[510] != 0x55 || sec_buf[511] != 0xAA) return -3;

    bytes_per_sec = rd16(sec_buf + 11); if (bytes_per_sec != SEC) return -4;
    sec_per_clus  = sec_buf[13];        if (sec_per_clus == 0) return -5;
    reserved      = rd16(sec_buf + 14);
    num_fats      = sec_buf[16];
    u32 total_sec = rd16(sec_buf + 19); if (total_sec == 0) total_sec = rd32(sec_buf + 32);
    u32 fat16_sz  = rd16(sec_buf + 22);
    fat_size      = fat16_sz ? fat16_sz : rd32(sec_buf + 36);
    root_cluster  = rd32(sec_buf + 44); if (root_cluster < 2) root_cluster = 2;

    fat_start  = part_lba + reserved;
    data_start = fat_start + num_fats * fat_size;

    u32 data_sec = total_sec - reserved - num_fats * fat_size;
    total_clusters = data_sec / sec_per_clus;

    if (fat_size == 0) return -6;
    mounted = 1;
    return 0;
}

static void name83_to_str(const u8 *e, char *out) {
    int n = 0;
    for (int i = 0; i < 8; i++) { if (e[i] != ' ') out[n++] = (char)e[i]; }
    if (e[8] != ' ') {
        out[n++] = '.';
        for (int i = 8; i < 11; i++) { if (e[i] != ' ') out[n++] = (char)e[i]; }
    }
    out[n] = 0;
}

static void lfn_put(char *out, int base, const u8 *e) {
    static const int offs[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
    for (int i = 0; i < 13; i++) {
        u16 ch = rd16(e + offs[i]);
        int pos = base + i;
        if (pos < FAT32_MAX_NAME - 1) {
            if (ch == 0x0000 || ch == 0xFFFF) { out[pos] = 0; return; }
            out[pos] = (ch < 0x80) ? (char)ch : '?';
        }
    }
}

static int read_cluster(u32 clus, u8 *buf) {
    u32 lba = cluster_to_lba(clus);
    return blk_read_sec(lba, sec_per_clus, buf);
}

static int str_ieq(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'a' && ca <= 'z') ca -= 32;
        if (cb >= 'a' && cb <= 'z') cb -= 32;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == *b;
}

static void fill_dirent(FAT32_DIRENT *d, const char *name, u8 attr, u32 clus, u32 size) {
    int i = 0; while (name[i] && i < FAT32_MAX_NAME - 1) { d->name[i] = name[i]; i++; } d->name[i] = 0;
    d->attr = attr;
    d->first_cluster = clus;
    d->size = size;
    d->is_dir = (attr & FAT_ATTR_DIRECTORY) ? 1 : 0;
}

static int dir_scan(u32 start_clus, const char *want_name, FAT32_DIRENT *found,
                    fat32_list_cb cb, void *ctx)
{
    u32 clus = start_clus;
    u32 clus_bytes = sec_per_clus * SEC;
    if (clus_bytes > CLUS_MAX) clus_bytes = CLUS_MAX;

    char lfn[FAT32_MAX_NAME];
    int lfn_len = 0;
    lfn[0] = 0;

    while (!cluster_chain_end(clus)) {
        if (read_cluster(clus, clus_buf) != 0) return -1;

        for (u32 off = 0; off + 32 <= clus_bytes; off += 32) {
            u8 *e = clus_buf + off;
            u8 first = e[0];
            if (first == 0x00) return 0;
            if (first == 0xE5) { lfn_len = 0; lfn[0] = 0; continue; }

            u8 attr = e[11];
            if (attr == FAT_ATTR_LFN) {
                int order = first & 0x1F;
                int base = (order - 1) * 13;
                if (first & 0x40) { lfn_len = base + 13; if (lfn_len > FAT32_MAX_NAME - 1) lfn_len = FAT32_MAX_NAME - 1; lfn[lfn_len] = 0; }
                lfn_put(lfn, base, e);
                continue;
            }
            if (attr & FAT_ATTR_VOLUME_ID) { lfn_len = 0; lfn[0] = 0; continue; }

            char name[FAT32_MAX_NAME];
            if (lfn_len > 0 && lfn[0]) { int i=0; while (lfn[i] && i<FAT32_MAX_NAME-1){name[i]=lfn[i];i++;} name[i]=0; }
            else name83_to_str(e, name);

            u32 clus = ((u32)rd16(e + 20) << 16) | rd16(e + 26);
            u32 size = rd32(e + 28);

            FAT32_DIRENT d; fill_dirent(&d, name, attr, clus, size);

            if (cb) {
                if (name[0] != '.' || (name[1] && !(name[1]=='.'&&!name[2]))) cb(&d, ctx);
            }

            if (want_name && str_ieq(name, want_name)) { if (found) *found = d; return 1; }

            lfn_len = 0; lfn[0] = 0;
        }

        clus = fat_next_cluster(clus);
    }
    return 0;
}

static int path_resolve(const char *path, FAT32_DIRENT *out) {
    u32 clus = root_cluster;
    FAT32_DIRENT cur; fill_dirent(&cur, "", FAT_ATTR_DIRECTORY, clus, 0);

    const char *p = path;
    while (*p == '/' || *p == '\\') p++;

    while (*p) {
        char comp[FAT32_MAX_NAME]; int n = 0;
        while (*p && *p != '/' && *p != '\\') { if (n < FAT32_MAX_NAME - 1) comp[n++] = *p; p++; }
        comp[n] = 0;
        while (*p == '/' || *p == '\\') p++;
        if (n == 0) break;
        if (!cur.is_dir) return -1;

        FAT32_DIRENT found;
        int r = dir_scan(cur.first_cluster ? cur.first_cluster : root_cluster, comp, &found, 0, 0);
        if (r != 1) return -1;
        cur = found;
    }
    if (out) *out = cur;
    return 0;
}

int fat32_stat(const char *path, FAT32_DIRENT *out) {
    if (!mounted) return -1;
    const char *p = path; while (*p == '/' || *p == '\\') p++;
    if (*p == 0) { fill_dirent(out, "/", FAT_ATTR_DIRECTORY, root_cluster, 0); return 0; }
    return path_resolve(path, out);
}

int fat32_list(const char *path, fat32_list_cb cb, void *ctx) {
    if (!mounted) return -1;
    FAT32_DIRENT d;
    const char *p = path ? path : "/";
    if (fat32_stat(p, &d) != 0) return -1;
    if (!d.is_dir) return -1;
    u32 clus = d.first_cluster ? d.first_cluster : root_cluster;
    return dir_scan(clus, 0, 0, cb, ctx);
}

int fat32_read_file_at(const char *path, u32 offset, u8 *buf, u32 len, u32 *out_read) {
    if (out_read) *out_read = 0;
    if (!mounted) return -1;
    FAT32_DIRENT d;
    if (fat32_stat(path, &d) != 0) return -1;
    if (d.is_dir) return -1;

    u32 clus_bytes = sec_per_clus * SEC;
    u8 *tmp = clus_buf;
    if (clus_bytes > CLUS_MAX) clus_bytes = CLUS_MAX;

    u32 pos = 0, written = 0;
    u32 clus = d.first_cluster;

    while (!cluster_chain_end(clus) && written < len) {
        if (read_cluster(clus, tmp) != 0) return -1;
        for (u32 i = 0; i < clus_bytes; i++) {
            u32 file_pos = pos + i;
            if (file_pos >= d.size) { if (out_read) *out_read = written; return 0; }
            if (file_pos >= offset) {
                if (written < len) buf[written++] = tmp[i];
                if (written >= len) { if (out_read) *out_read = written; return 0; }
            }
        }
        pos += clus_bytes;
        clus = fat_next_cluster(clus);
    }
    if (out_read) *out_read = written;
    return 0;
}

int fat32_read_file(const char *path, u8 *buf, u32 max_len, u32 *out_len) {
    return fat32_read_file_at(path, 0, buf, max_len, out_len);
}

void fat32_info(void) {
    kprintf("FAT32: %s  part_lba=%u  sec/clus=%u  reserved=%u  fats=%u  fat_sz=%u\n",
            mounted ? "mounted" : "not mounted", part_lba, sec_per_clus, reserved, num_fats, fat_size);
    kprintf("       data_start=%u  root_clus=%u  clusters=%u  (~%u MiB)\n",
            data_start, root_cluster, total_clusters,
            (total_clusters * sec_per_clus * SEC) / 1048576u);
}

static int write_sec(u32 lba, const void *buf) { return blk_write_sec(lba, 1, buf); }

static int fat_read_entry(u32 clus, u32 *out) {
    u32 off = clus * 4u;
    u32 sec_num = fat_start + off / bytes_per_sec;
    u32 idx = off % bytes_per_sec;
    if (read_sec(sec_num, sec_buf) != 0) return -1;
    *out = rd32(sec_buf + idx) & 0x0FFFFFFFu;
    return 0;
}

static int fat_write_entry(u32 clus, u32 val) {
    u32 off = clus * 4u;
    u32 sec_num = fat_start + off / bytes_per_sec;
    u32 idx = off % bytes_per_sec;
    u8 *sec = clus_buf;
    if (read_sec(sec_num, sec) != 0) return -1;
    u32 cur = rd32(sec + idx);
    u32 hi = cur & 0xF0000000u;
    u32 nv = (val & 0x0FFFFFFFu) | hi;
    sec[idx + 0] = (u8)(nv & 0xFF);
    sec[idx + 1] = (u8)((nv >> 8) & 0xFF);
    sec[idx + 2] = (u8)((nv >> 16) & 0xFF);
    sec[idx + 3] = (u8)((nv >> 24) & 0xFF);
    for (u32 f = 0; f < num_fats; f++)
        if (write_sec(sec_num + f * fat_size, sec) != 0) return -1;
    return 0;
}

static u32 fat_alloc(void) {
    for (u32 c = 2; c < total_clusters + 2; c++) {
        u32 v;
        if (fat_read_entry(c, &v) != 0) return 0;
        if (v == 0) { if (fat_write_entry(c, 0x0FFFFFFFu) != 0) return 0; return c; }
    }
    return 0;
}

static void fat_free_chain(u32 clus) {
    int guard = 1 << 24;
    while (!cluster_chain_end(clus) && guard--) {
        u32 next;
        if (fat_read_entry(clus, &next) != 0) return;
        fat_write_entry(clus, 0);
        clus = next;
    }
}

static int cluster_zero(u32 clus) {
    memset(clus_buf, 0, sec_per_clus * SEC);
    u32 lba = cluster_to_lba(clus);
    return blk_write_sec(lba, sec_per_clus, clus_buf);
}

static int write_cluster(u32 clus, const u8 *buf) {
    u32 lba = cluster_to_lba(clus);
    return blk_write_sec(lba, sec_per_clus, buf);
}

typedef struct { u32 clus; u32 off; } DIR_POS;

static int name_to_83(const char *name, u8 out[11]) {
    for (int i = 0; i < 11; i++) out[i] = ' ';
    if (!name || !name[0]) return -1;
    const char *dot = 0;
    for (const char *p = name; *p; p++) { if (*p == '.') dot = p; }
    int namelen; if (dot) namelen = (int)(dot - name); else { namelen = 0; while (name[namelen]) namelen++; }
    int ni = 0;
    for (int k = 0; k < namelen && ni < 8; k++) {
        char c = name[k]; if (c == '/' || c == '\\') return -1;
        if (c >= 'a' && c <= 'z') c -= 32;
        out[ni++] = (u8)c;
    }
    if (dot) {
        int j = 8;
        for (const char *p = dot + 1; *p && j < 11; p++) {
            char c = *p; if (c >= 'a' && c <= 'z') c -= 32;
            out[j++] = (u8)c;
        }
    }
    return 0;
}

static int dir_find(u32 dir_clus, const char *name, FAT32_DIRENT *out, DIR_POS *pos) {
    u8 want[11];
    int has83 = (name_to_83(name, want) == 0);
    u32 clus_bytes = sec_per_clus * SEC;
    u32 clus = dir_clus;
    char lfn[FAT32_MAX_NAME]; int lfn_len = 0; lfn[0] = 0;

    while (!cluster_chain_end(clus)) {
        if (read_cluster(clus, clus_buf) != 0) return -1;
        for (u32 off = 0; off + 32 <= clus_bytes; off += 32) {
            u8 *e = clus_buf + off;
            u8 first = e[0];
            if (first == 0x00) return 0;
            if (first == 0xE5) { lfn_len = 0; lfn[0] = 0; continue; }
            u8 attr = e[11];
            if (attr == FAT_ATTR_LFN) {
                int order = first & 0x1F; int base = (order - 1) * 13;
                if (first & 0x40) { lfn_len = base + 13; if (lfn_len > FAT32_MAX_NAME-1) lfn_len = FAT32_MAX_NAME-1; lfn[lfn_len] = 0; }
                lfn_put(lfn, base, e); continue;
            }
            if (attr & FAT_ATTR_VOLUME_ID) { lfn_len = 0; lfn[0] = 0; continue; }

            int match = 0;
            if (has83 && (!memcmp(e, want, 11))) match = 1;
            if (!match && lfn_len && str_ieq(lfn, name)) match = 1;
            if (!match) { char n83[16]; name83_to_str(e, n83); if (str_ieq(n83, name)) match = 1; }

            if (match) {
                u32 c = ((u32)rd16(e + 20) << 16) | rd16(e + 26);
                char nm[FAT32_MAX_NAME];
                if (lfn_len && lfn[0]) { int i=0; while(lfn[i]&&i<FAT32_MAX_NAME-1){nm[i]=lfn[i];i++;} nm[i]=0; }
                else name83_to_str(e, nm);
                fill_dirent(out, nm, attr, c, rd32(e + 28));
                if (pos) { pos->clus = clus; pos->off = off; }
                return 1;
            }
            lfn_len = 0; lfn[0] = 0;
        }
        clus = fat_next_cluster(clus);
    }
    return 0;
}

static int dir_write_raw(DIR_POS pos, const u8 raw[32]) {
    if (read_cluster(pos.clus, clus_buf) != 0) return -1;
    for (int i = 0; i < 32; i++) clus_buf[pos.off + i] = raw[i];
    return write_cluster(pos.clus, clus_buf);
}

static int dir_alloc_slot(u32 dir_clus, DIR_POS *pos) {
    u32 clus_bytes = sec_per_clus * SEC;
    u32 clus = dir_clus;
    u32 last = dir_clus;

    while (!cluster_chain_end(clus)) {
        if (read_cluster(clus, clus_buf) != 0) return -1;
        for (u32 off = 0; off + 32 <= clus_bytes; off += 32) {
            u8 first = clus_buf[off];
            if (first == 0x00 || first == 0xE5) { pos->clus = clus; pos->off = off; return 0; }
        }
        last = clus;
        clus = fat_next_cluster(clus);
    }
    u32 nc = fat_alloc();
    if (nc == 0) return -1;
    if (cluster_zero(nc) != 0) return -1;
    if (fat_write_entry(last, nc) != 0) return -1;
    pos->clus = nc; pos->off = 0;
    return 0;
}

static int dir_add_entry(u32 dir_clus, const char *name, u8 attr, u32 clus, u32 size) {
    u8 raw[32]; memset(raw, 0, 32);
    if (name_to_83(name, raw) != 0) return -1;
    raw[11] = attr;
    raw[20] = (u8)((clus >> 16) & 0xFF); raw[21] = (u8)((clus >> 24) & 0xFF);
    raw[26] = (u8)(clus & 0xFF);        raw[27] = (u8)((clus >> 8) & 0xFF);
    raw[28] = (u8)(size & 0xFF); raw[29] = (u8)((size >> 8) & 0xFF);
    raw[30] = (u8)((size >> 16) & 0xFF); raw[31] = (u8)((size >> 24) & 0xFF);
    DIR_POS pos;
    if (dir_alloc_slot(dir_clus, &pos) != 0) return -1;
    return dir_write_raw(pos, raw);
}

static int split_path(const char *path, u32 *parent_clus, char *name_out) {
    char buf[FAT32_MAX_PATH]; int n = 0;
    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    while (p[n] && n < FAT32_MAX_PATH - 1) { buf[n] = p[n]; n++; }
    buf[n] = 0;
    while (n > 0 && (buf[n-1] == '/' || buf[n-1] == '\\')) buf[--n] = 0;
    int slash = -1;
    for (int i = 0; i < n; i++) if (buf[i] == '/' || buf[i] == '\\') slash = i;
    const char *name;
    u32 pc = root_cluster;
    if (slash < 0) { name = buf; }
    else {
        buf[slash] = 0; name = buf + slash + 1;
        FAT32_DIRENT d;
        const char *dir = buf; while (*dir == '/' || *dir == '\\') dir++;
        if (*dir == 0) pc = root_cluster;
        else { if (path_resolve(buf, &d) != 0 || !d.is_dir) return -1; pc = d.first_cluster ? d.first_cluster : root_cluster; }
    }
    int i = 0; while (name[i] && i < FAT32_MAX_NAME - 1) { name_out[i] = name[i]; i++; } name_out[i] = 0;
    *parent_clus = pc;
    return name_out[0] ? 0 : -1;
}

int fat32_write_file(const char *path, const u8 *buf, u32 len) {
    if (!mounted) return -1;
    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(path, &parent, name) != 0) return -1;

    FAT32_DIRENT old; DIR_POS oldpos; int exists = 0;
    if (dir_find(parent, name, &old, &oldpos) == 1 && !old.is_dir) { exists = 1; }

    u32 first = 0, prev = 0, needed = (len + sec_per_clus * SEC - 1) / (sec_per_clus * SEC);
    u32 clus_bytes = sec_per_clus * SEC;

    if (exists && old.first_cluster >= 2) fat_free_chain(old.first_cluster);

    u8 *cblock = clus_buf;
    for (u32 c = 0; c < needed; c++) {
        u32 nc = fat_alloc(); if (nc == 0) return -1;
        if (first == 0) first = nc;
        if (prev != 0) { if (fat_write_entry(prev, nc) != 0) return -1; }
        u32 chunk = len - c * clus_bytes; if (chunk > clus_bytes) chunk = clus_bytes;
        memset(cblock, 0, clus_bytes);
        for (u32 i = 0; i < chunk; i++) cblock[i] = buf[c * clus_bytes + i];
        if (write_cluster(nc, cblock) != 0) return -1;
        prev = nc;
    }
    if (prev != 0) { if (fat_write_entry(prev, 0x0FFFFFFFu) != 0) return -1; }

    if (exists) {
        u8 raw[32];
        if (read_cluster(oldpos.clus, clus_buf) != 0) return -1;
        for (int i = 0; i < 32; i++) raw[i] = clus_buf[oldpos.off + i];
        raw[20] = (u8)((first >> 16) & 0xFF); raw[21] = (u8)((first >> 24) & 0xFF);
        raw[26] = (u8)(first & 0xFF); raw[27] = (u8)((first >> 8) & 0xFF);
        raw[28] = (u8)(len & 0xFF); raw[29] = (u8)((len >> 8) & 0xFF);
        raw[30] = (u8)((len >> 16) & 0xFF); raw[31] = (u8)((len >> 24) & 0xFF);
        if (dir_write_raw(oldpos, raw) != 0) return -1;
    } else {
        if (dir_add_entry(parent, name, FAT_ATTR_ARCHIVE, first, len) != 0) return -1;
    }
    blk_flush();
    return 0;
}

int fat32_append_file(const char *path, const u8 *buf, u32 len) {
    FAT32_DIRENT d;
    if (!mounted) return -1;
    if (fat32_stat(path, &d) == 0 && !d.is_dir && d.size > 0) {
        u32 oldsize = d.size;
        static u8 merged[65536];
        u32 rd = 0;
        if (len > sizeof(merged)) return -1;
        if (oldsize > sizeof(merged) - len) return -1;
        if (fat32_read_file(path, merged, oldsize, &rd) != 0) return -1;
        if (rd < oldsize) return -1;
        for (u32 i = 0; i < len; i++) merged[oldsize + i] = buf[i];
        return fat32_write_file(path, merged, oldsize + len);
    }
    return fat32_write_file(path, buf, len);
}

int fat32_mkdir(const char *path) {
    if (!mounted) return -1;
    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(path, &parent, name) != 0) return -1;
    FAT32_DIRENT d;
    if (dir_find(parent, name, &d, 0) == 1) return -1;
    u32 nc = fat_alloc(); if (nc == 0) return -1;
    if (cluster_zero(nc) != 0) return -1;
    u8 raw[32]; memset(raw, 0, 32);
    memcpy(raw, ".          ", 11); raw[11] = FAT_ATTR_DIRECTORY;
    raw[20] = (u8)((nc >> 16) & 0xFF); raw[21] = (u8)((nc >> 24) & 0xFF);
    raw[26] = (u8)(nc & 0xFF); raw[27] = (u8)((nc >> 8) & 0xFF);
    u8 blk[SEC]; memset(blk, 0, SEC);
    memcpy(blk, raw, 32);
    memcpy(blk + 32, "..         ", 11); blk[32 + 11] = FAT_ATTR_DIRECTORY;
    u32 dotdot = (parent == root_cluster) ? 0u : parent;
    blk[32 + 20] = (u8)((dotdot >> 16) & 0xFF); blk[32 + 21] = (u8)((dotdot >> 24) & 0xFF);
    blk[32 + 26] = (u8)(dotdot & 0xFF); blk[32 + 27] = (u8)((dotdot >> 8) & 0xFF);
    memset(blk + 64, 0, SEC - 64);
    if (write_sec(cluster_to_lba(nc), blk) != 0) return -1;
    if (sec_per_clus > 1) { memset(blk, 0, SEC); for (u32 i = 1; i < sec_per_clus; i++) write_sec(cluster_to_lba(nc) + i, blk); }
    if (dir_add_entry(parent, name, FAT_ATTR_DIRECTORY, nc, 0) != 0) return -1;
    blk_flush();
    return 0;
}

int fat32_remove(const char *path) {
    if (!mounted) return -1;
    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(path, &parent, name) != 0) return -1;
    FAT32_DIRENT d; DIR_POS pos;
    if (dir_find(parent, name, &d, &pos) != 1) return -1;
    if (d.is_dir) return -1;
    u8 raw[32];
    if (read_cluster(pos.clus, clus_buf) != 0) return -1;
    for (int i = 0; i < 32; i++) raw[i] = clus_buf[pos.off + i];
    raw[0] = 0xE5;
    if (dir_write_raw(pos, raw) != 0) return -1;
    if (d.first_cluster >= 2) fat_free_chain(d.first_cluster);
    blk_flush();
    return 0;
}

int fat32_rmdir(const char *path) {
    if (!mounted) return -1;
    FAT32_DIRENT d;
    if (fat32_stat(path, &d) != 0 || !d.is_dir) return -1;
    u32 clus = d.first_cluster ? d.first_cluster : root_cluster;
    int empty = 1;
    if (read_cluster(clus, clus_buf) != 0) return -1;
    u32 clus_bytes = sec_per_clus * SEC;
    for (u32 off = 0; off + 32 <= clus_bytes; off += 32) {
        u8 first = clus_buf[off]; u8 attr = clus_buf[off + 11];
        if (first == 0x00) break;
        if (first == 0xE5) continue;
        if (attr == FAT_ATTR_LFN) continue;
        if (attr & FAT_ATTR_VOLUME_ID) continue;
        if (first == '.' && (clus_buf[off+1] == ' ' || clus_buf[off+1] == '.')) continue;
        empty = 0; break;
    }
    if (!empty) return -1;
    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(path, &parent, name) != 0) return -1;
    DIR_POS pos; FAT32_DIRENT dd;
    if (dir_find(parent, name, &dd, &pos) != 1) return -1;
    u8 raw[32];
    if (read_cluster(pos.clus, clus_buf) != 0) return -1;
    for (int i = 0; i < 32; i++) raw[i] = clus_buf[pos.off + i];
    raw[0] = 0xE5;
    if (dir_write_raw(pos, raw) != 0) return -1;
    if (d.first_cluster >= 2) fat_free_chain(d.first_cluster);
    blk_flush();
    return 0;
}

int fat32_rename(const char *oldpath, const char *newname) {
    if (!mounted) return -1;
    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(oldpath, &parent, name) != 0) return -1;
    FAT32_DIRENT d; DIR_POS pos;
    if (dir_find(parent, name, &d, &pos) != 1) return -1;
    u8 raw[32];
    if (read_cluster(pos.clus, clus_buf) != 0) return -1;
    for (int i = 0; i < 32; i++) raw[i] = clus_buf[pos.off + i];
    u8 n83[11];
    if (name_to_83(newname, n83) != 0) return -1;
    for (int i = 0; i < 11; i++) raw[i] = n83[i];
    raw[11] &= ~FAT_ATTR_LFN;
    if (dir_write_raw(pos, raw) != 0) return -1;
    blk_flush();
    return 0;
}

int fat32_touch(const char *path) {
    FAT32_DIRENT d;
    if (fat32_stat(path, &d) == 0) return 0;
    return fat32_write_file(path, (const u8 *)"", 0);
}

int fat32_truncate(const char *path, u32 size) {
    if (!mounted) return -1;
    FAT32_DIRENT d;
    if (fat32_stat(path, &d) != 0 || d.is_dir) return -1;
    if (size == d.size) return 0;

    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(path, &parent, name) != 0) return -1;
    DIR_POS pos; FAT32_DIRENT dd;
    if (dir_find(parent, name, &dd, &pos) != 1) return -1;

    u32 clus_bytes = sec_per_clus * SEC; if (clus_bytes > CLUS_MAX) clus_bytes = CLUS_MAX;
    u32 oldsize = d.size;
    u32 first = d.first_cluster;

    if (size < oldsize) {
        u32 keep = size == 0 ? 0 : (size + clus_bytes - 1) / clus_bytes;
        u32 clus = first, prev = 0, i = 0;
        for (; i < keep && !cluster_chain_end(clus); i++) { prev = clus; clus = fat_next_cluster(clus); }
        if (size == 0) {
            if (first >= 2) fat_free_chain(first);
            first = 0;
        } else if (prev >= 2) {
            u32 rest = clus;
            if (fat_write_entry(prev, 0x0FFFFFFFu) != 0) return -1;
            if (!cluster_chain_end(rest)) fat_free_chain(rest);
        }
    } else {
        u32 need = (size + clus_bytes - 1) / clus_bytes;
        u32 have = oldsize == 0 ? 0 : (oldsize + clus_bytes - 1) / clus_bytes;
        u32 clus = first, prev = 0;
        while (!cluster_chain_end(clus)) { prev = clus; clus = fat_next_cluster(clus); }
        u32 off_in_clus = oldsize % clus_bytes;
        if (oldsize > 0 && off_in_clus != 0 && prev >= 2) {
            if (read_cluster(prev, clus_buf) != 0) return -1;
            memset(clus_buf + off_in_clus, 0, clus_bytes - off_in_clus);
            if (write_cluster(prev, clus_buf) != 0) return -1;
        }
        for (u32 i = have; i < need; i++) {
            u32 nc = fat_alloc(); if (nc == 0) return -1;
            memset(clus_buf, 0, clus_bytes);
            if (write_cluster(nc, clus_buf) != 0) return -1;
            if (first == 0) { first = nc; prev = nc; }
            else { if (fat_write_entry(prev, nc) != 0) return -1; prev = nc; }
        }
        if (prev >= 2) { if (fat_write_entry(prev, 0x0FFFFFFFu) != 0) return -1; }
        if (first == 0) first = 0;
    }

    u8 raw[32];
    if (read_cluster(pos.clus, clus_buf) != 0) return -1;
    for (int i = 0; i < 32; i++) raw[i] = clus_buf[pos.off + i];
    raw[20] = (u8)((first >> 16) & 0xFF); raw[21] = (u8)((first >> 24) & 0xFF);
    raw[26] = (u8)(first & 0xFF);         raw[27] = (u8)((first >> 8) & 0xFF);
    raw[28] = (u8)(size & 0xFF);          raw[29] = (u8)((size >> 8) & 0xFF);
    raw[30] = (u8)((size >> 16) & 0xFF);  raw[31] = (u8)((size >> 24) & 0xFF);
    if (dir_write_raw(pos, raw) != 0) return -1;
    blk_flush();
    return 0;
}

int fat32_cp(const char *src, const char *dst) {
    if (!mounted) return -1;
    FAT32_DIRENT d;
    if (fat32_stat(src, &d) != 0 || d.is_dir) return -1;

    u32 size = d.size;
    u32 src_clus = d.first_cluster;
    u32 clus_bytes = sec_per_clus * SEC;
    if (clus_bytes > CLUS_MAX) clus_bytes = CLUS_MAX;

    u32 parent; char name[FAT32_MAX_NAME];
    if (split_path(dst, &parent, name) != 0) return -1;

    DIR_POS oldpos; FAT32_DIRENT old; int exists = 0;
    if (dir_find(parent, name, &old, &oldpos) == 1) {
        if (old.is_dir) return -1;
        if (old.first_cluster >= 2 && old.first_cluster == src_clus) return 0;
        exists = 1;
    }

    static u8 cp_buf[CLUS_MAX];
    u32 needed = (size == 0) ? 0 : (size + clus_bytes - 1) / clus_bytes;
    u32 first = 0, prev = 0, sclus = src_clus;

    if (exists && old.first_cluster >= 2) fat_free_chain(old.first_cluster);

    for (u32 c = 0; c < needed; c++) {
        if (cluster_chain_end(sclus)) break;
        if (read_cluster(sclus, cp_buf) != 0) return -1;
        u32 nc = fat_alloc(); if (nc == 0) return -1;
        if (write_cluster(nc, cp_buf) != 0) return -1;
        if (first == 0) first = nc;
        if (prev != 0) { if (fat_write_entry(prev, nc) != 0) return -1; }
        prev = nc;
        sclus = fat_next_cluster(sclus);
    }
    if (prev != 0) { if (fat_write_entry(prev, 0x0FFFFFFFu) != 0) return -1; }

    if (exists) {
        u8 raw[32];
        if (read_cluster(oldpos.clus, clus_buf) != 0) return -1;
        for (int i = 0; i < 32; i++) raw[i] = clus_buf[oldpos.off + i];
        raw[20] = (u8)((first >> 16) & 0xFF); raw[21] = (u8)((first >> 24) & 0xFF);
        raw[26] = (u8)(first & 0xFF);         raw[27] = (u8)((first >> 8) & 0xFF);
        raw[28] = (u8)(size & 0xFF);          raw[29] = (u8)((size >> 8) & 0xFF);
        raw[30] = (u8)((size >> 16) & 0xFF);  raw[31] = (u8)((size >> 24) & 0xFF);
        if (dir_write_raw(oldpos, raw) != 0) return -1;
    } else {
        if (dir_add_entry(parent, name, FAT_ATTR_ARCHIVE, first, size) != 0) return -1;
    }
    blk_flush();
    return 0;
}

int fat32_move(const char *oldpath, const char *newpath) {
    if (!mounted) return -1;
    u32 old_parent; char old_name[FAT32_MAX_NAME];
    if (split_path(oldpath, &old_parent, old_name) != 0) return -1;
    FAT32_DIRENT d; DIR_POS oldpos;
    if (dir_find(old_parent, old_name, &d, &oldpos) != 1) return -1;

    u32 new_parent; char new_name[FAT32_MAX_NAME];
    if (split_path(newpath, &new_parent, new_name) != 0) return -1;

    FAT32_DIRENT tgt;
    if (dir_find(new_parent, new_name, &tgt, 0) == 1 && tgt.is_dir) {
        new_parent = tgt.first_cluster ? tgt.first_cluster : root_cluster;
        int i=0; while(old_name[i] && i<FAT32_MAX_NAME-1){new_name[i]=old_name[i];i++;} new_name[i]=0;
    }

    u8 raw[32];
    if (read_cluster(oldpos.clus, clus_buf) != 0) return -1;
    for (int i = 0; i < 32; i++) raw[i] = clus_buf[oldpos.off + i];
    raw[0] = 0xE5;
    if (dir_write_raw(oldpos, raw) != 0) return -1;

    if (dir_add_entry(new_parent, new_name, d.attr, d.first_cluster, d.size) != 0) return -1;
    blk_flush();
    return 0;
}
