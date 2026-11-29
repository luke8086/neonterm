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

#ifdef __DOS__

#include <bios.h>
#include <conio.h>
#include <dos.h>
#include <i86.h>

#define far __far
#define interrupt __interrupt

void cpu_sti_hlt(void);
#pragma aux cpu_sti_hlt = "sti" "hlt" modify exact [];

void cpu_movsb_fwd(void far *, const void far *, uint16_t);
#pragma aux cpu_movsb_fwd = \
    "push ds" \
    "mov ds, dx" \
    "cld" \
    "rep movsb" \
    "pop ds" \
    parm [es di] [dx si] [cx] \
    modify exact [di si cx];

void cpu_movsb_bwd(void far *, const void far *, uint16_t);
#pragma aux cpu_movsb_bwd = \
    "push ds" \
    "mov ds, dx" \
    "std" \
    "rep movsb" \
    "cld" \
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
void cpu_movsb_fwd(void far *, const void far *, uint16_t);
void cpu_movsb_bwd(void far *, const void far *, uint16_t);

#endif

/* bios.c */

uint16_t bios_get_ticks(void);

/* colors.c */

extern uint8_t colors_table[256];
void colors_init(void);
void colors_update_table(const uint8_t[16][3]);
void colors_get(const vt_cell_st *, unsigned int, uint8_t *, uint8_t *);

/* config.c */

typedef struct {
    uint32_t uart_baud_rate;

    uint8_t fg_color;
    uint8_t bg_color;
} config_st;

extern config_st config;

void config_load(const char *);

/* font.c */

enum {
    FONT_WIDTH  = 8,
    FONT_HEIGHT = 14,
};

enum {
    FONT_NORMAL,
    FONT_NORMAL_AUX,
    FONT_BOLD,
    FONT_EMOJI,
};

const uint8_t far *font_find_glyph_in_font(vt_rune_t, int);
const uint8_t far *font_find_glyph(vt_rune_t, int);
void font_init(void);

/* keyboard.c */

#define KEYBOARD_SEQ_MAX 16

extern int keyboard_requested_quit;

int keyboard_pending(void);
int keyboard_read_key(uint16_t *, uint8_t *);
int keyboard_key_to_seq(uint16_t, uint8_t, unsigned int, char *);

/* rune.c */

int rune_width(vt_rune_t);

/* uart.c */

void uart_init(void);
int uart_pending(void);
int uart_read(char *, int);
void uart_write(const char *, size_t);

/* util.c */

void util_abort(const char *, ...);
void *util_calloc(size_t, size_t);
void util_debug(const char *, ...);
void util_idle(void);

/* vga.c */

enum {
    VGA_WIDTH  = 640,
    VGA_HEIGHT = 480,
};

void vga_init(void);
void vga_deinit(void);
void vga_set_color(uint8_t, uint8_t, uint8_t, uint8_t);
void vga_draw_glyph(int, int, int, const uint8_t far *, uint8_t, uint8_t, int);
void vga_move_rows(int, int, int);

#endif /* _COMMON_H_ */
