/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: keyboard.c - Driver for BIOS keyboard
 */

#include <stdint.h>

#include "./common.h"

int keyboard_requested_quit;

int
keyboard_pending(void)
{
    volatile uint16_t far *kbd_buf_head = (volatile uint16_t far *)MK_FP(0x40, 0x1a);
    volatile uint16_t far *kbd_buf_tail = (volatile uint16_t far *)MK_FP(0x40, 0x1c);

    return *kbd_buf_head != *kbd_buf_tail;
}

int
keyboard_read_key(uint16_t *key)
{
    if (!keyboard_pending()) {
        return 0;
    }

    *key = _bios_keybrd(_KEYBRD_READ);

    return 1;
}

int
keyboard_key_to_seq(uint16_t key, char *seq)
{
    uint8_t ascii = key & 0xff;

    if (ascii == '$') {
        keyboard_requested_quit = 1;
        return 0;
    }

    if ((ascii < 0x20 || ascii >= 0x7f) && ascii != '\r') {
        return 0;
    }

    seq[0] = (char)ascii;

    return 1;
}
