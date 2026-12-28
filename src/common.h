/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: common.h - Declarations shared across NeonTerm
 */

#ifndef _COMMON_H_
#define _COMMON_H_

#include "./vt.h"

#define COUNT_OF(a) (sizeof(a) / sizeof(a)[0])
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

#ifdef __DOS__

#include <bios.h>
#include <conio.h>
#include <dos.h>
#include <i86.h>

#define far __far
#define interrupt __interrupt

void cpu_sti_hlt(void);
#pragma aux cpu_sti_hlt = "sti" "hlt" modify exact [];

void cpu_movsb(void far *, const void far *, uint16_t);
#pragma aux cpu_movsb = \
    "push ds" \
    "mov ds, dx" \
    "rep movsb" \
    "pop ds" \
    parm [es di] [dx si] [cx] \
    modify exact [di si cx];

#else

#define far
#define interrupt
#define _MAX_DRIVE 3
#define _MAX_DIR 130
#define _MAX_PATH 144
#define SIGBREAK 21
#define _NKEYBRD_READ 0x10
#define _NKEYBRD_SHIFTSTATUS 0x12

#define MK_FP(seg, ofs) ((void far *)(uintptr_t)(((uint32_t)(seg) << 16) | (uint16_t)(ofs)))

struct WORDREGS {
    uint16_t ax, bx, cx, dx, si, di, cflag;
};

struct BYTEREGS {
    uint8_t al, ah, bl, bh, cl, ch, dl, dh;
};

union REGS {
    struct WORDREGS w;
    struct WORDREGS x;
    struct BYTEREGS h;
};

typedef void (interrupt far *nt_isr_t)(void);

int int86(int, union REGS *, union REGS *);
unsigned short _bios_keybrd(unsigned);
unsigned int inp(unsigned int);
unsigned int outp(unsigned int, unsigned int);
void _disable(void);
void _enable(void);
unsigned int outpw(unsigned int, unsigned int);
nt_isr_t _dos_getvect(unsigned int);
void _dos_setvect(unsigned int, nt_isr_t);
int stricmp(const char *, const char *);
int strnicmp(const char *, const char *, size_t);
void _splitpath(const char *, char *, char *, char *, char *);
void _makepath(char *, const char *, const char *, const char *, const char *);
void cpu_sti_hlt(void);
void cpu_movsb(void far *, const void far *, uint16_t);

#endif

/* bios.c */

uint16_t bios_get_ticks(void);

/* colors.c */

extern uint8_t colors_table[256];
void colors_init(void);
void colors_get(const vt_cell_st *, unsigned int, uint8_t *, uint8_t *);
int colors_nearest(const uint8_t *);

/* config.c */

typedef struct {
    int show_welcome;
    int debug_log;

    uint8_t serial_port;
    uint32_t serial_speed;

    uint8_t fg_color;
    uint8_t bg_color;
    uint8_t osd_fg_color;
    uint8_t osd_bg_color;
    uint8_t (*colors)[3];
    const char *log_path;
    const char *exit_shortcut;
} config_st;

extern config_st config;

void config_load(const char *);

/* font.c */

enum {
    FONT_WIDTH  = 8,
    FONT_HEIGHT = 14,
};

enum {
    FONT_NORMAL_0,
    FONT_NORMAL_1,
    FONT_NORMAL_2,
    FONT_NORMAL_3,
    FONT_NORMAL_4,
    FONT_NORMAL_5,
    FONT_BOLD,
    FONT_EMOJI,
};

const uint8_t far *font_find_glyph_in_font(vt_rune_t, int);
const uint8_t far *font_find_glyph(vt_rune_t, int);
int font_get_codes(int, const uint32_t far **);
int font_has_glyph(vt_rune_t);
void font_init(void);

/* kbd.c */

enum {
    SC_ESC       = 0x01,
    SC_2         = 0x03,
    SC_BACKSPACE = 0x0e,
    SC_TAB       = 0x0f,
    SC_ENTER     = 0x1c,
    SC_KP_STAR   = 0x37,
    SC_SPACE     = 0x39,
    SC_HOME      = 0x47,
    SC_UP        = 0x48,
    SC_PGUP      = 0x49,
    SC_KP_MINUS  = 0x4a,
    SC_LEFT      = 0x4b,
    SC_RIGHT     = 0x4d,
    SC_KP_PLUS   = 0x4e,
    SC_END       = 0x4f,
    SC_DOWN      = 0x50,
    SC_PGDN      = 0x51,
    SC_E0        = 0xe0  /* Extended key, identified by ASCII code */
};

extern int kbd_requested_quit;

void kbd_init(void);
int kbd_parse_shortcut(const char *, const char *);
int kbd_pending(void);
void kbd_process(vt_term_st *, unsigned int);

/* osd.c */

typedef struct {
    int x;
    int y;
    int w;
    int h;
} osd_rect_st;

enum {
    OSD_DRAW_NONE,
    OSD_DRAW_WINDOW,
    OSD_DRAW_SCREEN
};

extern int osd_needs_draw;
extern int osd_requested_quit;

const vt_cell_st *osd_get_cells(osd_rect_st *);
void osd_handle_key(vt_term_st *, uint16_t);
void osd_open(void);
int osd_is_open(void);
void osd_init(int, int);

/* rune.c */

int rune_width(vt_rune_t);

/* uart.c */

extern uint8_t uart_has_fifo;

void uart_init(void);
int uart_pending(void);
int uart_read(char *, int);
void uart_write(const char *, size_t);

/* util.c */

void util_abort(const char *, ...);
void *util_calloc(size_t, size_t);
char *util_strdup(const char *);
void util_debug(const char *, ...);
void util_idle(void);
int util_xdigit_to_int(int);

/* vga.c */

extern int vga_width;
extern int vga_height;

void vga_init(void);
void vga_deinit(void);
void vga_set_color(uint8_t, uint8_t, uint8_t, uint8_t);
void vga_draw_glyph(int, int, int, const uint8_t far *, uint8_t, uint8_t, int);
void vga_move_rows(int, int, int);

#endif /* _COMMON_H_ */
