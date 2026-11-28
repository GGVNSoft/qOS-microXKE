#pragma once
#include "TYPES.H"

typedef struct {
    u32 width;
    u32 height;
    u32 num_glyphs;
    u32 row_bytes;
    u32 glyph_bytes;
    const u8 *glyph_data;
    const u8 *unicode_data;
    u8  ascii_to_glyph[128];
} PSF_FONT;

 
int psf_init(PSF_FONT *f, const u8 *data, u32 len);

 
u32 psf_lookup_unicode(const PSF_FONT *f, u32 codepoint);