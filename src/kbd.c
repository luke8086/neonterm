/*
 * Copyright (c) 2026 luke8086
 * Distributed under the terms of MIT License
 *
 * File: kbd.c - Driver for BIOS keyboard
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "./common.h"

enum {
    MOD_RSHIFT = 0x01,
    MOD_LSHIFT = 0x02,
    MOD_CTRL   = 0x04,
    MOD_ALT    = 0x08,
    MOD_CAPS   = 0x40,
    MOD_LCTRL  = 0x100,
    MOD_LALT   = 0x200,
    MOD_RCTRL  = 0x400,
    MOD_RALT   = 0x800
};

enum {
    KEY_NONE,
    KEY_UP,
    KEY_DOWN,
    KEY_RIGHT,
    KEY_LEFT,
    KEY_HOME,
    KEY_END,
    KEY_BEGIN,
    KEY_INSERT,
    KEY_DELETE,
    KEY_PGUP,
    KEY_PGDN,
    KEY_BACKTAB,
    KEY_F1,
    KEY_F2,
    KEY_F3,
    KEY_F4,
    KEY_F5,
    KEY_F6,
    KEY_F7,
    KEY_F8,
    KEY_F9,
    KEY_F10,
    KEY_F11,
    KEY_F12
};

enum {
    KBD_STATE_NORMAL,
    KBD_STATE_UNICODE
};

enum {
    KBD_SHORTCUT_ACTION_EXIT,
    KBD_SHORTCUT_ACTION_UNICODE_ENTRY,
    KBD_SHORTCUT_ACTION_OSD,
    KBD_SHORTCUT_ACTION_RUNE
};

typedef struct {
    uint8_t scan;
    uint8_t key;
} kbd_special_key_st;

typedef struct {
    uint8_t normal_scan;
    uint8_t alted_scan;
    char normal_ch;
    char shifted_ch;
} kbd_char_key_st;

typedef struct {
    uint8_t scan;
    uint16_t mods;
    uint8_t action;
    vt_rune_t rune;
} kbd_shortcut_st;

typedef struct {
    const char *name;
    char ch;
} kbd_key_name_st;

typedef struct {
    const char *name;
    uint16_t mod;
} kbd_mod_name_st;

static const kbd_special_key_st kbd_special_keys[] = {
    { 0x48, KEY_UP },     { 0x8d, KEY_UP },     { 0x98, KEY_UP },
    { 0x50, KEY_DOWN },   { 0x91, KEY_DOWN },   { 0xa0, KEY_DOWN },
    { 0x4d, KEY_RIGHT },  { 0x74, KEY_RIGHT },  { 0x9d, KEY_RIGHT },
    { 0x4b, KEY_LEFT },   { 0x73, KEY_LEFT },   { 0x9b, KEY_LEFT },
    { 0x47, KEY_HOME },   { 0x77, KEY_HOME },   { 0x97, KEY_HOME },
    { 0x4f, KEY_END },    { 0x75, KEY_END },    { 0x9f, KEY_END },
    { 0x4c, KEY_BEGIN },  { 0x8f, KEY_BEGIN },
    { 0x52, KEY_INSERT }, { 0x92, KEY_INSERT }, { 0xa2, KEY_INSERT },
    { 0x53, KEY_DELETE }, { 0x93, KEY_DELETE }, { 0xa3, KEY_DELETE },
    { 0x49, KEY_PGUP },   { 0x84, KEY_PGUP },   { 0x99, KEY_PGUP },
    { 0x51, KEY_PGDN },   { 0x76, KEY_PGDN },   { 0xa1, KEY_PGDN },
    { 0x0f, KEY_BACKTAB }
};

static const kbd_char_key_st kbd_alt_keys[] = {
    { 0x01, 0x01, '\033', '\033' },
    { 0x0e, 0x0e, '\177', '\177' },
    { 0x10, 0x10, 'q', 'Q' },
    { 0x11, 0x11, 'w', 'W' },
    { 0x12, 0x12, 'e', 'E' },
    { 0x13, 0x13, 'r', 'R' },
    { 0x14, 0x14, 't', 'T' },
    { 0x15, 0x15, 'y', 'Y' },
    { 0x16, 0x16, 'u', 'U' },
    { 0x17, 0x17, 'i', 'I' },
    { 0x18, 0x18, 'o', 'O' },
    { 0x19, 0x19, 'p', 'P' },
    { 0x1a, 0x1a, '[', '{' },
    { 0x1b, 0x1b, ']', '}' },
    { 0x1c, 0x1c, '\r', '\r' },
    { 0x1e, 0x1e, 'a', 'A' },
    { 0x1f, 0x1f, 's', 'S' },
    { 0x20, 0x20, 'd', 'D' },
    { 0x21, 0x21, 'f', 'F' },
    { 0x22, 0x22, 'g', 'G' },
    { 0x23, 0x23, 'h', 'H' },
    { 0x24, 0x24, 'j', 'J' },
    { 0x25, 0x25, 'k', 'K' },
    { 0x26, 0x26, 'l', 'L' },
    { 0x27, 0x27, ';', ':' },
    { 0x28, 0x28, '\'', '"' },
    { 0x29, 0x29, '`', '~' },
    { 0x2b, 0x2b, '\\', '|' },
    { 0x2c, 0x2c, 'z', 'Z' },
    { 0x2d, 0x2d, 'x', 'X' },
    { 0x2e, 0x2e, 'c', 'C' },
    { 0x2f, 0x2f, 'v', 'V' },
    { 0x30, 0x30, 'b', 'B' },
    { 0x31, 0x31, 'n', 'N' },
    { 0x32, 0x32, 'm', 'M' },
    { 0x33, 0x33, ',', '<' },
    { 0x34, 0x34, '.', '>' },
    { 0x35, 0x35, '/', '?' },
    { 0x39, 0x39, ' ', ' ' },
    { 0x02, 0x78, '1', '!' },
    { 0x03, 0x79, '2', '@' },
    { 0x04, 0x7a, '3', '#' },
    { 0x05, 0x7b, '4', '$' },
    { 0x06, 0x7c, '5', '%' },
    { 0x07, 0x7d, '6', '^' },
    { 0x08, 0x7e, '7', '&' },
    { 0x09, 0x7f, '8', '*' },
    { 0x0a, 0x80, '9', '(' },
    { 0x0b, 0x81, '0', ')' },
    { 0x0c, 0x82, '-', '_' },
    { 0x0d, 0x83, '=', '+' },
    { 0x0f, 0xa5, '\t', '\t' }
};

static const kbd_key_name_st kbd_key_names[] = {
    { "minus", '-' },
    { "equal", '=' },
    { "bracketleft", '[' },
    { "bracketright", ']' },
    { "semicolon", ';' },
    { "apostrophe", '\'' },
    { "grave", '`' },
    { "backslash", '\\' },
    { "comma", ',' },
    { "period", '.' },
    { "slash", '/' },
    { "space", ' ' }
};

static const kbd_mod_name_st kbd_mod_names[] = {
    { "shift", MOD_LSHIFT },
    { "ctrl", MOD_CTRL },
    { "lalt", MOD_LALT },
    { "ralt", MOD_RALT }
};

int kbd_requested_quit;

static int kbd_state = KBD_STATE_NORMAL;
static vt_rune_t kbd_unicode_code_entered;
static kbd_shortcut_st kbd_shortcuts[64];
static int kbd_shortcuts_count;

int
kbd_pending(void)
{
    volatile uint16_t far *kbd_buf_head = (volatile uint16_t far *)MK_FP(0x40, 0x1a);
    volatile uint16_t far *kbd_buf_tail = (volatile uint16_t far *)MK_FP(0x40, 0x1c);

    return *kbd_buf_head != *kbd_buf_tail;
}

static int
kbd_read_key(uint16_t *key, uint16_t *flags)
{
    if (!kbd_pending()) {
        return 0;
    }

    *key = _bios_keybrd(_NKEYBRD_READ);
    *flags = _bios_keybrd(_NKEYBRD_SHIFTSTATUS);

    return 1;
}

static int
kbd_xterm_mod(int shift, int alt, int ctrl)
{
    return 1 + shift + alt * 2 + ctrl * 4;
}

static int
kbd_find_special_key(uint8_t scan)
{
    int i;

    /* F1-F10 without modifiers */
    if (scan >= 0x3b && scan <= 0x44) {
        return KEY_F1 + (scan - 0x3b);
    }

    /* F1-F10 with modifiers, in blocks of 10 for every modifier */
    if (scan >= 0x54 && scan <= 0x71) {
        return KEY_F1 + (scan - 0x54) % 10;
    }

    /* F11-F12 with and without modifiers */
    if (scan >= 0x85 && scan <= 0x8c) {
        return KEY_F11 + (scan - 0x85) % 2;
    }

    for (i = 0; i < COUNT_OF(kbd_special_keys); ++i) {
        if (kbd_special_keys[i].scan == scan) {
            return kbd_special_keys[i].key;
        }
    }

    return KEY_NONE;
}

static int
kbd_special_key_to_seq(int key, int xterm_mod, unsigned int modes, char *seq)
{
    static const char params[][3] = {
        "", "A", "B", "C", "D", "H", "F", "E", "2", "3", "5", "6", "Z",
        "P", "Q", "R", "S", "15", "17", "18", "19", "20", "21", "23", "24"
    };

    const char *param = params[key];

    if (key == KEY_BACKTAB) {
        return sprintf(seq, "\033[%s", param);
    }

    if ((key >= KEY_UP && key <= KEY_BEGIN) || (key >= KEY_F1 && key <= KEY_F4)) {
        return (xterm_mod > 1)
            ? sprintf(seq, "\033[1;%d%s", xterm_mod, param)
            : sprintf(seq, "\033%c%s",
                (key >= KEY_F1 || (modes & VT_MODE_APPCURSOR)) ? 'O' : '[', param);
    }

    if ((key >= KEY_INSERT && key <= KEY_PGDN) || (key >= KEY_F5 && key <= KEY_F12)) {
        return (xterm_mod > 1)
            ? sprintf(seq, "\033[%s;%d~", param, xterm_mod)
            : sprintf(seq, "\033[%s~", param);
    }

    return 0;
}

static char
kbd_find_ch(uint8_t scan, int shifted)
{
    int i;

    for (i = 0; i < COUNT_OF(kbd_alt_keys); ++i) {
        if (kbd_alt_keys[i].alted_scan == scan) {
            return shifted
                ? kbd_alt_keys[i].shifted_ch
                : kbd_alt_keys[i].normal_ch;
        }
    }

    return 0;
}

static int
kbd_alt_key_to_seq(char ch, int ctrl, char *seq)
{
    if (ctrl && ch >= '@' && ch <= '~') {
        ch &= 0x1f;
    }

    seq[0] = '\033';
    seq[1] = ch;

    return 2;
}

static int
kbd_keypad_key_to_seq(uint16_t key, unsigned int modes, char *seq)
{
    uint8_t scan = key >> 8;
    uint8_t ascii = key & 0xff;
    char final = 0;

    if (!(modes & VT_MODE_APPKEYPAD)) {
        return 0;
    }

    if (scan == SC_E0 && ascii == '\r') {
        final = 'M';
    } else if (scan == SC_E0 && ascii == '/') {
        final = 'o';
    } else if (scan == SC_KP_STAR && ascii == '*') {
        final = 'j';
    } else if (scan == SC_KP_MINUS && ascii == '-') {
        final = 'm';
    } else if (scan == SC_KP_PLUS && ascii == '+') {
        final = 'k';
    }

    if (!final) {
        return 0;
    }

    return sprintf(seq, "\033O%c", final);
}

static int
kbd_key_to_seq(uint16_t key, uint16_t flags, unsigned int modes, char *seq)
{
    uint8_t scan = key >> 8;
    uint8_t ascii = key & 0xff;
    int shift = (flags & (MOD_LSHIFT | MOD_RSHIFT)) != 0;
    int ctrl = (flags & MOD_CTRL) != 0;
    int alt = (flags & MOD_ALT) != 0;
    int xterm_mod = kbd_xterm_mod(shift, alt, ctrl);
    int special;
    char ch;
    int n;

    /* Ctrl+Break leaves an empty keystroke in the buffer */
    if (key == 0) {
        return 0;
    }

    if ((n = kbd_keypad_key_to_seq(key, modes, seq))) {
        return n;
    }

    if ((scan == SC_2 && ascii == 0) || (scan == SC_SPACE && ctrl)) {
        /* Ctrl+2, Ctrl+@ and Ctrl+Space send NUL, like xterm */
        ascii = 0;
    } else if ((ascii == 0 || ascii == 0xe0) && scan != 0) {
        if ((special = kbd_find_special_key(scan)) != KEY_NONE) {
            return kbd_special_key_to_seq(special, xterm_mod, modes, seq);
        }

        if ((ch = kbd_find_ch(scan, shift))) {
            return kbd_alt_key_to_seq(ch, ctrl, seq);
        }

        return 0;
    }

    if (ascii >= 0x80) {
        return 0;
    }

    /* Backspace sends DEL, Ctrl+Backspace sends BS, like xterm */
    if (scan == SC_BACKSPACE) {
        ascii = (ascii == 0x08) ? 0x7f : 0x08;
    }

    n = 0;

    if (alt) {
        seq[n++] = '\033';
    }

    seq[n++] = (char)ascii;

    return n;
}

static int
kbd_add_shortcut(uint8_t scan, uint16_t mods, uint8_t action, vt_rune_t rune)
{
    kbd_shortcut_st *shortcut;

    if (kbd_shortcuts_count == COUNT_OF(kbd_shortcuts)) {
        return 0;
    }

    shortcut = &kbd_shortcuts[kbd_shortcuts_count++];
    shortcut->scan = scan;
    shortcut->mods = mods;
    shortcut->action = action;
    shortcut->rune = rune;

    return 1;
}

static uint16_t
kbd_parse_shortcut_mod(const char *s, size_t len)
{
    int i;
    const kbd_mod_name_st *m;

    for (i = 0; i < COUNT_OF(kbd_mod_names); ++i) {
        m = &kbd_mod_names[i];

        if (strlen(m->name) == len && strnicmp(s, m->name, len) == 0) {
            return m->mod;
        }
    }

    return 0;
}

static int
kbd_parse_shortcut_scan(const char *s, uint8_t *scan)
{
    char ch = 0;
    int i;

    if (strlen(s) == 1 && isalnum((unsigned char)s[0])) {
        ch = (char)tolower((unsigned char)s[0]);
    }

    for (i = 0; !ch && i < COUNT_OF(kbd_key_names); ++i) {
        if (stricmp(s, kbd_key_names[i].name) == 0) {
            ch = kbd_key_names[i].ch;
        }
    }

    for (i = 0; ch && i < COUNT_OF(kbd_alt_keys); ++i) {
        if (kbd_alt_keys[i].normal_ch == ch) {
            *scan = kbd_alt_keys[i].normal_scan;
            return 1;
        }
    }

    return 0;
}

int
kbd_parse_shortcut(const char *key, const char *value)
{
    const char *plus;
    uint8_t scan;
    uint16_t mods = 0;
    uint16_t mod;
    uint8_t action = KBD_SHORTCUT_ACTION_RUNE;
    vt_rune_t rune = 0;
    size_t len;

    while ((plus = strchr(key, '+')) != NULL) {
        mod = kbd_parse_shortcut_mod(key, plus - key);

        if (mod == 0) {
            return 0;
        }

        mods |= mod;
        key = plus + 1;
    }

    if (!kbd_parse_shortcut_scan(key, &scan)) {
        return 0;
    }

    if (strcmp(value, "exit") == 0) {
        action = KBD_SHORTCUT_ACTION_EXIT;
    } else if (strcmp(value, "unicode_entry") == 0) {
        action = KBD_SHORTCUT_ACTION_UNICODE_ENTRY;
    } else if (strcmp(value, "osd") == 0) {
        action = KBD_SHORTCUT_ACTION_OSD;
    } else {
        len = strlen(value);

        if (len == 0 || vt_utf8_decode(value, &rune, len) != len) {
            return 0;
        }

        if (!font_has_glyph(rune)) {
            return 0;
        }
    }

    return kbd_add_shortcut(scan, mods, action, rune);
}

static const kbd_shortcut_st *
kbd_find_shortcut(uint8_t scan, uint16_t flags)
{
    uint16_t mods = flags & (MOD_CTRL | MOD_LALT | MOD_RALT);
    int i;

    /* Shortcuts store either Shift as left Shift */
    if (flags & (MOD_LSHIFT | MOD_RSHIFT)) {
        mods |= MOD_LSHIFT;
    }

    for (i = 0; i < COUNT_OF(kbd_alt_keys); ++i) {
        if (kbd_alt_keys[i].alted_scan == scan) {
            scan = kbd_alt_keys[i].normal_scan;
            break;
        }
    }

    for (i = 0; i < kbd_shortcuts_count; ++i) {
        if (kbd_shortcuts[i].scan == scan && kbd_shortcuts[i].mods == mods) {
            return &kbd_shortcuts[i];
        }
    }

    return NULL;
}

static void
kbd_unicode_start(void)
{
    kbd_state = KBD_STATE_UNICODE;
    kbd_unicode_code_entered = 0;
}

static void
kbd_unicode_handle_key(vt_term_st *vt_term, uint8_t ascii)
{
    char seq[4];
    vt_rune_t code = kbd_unicode_code_entered;
    size_t n;

    if (ascii < 0x80 && isxdigit(ascii)) {
        if (code <= 0xFFFFFL) {
            kbd_unicode_code_entered = (code << 4) | util_xdigit_to_int(ascii);
        }

        return;
    }

    if ((ascii == '\r' || ascii == ' ') && code != 0 && font_has_glyph(code)) {
        n = vt_utf8_encode(code, seq);
        vt_tty_write(vt_term, seq, n);
    }

    kbd_state = KBD_STATE_NORMAL;
}

static void
kbd_handle_key(vt_term_st *vt_term, uint16_t key, uint16_t flags, unsigned int modes)
{
    char seq[16];
    uint8_t scan = key >> 8;
    uint8_t ascii = key & 0xff;
    const kbd_shortcut_st *shortcut = kbd_find_shortcut(scan, flags);
    int n;

    if (shortcut && shortcut->action == KBD_SHORTCUT_ACTION_EXIT) {
        kbd_requested_quit = 1;
        return;
    }

    if (kbd_state == KBD_STATE_UNICODE) {
        kbd_unicode_handle_key(vt_term, ascii);
        return;
    }

    if (osd_is_open()) {
        osd_handle_key(vt_term, key);
        return;
    }

    if (shortcut && shortcut->action == KBD_SHORTCUT_ACTION_UNICODE_ENTRY) {
        kbd_unicode_start();
        return;
    }

    if (shortcut && shortcut->action == KBD_SHORTCUT_ACTION_OSD) {
        osd_open();
        return;
    }

    if (shortcut && shortcut->action == KBD_SHORTCUT_ACTION_RUNE) {
        n = vt_utf8_encode(shortcut->rune, seq);
        vt_tty_write(vt_term, seq, n);
        return;
    }

    if ((n = kbd_key_to_seq(key, flags, modes, seq)) > 0) {
        vt_tty_write(vt_term, seq, n);
    }
}

void
kbd_process(vt_term_st *vt_term, unsigned int modes)
{
    uint16_t key;
    uint16_t flags;

    while (!kbd_requested_quit && kbd_read_key(&key, &flags)) {
        kbd_handle_key(vt_term, key, flags, modes);
    }
}

void
kbd_init(void)
{
    /* empty */
}
