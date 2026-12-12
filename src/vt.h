/*
 * Copyright (c) 2026 luke8086
 * Copyright (c) the st authors
 * Distributed under the terms of MIT License
 *
 * File: vt.h - Interface to terminal emulator
 *
 * Derived from st (https://st.suckless.org), see licenses/NEONTERM.TXT
 */

#ifndef _VT_H_
#define _VT_H_

#include <stdint.h>
#include <sys/types.h>

enum {
    VT_ATTR_NULL       = 0,
    VT_ATTR_BOLD       = 1 << 0,
    VT_ATTR_FAINT      = 1 << 1,
    VT_ATTR_ITALIC     = 1 << 2,
    VT_ATTR_UNDERLINE  = 1 << 3,
    VT_ATTR_REVERSE    = 1 << 5,
    VT_ATTR_INVISIBLE  = 1 << 6,
    VT_ATTR_STRUCK     = 1 << 7,
    VT_ATTR_WRAP       = 1 << 8,
    VT_ATTR_WIDE       = 1 << 9,
    VT_ATTR_WDUMMY     = 1 << 10,
    VT_ATTR_BOLD_FAINT = VT_ATTR_BOLD | VT_ATTR_FAINT
};

enum {
    VT_MODE_VISIBLE     = 1 << 0,
    VT_MODE_APPKEYPAD   = 1 << 2,
    VT_MODE_REVERSE     = 1 << 5,
    VT_MODE_KBDLOCK     = 1 << 6,
    VT_MODE_HIDE        = 1 << 7,
    VT_MODE_APPCURSOR   = 1 << 8,
    VT_MODE_NUMLOCK     = 1 << 9
};

typedef uint_least32_t vt_rune_t;

typedef struct {
    vt_rune_t u;      /* character code */
    uint16_t mode;    /* attribute flags */
    uint16_t fg;      /* foreground  */
    uint16_t bg;      /* background  */
} vt_cell_st;

typedef struct {
    int col;
    int row;

    void (*abort)(const char *, ...); /* Must not return */
    void (*debug)(const char *, ...);
    int (*wcwidth)(vt_rune_t);

    void (*tty_write_raw)(const char *, size_t);
    void (*bell)(void);
    void (*draw_cursor)(int, int, vt_cell_st, int, int, vt_cell_st);
    void (*draw_line)(vt_cell_st *, int, int, int);
    void (*finish_draw)(void);
    int (*nearest_color)(const uint8_t *);
    int (*set_cursor)(int);
    void (*set_mode)(int, unsigned int);
    int (*start_draw)(void);
    void (*scroll)(int, int, int);
} vt_config_st;

typedef struct vt_term_st vt_term_st;

vt_term_st *vt_init(const vt_config_st *);
int vt_write(vt_term_st *, const char *, int);
void vt_tty_write(vt_term_st *, const char *, size_t);
void vt_draw(vt_term_st *);
void vt_redraw(vt_term_st *);
size_t vt_utf8_encode(vt_rune_t, char *);
size_t vt_utf8_decode(const char *, vt_rune_t *, size_t);

#endif /* _VT_H_ */
