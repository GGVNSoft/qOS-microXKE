#pragma once
#include "TYPES.H"
#include "PSF.H"

typedef struct {
    u64  fb_addr;
    u32  width;
    u32  height;
    u32  pitch;
    u32  bpp;
} VIDEO_INFO;

int  video_init(const VIDEO_INFO *info, const u8 *font_data, u32 font_len);


void video_put_pixel(u32 x, u32 y, u32 color);
void video_fill(u32 color);
void video_fill_rect(u32 x0, u32 y0, u32 x1, u32 y1, u32 color);
void video_scroll_up(u32 pixels, u32 bg_color);
void video_draw_glyph(u32 glyph_index, u32 x, u32 y, u32 fg, u32 bg);


u64  video_get_fb(void);
u32  video_get_width(void);
u32  video_get_height(void);
u32  video_get_pitch(void);
u32  video_get_bpp(void);
u32  video_font_width(void);
u32  video_font_height(void);
u8   psf_ascii_glyph(u8 c);

void video_mark_dirty(u32 x0, u32 y0, u32 x1, u32 y1);
void video_set_back_buffer(u8 *back);
void video_flip(void);
int  video_is_double_buffered(void);
void video_clear_line(u32 y, u32 h, u32 color);
