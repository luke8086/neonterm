/*
 * SPDX-License-Identifier: GPL-3.0-only AND MIT
 * Copyright (C) 2026 luke8086
 * Modified for NeonTerm, originally from st (https://st.suckless.org),
 * Copyright (C) the st authors, MIT license: see LICENSE.MIT.
 * NeonTerm modifications are licensed under the GNU GPL v3: see LICENSE.
 */

#include <stdint.h>
#include <sys/types.h>

enum glyph_attribute {
    ATTR_NULL       = 0,
    ATTR_BOLD       = 1 << 0,
    ATTR_FAINT      = 1 << 1,
    ATTR_ITALIC     = 1 << 2,
    ATTR_UNDERLINE  = 1 << 3,
    ATTR_REVERSE    = 1 << 5,
    ATTR_INVISIBLE  = 1 << 6,
    ATTR_STRUCK     = 1 << 7,
    ATTR_WRAP       = 1 << 8,
    ATTR_WIDE       = 1 << 9,
    ATTR_WDUMMY     = 1 << 10,
    ATTR_BOLD_FAINT = ATTR_BOLD | ATTR_FAINT
};

typedef unsigned char uchar;
typedef unsigned int uint;
typedef unsigned long ulong;
typedef unsigned short ushort;

typedef uint_least32_t rune_t;

typedef struct {
    rune_t u;         /* character code */
    ushort mode;      /* attribute flags */
    uint16_t fg;      /* foreground  */
    uint16_t bg;      /* background  */
} cell_st;

void die(const char *, ...);
void redraw(void);
void draw(void);

void tnew(int, int);
int twrite(const char *, int);
void ttywrite(const char *, size_t);

int nt_wcwidth(rune_t);

void *xmalloc(size_t);
void *xrealloc(void *, size_t);
