/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: config.c - Global config loaded from INI file
 */

#include <ctype.h>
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
    config.uart_flow = UART_FLOW_NONE;
    config.fg_color = 7;
    config.bg_color = 0;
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
config_parse_uart_flow(const char *value, uint8_t *flow)
{
    if (stricmp(value, "none") == 0) {
        *flow = UART_FLOW_NONE;
        return 1;
    }

    if (stricmp(value, "rtscts") == 0) {
        *flow = UART_FLOW_RTSCTS;
        return 1;
    }

    return 0;
}

static int
config_parse_color_index(const char *value, uint8_t *color)
{
    char *end;
    long n = strtol(value, &end, 10);

    if (end == value || *end != '\0' || n < 0 || n > 15) {
        return 0;
    }

    *color = (uint8_t)n;

    return 1;
}

static int
config_parse_color_rgb(const char *value, int color_index)
{
    uint8_t rgb[3];
    char hex[3];
    int i;

    if (value[0] != '#' || strlen(value) != 7) {
        return 0;
    }

    for (i = 1; i < 7; ++i) {
        if (!isxdigit((unsigned char)value[i])) {
            return 0;
        }
    }

    hex[2] = '\0';

    for (i = 0; i < 3; ++i) {
        hex[0] = value[1 + i * 2];
        hex[1] = value[2 + i * 2];
        rgb[i] = (uint8_t)strtol(hex, NULL, 16);
    }

    vga_set_color(colors_table[color_index], rgb[0], rgb[1], rgb[2]);

    return 1;
}

static int
config_parse_color_key(const char *key)
{
    char *end;
    long n;

    if (strnicmp(key, "color", 5) != 0 || !isdigit((unsigned char)key[5])) {
        return -1;
    }

    n = strtol(key + 5, &end, 10);

    if (*end != '\0' || n > 15) {
        return -1;
    }

    return (int)n;
}

static int
config_handle(void *user, const char *section, const char *name, const char *value)
{
    int color_index;

    (void)user;

    if (stricmp(section, "uart") == 0 && stricmp(name, "baud_rate") == 0) {
        return config_parse_uart_baud_rate(value, &config.uart_baud_rate);
    }

    if (stricmp(section, "uart") == 0 && stricmp(name, "flow") == 0) {
        return config_parse_uart_flow(value, &config.uart_flow);
    }

    if (stricmp(section, "colors") == 0) {
        if (stricmp(name, "fg") == 0) {
            return config_parse_color_index(value, &config.fg_color);
        }

        if (stricmp(name, "bg") == 0) {
            return config_parse_color_index(value, &config.bg_color);
        }

        if ((color_index = config_parse_color_key(name)) >= 0) {
            return config_parse_color_rgb(value, color_index);
        }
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
