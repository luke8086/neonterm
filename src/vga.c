/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: vga.c - Driver for VGA planar mode
 */

#include <stdint.h>

#include "./common.h"

enum {
    VGA_SEQ_INDEX  = 0x3C4,
    VGA_GC_INDEX   = 0x3CE,
    VGA_DAC_INDEX  = 0x3C8,
    VGA_DAC_DATA   = 0x3C9
};

enum {
    VGA_SEQ_MAP_MASK    = 0x02,
    VGA_GC_SET_RESET    = 0x00,
    VGA_GC_MODE         = 0x05
};

enum {
    VGA_PITCH = VGA_WIDTH / 8
};

/* Unused VGA memory */
#define VGA_UNUSED_OFS ((uint16_t)VGA_PITCH * VGA_HEIGHT)

/* Bytes filled with bg colors for loading latches to draw glyphs */
#define VGA_BG_COLORS_OFS VGA_UNUSED_OFS

/* Dummy var to prevent Watcom from optimizing away memory reads */
static volatile uint8_t vga_latch_sink;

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
    outpw(VGA_SEQ_INDEX, (plane_mask << 8) | VGA_SEQ_MAP_MASK);
}

static void
vga_set_write_mode(uint8_t mode)
{
    outpw(VGA_GC_INDEX, (mode << 8) | VGA_GC_MODE);
}

static void
vga_set_sr(uint8_t color)
{
    outpw(VGA_GC_INDEX, (color << 8) | VGA_GC_SET_RESET);
}

static void
vga_init_bg_colors(void)
{
    uint8_t far *dst = MK_FP(0xA000, VGA_BG_COLORS_OFS);
    int plane, color;

    for (plane = 0; plane < 4; ++plane) {
        vga_set_write_planes(1 << plane);

        for (color = 0; color < 16; ++color) {
            dst[color] = ((color >> plane) & 1) ? 0xFF : 0x00;
        }
    }

    vga_set_write_planes(0x0F);
}

void
vga_init(void)
{
    vga_set_mode(0x12);
    vga_init_bg_colors();
    vga_set_write_mode(0x03);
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
    const uint8_t far *bg_byte = MK_FP(0xA000, VGA_BG_COLORS_OFS + bg);
    uint8_t far *dst = MK_FP(0xA000, (uint16_t)y * VGA_PITCH + x / 8);
    int glyph_rows = FONT_HEIGHT - underline;
    int row;

    vga_latch_sink = *bg_byte;
    vga_set_sr(fg);

    if (width == 8) {
        for (row = 0; row < glyph_rows; ++row) {
            *dst = *glyph++;
            dst += VGA_PITCH;
        }

        for (; row < FONT_HEIGHT; ++row) {
            *dst = 0xFF;
            dst += VGA_PITCH;
        }
    } else {
        for (row = 0; row < glyph_rows; ++row) {
            dst[0] = *glyph++;
            dst[1] = *glyph++;
            dst += VGA_PITCH;
        }

        for (; row < FONT_HEIGHT; ++row) {
            dst[0] = 0xFF;
            dst[1] = 0xFF;
            dst += VGA_PITCH;
        }
    }
}

void
vga_move_rows(int dst_y, int src_y, int rows)
{
    uint16_t dst_ofs = (uint16_t)dst_y * VGA_PITCH;
    uint16_t src_ofs = (uint16_t)src_y * VGA_PITCH;
    uint16_t len = (uint16_t)rows * VGA_PITCH;
    uint8_t far *dst = MK_FP(0xA000, dst_ofs);
    const uint8_t far *src = MK_FP(0xA000, src_ofs);
    uint16_t chunk;

    if (len == 0 || dst_ofs == src_ofs) {
        return;
    }

    vga_set_write_mode(0x01);

    if (dst_ofs < src_ofs) {
        cpu_movsb(dst, src, len);
    } else {
        while (len > 0) {
            chunk = (len < dst_ofs - src_ofs) ? len : dst_ofs - src_ofs;
            len -= chunk;
            cpu_movsb(dst + len, src + len, chunk);
        }
    }

    vga_set_write_mode(0x03);
}
