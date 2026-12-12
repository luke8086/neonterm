/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: uart.c - Driver for UART 8250
 */

#include <stdint.h>
#include <stdlib.h>

#include "./common.h"

enum {
    UART_RBR  = 0, /* Receiver Buffer Register (read, DLAB=0) */
    UART_THR  = 0, /* Transmitter Holding Register (write, DLAB=0) */
    UART_DLL  = 0, /* Divisor Latch LSB (DLAB=1) */
    UART_IER  = 1, /* Interrupt Enable (DLAB=0) */
    UART_DLM  = 1, /* Divisor Latch MSB (DLAB=1) */
    UART_IIR  = 2, /* Interrupt Identification (read) */
    UART_FCR  = 2, /* FIFO Control (write) */
    UART_LCR  = 3, /* Line Control */
    UART_MCR  = 4, /* Modem Control */
    UART_LSR  = 5, /* Line Status */
    UART_MSR  = 6, /* Modem Status */
    UART_SR   = 7, /* Scratch Register */
};

enum {
    PIC1_CMD    = 0x20,
    PIC1_DATA   = 0x21,
    PIC1_OFFSET = 0x08, /* Interrupt vector of IRQ 0 */
    PIC_EOI     = 0x20,
};

enum {
    UART_BUF_SIZE = 4096,
    UART_BUF_HIGH = UART_BUF_SIZE * 3 / 4,
    UART_BUF_LOW  = UART_BUF_SIZE * 1 / 4,
};

static const struct {
    uint16_t base;
    uint8_t irq;
} uart_ports[4] = {
    { 0x3F8, 4 },
    { 0x2F8, 3 },
    { 0x3E8, 4 },
    { 0x2E8, 3 },
};

uint8_t uart_has_fifo;

static uint16_t uart_base;
static uint8_t uart_irq;

static volatile uint8_t uart_buf[UART_BUF_SIZE];
static volatile uint16_t uart_buf_head;
static volatile uint16_t uart_buf_tail;

static volatile uint8_t uart_rts_set;
static uint8_t uart_cts_available;

static volatile uint16_t uart_overruns;
static volatile uint16_t uart_dropped;

static uint8_t uart_saved_pic_mask;
static void (interrupt far *uart_saved_isr)(void);

/* Watcom's stack overflow checks are incompatible with interrupt handlers */
#pragma off (check_stack)

static inline void
uart_outb(uint8_t reg, uint8_t val)
{
    outp(uart_base + reg, val);
}

static inline uint8_t
uart_inb(uint8_t reg)
{
    return (uint8_t)inp(uart_base + reg);
}

static int
uart_probe(void)
{
    uart_outb(UART_SR, 0xAA);

    if (uart_inb(UART_SR) != 0xAA) {
        return 0;
    }

    uart_outb(UART_SR, 0x55);

    if (uart_inb(UART_SR) != 0x55) {
        return 0;
    }

    return 1;
}

static uint8_t
uart_read_lsr(void)
{
    uint8_t lsr = uart_inb(UART_LSR);

    if (lsr & 0x02) {
        ++uart_overruns;
    }

    return lsr;
}

static int
uart_has_data(void)
{
    return uart_read_lsr() & 0x01;
}

static uint8_t
uart_read_data(void)
{
    return uart_inb(UART_RBR);
}

static void
uart_flush_data(void)
{
    size_t i;

    for (i = 0; i < 1024 && uart_has_data(); ++i) {
        (void)uart_inb(UART_RBR);
    }
}

static int
uart_thr_empty(void)
{
    return uart_read_lsr() & 0x20;
}

static int
uart_cts_set(void)
{
    return uart_inb(UART_MSR) & 0x10;
}

static void
uart_set_mcr(int rts)
{
    /* DTR + OUT2, and RTS if requested */
    uart_outb(UART_MCR, rts ? 0x0B : 0x09);
    uart_rts_set = rts;
}

static uint16_t
uart_buf_used(void)
{
    uint16_t head = uart_buf_head;
    uint16_t tail = uart_buf_tail;

    return (head >= tail) ? head - tail : UART_BUF_SIZE - tail + head;
}

static int
uart_can_write_data(void)
{
    if (uart_cts_set()) {
        uart_cts_available = 1;
    } else if (uart_cts_available) {
        return 0;
    }

    return uart_thr_empty();
}

static int
uart_write_data(uint8_t data)
{
    const int max_ticks = 18; /* 1s */
    uint16_t start = bios_get_ticks();

    while (!uart_can_write_data()) {
        if ((uint16_t)(bios_get_ticks() - start) > max_ticks) {
            uart_cts_available = 0;
            return 0;
        }
    }

    uart_outb(UART_THR, data);

    return 1;
}

static void
uart_handle_data(uint8_t data)
{
    uint16_t uart_buf_next_head = (uart_buf_head + 1) % UART_BUF_SIZE;

    /* Drop the byte if the buffer is full */
    if (uart_buf_next_head == uart_buf_tail) {
        ++uart_dropped;
        return;
    }

    uart_buf[uart_buf_head] = data;
    uart_buf_head = uart_buf_next_head;
}

static void
uart_process(void)
{
    uint8_t iir;
    int i;

    for (i = 0; i < 16; ++i) {
        iir = uart_inb(UART_IIR);

        /* Nothing pending */
        if (iir & 0x01) {
            break;
        }

        switch (iir & 0x0E) {

        /* Modem status */
        case 0x00:
            (void)uart_inb(UART_MSR);
            break;

        /* THR empty */
        case 0x02:
            break;

        /* Received data available */
        case 0x04:
            while (uart_has_data()) {
                uart_handle_data(uart_read_data());
            }

            break;

        /* Receiver line status */
        case 0x06:
            (void)uart_read_lsr();
            break;

        /* Character timeout */
        case 0x0C:
            if (!uart_has_data()) {
                (void)uart_read_data();
                break;
            }

            while (uart_has_data()) {
                uart_handle_data(uart_read_data());
            }

            break;
        }
    }

    if (uart_rts_set && uart_buf_used() > UART_BUF_HIGH) {
        uart_set_mcr(0);
    }
}

static void interrupt far
uart_handle_intr(void)
{
    uart_process();

    outp(PIC1_CMD, PIC_EOI);
}

#pragma on (check_stack)

static void
uart_set_baud_rate(uint32_t rate)
{
    uint16_t div = (uint16_t)(115200L / rate);
    uint8_t lcr = uart_inb(UART_LCR);

    uart_outb(UART_LCR, lcr | 0x80);
    uart_outb(UART_DLL, div & 0xFF);
    uart_outb(UART_DLM, (div >> 8) & 0xFF);
    uart_outb(UART_LCR, lcr & 0x7F);
}

static void
uart_deinit(void)
{
    uart_outb(UART_IER, 0x00);

    _disable();

    uart_process();
    uart_outb(UART_MCR, 0x03); /* DTR + RTS */
    outp(PIC1_DATA, (inp(PIC1_DATA) & ~(1 << uart_irq)) | (uart_saved_pic_mask & (1 << uart_irq)));
    _dos_setvect(PIC1_OFFSET + uart_irq, uart_saved_isr);

    _enable();
}

static void
uart_set_fifo(void)
{
    /* Clear and enable FIFO, set 8-byte trigger */
    uart_outb(UART_FCR, 0x87);

    /* Confirm that it's both enabled and usable, otherwise turn it off */
    uart_has_fifo = (uart_inb(UART_IIR) & 0xC0) == 0xC0;

    if (!uart_has_fifo) {
        uart_outb(UART_FCR, 0x00);
    }
}

void
uart_init(void)
{
    uart_base = uart_ports[config.serial_port].base;
    uart_irq = uart_ports[config.serial_port].irq;

    if (!uart_probe()) {
        util_abort("No serial port found at COM%d\n", config.serial_port + 1);
    }

    uart_outb(UART_IER, 0x00);

    uart_saved_isr = _dos_getvect(PIC1_OFFSET + uart_irq);
    _dos_setvect(PIC1_OFFSET + uart_irq, uart_handle_intr);

    uart_set_fifo();

    uart_set_baud_rate(config.serial_speed);
    uart_outb(UART_LCR, 0x03); /* 8N1 */
    uart_set_mcr(1);

    uart_flush_data();
    uart_overruns = 0;
    uart_outb(UART_IER, 0x01);

    uart_saved_pic_mask = (uint8_t)inp(PIC1_DATA);
    outp(PIC1_DATA, uart_saved_pic_mask & ~(1 << uart_irq));

    atexit(uart_deinit);
}

int
uart_pending(void)
{
    return uart_buf_head != uart_buf_tail;
}

static void
uart_log_missed_data(void)
{
    static uint16_t logged_overruns;
    static uint16_t logged_dropped;
    static uint16_t logged_at;
    uint16_t overruns = uart_overruns;
    uint16_t dropped = uart_dropped;
    uint16_t now;

    if (overruns == logged_overruns && dropped == logged_dropped) {
        return;
    }

    now = bios_get_ticks();

    if ((uint16_t)(now - logged_at) < 100) {
        /* Don't log too often */
        return;
    }

    if (overruns != logged_overruns) {
        util_debug("uart: Missed data: %u overruns (port not read in time)\n",
            overruns - logged_overruns);
    }

    if (dropped != logged_dropped) {
        util_debug("uart: Missed data: %u bytes dropped (buffer full)\n",
            dropped - logged_dropped);
    }

    logged_overruns = overruns;
    logged_dropped = dropped;
    logged_at = now;
}

int
uart_read(char *buf, int n)
{
    int i = 0;

    /* Process any pending UART events in case of a missed interrupt */
    if (!(uart_inb(UART_IIR) & 0x01)) {
        _disable();
        uart_process();
        _enable();
    }

    while (i < n && uart_buf_tail != uart_buf_head) {
        buf[i++] = (char)uart_buf[uart_buf_tail];
        uart_buf_tail = (uart_buf_tail + 1) % UART_BUF_SIZE;
    }

    if (!uart_rts_set && uart_buf_used() < UART_BUF_LOW) {
        uart_set_mcr(1);
    }

    if (config.debug_log) {
        uart_log_missed_data();
    }

    return i;
}

void
uart_write(const char *s, size_t n)
{
    size_t i;

    for (i = 0; i < n; ++i) {
        if (!uart_write_data((uint8_t)s[i])) {
            util_debug("uart: Send timed out, dropped %u bytes\n",
                (unsigned int)(n - i));
            return;
        }
    }
}
