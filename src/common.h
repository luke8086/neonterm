/*
 * Copyright (c) 2026 luke8086
 * Copyright (c) the st authors
 * SPDX-License-Identifier: GPL-3.0-only AND MIT
 *
 * File: common.h - Declarations shared across NeonTerm
 *
 * Partly derived from st (https://st.suckless.org), see LICENSE.MIT.
 * NeonTerm modifications are licensed under GPL-3.0, see LICENSE.
 */

#ifndef _COMMON_H_
#define _COMMON_H_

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

enum win_mode {
    MODE_VISIBLE     = 1 << 0,
    MODE_APPKEYPAD   = 1 << 2,
    MODE_REVERSE     = 1 << 5,
    MODE_KBDLOCK     = 1 << 6,
    MODE_HIDE        = 1 << 7,
    MODE_APPCURSOR   = 1 << 8,
    MODE_NUMLOCK     = 1 << 9
};

typedef uint_least32_t rune_t;

typedef struct {
    rune_t u;         /* character code */
    uint16_t mode;    /* attribute flags */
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

void ttywriteraw(const char *, size_t);
void xbell(void);
void xdrawcursor(int, int, cell_st, int, int, cell_st);
void xdrawline(cell_st *, int, int, int);
void xfinishdraw(void);
int xsetcursor(int);
void xsetmode(int, unsigned int);
int xstartdraw(void);

#endif /* _COMMON_H_ */
