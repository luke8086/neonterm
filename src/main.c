/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: main.c - Main code of NeonTerm
 */

#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "./common.h"

enum {
    CURSOR_NONE,
    CURSOR_BLOCK,
    CURSOR_UNDERLINE,
};

enum {
    CELL_INVALID = 0xFFFF,
};

static int term_cols;
static int term_rows;
static vt_cell_st *term_cells;
static unsigned int term_modes;
static int term_needs_redraw;
static int term_cursor_style = CURSOR_BLOCK;

static void
draw_cell(int x, int y, const vt_cell_st *cell, int cursor_style)
{
    int px = x * FONT_WIDTH;
    int py = y * FONT_HEIGHT;
    int underline = 0;
    int bold;
    const uint8_t far *glyph;
    uint8_t fg, bg, tmp;
    vt_rune_t u;

    if (cell->mode & VT_ATTR_WDUMMY) {
        return;
    }

    colors_get(cell, term_modes, &fg, &bg);

    if (cell->mode & VT_ATTR_UNDERLINE) {
        underline = 1;
    }

    if (cursor_style == CURSOR_BLOCK) {
        tmp = fg;
        fg = bg;
        bg = tmp;
    } else if (cursor_style == CURSOR_UNDERLINE) {
        underline = 2;
    }

    if (cell->mode & VT_ATTR_WIDE) {
        glyph = font_find_glyph_in_font(cell->u, FONT_EMOJI);

        if (glyph) {
            vga_draw_glyph(px, py, 2 * FONT_WIDTH, glyph, fg, bg, underline);
            return;
        }

        /* Draw unknown wide chars as a replacement char and a space */
        vga_draw_glyph(px + FONT_WIDTH, py, FONT_WIDTH,
            font_find_glyph(' ', 0), fg, bg, underline);
    }

    bold = !!(cell->mode & VT_ATTR_BOLD);
    u = cell->u == 0 ? ' ' : cell->u;
    glyph = font_find_glyph(u, bold);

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

    for (i = 0; i < term_rows * term_cols; ++i) {
        term_cells[i].mode = CELL_INVALID;
    }
}

static void
on_tty_write_raw(const char *s, size_t n)
{
    uart_write(s, n);
}

static void
on_bell(void)
{
}

static void
on_draw_cursor(int cx, int cy, vt_cell_st g, int ox, int oy, vt_cell_st og)
{
    int style = (term_modes & VT_MODE_HIDE) ? CURSOR_NONE : term_cursor_style;

    draw_cell(ox, oy, &og, CURSOR_NONE);
    term_cells[oy * term_cols + ox] = og;

    draw_cell(cx, cy, &g, style);
    term_cells[cy * term_cols + cx] = g;

    if (style != CURSOR_NONE) {
        term_cells[cy * term_cols + cx].mode = CELL_INVALID;
    }
}

static void
on_draw_line(vt_cell_st *line, int x1, int y, int x2)
{
    vt_cell_st *shown = &term_cells[y * term_cols];
    int x;

    for (x = x1; x < x2; ++x) {
        if (!cell_equal(&line[x], &shown[x])) {
            draw_cell(x, y, &line[x], CURSOR_NONE);
            shown[x] = line[x];
        }
    }
}

static void
on_finish_draw(void)
{
}

static void
on_scroll(int top, int bot, int n)
{
    int rows = bot - top + 1;
    int dst = (n > 0) ? top : top - n;
    int src = (n > 0) ? top + n : top;

    rows -= (n > 0) ? n : -n;

    vga_move_rows(dst * FONT_HEIGHT, src * FONT_HEIGHT, rows * FONT_HEIGHT);
    memmove(&term_cells[dst * term_cols], &term_cells[src * term_cols],
        (size_t)rows * term_cols * sizeof(*term_cells));
}

static int
on_set_cursor(int cursor)
{
    /* DECSCUSR: 0-2 block, 3-4 underline, 5-6 bar (drawn as underline) */

    if (cursor < 0 || cursor > 6) {
        return 1;
    }

    term_cursor_style = (cursor <= 2) ? CURSOR_BLOCK : CURSOR_UNDERLINE;

    return 0;
}

static void
on_set_mode(int set, unsigned int flags)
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
on_start_draw(void)
{
    return 1;
}

static void
term_printf(vt_term_st *vt_term, const char *fmt, ...)
{
    char buf[512];
    int len;
    va_list va;

    va_start(va, fmt);
    len = vsnprintf(buf, sizeof(buf), fmt, va);
    va_end(va);

    if (len < 0) {
        return;
    }

    if (len >= (int)sizeof(buf)) {
        len = (int)sizeof(buf) - 1;
    }

    vt_write(vt_term, buf, len);
}

static void
term_print_welcome(vt_term_st *vt_term)
{
    term_printf(vt_term,
        "Welcome to NeonTerm!\r\n"
        "\r\n"
        "After connecting to the host, remember to:\r\n"
        "- Set: TERM=xterm-256color\r\n"
        "- Run: stty rows %d cols %d\r\n"
        "\r\n", term_rows, term_cols);

    if (config.exit_shortcut) {
        term_printf(vt_term, "To exit, press: %s\r\n\r\n", config.exit_shortcut);
    }

    term_printf(vt_term, "%s",
        "In case of any issues, check the Q/A on luke8086.dev/neonterm\r\n"
        "\r\n");

    if (!uart_has_fifo) {
        term_printf(vt_term, "%s",
            "Warning: FIFO unavailable in your serial port, see Q/A\r\n"
            "\r\n");
    }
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
draw_osd(vt_term_st *vt_term)
{
    osd_rect_st r;
    const vt_cell_st *cell = osd_get_cells(&r);
    int x, y;

    if (osd_needs_draw == OSD_DRAW_SCREEN) {
        term_needs_redraw = 1;
        draw(vt_term);
    }

    osd_needs_draw = OSD_DRAW_NONE;

    if (!osd_is_open()) {
        return;
    }

    for (y = 0; y < r.h; ++y) {
        for (x = 0; x < r.w; ++x) {
            draw_cell(r.x + x, r.y + y, cell++, CURSOR_NONE);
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
    uint16_t drawn_at = 0;
    uint16_t now;

    (void)argc;

    signal(SIGINT, SIG_IGN);
    signal(SIGBREAK, SIG_IGN);

    config_load(argv[0]);

    vga_init();
    font_init();
    colors_init();
    kbd_init();
    uart_init();

    term_cols = vga_width / FONT_WIDTH;
    term_rows = vga_height / FONT_HEIGHT;

    term_cells = util_calloc(term_rows * term_cols, sizeof(*term_cells));
    invalidate_cells();

    osd_init(term_cols, term_rows);

    memset(&vt_config, 0, sizeof(vt_config));
    vt_config.col = term_cols;
    vt_config.row = term_rows;
    vt_config.abort = util_abort;
    vt_config.debug = util_debug;
    vt_config.wcwidth = rune_width;
    vt_config.tty_write_raw = on_tty_write_raw;
    vt_config.bell = on_bell;
    vt_config.draw_cursor = on_draw_cursor;
    vt_config.draw_line = on_draw_line;
    vt_config.finish_draw = on_finish_draw;
    vt_config.nearest_color = colors_nearest;
    vt_config.set_cursor = on_set_cursor;
    vt_config.set_mode = on_set_mode;
    vt_config.start_draw = on_start_draw;
    vt_config.scroll = on_scroll;

    vt_term = vt_init(&vt_config);

    if (config.show_welcome) {
        term_print_welcome(vt_term);
    }

    draw(vt_term);

    for (;;) {
        nread = uart_read(buf + buf_len, (int)sizeof(buf) - buf_len);
        buf_len += nread;

        if (nread > 0) {
            /* Keep an incomplete UTF-8 sequence for the next read */
            nconsumed = vt_write(vt_term, buf, buf_len);
            memmove(buf, buf + nconsumed, buf_len - nconsumed);
            buf_len -= nconsumed;

            needs_draw = 1;
        }

        now = bios_get_ticks();

        if (needs_draw && !osd_is_open()
                && (nread == 0 || (uint16_t)(now - drawn_at) >= 4)) {
            draw(vt_term);
            needs_draw = 0;
            drawn_at = bios_get_ticks();
        }

        kbd_process(vt_term, term_modes);

        if (kbd_requested_quit || osd_requested_quit) {
            break;
        }

        if (osd_needs_draw) {
            draw_osd(vt_term);
        }

        if (!needs_draw || osd_is_open()) {
            util_idle();
        }
    }

    vga_deinit();

    return 0;
}
