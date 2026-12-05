#include "PSF.H"

static u32 decode_utf8(const u8 **pp) {
    const u8 *p = *pp;
    u32 c;
    if (p[0] < 0x80) { c = p[0]; *pp = p + 1; return c; }
    if ((p[0] & 0xE0) == 0xC0) { c = ((u32)(p[0] & 0x1F) << 6) | (p[1] & 0x3F); *pp = p + 2; return c; }
    if ((p[0] & 0xF0) == 0xE0) { c = ((u32)(p[0] & 0x0F) << 12) | ((u32)(p[1] & 0x3F) << 6) | (p[2] & 0x3F); *pp = p + 3; return c; }
    if ((p[0] & 0xF8) == 0xF0) { c = ((u32)(p[0] & 0x07) << 18) | ((u32)(p[1] & 0x3F) << 12) | ((u32)(p[2] & 0x3F) << 6) | (p[3] & 0x3F); *pp = p + 4; return c; }
    *pp = p + 1;
    return 0;
}

static u32 get_u32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

int psf_init(PSF_FONT *f, const u8 *data, u32 len) {
    u8 *fp = (u8 *)f;
    for (u32 i = 0; i < sizeof(*f); i++) fp[i] = 0;

    if (len < 4) return -1;

    if (data[0] == 0x36 && data[1] == 0x04) {
        u8 mode      = data[2];
        u8 charsize  = data[3];
        u32 num      = (mode & 0x01) ? 512 : 256;
        u32 hdr      = 4;
        if (hdr + num * charsize > len) return -2;
        f->width       = 8;
        f->height      = charsize;
        f->row_bytes   = 1;
        f->glyph_bytes = charsize;
        f->num_glyphs  = num;
        f->glyph_data  = data + hdr;
        f->unicode_data = 0;
    } else if (data[0] == 0x72 && data[1] == 0xB5 && data[2] == 0x4A && data[3] == 0x86) {
        if (len < 32) return -3;
        u32 headersize = get_u32(data + 8);
        u32 flags      = get_u32(data + 12);
        u32 length     = get_u32(data + 16);
        u32 charsize   = get_u32(data + 20);
        u32 height     = get_u32(data + 24);
        u32 width      = get_u32(data + 28);
        if (headersize + length * charsize > len) return -4;
        f->width       = width;
        f->height      = height;
        f->row_bytes   = (width + 7) / 8;
        f->glyph_bytes = charsize;
        f->num_glyphs  = length;
        f->glyph_data  = data + headersize;
        f->unicode_data = (flags & 0x01) ? (data + headersize + length * charsize) : 0;
    } else {
        return -5;
    }

    for (u32 i = 0; i < 128; i++) f->ascii_to_glyph[i] = 0;

    if (f->unicode_data) {
        const u8 *p = f->unicode_data;
        for (u32 g = 0; g < f->num_glyphs; g++) {
            while (*p != 0xFF) {
                if (*p == 0) break;
                u32 cp = decode_utf8(&p);
                if (cp >= 32 && cp < 128) f->ascii_to_glyph[cp] = (u8)g;
            }
            if (*p == 0xFF) p++;
        }
    } else {
        u32 lim = f->num_glyphs < 128 ? f->num_glyphs : 128;
        for (u32 i = 32; i < lim; i++) f->ascii_to_glyph[i] = (u8)i;
    }

    return 0;
}

u32 psf_lookup_unicode(const PSF_FONT *f, u32 codepoint) {
    if (!f->unicode_data) {
        if (codepoint < 128) return f->ascii_to_glyph[codepoint];
        return 0;
    }
    const u8 *p = f->unicode_data;
    for (u32 g = 0; g < f->num_glyphs; g++) {
        while (*p != 0xFF) {
            if (*p == 0) break;
            u32 cp = decode_utf8(&p);
            if (cp == codepoint) return g;
        }
        if (*p == 0xFF) p++;
    }
    return 0;
}
