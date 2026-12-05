#pragma once
#include "TYPES.H"

int  console_init(u64 fb_addr, u32 w, u32 h, u32 pitch, u32 bpp,
                  const u8 *font_data, u32 font_len);
void console_clear(void);
void console_putc(char c);
void console_puts(const char *s);
void console_printf(const char *fmt, ...);
void console_print_markup(const char *s);

void console_set_fg(u32 color);
void console_set_bg(u32 color);
u32  console_get_fg(void);
u32  console_get_bg(void);
u32  console_get_x(void);
u32  console_get_y(void);
void console_set_cursor(u32 x, u32 y);

void console_rule(u32 color);
void console_banner(const char *title, u32 color);
