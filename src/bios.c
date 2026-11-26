/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: bios.c - BIOS helpers
 */

#include <stdint.h>

#include "./common.h"

uint16_t
bios_get_ticks(void)
{
    return *(volatile uint16_t far *)MK_FP(0x40, 0x6c);
}
