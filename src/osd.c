/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: osd.c - On-screen display menu
 */

#include <stdint.h>
#include <string.h>

#include "./common.h"

enum {
    OSD_WINDOW_CLOSED,
    OSD_WINDOW_MENU
};

enum {
    OSD_MENU_ITEM_EXIT,
    OSD_MENU_ITEM_COUNT
};

enum {
    OSD_MENU_WIDTH = 26
};

static const char *const osd_menu_labels[OSD_MENU_ITEM_COUNT] = {
    "Exit to DOS"
};

int osd_needs_draw;
int osd_requested_quit;

static int osd_cols;
static int osd_rows;
static vt_cell_st *osd_cells;

static int osd_window = OSD_WINDOW_CLOSED;
static osd_rect_st osd_rect;
static int osd_menu_selected;

static int
osd_nav_key(uint16_t key)
{
    uint8_t ascii = key & 0xff;

    return (ascii == 0 || ascii == 0xe0) ? key >> 8 : 0;
}

static void
osd_set_window(int window, int w, int h)
{
    osd_needs_draw = OSD_DRAW_SCREEN;
    osd_window = window;
    osd_rect.w = w;
    osd_rect.h = h;
    osd_rect.x = (osd_cols - w) / 2;
    osd_rect.y = (osd_rows - h) / 2;
}

static void
osd_close(void)
{
    osd_needs_draw = OSD_DRAW_SCREEN;
    osd_window = OSD_WINDOW_CLOSED;
    osd_menu_selected = 0;
}

static int
osd_putc(int x, int y, vt_rune_t u, int width, uint16_t mode)
{
    vt_cell_st *cell = &osd_cells[y * osd_rect.w + x];

    cell->u = u;
    cell->mode = mode;
    cell->fg = config.osd_fg_color;
    cell->bg = config.osd_bg_color;

    if (width != 2) {
        return 1;
    }

    cell->mode |= VT_ATTR_WIDE;
    cell[1] = *cell;
    cell[1].u = 0;
    cell[1].mode = mode | VT_ATTR_WDUMMY;

    return 2;
}

static int
osd_puts(int x, int y, const char *s, uint16_t mode)
{
    while (*s) {
        x += osd_putc(x, y, (uint8_t)*s++, 1, mode);
    }

    return x;
}

static void
osd_fill(int x, int y, int w, int h, vt_rune_t u, uint16_t mode)
{
    int i, j;

    for (j = y; j < y + h; ++j) {
        for (i = x; i < x + w; ++i) {
            osd_putc(i, j, u, 1, mode);
        }
    }
}

static void
osd_draw_frame(const char *title)
{
    int w = osd_rect.w;
    int h = osd_rect.h;
    uint16_t m = 0;
    int x;

    osd_fill(0, 0, w, h, ' ', m);
    osd_fill(1, 0, w - 2, 1, 0x2500, m);
    osd_fill(1, h - 1, w - 2, 1, 0x2500, m);
    osd_fill(0, 1, 1, h - 2, 0x2502, m);
    osd_fill(w - 1, 1, 1, h - 2, 0x2502, m);
    osd_putc(0, 0, 0x250c, 1, m);
    osd_putc(w - 1, 0, 0x2510, 1, m);
    osd_putc(0, h - 1, 0x2514, 1, m);
    osd_putc(w - 1, h - 1, 0x2518, 1, m);

    x = (w - (int)strlen(title)) / 2 - 1;
    osd_putc(x, 0, ' ', 1, m);
    x = osd_puts(x + 1, 0, title, m);
    osd_putc(x, 0, ' ', 1, m);
}

static void
osd_menu_compose(void)
{
    uint16_t mode;
    int i;

    osd_draw_frame("NeonTerm");

    for (i = 0; i < OSD_MENU_ITEM_COUNT; ++i) {
        mode = (i == osd_menu_selected) ? VT_ATTR_REVERSE : 0;
        osd_fill(2, i + 2, osd_rect.w - 4, 1, ' ', mode);
        osd_puts(3, i + 2, osd_menu_labels[i], mode);
    }
}

static void
osd_menu_handle_key(uint16_t key)
{
    uint8_t ascii = key & 0xff;
    int nav = osd_nav_key(key);

    if (nav == SC_UP && osd_menu_selected > 0) {
        --osd_menu_selected;
    } else if (nav == SC_DOWN && osd_menu_selected < OSD_MENU_ITEM_COUNT - 1) {
        ++osd_menu_selected;
    } else if (nav == SC_HOME) {
        osd_menu_selected = 0;
    } else if (nav == SC_END) {
        osd_menu_selected = OSD_MENU_ITEM_COUNT - 1;
    } else if (ascii == '\033') {
        osd_close();
    } else if (ascii == '\r' || ascii == ' ') {
        switch (osd_menu_selected) {
        case OSD_MENU_ITEM_EXIT:
            osd_requested_quit = 1;
            osd_close();
            break;
        }
    }
}

static void
osd_menu_open(void)
{
    osd_set_window(OSD_WINDOW_MENU, OSD_MENU_WIDTH, OSD_MENU_ITEM_COUNT + 4);
}

static void
osd_compose(void)
{
    if (osd_window == OSD_WINDOW_MENU) {
        osd_menu_compose();
    }
}

const vt_cell_st *
osd_get_cells(osd_rect_st *rect)
{
    *rect = osd_rect;

    return osd_cells;
}

void
osd_handle_key(vt_term_st *vt_term, uint16_t key)
{
    (void)vt_term;

    if (osd_window == OSD_WINDOW_MENU) {
        osd_menu_handle_key(key);
    }

    osd_needs_draw = MAX(osd_needs_draw, OSD_DRAW_WINDOW);
    osd_compose();
}

void
osd_open(void)
{
    osd_menu_open();
    osd_compose();
}

int
osd_is_open(void)
{
    return osd_window != OSD_WINDOW_CLOSED;
}

void
osd_init(int cols, int rows)
{
    osd_cols = cols;
    osd_rows = rows;
    osd_cells = util_calloc(rows * cols, sizeof(*osd_cells));
}
