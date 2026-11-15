/*
 * Copyright (c) 2026 luke8086
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * File: main.c - Main code of NeonTerm
 */

#include <stdint.h>
#include <string.h>

#ifdef __DOS__

#include <i86.h>

#define far __far

#else

#define far
#define MK_FP(seg, ofs) ((void far *) (((uint32_t)(seg) << 16) | (uint16_t)(ofs)))

#endif

#include "./common.h"

#define TERM_COLS 80
#define TERM_ROWS 24

#define VGA_COLS 80
#define VGA_ROWS 25
#define VGA_ATTR_DEFAULT 0x0700

static uint16_t far *vga_text;

static void vga_init(void)
{
    int i;

    vga_text = (uint16_t far *)MK_FP(0xB800, 0);

    for (i = 0; i < VGA_COLS * VGA_ROWS; ++i) {
        vga_text[i] = VGA_ATTR_DEFAULT | ' ';
    }
}

void ttywriteraw(const char *s, size_t n)
{
    (void)s;
    (void)n;
}

void xbell(void)
{
}

void xdrawcursor(int cx, int cy, cell_st g, int ox, int oy, cell_st og)
{
    (void)cx;
    (void)cy;
    (void)g;
    (void)ox;
    (void)oy;
    (void)og;
}

void xdrawline(cell_st *line, int x1, int y, int x2)
{
    uint16_t far *dst = vga_text + y * VGA_COLS + x1;
    int x;

    for (x = x1; x < x2; ++x) {
        rune_t u = line[x].u;
        uint8_t c = (u == 0) ? ' ' : (u < 0x80) ? (uint8_t)u : '?';

        *dst++ = VGA_ATTR_DEFAULT | c;
    }
}

void xfinishdraw(void)
{
}

int xsetcursor(int cursor)
{
    (void)cursor;

    return 0;
}

void xsetmode(int set, unsigned int flags)
{
    (void)set;
    (void)flags;
}

int xstartdraw(void)
{
    return 1;
}

int main(void)
{
    const char *test_input = "\n\n\n\nHello World\n";

    vga_init();

    tnew(TERM_COLS, TERM_ROWS);
    twrite(test_input, (int)strlen(test_input));
    draw();

    return 0;
}
