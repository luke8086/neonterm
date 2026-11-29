/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: main.c - Main code of NeonTerm
 */

#include <signal.h>
#include <stdint.h>
#include <string.h>

#include "./common.h"

enum {
    TERM_COLS = VGA_WIDTH / FONT_WIDTH,
    TERM_ROWS = VGA_HEIGHT / FONT_HEIGHT,
};

enum {
    CURSOR_NONE,
    CURSOR_BLOCK,
    CURSOR_UNDERLINE,
};

enum {
    CELL_INVALID = 0xFFFF,
};

static vt_cell_st *cells;

static unsigned int term_modes;
static int term_needs_redraw;
static int term_cursor_style = CURSOR_BLOCK;

static void
draw_cell(int x, int y, const vt_cell_st *cell, int cursor_style)
{
    int px = x * FONT_WIDTH;
    int py = y * FONT_HEIGHT;
    int underline = 0;
    const uint8_t far *glyph;
    uint8_t fg, bg, tmp;
    vt_rune_t u;

    if (cell->mode & VT_ATTR_WDUMMY) {
        return;
    }

    colors_get(cell, term_modes, &fg, &bg);

    if (cursor_style == CURSOR_BLOCK) {
        tmp = fg;
        fg = bg;
        bg = tmp;
    } else if (cursor_style == CURSOR_UNDERLINE) {
        underline = 2;
    }

    if (cell->mode & VT_ATTR_WIDE) {
        glyph = font_find_glyph(FONT_EMOJI, cell->u);

        if (glyph) {
            vga_draw_glyph(px, py, 2 * FONT_WIDTH, glyph, fg, bg, underline);
            return;
        }

        /* Draw unknown wide chars as a replacement char and a space */
        vga_draw_glyph(px + FONT_WIDTH, py, FONT_WIDTH,
            font_find_glyph(FONT_NORMAL, ' '), fg, bg, underline);
    }

    u = cell->u == 0 ? ' ' : cell->u;
    glyph = NULL;

    if (cell->mode & VT_ATTR_BOLD) {
        glyph = font_find_glyph(FONT_BOLD, u);
    }

    if (!glyph) {
        glyph = font_find_glyph(FONT_NORMAL, u);
    }

    if (!glyph) {
        glyph = font_find_glyph(FONT_NORMAL_AUX, u);
    }

    if (!glyph) {
        glyph = font_find_glyph(FONT_NORMAL, 0xFFFD);
    }

    vga_draw_glyph(px, py, FONT_WIDTH, glyph, fg, bg, underline);
}

static int
cell_equal(const vt_cell_st *a, const vt_cell_st *b)
{
    return a->u == b->u && a->mode == b->mode && a->fg == b->fg && a->bg == b->bg;
}

static void
invalidate_cells(void)
{
    int i;

    for (i = 0; i < TERM_ROWS * TERM_COLS; ++i) {
        cells[i].mode = CELL_INVALID;
    }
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
    int style = (term_modes & VT_MODE_HIDE) ? CURSOR_NONE : term_cursor_style;

    draw_cell(ox, oy, &og, CURSOR_NONE);
    cells[oy * TERM_COLS + ox] = og;

    draw_cell(cx, cy, &g, style);
    cells[cy * TERM_COLS + cx] = g;

    if (style != CURSOR_NONE) {
        cells[cy * TERM_COLS + cx].mode = CELL_INVALID;
    }
}

static void
draw_line(vt_cell_st *line, int x1, int y, int x2)
{
    vt_cell_st *shown = &cells[y * TERM_COLS];
    int x;

    for (x = x1; x < x2; ++x) {
        if (!cell_equal(&line[x], &shown[x])) {
            draw_cell(x, y, &line[x], CURSOR_NONE);
            shown[x] = line[x];
        }
    }
}

static void
finish_draw(void)
{
}

static void
scroll(int top, int bot, int n)
{
    int rows = bot - top + 1;
    int dst = (n > 0) ? top : top - n;
    int src = (n > 0) ? top + n : top;

    rows -= (n > 0) ? n : -n;

    vga_move_rows(dst * FONT_HEIGHT, src * FONT_HEIGHT, rows * FONT_HEIGHT);
    memmove(&cells[dst * TERM_COLS], &cells[src * TERM_COLS],
        (size_t)rows * TERM_COLS * sizeof(*cells));
}

static int
set_cursor(int cursor)
{
    /* DECSCUSR: 0-2 block, 3-4 underline, 5-6 bar (drawn as underline) */

    if (cursor < 0 || cursor > 6) {
        return 1;
    }

    term_cursor_style = (cursor <= 2) ? CURSOR_BLOCK : CURSOR_UNDERLINE;

    return 0;
}

static void
set_mode(int set, unsigned int flags)
{
    if (set) {
        term_modes |= flags;
    } else {
        term_modes &= ~flags;
    }

    if (flags & VT_MODE_REVERSE) {
        term_needs_redraw = 1;
    }
}

static int
start_draw(void)
{
    return 1;
}

static void
draw(vt_term_st *vt_term)
{
    if (term_needs_redraw) {
        term_needs_redraw = 0;
        invalidate_cells();
        vt_redraw(vt_term);
    } else {
        vt_draw(vt_term);
    }
}

static void
poll_keyboard(vt_term_st *vt_term)
{
    char seq[KEYBOARD_SEQ_MAX];
    uint16_t key;
    uint8_t flags;
    int n;

    while (!keyboard_requested_quit && keyboard_read_key(&key, &flags)) {
        n = keyboard_key_to_seq(key, flags, term_modes, seq);

        if (n > 0) {
            vt_tty_write(vt_term, seq, n);
        }
    }
}

int
main(int argc, char *argv[])
{
    vt_config_st vt_config;
    vt_term_st *vt_term;
    char buf[512];
    int buf_len = 0;
    int nread, nconsumed;
    int needs_draw = 0;
    size_t since_draw = 0;

    (void)argc;

    signal(SIGINT, SIG_IGN);
    signal(SIGBREAK, SIG_IGN);

    vga_init();

    config_load(argv[0]);

    uart_init();

    cells = util_calloc(TERM_ROWS * TERM_COLS, sizeof(*cells));
    invalidate_cells();

    memset(&vt_config, 0, sizeof(vt_config));
    vt_config.col = TERM_COLS;
    vt_config.row = TERM_ROWS;
    vt_config.abort = util_abort;
    vt_config.debug = util_debug;
    vt_config.wcwidth = rune_width;
    vt_config.tty_write_raw = tty_write_raw;
    vt_config.bell = bell;
    vt_config.draw_cursor = draw_cursor;
    vt_config.draw_line = draw_line;
    vt_config.finish_draw = finish_draw;
    vt_config.set_cursor = set_cursor;
    vt_config.set_mode = set_mode;
    vt_config.start_draw = start_draw;
    vt_config.scroll = scroll;

    vt_term = vt_init(&vt_config);
    draw(vt_term);

    for (;;) {
        nread = uart_read(buf + buf_len, (int)sizeof(buf) - buf_len);
        buf_len += nread;

        if (nread > 0) {
            /* Keep an incomplete UTF-8 sequence for the next read */
            nconsumed = vt_write(vt_term, buf, buf_len);
            memmove(buf, buf + nconsumed, buf_len - nconsumed);
            buf_len -= nconsumed;

            since_draw += nread;
            needs_draw = 1;
        }

        if (needs_draw && (nread == 0 || since_draw >= 2048)) {
            draw(vt_term);
            needs_draw = 0;
            since_draw = 0;
        }

        poll_keyboard(vt_term);

        if (keyboard_requested_quit) {
            break;
        }

        if (!needs_draw) {
            util_idle();
        }
    }

    vga_deinit();

    return 0;
}
