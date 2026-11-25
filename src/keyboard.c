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
    SC_TAB       = 0x0f,
    SC_ENTER     = 0x1c,
    SC_X         = 0x2d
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
    int alt = (flags & MOD_ALT) != 0;

    if (scan == SC_X && ascii == 0 && alt && shift) {
        keyboard_requested_quit = 1;
        return 0;
    }

    if ((ascii < 0x20 || ascii >= 0x7f) && ascii != '\r') {
        return 0;
    }

    seq[0] = (char)ascii;

    return 1;
}
