/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: font.c - Operations on fonts
 */

#include <stddef.h>
#include <stdint.h>

#include "./common.h"
#include "../vendor/terminus/ter-u14n.h"
#include "../vendor/terminus/ter-u14b.h"
#include "../vendor/mona/mona12em.h"
#include "../vendor/fixed/8x13.h"

typedef struct {
    const uint32_t far *codes;
    int count;
    const uint8_t far *glyphs;
    int glyph_size;
} font_st;

static const font_st fonts[] = {
    {
        font_terminus_codes,
        COUNT_OF(font_terminus_codes),
        font_terminus_glyphs,
        FONT_HEIGHT,
    },
    {
        font_fixed_codes,
        COUNT_OF(font_fixed_codes),
        font_fixed_glyphs,
        FONT_HEIGHT,
    },
    {
        font_terminus_bold_codes,
        COUNT_OF(font_terminus_bold_codes),
        font_terminus_bold_glyphs,
        FONT_HEIGHT,
    },
    {
        font_mona_codes,
        COUNT_OF(font_mona_codes),
        font_mona_glyphs,
        FONT_HEIGHT * 2,
    },
};

const uint8_t far *
font_find_glyph(int variant, vt_rune_t u)
{
    const font_st *font = &fonts[variant];
    int lo = 0;
    int hi = font->count - 1;
    int mid;

    while (lo <= hi) {
        mid = (lo + hi) / 2;

        if (font->codes[mid] == u) {
            return font->glyphs + (uint16_t)mid * font->glyph_size;
        }

        if (font->codes[mid] < u) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }

    return NULL;
}
