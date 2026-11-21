/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: config.c - Global config loaded from INI file
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../vendor/inih/ini.h"

#include "./common.h"

config_st config;

static void
config_set_defaults(void)
{
    config.uart_baud_rate = 115200L;
}

static int
config_parse_uart_baud_rate(const char *value, uint32_t *baud_rate)
{
    char *end;
    long n = strtol(value, &end, 10);

    if (end == value || *end != '\0' || n <= 0 || 115200L % n != 0) {
        return 0;
    }

    *baud_rate = (uint32_t)n;

    return 1;
}

static int
config_handle(void *user, const char *section, const char *name, const char *value)
{
    (void)user;

    if (stricmp(section, "uart") == 0 && stricmp(name, "baud_rate") == 0) {
        return config_parse_uart_baud_rate(value, &config.uart_baud_rate);
    }

    util_debug("config: unknown setting [%s] %s\n", section, name);

    return 1;
}

void
config_load(const char *exe_path)
{
    char drive[_MAX_DRIVE];
    char dir[_MAX_DIR];
    char path[_MAX_PATH];
    int err;

    config_set_defaults();

    _splitpath(exe_path, drive, dir, NULL, NULL);
    _makepath(path, drive, dir, "NEONTERM.INI", NULL);

    err = ini_parse(path, config_handle, NULL);

    if (err > 0) {
        util_abort("%s: invalid setting on line %d\n", path, err);
    } else if (err < 0 && err != -1) {
        util_abort("%s: cannot read the file\n", path);
    }
}
