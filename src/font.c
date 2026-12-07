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
        font_fixed_8x13_codes,
        COUNT_OF(font_fixed_8x13_codes),
        font_fixed_8x13_glyphs,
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

enum {
    FONT_GLYPHS_DIRECT_COUNT = 256,
};

static const uint8_t far *font_glyphs_direct[2][FONT_GLYPHS_DIRECT_COUNT];

const uint8_t far *
font_find_glyph_in_font(vt_rune_t u, int variant)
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

const uint8_t far *
font_find_glyph(vt_rune_t u, int bold)
{
    const uint8_t far *glyph = NULL;

    if (u < FONT_GLYPHS_DIRECT_COUNT) {
        glyph = font_glyphs_direct[bold][u];

        if (glyph) {
            return glyph;
        }
    }

    if (bold) {
        glyph = font_find_glyph_in_font(u, FONT_BOLD);
    }

    if (!glyph) {
        glyph = font_find_glyph_in_font(u, FONT_NORMAL);
    }

    if (!glyph) {
        glyph = font_find_glyph_in_font(u, FONT_NORMAL_AUX);
    }

    if (!glyph) {
        glyph = font_find_glyph_in_font(0xFFFD, FONT_NORMAL);
    }

    return glyph;
}

int
font_has_glyph(vt_rune_t u)
{
    return font_find_glyph_in_font(u, FONT_NORMAL) != NULL ||
        font_find_glyph_in_font(u, FONT_NORMAL_AUX) != NULL ||
        font_find_glyph_in_font(u, FONT_EMOJI) != NULL;
}

void
font_init(void)
{
    int i;

    for (i = 0; i < FONT_GLYPHS_DIRECT_COUNT; ++i) {
        font_glyphs_direct[0][i] = font_find_glyph(i, 0);
        font_glyphs_direct[1][i] = font_find_glyph(i, 1);
    }
}
