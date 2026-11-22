/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: keyboard.c - Driver for BIOS keyboard
 */

#include <stdint.h>

#include "./common.h"

int
keyboard_pending(void)
{
    volatile uint16_t far *kbd_buf_head = (volatile uint16_t far *)MK_FP(0x40, 0x1a);
    volatile uint16_t far *kbd_buf_tail = (volatile uint16_t far *)MK_FP(0x40, 0x1c);

    return *kbd_buf_head != *kbd_buf_tail;
}

int
keyboard_read(void)
{
    union REGS r;

    if (!keyboard_pending()) {
        return -1;
    }

    r.h.ah = 0x00;
    int86(0x16, &r, &r);

    return r.h.al;
}
