/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: osd.c - On-screen display menu
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "./common.h"

enum {
    OSD_WINDOW_CLOSED,
    OSD_WINDOW_MENU,
    OSD_WINDOW_GRID
};

enum {
    OSD_MENU_ITEM_RECENT,
    OSD_MENU_ITEM_EMOJI,
    OSD_MENU_ITEM_SYMBOLS,
    OSD_MENU_ITEM_EXIT,
    OSD_MENU_ITEM_COUNT
};

enum {
    OSD_LIST_RECENT,
    OSD_LIST_EMOJI,
    OSD_LIST_SYMBOLS
};

enum {
    OSD_MENU_WIDTH = 26,
    OSD_GRID_WIDTH = 53,
    OSD_RECENT_MAX = 32
};

static const char *const osd_menu_labels[OSD_MENU_ITEM_COUNT] = {
    "Enter recent",
    "Enter emoji",
    "Enter symbol",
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

static int osd_grid_list;
static const vt_rune_t *osd_grid_items;
static int osd_grid_count;
static int osd_grid_selected;
static int osd_grid_top;
static int osd_grid_item_width;
static int osd_grid_cols;
static int osd_grid_rows;

static vt_rune_t osd_recent[OSD_RECENT_MAX];
static int osd_recent_count;
static vt_rune_t *osd_emoji;
static int osd_emoji_count;
static vt_rune_t *osd_symbols;
static int osd_symbols_count;

static void osd_grid_open(int);

static int
osd_nav_key(uint16_t key)
{
    uint8_t ascii = key & 0xff;

    return (ascii == 0 || ascii == 0xe0) ? key >> 8 : 0;
}

static void
osd_send(vt_term_st *vt_term, vt_rune_t u)
{
    char seq[4];
    size_t n;

    n = vt_utf8_encode(u, seq);
    vt_tty_write(vt_term, seq, n);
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
        case OSD_MENU_ITEM_RECENT:
            osd_grid_open(OSD_LIST_RECENT);
            break;
        case OSD_MENU_ITEM_EMOJI:
            osd_grid_open(OSD_LIST_EMOJI);
            break;
        case OSD_MENU_ITEM_SYMBOLS:
            osd_grid_open(OSD_LIST_SYMBOLS);
            break;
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
osd_recent_load(void)
{
    FILE *f = fopen(config.recent_path, "rb");
    char buf[OSD_RECENT_MAX * 4];
    size_t len, pos, n;
    vt_rune_t u;

    if (!f) {
        return;
    }

    len = fread(buf, 1, sizeof(buf), f);
    fclose(f);

    for (pos = 0; pos < len && osd_recent_count < OSD_RECENT_MAX; pos += n) {
        if ((n = vt_utf8_decode(buf + pos, &u, len - pos)) == 0) {
            break;
        }

        if (u >= 0x20) {
            osd_recent[osd_recent_count++] = u;
        }
    }
}

static void
osd_recent_save(void)
{
    FILE *f = fopen(config.recent_path, "wb");
    char seq[4];
    int i;

    if (!f) {
        util_debug("osd: Cannot write %s\n", config.recent_path);
        return;
    }

    for (i = 0; i < osd_recent_count; ++i) {
        fwrite(seq, 1, vt_utf8_encode(osd_recent[i], seq), f);
    }

    fclose(f);
}

static void
osd_recent_add(vt_rune_t u)
{
    int i;

    for (i = 0; i < osd_recent_count && osd_recent[i] != u; ++i) {
        /* skip */
    }

    if (i == osd_recent_count) {
        if (osd_recent_count < OSD_RECENT_MAX) {
            ++osd_recent_count;
        } else {
            i = osd_recent_count - 1;
        }
    }

    memmove(&osd_recent[1], &osd_recent[0], i * sizeof(*osd_recent));
    osd_recent[0] = u;

    osd_recent_save();
}

static int
osd_grid_rune_width(vt_rune_t u)
{
    if (osd_grid_list == OSD_LIST_EMOJI) {
        return 2;
    }

    if (osd_grid_list == OSD_LIST_SYMBOLS) {
        return 1;
    }

    return rune_width(u);
}

static void
osd_grid_compose(void)
{
    static const char *const titles[] = {
        "NeonTerm > Enter recent",
        "NeonTerm > Enter emoji",
        "NeonTerm > Enter symbol"
    };

    int r, c, i, w, x;
    uint16_t mode;

    osd_draw_frame(titles[osd_grid_list]);

    if (osd_grid_count == 0) {
        osd_puts(3, 2, "Nothing here yet", 0);
        return;
    }

    for (r = 0; r < osd_grid_rows; ++r) {
        for (c = 0; c < osd_grid_cols; ++c) {
            i = (osd_grid_top + r) * osd_grid_cols + c;

            if (i >= osd_grid_count) {
                return;
            }

            x = 3 + c * osd_grid_item_width;
            w = osd_grid_rune_width(osd_grid_items[i]);
            mode = (i == osd_grid_selected) ? VT_ATTR_REVERSE : 0;
            osd_fill(x, r + 2, osd_grid_item_width - 1, 1, ' ', mode);
            osd_putc(x, r + 2, osd_grid_items[i], w, mode);
        }
    }
}

static void
osd_grid_handle_key(vt_term_st *vt_term, uint16_t key)
{
    uint8_t ascii = key & 0xff;
    int nav = osd_nav_key(key);
    int last = osd_grid_count - 1;
    int page = osd_grid_cols * osd_grid_rows;
    int sel = osd_grid_selected;
    int row;

    if (ascii == '\033') {
        osd_menu_open();
        return;
    }

    if (osd_grid_count == 0) {
        return;
    }

    if (ascii == '\r' || ascii == ' ') {
        osd_send(vt_term, osd_grid_items[sel]);
        osd_recent_add(osd_grid_items[sel]);
        osd_close();
        return;
    }

    switch (nav) {
    case SC_LEFT: --sel; break;
    case SC_RIGHT: ++sel; break;
    case SC_UP: sel = (sel >= osd_grid_cols) ? sel - osd_grid_cols : sel; break;
    case SC_DOWN: sel += osd_grid_cols; break;
    case SC_PGUP: sel -= page; break;
    case SC_PGDN: sel += page; break;
    case SC_HOME: sel = 0; break;
    case SC_END: sel = last; break;
    }

    sel = MAX(0, MIN(sel, last));

    osd_grid_selected = sel;
    row = sel / osd_grid_cols;

    if (row < osd_grid_top) {
        osd_grid_top = row;
    } else if (row >= osd_grid_top + osd_grid_rows) {
        osd_grid_top = row - osd_grid_rows + 1;
    }
}

static void
osd_grid_open(int list)
{
    int rows;

    osd_grid_list = list;
    osd_grid_selected = 0;
    osd_grid_top = 0;

    if (list == OSD_LIST_RECENT) {
        osd_grid_items = osd_recent;
        osd_grid_count = osd_recent_count;
    } else if (list == OSD_LIST_EMOJI) {
        osd_grid_items = osd_emoji;
        osd_grid_count = osd_emoji_count;
    } else {
        osd_grid_items = osd_symbols;
        osd_grid_count = osd_symbols_count;
    }

    osd_grid_item_width = (list == OSD_LIST_SYMBOLS) ? 2 : 3;
    osd_grid_cols = (OSD_GRID_WIDTH - 5) / osd_grid_item_width;

    rows = (osd_grid_count + osd_grid_cols - 1) / osd_grid_cols;

    if (rows < 1) {
        rows = 1;
    }

    if (rows > osd_rows * 2 / 3 - 4) {
        rows = osd_rows * 2 / 3 - 4;
    }

    osd_grid_rows = rows;
    osd_set_window(OSD_WINDOW_GRID, OSD_GRID_WIDTH, rows + 4);
}

static void
osd_compose(void)
{
    if (osd_window == OSD_WINDOW_MENU) {
        osd_menu_compose();
    } else if (osd_window == OSD_WINDOW_GRID) {
        osd_grid_compose();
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
    if (osd_window == OSD_WINDOW_MENU) {
        osd_menu_handle_key(key);
    } else if (osd_window == OSD_WINDOW_GRID) {
        osd_grid_handle_key(vt_term, key);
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

static void
osd_init_emoji(void)
{
    const uint32_t far *codes;
    int count = font_get_codes(FONT_EMOJI, &codes);
    int i;

    osd_emoji = util_calloc(count, sizeof(*osd_emoji));

    for (i = 0; i < count; ++i) {
        if (rune_width(codes[i]) == 2) {
            osd_emoji[osd_emoji_count++] = codes[i];
        }
    }
}

static void
osd_init_symbols(void)
{
    const uint32_t far *codes[FONT_NORMAL_5 + 1];
    int counts[FONT_NORMAL_5 + 1];
    int pos[FONT_NORMAL_5 + 1];
    int total = 0;
    int f, best;
    vt_rune_t u;

    for (f = FONT_NORMAL_0; f <= FONT_NORMAL_5; ++f) {
        counts[f] = font_get_codes(f, &codes[f]);
        pos[f] = 0;
        total += counts[f];
    }

    osd_symbols = util_calloc(total, sizeof(*osd_symbols));

    for (;;) {
        best = -1;

        for (f = FONT_NORMAL_0; f <= FONT_NORMAL_5; ++f) {
            if (pos[f] < counts[f]
                    && (best < 0 || codes[f][pos[f]] < codes[best][pos[best]])) {
                best = f;
            }
        }

        if (best < 0) {
            break;
        }

        u = codes[best][pos[best]++];

        if (u < 0x20 || (u >= 0x7f && u < 0xa0) || rune_width(u) != 1) {
            continue;
        }

        if (osd_symbols_count > 0 && osd_symbols[osd_symbols_count - 1] == u) {
            continue;
        }

        osd_symbols[osd_symbols_count++] = u;
    }
}

void
osd_init(int cols, int rows)
{
    osd_cols = cols;
    osd_rows = rows;
    osd_cells = util_calloc(rows * cols, sizeof(*osd_cells));

    osd_init_emoji();
    osd_init_symbols();
    osd_recent_load();
}
