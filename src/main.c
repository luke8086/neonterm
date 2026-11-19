/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: main.c - Main code of NeonTerm
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "./common.h"

#define TERM_COLS 80
#define TERM_ROWS 24

#define VGA_COLS 80
#define VGA_ROWS 25
#define VGA_ATTR_DEFAULT 0x0700

static uint16_t far *vga_text;

static void
vga_init(void)
{
    int i;

    vga_text = (uint16_t far *)MK_FP(0xB800, 0);

    for (i = 0; i < VGA_COLS * VGA_ROWS; ++i) {
        vga_text[i] = VGA_ATTR_DEFAULT | ' ';
    }
}

static void
nt_abort(const char *fmt, ...)
{
    va_list ap;

    uart_deinit();

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    exit(1);
}

static void
nt_debug(const char *fmt, ...)
{
    static FILE *f = NULL;
    static int failed = 0;
    va_list ap;

    if (!f && !failed && !(f = fopen("debug.log", "w"))) {
        failed = 1;
    }

    if (!f) {
        return;
    }

    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);

    fflush(f);
}

static void
tty_write_raw(const char *s, size_t n)
{
    uart_write(s, n);
}

static void
bell(void)
{
}

static void
draw_cursor(int cx, int cy, vt_cell_st g, int ox, int oy, vt_cell_st og)
{
    union REGS r;

    (void)g;
    (void)ox;
    (void)oy;
    (void)og;

    r.h.ah = 0x02;
    r.h.bh = 0;
    r.h.dh = (uint8_t)cy;
    r.h.dl = (uint8_t)cx;
    int86(0x10, &r, &r);
}

static void
draw_line(vt_cell_st *line, int x1, int y, int x2)
{
    uint16_t far *dst = vga_text + y * VGA_COLS + x1;
    int x;

    for (x = x1; x < x2; ++x) {
        vt_rune_t u = line[x].u;
        uint8_t c = (u == 0) ? ' ' : (u < 0x80) ? (uint8_t)u : '?';

        *dst++ = VGA_ATTR_DEFAULT | c;
    }
}

static void
finish_draw(void)
{
}

static int
set_cursor(int cursor)
{
    (void)cursor;

    return 0;
}

static void
set_mode(int set, unsigned int flags)
{
    (void)set;
    (void)flags;
}

static int
start_draw(void)
{
    return 1;
}

int
main(void)
{
    vt_config_st vt_config;
    vt_term_st *vt_term;
    char buf[512];
    char key;
    int n;

    vga_init();
    uart_init();

    memset(&vt_config, 0, sizeof(vt_config));
    vt_config.col = TERM_COLS;
    vt_config.row = TERM_ROWS;
    vt_config.abort = nt_abort;
    vt_config.debug = nt_debug;
    vt_config.wcwidth = nt_wcwidth;
    vt_config.tty_write_raw = tty_write_raw;
    vt_config.bell = bell;
    vt_config.draw_cursor = draw_cursor;
    vt_config.draw_line = draw_line;
    vt_config.finish_draw = finish_draw;
    vt_config.set_cursor = set_cursor;
    vt_config.set_mode = set_mode;
    vt_config.start_draw = start_draw;

    vt_term = vt_init(&vt_config);
    vt_draw(vt_term);

    for (;;) {
        n = uart_read(buf, sizeof(buf));

        if (n > 0) {
            vt_write(vt_term, buf, n);
            vt_draw(vt_term);
        }

        n = keyboard_read();

        if (n == '$') {
            break;
        }

        if ((n >= 0x20 && n < 0x7f) || n == '\r') {
            key = (char)n;
            vt_tty_write(vt_term, &key, 1);
        }
    }

    uart_deinit();

    return 0;
}
