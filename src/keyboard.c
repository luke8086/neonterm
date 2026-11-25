/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: keyboard.c - Driver for BIOS keyboard
 */

#include <stdint.h>

#include "./common.h"

enum {
    MOD_RSHIFT = 0x01,
    MOD_LSHIFT = 0x02,
    MOD_CTRL   = 0x04,
    MOD_ALT    = 0x08
};

enum {
    SC_ESC       = 0x01,
    SC_2         = 0x03,
    SC_BACKSPACE = 0x0e,
    SC_TAB       = 0x0f,
    SC_ENTER     = 0x1c,
    SC_X         = 0x2d,
    SC_SPACE     = 0x39
};

int keyboard_requested_quit;

int
keyboard_pending(void)
{
    volatile uint16_t far *kbd_buf_head = (volatile uint16_t far *)MK_FP(0x40, 0x1a);
    volatile uint16_t far *kbd_buf_tail = (volatile uint16_t far *)MK_FP(0x40, 0x1c);

    return *kbd_buf_head != *kbd_buf_tail;
}

int
keyboard_read_key(uint16_t *key, uint8_t *flags)
{
    if (!keyboard_pending()) {
        return 0;
    }

    *key = _bios_keybrd(_NKEYBRD_READ);
    *flags = (uint8_t)_bios_keybrd(_NKEYBRD_SHIFTSTATUS);

    return 1;
}

int
keyboard_key_to_seq(uint16_t key, uint8_t flags, char *seq)
{
    uint8_t scan = key >> 8;
    uint8_t ascii = key & 0xff;
    int shift = (flags & (MOD_LSHIFT | MOD_RSHIFT)) != 0;
    int ctrl = (flags & MOD_CTRL) != 0;
    int alt = (flags & MOD_ALT) != 0;
    int n;

    if (scan == SC_X && ascii == 0 && alt && shift) {
        keyboard_requested_quit = 1;
        return 0;
    }

    /* Ctrl+Break leaves an empty keystroke in the buffer */
    if (key == 0) {
        return 0;
    }

    /* Ctrl+2, Ctrl+@ and Ctrl+Space send NUL, like xterm */
    if ((scan == SC_2 && ascii == 0) || (scan == SC_SPACE && ctrl)) {
        ascii = 0;
    } else if ((ascii == 0 || ascii == 0xe0) && scan != 0) {
        /* Keys without an ASCII code, or grey keys reported with 0xE0 */
        return 0;
    }

    if (ascii >= 0x80) {
        return 0;
    }

    /* Backspace sends DEL, Ctrl+Backspace sends BS, like xterm */
    if (scan == SC_BACKSPACE) {
        ascii = (ascii == 0x08) ? 0x7f : 0x08;
    }

    n = 0;

    if (alt) {
        seq[n++] = '\033';
    }

    seq[n++] = (char)ascii;

    return n;
}
