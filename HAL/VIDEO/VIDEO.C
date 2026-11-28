#include "VIDEO.H"
#include "STRING.H"

static VIDEO_INFO vid;
static PSF_FONT   font;
static u32        bytes_per_px;

 
int video_init(const VIDEO_INFO *info, const u8 *font_data, u32 font_len) {
    vid = *info;
    bytes_per_px = info->bpp / 8;
    return psf_init(&font, font_data, font_len);
}

 
void video_put_pixel(u32 x, u32 y, u32 color) {
    if (x >= vid.width || y >= vid.height) return;
    volatile u8 *p = (volatile u8 *)(u64)vid.fb_addr + y * vid.pitch + x * bytes_per_px;
    switch (vid.bpp) {
        case 32: *(volatile u32 *)p = color; break;
        case 24:
            p[0] = color & 0xFF;
            p[1] = (color >> 8) & 0xFF;
            p[2] = (color >> 16) & 0xFF;
            break;
        case 16: {
            u16 c = (u16)((((color >> 19) & 0x1F) << 11) |
                          (((color >> 10) & 0x3F) << 5)  |
                          ((color >> 3)  & 0x1F));
            *(volatile u16 *)p = c;
        } break;
    }
}

 
void video_fill(u32 color) {
    u32 W = vid.width, H = vid.height, P = vid.pitch;
    volatile u8 *fb = (volatile u8 *)(u64)vid.fb_addr;

    if (vid.bpp == 32) {
         
        for (u32 y = 0; y < H; y++) {
            volatile u32 *row = (volatile u32 *)(fb + y * P);
            for (u32 x = 0; x < W; x++) row[x] = color;
        }
    } else if (vid.bpp == 24) {
        u8 b = color & 0xFF, g = (color >> 8) & 0xFF, r = (color >> 16) & 0xFF;
        for (u32 y = 0; y < H; y++) {
            volatile u8 *row = fb + y * P;
            for (u32 x = 0; x < W; x++) {
                row[x * 3 + 0] = b;
                row[x * 3 + 1] = g;
                row[x * 3 + 2] = r;
            }
        }
    } else {
        for (u32 y = 0; y < H; y++)
            for (u32 x = 0; x < W; x++)
                video_put_pixel(x, y, color);
    }
}

 
void video_fill_rect(u32 x0, u32 y0, u32 x1, u32 y1, u32 color) {
    if (x1 > vid.width)  x1 = vid.width;
    if (y1 > vid.height) y1 = vid.height;
    if (x0 >= x1 || y0 >= y1) return;

    volatile u8 *fb = (volatile u8 *)(u64)vid.fb_addr;

    if (vid.bpp == 32) {
        for (u32 y = y0; y < y1; y++) {
            volatile u32 *row = (volatile u32 *)(fb + y * vid.pitch);
            for (u32 x = x0; x < x1; x++) row[x] = color;
        }
    } else if (vid.bpp == 24) {
        u8 b = color & 0xFF, g = (color >> 8) & 0xFF, r = (color >> 16) & 0xFF;
        for (u32 y = y0; y < y1; y++) {
            volatile u8 *row = fb + y * vid.pitch;
            for (u32 x = x0; x < x1; x++) {
                row[x * 3 + 0] = b;
                row[x * 3 + 1] = g;
                row[x * 3 + 2] = r;
            }
        }
    } else {
        for (u32 y = y0; y < y1; y++)
            for (u32 x = x0; x < x1; x++)
                video_put_pixel(x, y, color);
    }
}

 
void video_scroll_up(u32 pixels, u32 bg_color) {
    if (pixels == 0 || pixels >= vid.height) { video_fill(bg_color); return; }

    u32 P = vid.pitch;
    u32 H = vid.height;
    u32 row_bytes = vid.width * bytes_per_px;
    volatile u8 *fb = (volatile u8 *)(u64)vid.fb_addr;

    memmove((void *)fb,
            (void *)(fb + pixels * P),
            (u64)(H - pixels) * P);

     
    video_fill_rect(0, H - pixels, vid.width, H, bg_color);

    (void)row_bytes;
}

 
void video_draw_glyph(u32 glyph_index, u32 x, u32 y, u32 fg, u32 bg) {
    if (glyph_index >= font.num_glyphs) return;

    const u8 *g = font.glyph_data + glyph_index * font.glyph_bytes;
    u32 fw = font.width;
    u32 fh = font.height;

    if (x + fw > vid.width || y + fh > vid.height) {
         
        for (u32 row = 0; row < fh; row++)
            for (u32 col = 0; col < fw; col++) {
                u8 byte = g[row * font.row_bytes + col / 8];
                video_put_pixel(x + col, y + row,
                                (byte & (0x80u >> (col & 7))) ? fg : bg);
            }
        return;
    }

    volatile u8 *base = (volatile u8 *)(u64)vid.fb_addr + y * vid.pitch + x * bytes_per_px;

    for (u32 row = 0; row < fh; row++) {
        volatile u8 *line = base + row * vid.pitch;
        for (u32 col = 0; col < fw; col++) {
            u8 byte = g[row * font.row_bytes + col / 8];
            u32 color = (byte & (0x80u >> (col & 7))) ? fg : bg;
            volatile u8 *p = line + col * bytes_per_px;
            switch (vid.bpp) {
                case 32: *(volatile u32 *)p = color; break;
                case 24:
                    p[0] = color & 0xFF;
                    p[1] = (color >> 8) & 0xFF;
                    p[2] = (color >> 16) & 0xFF;
                    break;
                case 16: {
                    u16 c = (u16)((((color >> 19) & 0x1F) << 11) |
                                  (((color >> 10) & 0x3F) << 5)  |
                                  ((color >> 3)  & 0x1F));
                    *(volatile u16 *)p = c;
                } break;
            }
        }
    }
}

 
u64  video_get_fb(void)      { return vid.fb_addr; }
u32  video_get_width(void)   { return vid.width;   }
u32  video_get_height(void)  { return vid.height;  }
u32  video_get_pitch(void)   { return vid.pitch;   }
u32  video_get_bpp(void)     { return vid.bpp;     }
u32  video_font_width(void)  { return font.width;  }
u32  video_font_height(void) { return font.height; }
u8   psf_ascii_glyph(u8 c)   { return font.ascii_to_glyph[c & 0x7F]; }