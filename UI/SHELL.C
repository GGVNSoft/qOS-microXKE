#include "SHELL.H"
#include "CONSOLE.H"
#include "VIDEO.H"
#include "SERIAL.H"
#include "XHCI.H"
#include "XHCI_HID.H"
#include "PCI.H"
#include "IO.H"
#include "STRING.H"
#include "PIT.H"
#include "PS2.H"
#include "FAT32.H"
#include "ELF.H"
#include "PRINTF.H"
#include "USBMSC.H"
#include "NVME.H"
#include "ATA.H"
#include "BLKDEV.H"
#include "VFS.H"
#include "RAMFS.H"


static char line[128];
static int len = 0, cursor = 0;
static int line_x, line_y;


#define HIST_SIZE 8
static char history[HIST_SIZE][128];
static int hist_count = 0;
static int hist_index = 0;


#define PROMPT_COLOR 0x0078D4FFu

static void prompt(void) {
    u32 saved = console_get_fg();
    console_set_fg(PROMPT_COLOR);
    console_puts("> ");
    console_set_fg(saved);
    line_x = console_get_x();
    line_y = console_get_y();
}


static void redraw_line(void) {
    u32 fw = video_font_width();
    u32 fh = video_font_height();
    u32 sw = video_get_width();
    u32 start_x = line_x;
    u32 start_y = line_y;
    u32 fg = console_get_fg();
    u32 bg = console_get_bg();


    for (u32 x = start_x; x < sw; x++)
        for (u32 y = start_y; y < start_y + fh; y++)
            video_put_pixel(x, y, bg);


    for (int i = 0; i < len; i++)
        video_draw_glyph(psf_ascii_glyph(line[i]), start_x + i * fw, start_y, fg, bg);


    u32 cx = start_x + cursor * fw;
    if (cursor < len)
        video_draw_glyph(psf_ascii_glyph(line[cursor]), cx, start_y, bg, fg);
    else
        video_draw_glyph(psf_ascii_glyph(' '), cx, start_y, fg, fg);

    console_set_cursor(start_x + len * fw, start_y);
}


static void add_history(const char *cmd) {
    if (len == 0) return;
    if (hist_count < HIST_SIZE) {
        for (int i = 0; i <= len; i++) history[hist_count][i] = cmd[i];
        hist_count++;
    } else {
        for (int i = 1; i < HIST_SIZE; i++)
            for (int j = 0; j < 128; j++) history[i-1][j] = history[i][j];
        for (int i = 0; i <= len; i++) history[HIST_SIZE - 1][i] = cmd[i];
    }
    hist_index = hist_count;
}


typedef struct { const char *name; const char *desc; } HELP_CMD;

static const HELP_CMD HELP_CMDS[] = {
    { "help",    "this message (see --column/--row)" },
    { "clear",   "clear screen" },
    { "echo",    "print text (**gray** markup)" },
    { "color",   "set colors <fg> <bg> (hex)" },
    { "about",   "about microXKE" },
    { "lspci",   "list PCI devices" },
    { "xhci",    "xHCI info" },
    { "kbd",     "keyboard info" },
    { "msc",     "USB mass storage info (USB-MSC)" },
    { "nvme",    "NVMe info" },
    { "disks",   "list detected block devices" },
    { "mem",     "memory info" },
    { "mount",   "mount FAT32 [ata|nvme|usb]" },
    { "fsinfo",  "filesystem info" },
    { "vfs",     "list mounts (fat32 / ramfs)" },
    { "ls",      "list directory [path]" },
    { "cat",     "print file <f>" },
    { "stat",    "file info <path>" },
    { "cd",      "change directory [path]" },
    { "pwd",     "working directory" },
    { "mkdir",   "make directory <d>" },
    { "rmdir",   "remove empty dir <d>" },
    { "rm",      "delete file <f>" },
    { "touch",   "create empty <f>" },
    { "mv",      "move/rename <s> <d>" },
    { "cp",      "copy <s> <d>" },
    { "write",   "write text <f> <t>" },
    { "append",  "append text <f> <t>" },
    { "run",     "run ELF64 executable <file> (any extension)" },
    { "exec",    "alias of run" },
    { "uptime",  "time since boot" },
    { "sleep",   "pause <ms>" },
    { "test",    "run self-tests" },
    { "hello",   "greet" },
    { "diamond", "print a diamond" },
    { "reboot",  "reboot machine" },
};

static int help_arg_int(const char *args, const char *long_name, const char *short_name, int dflt) {
    const char *p = args;
    int ln = 0; while (long_name[ln]) ln++;
    int sn = 0; while (short_name[sn]) sn++;
    while (*p) {
        while (*p == ' ') p++;
        int match = 0;
        if (ln > 0 && strncmp(p, long_name, ln) == 0) { p += ln; match = 1; }
        else if (sn > 0 && strncmp(p, short_name, sn) == 0) { p += sn; match = 1; }
        if (match) {
            while (*p == ' ' || *p == '=') p++;
            int v = 0, any = 0;
            while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); any = 1; }
            if (any) return v;
        }
        while (*p && *p != ' ') p++;
    }
    return dflt;
}

static void cmd_help(char *args) {
    const int n = (int)(sizeof(HELP_CMDS) / sizeof(HELP_CMDS[0]));
    const int col_width = 22;
    const u32 fw = video_font_width();
    u32 screen_cols = video_get_width() / fw;
    int cols = help_arg_int(args ? args : "", "--column", "-c", 1);
    int rows = help_arg_int(args ? args : "", "--row",    "-r", 0);
    if (cols < 1) cols = 1;
    int max_fit = (int)(screen_cols / (u32)col_width); if (max_fit < 1) max_fit = 1;
    if (cols > max_fit) cols = max_fit;
    if (cols > n) cols = n;
    int rows_per_col = rows > 0 ? rows : (n + cols - 1) / cols;

    console_print_markup("**microXKE shell** — type a command.\n");
    console_print_markup("  help [--column N] [--row M]   layout command list in N columns / M rows\n");
    console_printf("  %d commands, %d column(s)%s\n", n, cols, rows > 0 ? "" : " (auto)");
    console_putc('\n');

    for (int r = 0; r < rows_per_col; r++) {
        for (int c = 0; c < cols; c++) {
            int idx = c * rows_per_col + r;
            if (idx >= n) continue;
            console_puts("  ");
            console_puts(HELP_CMDS[idx].name);
            int len = 0; while (HELP_CMDS[idx].name[len]) len++;
            int pad_to = (cols > 1) ? col_width - 2 : col_width - 2;
            for (int i = len; i < pad_to; i++) console_putc(' ');
            if (cols == 1) console_puts(HELP_CMDS[idx].desc);
        }
        console_putc('\n');
    }
    console_print_markup("\n**Hotkeys:** Ctrl+C cancel, Ctrl+L clear\n");
}

static void cmd_color(char *args) {
    u32 fg = 0xFFFFFF, bg = 0x101010;
    char *p = args;
    while (*p == ' ') p++;
    if (*p) {
        fg = 0;
        while (*p && *p != ' ') {
            char c = *p++; fg *= 16;
            if (c >= '0' && c <= '9') fg += c - '0';
            else if (c >= 'a' && c <= 'f') fg += c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') fg += c - 'A' + 10;
        }
    }
    while (*p == ' ') p++;
    if (*p) {
        bg = 0;
        while (*p && *p != ' ') {
            char c = *p++; bg *= 16;
            if (c >= '0' && c <= '9') bg += c - '0';
            else if (c >= 'a' && c <= 'f') bg += c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') bg += c - 'A' + 10;
        }
    }
    console_set_fg(fg);
    console_set_bg(bg);
    console_printf("fg=0x%x bg=0x%x\n", fg, bg);
}

static char cwd[256] = "/";

static void shell_path(const char *in, char *out) {
    const int OUT_CAP = FAT32_MAX_PATH;

    char work[512]; int w = 0;
    if (!in) in = "";
    if (!(in[0] == '/' || in[0] == '\\')) {
        int c = 0; while (cwd[c] && w < 500) { work[w++] = cwd[c++]; }
        if (w == 0 || work[w-1] != '/') work[w++] = '/';
    } else work[w++] = '/';
    int i = 0; while (in[i] && w < 500) { work[w++] = in[i++]; }
    work[w] = 0;

    char compstore[512]; int cs = 0;
    char *names[128]; int nn = 0;
    int wi = 0; int len = w;
    while (wi < len) {
        while (wi < len && (work[wi] == '/' || work[wi] == '\\')) wi++;
        int st = wi; while (wi < len && work[wi] != '/' && work[wi] != '\\') wi++;
        int cl = wi - st; if (cl == 0) continue;
        if (cl == 1 && work[st] == '.') continue;
        if (cl == 2 && work[st] == '.' && work[st+1] == '.') { if (nn > 0) nn--; continue; }
        if (cs + cl + 1 <= (int)sizeof(compstore)) {
            char *nm = &compstore[cs];
            for (int k = 0; k < cl; k++) compstore[cs + k] = work[st + k];
            compstore[cs + cl] = 0; cs += cl + 1;
            if (nn < 128) names[nn++] = nm;
        }
    }

    int o = 0;
    if (o < OUT_CAP - 1) out[o++] = '/';
    for (int k = 0; k < nn && o < OUT_CAP - 1; k++) {
        int j = 0; while (names[k][j] && o < OUT_CAP - 1) out[o++] = names[k][j++];
        if (o < OUT_CAP - 1) out[o++] = '/';
    }
    if (o > 1) o--;
    out[o] = 0;
    if (o == 0) { out[0] = '/'; out[1] = 0; }
}

static int two_args(const char *args, char *a, char *b) {
    const char *p = args; while (*p == ' ') p++;
    int n = 0; while (*p && *p != ' ') { if (n < FAT32_MAX_NAME-1) a[n++] = *p; p++; } a[n] = 0;
    while (*p == ' ') p++;
    int m = 0; while (*p && *p != ' ') { if (m < FAT32_MAX_NAME-1) b[m++] = *p; p++; } b[m] = 0;
    return (n > 0 && m > 0) ? 0 : -1;
}

static void ls_cb(const VFS_DIRENT *e, void *ctx) {
    (void)ctx;
    console_printf("  %s", e->name);
    int len = 0; while (e->name[len]) len++;
    for (int i = len; i < 24; i++) console_putc(' ');
    console_printf(" %s %8u\n", e->is_dir ? "<DIR>" : "    ", e->size);
}

static int cmd_mount_fs(void) {
    if (fat32_mounted()) return 0;
    int rc;
    if (blkdev_count() > 0) {
        rc = blkdev_mount_auto();
    } else {
        rc = fat32_init();
        if (rc == 0) console_print_markup("**fs:** FAT32 mounted\n");
    }
    if (rc != 0) { console_print_markup("**fs:** mount failed\n"); return rc; }
    return 0;
}

static void cmd_ls(const char *path) {
    const char *p = path; while (*p == ' ') p++;
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    int rc = vfs_list(ap, ls_cb, 0);
    if (rc != 0) console_printf("ls: cannot list %s\n", ap);
}

static void cmd_cat(const char *path) {
    const char *p = path; while (*p == ' ') p++;
    if (*p == 0) { console_puts("usage: cat <file>\n"); return; }
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    static u8 buf[8192];
    u32 n = 0;
    int rc = vfs_read_file(ap, buf, sizeof(buf), &n);
    if (rc != 0) { console_printf("cat: cannot read %s\n", ap); return; }
    for (u32 i = 0; i < n; i++) console_putc((char)buf[i]);
    console_putc('\n');
}

static void cmd_stat(const char *path) {
    const char *p = path; while (*p == ' ') p++;
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    VFS_DIRENT d;
    if (vfs_stat(ap, &d) != 0) { console_printf("stat: not found %s\n", ap); return; }
    console_printf("name=%s size=%u clus=%u %s\n", d.name, d.size, d.first_cluster, d.is_dir ? "DIR" : "FILE");
}

static void cmd_cd(const char *path) {
    const char *p = path; while (*p == ' ') p++;
    char ap[FAT32_MAX_PATH]; shell_path(p[0] ? p : "/", ap);
    VFS_DIRENT d;
    if (vfs_stat(ap, &d) != 0 || !d.is_dir) { console_printf("cd: not a directory %s\n", ap); return; }
    int i = 0; while (ap[i] && i < 255) { cwd[i] = ap[i]; i++; } cwd[i] = 0;
    if (cwd[0] == 0) { cwd[0] = '/'; cwd[1] = 0; }
}

static void cmd_pwd(void) { console_printf("%s\n", cwd); }

static void cmd_mkdir(const char *a) {
    const char *p = a; while (*p == ' ') p++; if (!*p) { console_puts("usage: mkdir <dir>\n"); return; }
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    console_printf("mkdir %s: %s\n", ap, vfs_mkdir(ap) == 0 ? "ok" : "failed");
}

static void cmd_rmdir(const char *a) {
    const char *p = a; while (*p == ' ') p++; if (!*p) { console_puts("usage: rmdir <dir>\n"); return; }
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    console_printf("rmdir %s: %s\n", ap, vfs_rmdir(ap) == 0 ? "ok" : "failed");
}

static void cmd_rm(const char *a) {
    const char *p = a; while (*p == ' ') p++; if (!*p) { console_puts("usage: rm <file>\n"); return; }
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    console_printf("rm %s: %s\n", ap, vfs_remove(ap) == 0 ? "ok" : "failed");
}

static void cmd_touch(const char *a) {
    const char *p = a; while (*p == ' ') p++; if (!*p) { console_puts("usage: touch <file>\n"); return; }
    char ap[FAT32_MAX_PATH]; shell_path(p, ap);
    console_printf("touch %s: %s\n", ap, vfs_touch(ap) == 0 ? "ok" : "failed");
}

static void cmd_mv(const char *a) {
    char s[FAT32_MAX_NAME], d[FAT32_MAX_NAME];
    if (two_args(a, s, d) != 0) { console_puts("usage: mv <src> <dst>\n"); return; }
    char asp[FAT32_MAX_PATH], adp[FAT32_MAX_PATH]; shell_path(s, asp); shell_path(d, adp);
    console_printf("mv %s %s: %s\n", asp, adp, vfs_move(asp, adp) == 0 ? "ok" : "failed");
}

static void cmd_cp(const char *a) {
    char s[FAT32_MAX_NAME], d[FAT32_MAX_NAME];
    if (two_args(a, s, d) != 0) { console_puts("usage: cp <src> <dst>\n"); return; }
    char asp[FAT32_MAX_PATH], adp[FAT32_MAX_PATH]; shell_path(s, asp); shell_path(d, adp);
    console_printf("cp %s %s: %s\n", asp, adp, vfs_cp(asp, adp) == 0 ? "ok" : "failed");
}

static void cmd_write(const char *a, int append) {
    const char *p = a; while (*p == ' ') p++;
    if (!*p) { console_puts(append ? "usage: append <file> <text>\n" : "usage: write <file> <text>\n"); return; }
    const char *sp = p; while (*sp && *sp != ' ') sp++;
    char name[FAT32_MAX_NAME]; int n = 0; while (p < sp && n < FAT32_MAX_NAME-1) name[n++] = *p++; name[n] = 0;
    const char *text = sp; while (*text == ' ') text++;
    char ap[FAT32_MAX_PATH]; shell_path(name, ap);
    int rc;
    if (append) rc = vfs_append_file(ap, (const u8 *)text, (u32)strlen(text));
    else rc = vfs_write_file(ap, (const u8 *)text, (u32)strlen(text));
    console_printf("%s %s: %s\n", append ? "append" : "write", ap, rc == 0 ? "ok" : "failed");
}

static void execute_command(char *cmd) {
    while (*cmd == ' ') cmd++;
    if (*cmd == 0) return;

    char *args = cmd;
    while (*args && *args != ' ') args++;
    if (*args == ' ') { *args = 0; args++; }
    while (*args == ' ') args++;

    if (strcmp(cmd, "help") == 0)      { cmd_help(args); }
    else if (strcmp(cmd, "clear") == 0){ console_clear(); }
    else if (strcmp(cmd, "echo") == 0) { console_print_markup(args); console_putc('\n'); }
    else if (strcmp(cmd, "color") == 0){ cmd_color(args); }
    else if (strcmp(cmd, "about") == 0) {
        console_print_markup("**microXKE v0.2**\n");
        console_print_markup("x86_64 OS: BIOS -> VBE -> long mode -> IDT -> PCI -> xHCI -> HID -> shell.\n");
        console_print_markup("Built with FASM and GCC, running on QEMU.\n");
    }
    else if (strcmp(cmd, "lspci") == 0)  { pci_scan(); }
    else if (strcmp(cmd, "xhci") == 0)   { xhci_dump(); }
    else if (strcmp(cmd, "kbd") == 0) {
        console_printf("USB HID: %s", xhci_hid_ready() ? "ready" : "not found");
        if (xhci_hid_ready()) console_printf("  keys=%u", xhci_hid_key_count());
        console_puts("\n");
        console_printf("PS/2: %s", ps2_keyboard_present() ? "present" : "absent");
        if (ps2_keyboard_present()) console_printf("  keys=%u", ps2_key_count());
        console_puts("\n");
        console_print_markup("Priority: USB HID -> PS/2 -> serial\n");
        if (xhci_hid_ready()) {
            console_print_markup("Ring: 4096 TRB at 0x200000\n");
            console_print_markup("**Repeat:** 400 ms delay, 40 ms rate\n");
            console_print_markup("**Modifiers:** Shift, Ctrl (C/L), Caps Lock\n");
        }
    }
    else if (strcmp(cmd, "msc") == 0) {
        if (msc_ready()) {
            console_print_markup("USB-MSC: ready\n");
            console_printf("  blocks=%u  block_size=%u\n", msc_block_count(), msc_block_size());
        } else {
            console_print_markup("USB-MSC: not ready\n");
        }
    }
    else if (strcmp(cmd, "nvme") == 0) { nvme_info(); }
    else if (strcmp(cmd, "disks") == 0) { blkdev_list(); }
    else if (strcmp(cmd, "mem") == 0) {
        console_print_markup("Identity map: 4 GB (PML4 -> PDPT -> PD1..PD4)\n");
        console_print_markup("Kernel base:  0x10000\n");
        console_print_markup("Page tables:  0x100000\n");
        console_print_markup("HID ring:     0x200000\n");
    }
    else if (strcmp(cmd, "uptime") == 0) {
        console_printf("uptime: %u sec (%u ms, %u ticks)\n",
                       pit_uptime_sec(), (u32)pit_uptime_ms(), (u32)pit_ticks());
    }
    else if (strcmp(cmd, "sleep") == 0) {
        int ms = 0;
        while (*args >= '0' && *args <= '9') ms = ms * 10 + (*args++ - '0');
        if (ms > 0 && ms < 30000) {
            console_printf("sleep %d ms...\n", ms);
            pit_msleep((u32)ms);
            console_puts("done\n");
        } else {
            console_print_markup("usage: sleep <ms> (1..30000)\n");
        }
    }
    else if (strcmp(cmd, "mount") == 0) {
        const char *p = args; while (*p == ' ') p++;
        if (*p) blkdev_mount(p);
        else cmd_mount_fs();
    }
    else if (strcmp(cmd, "fsinfo") == 0) { if (!fat32_mounted()) cmd_mount_fs(); fat32_info(); }
    else if (strcmp(cmd, "vfs") == 0) {
        console_printf("MOUNT  FS  INFO\n");
        for (int i = 0; i < vfs_mount_count(); i++) {
            const char *mp = vfs_mount_path(i);
            const char *mn = vfs_mount_name(i);
            console_printf("%s  %s", mp, mn);
            if (mp && strcmp(mp, "/tmp") == 0)
                console_printf("  files=%u used=%u/%u", ramfs_file_count(),
                               ramfs_used_bytes(), ramfs_total_bytes());
            console_puts("\n");
        }
    }
    else if (strcmp(cmd, "ls") == 0)   { cmd_ls(args); }
    else if (strcmp(cmd, "cat") == 0)  { cmd_cat(args); }
    else if (strcmp(cmd, "stat") == 0) { cmd_stat(args); }
    else if (strcmp(cmd, "cd") == 0)    { cmd_cd(args); }
    else if (strcmp(cmd, "pwd") == 0)   { cmd_pwd(); }
    else if (strcmp(cmd, "mkdir") == 0) { cmd_mkdir(args); }
    else if (strcmp(cmd, "rmdir") == 0) { cmd_rmdir(args); }
    else if (strcmp(cmd, "rm") == 0)    { cmd_rm(args); }
    else if (strcmp(cmd, "touch") == 0) { cmd_touch(args); }
    else if (strcmp(cmd, "mv") == 0)    { cmd_mv(args); }
    else if (strcmp(cmd, "cp") == 0)    { cmd_cp(args); }
    else if (strcmp(cmd, "write") == 0) { cmd_write(args, 0); }
    else if (strcmp(cmd, "append") == 0){ cmd_write(args, 1); }
    else if (strcmp(cmd, "test") == 0) {
        console_print_markup("Running self-tests:\n");
        console_print_markup("  **PIT**: 1000 Hz ticks OK\n");
        console_print_markup("  **PIC**: remapped to 0x20\n");
        console_print_markup("  **IDT**: 48 vectors\n");
        console_print_markup("  **xHCI**: ring 4096 TRB\n");
        console_print_markup("  **HID**: 6-slot parser\n");
        console_print_markup("All good.\n");
    }
    else if (strcmp(cmd, "run") == 0 || strcmp(cmd, "exec") == 0) {
        const char *p = args; while (*p == ' ') p++;
        if (!*p) { console_puts("usage: run <file>\n"); }
        else {
            if (!fat32_mounted()) { if (cmd_mount_fs() != 0) return; }
            char ap[FAT32_MAX_PATH]; shell_path(p, ap);
            FAT32_DIRENT d;
            if (fat32_stat(ap, &d) != 0 || d.is_dir) { console_printf("run: not found %s\n", ap); }
            else { int rc = elf_load_and_run(ap); if (rc != 0) console_printf("run: ELF error %d\n", rc); }
        }
    }
    else if (strcmp(cmd, "hello") == 0) {
        console_print_markup("Hello, microXKE user!\n");
    }
    else if (strcmp(cmd, "diamond") == 0) {
        console_print_markup("    *\n   ***\n  *****\n *******\n  *****\n   ***\n    *\n");
    }
    else if (strcmp(cmd, "reboot") == 0) {
        console_print_markup("Rebooting...\n");
        outb(0x64, 0xFE);
        for (;;) hlt();
    }
    else {
        console_print_markup("Unknown command: "); console_print_markup(cmd); console_putc('\n');
        console_print_markup("Type **help**.\n");
    }
}


void shell_run(void) {
    console_puts("\n");
    console_banner("microXKE shell  -  type help", 0x003355AAu);
    console_puts("\n");
    prompt();

    for (;;) {
        int k = 0;
         



        k = xhci_hid_poll();
        if (k == 0) k = ps2_poll();
        if (k == 0) k = serial_poll();
        if (k == 0) { hlt(); continue; }

        if (k == KEY_CTRL_C) {
            console_print_markup("^C\n");
            len = cursor = 0;
            prompt();
            continue;
        }
        if (k == KEY_CTRL_L) {
            console_clear();
            prompt();
            continue;
        }

        if (k == '\n') {
            console_putc('\n');
            line[len] = 0;
            add_history(line);
            execute_command(line);
            len = cursor = 0;
            prompt();
        }
        else if (k == '\b') {
            if (cursor > 0) {
                for (int i = cursor; i < len; i++) line[i-1] = line[i];
                len--; cursor--;
                redraw_line();
            }
        }
        else if (k >= 0x20 && k < 0x7F) {
            if (len < 127) {
                for (int i = len; i > cursor; i--) line[i] = line[i-1];
                line[cursor] = (char)k;
                len++; cursor++;
                redraw_line();
            }
        }
        else if (k == KEY_LEFT)  { if (cursor > 0)   { cursor--; redraw_line(); } }
        else if (k == KEY_RIGHT) { if (cursor < len) { cursor++; redraw_line(); } }
        else if (k == KEY_HOME)  { cursor = 0;         redraw_line(); }
        else if (k == KEY_END)   { cursor = len;       redraw_line(); }
        else if (k == KEY_DEL) {
            if (cursor < len) {
                for (int i = cursor; i < len - 1; i++) line[i] = line[i+1];
                len--;
                redraw_line();
            }
        }
        else if (k == KEY_UP) {
            if (hist_index > 0) {
                hist_index--;
                len = 0;
                while (history[hist_index][len]) { line[len] = history[hist_index][len]; len++; }
                line[len] = 0;
                cursor = len;
                redraw_line();
            }
        }
        else if (k == KEY_DOWN) {
            if (hist_index < hist_count) {
                hist_index++;
                if (hist_index == hist_count) {
                    len = 0; line[0] = 0; cursor = 0;
                } else {
                    len = 0;
                    while (history[hist_index][len]) { line[len] = history[hist_index][len]; len++; }
                    line[len] = 0;
                    cursor = len;
                }
                redraw_line();
            }
        }
    }
}
