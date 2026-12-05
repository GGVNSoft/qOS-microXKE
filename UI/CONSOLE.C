#include "CONSOLE.H"
#include "VIDEO.H"
#include "STRING.H"
#include <stdarg.h>

#define DEFAULT_FG 0x00FFFFFFu
#define DEFAULT_BG 0x00101010u
#define COLOR_GRAY 0x00A0A0A0u

static u32 cx, cy;
static u32 fg_color = DEFAULT_FG;
static u32 bg_color = DEFAULT_BG;
static int ready = 0;

int console_init(u64 fb_addr, u32 w, u32 h, u32 pitch, u32 bpp,
                 const u8 *font_data, u32 font_len)
{
    VIDEO_INFO v = { fb_addr, w, h, pitch, bpp };
    int rc = video_init(&v, font_data, font_len);
    if (rc != 0) { ready = 0; return rc; }
    ready = 1;
    cx = cy = 0;
    video_fill(bg_color);
    return 0;
}

void console_clear(void) {
    if (!ready) return;
    video_fill(bg_color);
    video_flip();
    cx = cy = 0;
}

void console_set_fg(u32 c) { fg_color = c; }
void console_set_bg(u32 c) { bg_color = c; }
u32  console_get_fg(void)  { return fg_color; }
u32  console_get_bg(void)  { return bg_color; }
u32  console_get_x(void)   { return cx; }
u32  console_get_y(void)   { return cy; }
void console_set_cursor(u32 x, u32 y) { cx = x; cy = y; }

static void scroll_one_line(void) {
    u32 fh = video_font_height();
    video_scroll_up(fh, bg_color);
    if (cy >= fh) cy -= fh; else cy = 0;
}

void console_putc(char c) {
    if (!ready) return;
    u32 fw = video_font_width();
    u32 fh = video_font_height();

    if (c == '\n') { cx = 0; cy += fh; goto wrap; }
    if (c == '\r') { cx = 0; video_flip(); return; }
    if (c == '\t') { for (int i = 0; i < 4; i++) console_putc(' '); return; }
    if (c == '\b') {
        if (cx >= fw) {
            cx -= fw;
            video_draw_glyph(psf_ascii_glyph(' '), cx, cy, fg_color, bg_color);
        }
        video_flip();
        return;
    }

    video_draw_glyph(psf_ascii_glyph((u8)c), cx, cy, fg_color, bg_color);
    cx += fw;
    if (cx + fw > video_get_width()) { cx = 0; cy += fh; }

wrap:
    if (cy + fh > video_get_height()) scroll_one_line();
    video_flip();
}

void console_puts(const char *s) {
    while (*s) console_putc(*s++);
}


void console_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);

    while (*fmt) {
        if (*fmt != '%') { console_putc(*fmt++); continue; }
        fmt++;

        int width = 0;
        char pad = ' ';
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { if (width < 1000000) width = width * 10 + (*fmt - '0'); fmt++; }
        while (*fmt == 'l' || *fmt == 'h') fmt++;

        switch (*fmt) {
            case 'c': console_putc((char)va_arg(ap, int)); fmt++; break;
            case 's': console_puts(va_arg(ap, const char *)); fmt++; break;
            case 'd': {
                int v = va_arg(ap, int);
                char buf[16]; int n = 0;
                unsigned int u;
                if (v < 0) { console_putc('-'); u = 0u - (unsigned int)v; if (width) width--; }
                else u = (unsigned int)v;
                if (u == 0) buf[n++] = '0';
                while (u) { buf[n++] = '0' + (int)(u % 10u); u /= 10u; }
                while (n < width && n < (int)sizeof(buf) - 1) buf[n++] = pad;
                while (n--) console_putc(buf[n]);
                fmt++;
            } break;
            case 'u': {
                u64 v = va_arg(ap, unsigned);
                char buf[24]; int n = 0;
                if (v == 0) buf[n++] = '0';
                while (v) { buf[n++] = '0' + (v % 10); v /= 10; }
                while (n < width && n < (int)sizeof(buf) - 1) buf[n++] = pad;
                while (n--) console_putc(buf[n]);
                fmt++;
            } break;
            case 'x': case 'X': {
                u64 v = va_arg(ap, unsigned);
                const char *D = (*fmt == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
                char buf[20]; int n = 0;
                if (v == 0) buf[n++] = '0';
                while (v) { buf[n++] = D[v & 0xF]; v >>= 4; }
                while (n < width && n < (int)sizeof(buf) - 1) buf[n++] = pad;
                while (n--) console_putc(buf[n]);
                fmt++;
            } break;
            case 'p': {
                console_puts("0x");
                u64 v = (u64)(uintptr_t)va_arg(ap, void *);
                const char *D = "0123456789abcdef";
                char buf[16]; int n = 0;
                if (v == 0) buf[n++] = '0';
                while (v) { buf[n++] = D[v & 0xF]; v >>= 4; }
                while (n < 16) buf[n++] = '0';
                while (n--) console_putc(buf[n]);
                fmt++;
            } break;
            case '%': console_putc('%'); fmt++; break;
            case 0:   goto done;
            default:  console_putc('%'); console_putc(*fmt++); break;
        }
    }
done:
    va_end(ap);
}


void console_print_markup(const char *s) {
    int gray = 0;
    u32 base_fg = fg_color;
    while (*s) {
        if (s[0] == '*' && s[1] == '*') {
            gray = !gray;
            console_set_fg(gray ? COLOR_GRAY : base_fg);
            s += 2;
        } else {
            console_putc(*s++);
        }
    }
    console_set_fg(base_fg);
}

void console_rule(u32 color) {
    if (!ready) return;
    u32 w = video_get_width();
    u32 fw = video_font_width();
    u32 cols = w / fw;
    u32 y = cy + video_font_height() / 2;
    for (u32 x = 0; x < cols * fw; x++)
        video_put_pixel(x, y, color);
    console_putc('\n');
}

void console_banner(const char *title, u32 color) {
    u32 saved = fg_color;
    console_rule(color);
    console_set_fg(color);
    console_puts("  ");
    console_puts(title);
    console_putc('\n');
    console_set_fg(saved);
    console_rule(color);
}
