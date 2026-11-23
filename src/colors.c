/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: colors.c - Support for cell colors
 */

#include <stdint.h>

#include "./common.h"

/* Mapping of 256 cell (xterm) colors to 16 VGA colors */
static const uint8_t colors_table[256] = {
     0,  4,  2,  6,  1,  5,  3,  7,  8, 12, 10, 14,  9, 13, 11, 15,
     0,  1,  1,  1,  1,  1,  2,  8,  3,  3,  3,  9,  2,  3,  3,  3,
     3,  3,  2,  3,  3,  3,  3,  3,  2,  3,  3,  3,  3, 11,  2, 10,
     3,  3, 11, 11,  4,  8,  5,  5,  5,  9,  6,  8,  8,  9,  9,  9,
     6,  8,  8,  7,  9,  9,  2, 10,  7,  7,  7, 11, 10, 10, 10,  7,
    11, 11, 10, 10, 10, 11, 11, 11,  4,  5,  5,  5,  5,  5,  6,  8,
     8,  7,  9,  9,  6,  8,  7,  7,  7,  9,  6,  7,  7,  7,  7,  7,
    10, 10,  7,  7,  7, 11, 10, 10, 10,  7, 11, 11,  4,  5,  5,  5,
     5,  5,  6, 12,  7,  7,  7, 13,  6,  7,  7,  7,  7,  7,  6,  7,
     7,  7,  7,  7, 14,  7,  7,  7,  7, 15, 14, 14,  7,  7, 15, 15,
     4,  5,  5,  5,  5, 13,  6, 12, 12,  7, 13, 13,  6, 12,  7,  7,
     7, 13,  6,  7,  7,  7,  7, 15, 14, 14,  7,  7, 15, 15, 14, 14,
    14, 15, 15, 15,  4, 12,  5,  5, 13, 13,  6, 12, 12, 13, 13, 13,
     6, 12, 12,  7, 13, 13, 14, 14,  7,  7, 15, 15, 14, 14, 14, 15,
    15, 15, 14, 14, 14, 15, 15, 15,  0,  0,  0,  0,  8,  8,  8,  8,
     8,  8,  8,  8,  7,  7,  7,  7,  7,  7,  7,  7,  7, 15, 15, 15,
};

void
colors_get(const vt_cell_st *cell, unsigned int term_modes, uint8_t *fg, uint8_t *bg)
{
    uint8_t tmp;

    *fg = (cell->fg < 256) ? colors_table[cell->fg] : COLORS_DEFAULT_FG;
    *bg = (cell->bg < 256) ? colors_table[cell->bg] : COLORS_DEFAULT_BG;

    if (!(cell->mode & VT_ATTR_REVERSE) != !(term_modes & VT_MODE_REVERSE)) {
        tmp = *fg;
        *fg = *bg;
        *bg = tmp;
    }

    if (cell->mode & VT_ATTR_INVISIBLE) {
        *fg = *bg;
    }
}
