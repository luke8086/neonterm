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

static uint8_t config_colors[16][3] = {
    { 0x00, 0x00, 0x00 },
    { 0xaa, 0x00, 0x00 },
    { 0x00, 0xaa, 0x00 },
    { 0xaa, 0x55, 0x00 },
    { 0x00, 0x00, 0xaa },
    { 0xaa, 0x00, 0xaa },
    { 0x00, 0xaa, 0xaa },
    { 0xaa, 0xaa, 0xaa },
    { 0x55, 0x55, 0x55 },
    { 0xff, 0x55, 0x55 },
    { 0x55, 0xff, 0x55 },
    { 0xff, 0xff, 0x55 },
    { 0x55, 0x55, 0xff },
    { 0xff, 0x55, 0xff },
    { 0x55, 0xff, 0xff },
    { 0xff, 0xff, 0xff },
};

static void
config_set_defaults(void)
{
    config.show_welcome = 1;
    config.serial_port = 0;
    config.serial_speed = 115200L;
    config.fg_color = 7;
    config.bg_color = 0;
    config.osd_fg_color = 15;
    config.osd_bg_color = 4;
    config.colors = config_colors;
}

static int
config_parse_bool(const char *value, int *result)
{
    if (stricmp(value, "on") == 0) {
        *result = 1;
        return 1;
    }

    if (stricmp(value, "off") == 0) {
        *result = 0;
        return 1;
    }

    return 0;
}

static int
config_parse_serial_port(const char *value, uint8_t *port)
{
    if (strnicmp(value, "COM", 3) != 0 || value[3] < '1' || value[3] > '4' || value[4] != '\0') {
        return 0;
    }

    *port = (uint8_t)(value[3] - '1');

    return 1;
}

static int
config_parse_serial_speed(const char *value, uint32_t *speed)
{
    char *end;
    long n = strtol(value, &end, 10);

    if (end == value || *end != '\0' || n <= 0 || 115200L % n != 0) {
        return 0;
    }

    *speed = (uint32_t)n;

    return 1;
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
config_parse_color_rgb(const char *value, uint8_t rgb[3])
{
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
config_parse_shortcut(const char *key, const char *value)
{
    if (!kbd_parse_shortcut(key, value)) {
        return 0;
    }

    if (strcmp(value, "exit") == 0 && config.exit_shortcut == NULL) {
        config.exit_shortcut = util_strdup(key);
    }

    return 1;
}

static int
config_handle(void *user, const char *section, const char *name, const char *value)
{
    int color_index;

    (void)user;

    if (stricmp(section, "general") == 0 && stricmp(name, "show_welcome") == 0) {
        return config_parse_bool(value, &config.show_welcome);
    }

    if (stricmp(section, "general") == 0 && stricmp(name, "debug_log") == 0) {
        return config_parse_bool(value, &config.debug_log);
    }

    if (stricmp(section, "serial") == 0 && stricmp(name, "port") == 0) {
        return config_parse_serial_port(value, &config.serial_port);
    }

    if (stricmp(section, "serial") == 0 && stricmp(name, "speed") == 0) {
        return config_parse_serial_speed(value, &config.serial_speed);
    }

    if (stricmp(section, "colors") == 0) {
        if (stricmp(name, "fg") == 0) {
            return config_parse_color_index(value, &config.fg_color);
        }

        if (stricmp(name, "bg") == 0) {
            return config_parse_color_index(value, &config.bg_color);
        }

        if (stricmp(name, "osd_fg") == 0) {
            return config_parse_color_index(value, &config.osd_fg_color);
        }

        if (stricmp(name, "osd_bg") == 0) {
            return config_parse_color_index(value, &config.osd_bg_color);
        }

        if ((color_index = config_parse_color_key(name)) >= 0) {
            return config_parse_color_rgb(value, config.colors[color_index]);
        }
    }

    if (stricmp(section, "keymap") == 0) {
        return config_parse_shortcut(name, value);
    }

    util_debug("config: Unknown setting [%s] %s\n", section, name);

    return 1;
}

void
config_load(const char *exe_path)
{
    static char log_path[_MAX_PATH];
    static char recent_path[_MAX_PATH];
    char drive[_MAX_DRIVE];
    char dir[_MAX_DIR];
    char ini_path[_MAX_PATH];
    int err;

    config_set_defaults();

    _splitpath(exe_path, drive, dir, NULL, NULL);

    _makepath(log_path, drive, dir, "NEONTERM.LOG", NULL);
    config.log_path = log_path;

    _makepath(recent_path, drive, dir, "RECNTSYM.DAT", NULL);
    config.recent_path = recent_path;

    _makepath(ini_path, drive, dir, "NEONTERM.INI", NULL);

    err = ini_parse(ini_path, config_handle, NULL);

    if (err > 0) {
        util_abort("%s: invalid setting on line %d\n", ini_path, err);
    } else if (err < 0 && err != -1) {
        util_abort("%s: cannot read the file\n", ini_path);
    }
}
