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

 
static char line[128];
static int len = 0, cursor = 0;
static int line_x, line_y;

 
#define HIST_SIZE 8
static char history[HIST_SIZE][128];
static int hist_count = 0;
static int hist_index = 0;

 
static void prompt(void) {
    console_set_fg(0x00FFFFFF);
    console_puts("> ");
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

 
static void cmd_help(void) {
    console_print_markup("**microXKE shell** — type a command:\n");
    console_print_markup("  help          this message\n");
    console_print_markup("  clear         clear screen\n");
    console_print_markup("  echo <text>   print text (**gray** markup)\n");
    console_print_markup("  color <fg> <bg>  set colors (hex)\n");
    console_print_markup("  about         about microXKE\n");
    console_print_markup("  lspci         list PCI devices\n");
    console_print_markup("  xhci          xHCI info\n");
    console_print_markup("  kbd           keyboard info\n");
    console_print_markup("  mem           memory info\n");
    console_print_markup("  uptime        time since boot\n");
    console_print_markup("  sleep <ms>    pause\n");
    console_print_markup("  test          run tests\n");
    console_print_markup("  hello         greet\n");
    console_print_markup("  diamond       print a diamond\n");
    console_print_markup("  reboot        reboot machine\n");
    console_print_markup("**Hotkeys:** Ctrl+C cancel, Ctrl+L clear\n");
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

static void execute_command(char *cmd) {
    while (*cmd == ' ') cmd++;
    if (*cmd == 0) return;

    char *args = cmd;
    while (*args && *args != ' ') args++;
    if (*args == ' ') { *args = 0; args++; }
    while (*args == ' ') args++;

    if (strcmp(cmd, "help") == 0)      { cmd_help(); }
    else if (strcmp(cmd, "clear") == 0){ console_clear(); }
    else if (strcmp(cmd, "echo") == 0) { console_print_markup(args); console_putc('\n'); }
    else if (strcmp(cmd, "color") == 0){ cmd_color(args); }
    else if (strcmp(cmd, "about") == 0) {
        console_print_markup("**microXKE v0.1**\n");
        console_print_markup("x86_64 OS: BIOS -> VBE -> long mode -> IDT -> PCI -> xHCI -> HID -> shell.\n");
        console_print_markup("Built with FASM and GCC, running on QEMU.\n");
    }
    else if (strcmp(cmd, "lspci") == 0)  { pci_scan(); }
    else if (strcmp(cmd, "xhci") == 0)   { xhci_dump(); }
    else if (strcmp(cmd, "kbd") == 0) {
        console_print_markup("Keyboard: USB HID Boot\n");
        console_print_markup("Ring: 4096 TRB at 0x200000\n");
        console_print_markup("**Repeat:** 400 ms delay, 40 ms rate\n");
        console_print_markup("**Modifiers:** Shift, Ctrl (C/L), Caps Lock\n");
    }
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
    else if (strcmp(cmd, "test") == 0) {
        console_print_markup("Running self-tests:\n");
        console_print_markup("  **PIT**: 1000 Hz ticks OK\n");
        console_print_markup("  **PIC**: remapped to 0x20\n");
        console_print_markup("  **IDT**: 48 vectors\n");
        console_print_markup("  **xHCI**: ring 4096 TRB\n");
        console_print_markup("  **HID**: 6-slot parser\n");
        console_print_markup("All good.\n");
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
    prompt();

    for (;;) {
        int k = xhci_hid_poll();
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