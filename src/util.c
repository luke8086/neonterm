/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: util.c - Utility functions
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "./common.h"

void
util_abort(const char *fmt, ...)
{
    va_list ap;

    vga_deinit();

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    exit(1);
}

void *
util_calloc(size_t count, size_t size)
{
    void *ptr = calloc(count, size);

    if (!ptr) {
        util_abort("Out of memory\n");
    }

    return ptr;
}

char *
util_strdup(const char *s)
{
    char *ptr = strdup(s);

    if (!ptr) {
        util_abort("Out of memory\n");
    }

    return ptr;
}

void
util_debug(const char *fmt, ...)
{
    static FILE *f = NULL;
    static int failed = 0;
    va_list ap;

    if (!config.debug_log) {
        return;
    }

    if (!f && !failed) {
        f = fopen(config.log_path ? config.log_path : "NEONTERM.LOG", "w");

        if (!f) {
            failed = 1;
        }
    }

    if (!f) {
        return;
    }

    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);

    if (fmt[0] != '\0' && fmt[strlen(fmt) - 1] == '\n') {
        fflush(f);
    }
}

void
util_idle(void)
{
    _disable();

    if (uart_pending() || kbd_pending()) {
        _enable();
        return;
    }

    cpu_sti_hlt();
}

int
util_xdigit_to_int(int c)
{
    return isdigit(c) ? c - '0' : tolower(c) - 'a' + 10;
}
