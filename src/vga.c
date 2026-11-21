/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: vga.c - Driver for VGA planar mode
 */

#include <stdint.h>

#include "./common.h"

enum {
    VGA_SEQ_INDEX = 0x3C4,
    VGA_DAC_INDEX = 0x3C8,
    VGA_DAC_DATA  = 0x3C9,
    VGA_PITCH     = VGA_WIDTH / 8,
};

static void
vga_set_mode(uint8_t mode)
{
    union REGS r;

    r.h.ah = 0x00;
    r.h.al = mode;
    int86(0x10, &r, &r);
}

static void
vga_set_write_planes(uint8_t plane_mask)
{
    outpw(VGA_SEQ_INDEX, (plane_mask << 8) | 0x02);
}

void
vga_init(void)
{
    vga_set_mode(0x12);
}

void
vga_deinit(void)
{
    vga_set_mode(0x03);
}

void
vga_set_color(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    union REGS regs;

    /* Point palette register at given index to DAC register at the same index */
    regs.h.ah = 0x10;
    regs.h.al = 0x00;
    regs.h.bl = index;
    regs.h.bh = index;
    int86(0x10, &regs, &regs);

    outp(VGA_DAC_INDEX, index);
    outp(VGA_DAC_DATA, r >> 2);
    outp(VGA_DAC_DATA, g >> 2);
    outp(VGA_DAC_DATA, b >> 2);
}

void
vga_draw_glyph(int x, int y, int width, const uint8_t far *glyph,
    uint8_t fg, uint8_t bg, int underline)
{
    int pitch = width / 8;
    int glyph_rows = FONT_HEIGHT - underline;
    int plane, row, i;
    uint8_t bits;

    uint16_t ofs0 = (uint16_t)y * VGA_PITCH + x / 8;

    for (plane = 0; plane < 4; ++plane) {
        const uint8_t far *src = glyph;
        uint16_t ofs = ofs0;
        uint8_t fg_mask = ((fg >> plane) & 1) ? 0xFF : 0x00;
        uint8_t bg_mask = ((bg >> plane) & 1) ? 0xFF : 0x00;

        vga_set_write_planes(1 << plane);

        for (row = 0; row < FONT_HEIGHT; ++row) {
            uint8_t far *dst = MK_FP(0xA000, ofs);

            for (i = 0; i < pitch; ++i) {
                bits = (row < glyph_rows) ? src[i] : 0xFF;
                dst[i] = (bits & fg_mask) | (~bits & bg_mask);
            }

            src += pitch;
            ofs += VGA_PITCH;
        }
    }

    vga_set_write_planes(0x0F);
}
