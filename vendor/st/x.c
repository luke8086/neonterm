/*
 * SPDX-License-Identifier: GPL-3.0-only AND MIT
 * Copyright (C) 2026 luke8086
 * Modified for NeonTerm, originally from st (https://st.suckless.org),
 * Copyright (C) the st authors, MIT license: see LICENSE.MIT.
 * NeonTerm modifications are licensed under the GNU GPL v3: see LICENSE.
 */

#include <errno.h>
#include <math.h>
#include <limits.h>
#include <locale.h>
#include <pwd.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <libgen.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/Xft/Xft.h>
#include <X11/XKBlib.h>

#include "st.h"
#include "win.h"


/* types used in settings below */
typedef struct {
    uint mod;
    KeySym keysym;
    void (*func)(const Arg *);
    const Arg arg;
} Shortcut;

typedef struct {
    KeySym k;
    uint mask;
    char *s;
    /* three-valued logic variables: 0 indifferent, 1 on, -1 off */
    signed char appkey;    /* application keypad */
    signed char appcursor; /* application cursor */
} Key;

/* X modifiers */
#define XK_ANY_MOD    UINT_MAX
#define XK_NO_MOD     0
#define XK_SWITCH_MOD (1<<13|1<<14)

/* function definitions used in settings below */
static void numlock(const Arg *);
static void sendbreak(const Arg *);

/*
 * appearance
 *
 * font: see http://freedesktop.org/software/fontconfig/fontconfig-user.html
 */
static char *font = "Liberation Mono:size=12:antialias=true:autohint=true";
static int borderpx = 2;

/* Kerning / character bounding-box multipliers */
static float cwscale = 1.0;
static float chscale = 1.0;

/*
 * draw latency range in ms - from new content/keypress/etc until drawing.
 * within this range, st draws when content stops arriving (idle). mostly it's
 * near minlatency, but it waits longer for slow updates to avoid partial draw.
 * low minlatency will tear/flicker more, as it can "detect" idle too early.
 */
static double minlatency = 2;
static double maxlatency = 33;

/*
 * blinking timeout (set to 0 to disable blinking) for the terminal blinking
 * attribute.
 */
static unsigned int blinktimeout = 800;

/*
 * thickness of underline and bar cursors
 */
static unsigned int cursorthickness = 2;

/*
 * bell volume. It must be a value between -100 and 100. Use 0 for disabling
 * it
 */
static int bellvolume = 0;

/* default TERM value */
static char *termname = "st-256color";

/* Terminal colors (16 first used in escape sequence) */
static const char *colorname[] = {
    /* 8 normal colors */
    "black",
    "red3",
    "green3",
    "yellow3",
    "blue2",
    "magenta3",
    "cyan3",
    "gray90",

    /* 8 bright colors */
    "gray50",
    "red",
    "green",
    "yellow",
    "#5c5cff",
    "magenta",
    "cyan",
    "white",

    [255] = 0,

    /* more colors can be added after 255 to use with DefaultXX */
    "#cccccc",
    "#555555",
    "gray90", /* default foreground colour */
    "black", /* default background colour */
};

/*
 * Default colors (colorname index)
 * foreground, background, cursor, reverse cursor
 */
static unsigned int defaultfg = 258;
static unsigned int defaultbg = 259;
static unsigned int defaultcs = 256;
static unsigned int defaultrcs = 257;

/*
 * Default shape of cursor
 * 2: Block ("█")
 * 4: Underline ("_")
 * 6: Bar ("|")
 * 7: Snowman ("☃")
 */
static unsigned int cursorshape = 2;

/*
 * Color used to display font attributes when fontconfig selected a font which
 * doesn't match the ones requested.
 */
static unsigned int defaultattr = 11;

/* Internal keyboard shortcuts. */
#define MODKEY Mod1Mask
#define TERMMOD (ControlMask|ShiftMask)

static Shortcut shortcuts[] = {
    /* mask                 keysym          function        argument */
    { XK_ANY_MOD,           XK_Break,       sendbreak,      {.i =  0} },
    { TERMMOD,              XK_Num_Lock,    numlock,        {.i =  0} },
};

/*
 * Special keys (change & recompile st.info accordingly)
 *
 * Mask value:
 * * Use XK_ANY_MOD to match the key no matter modifiers state
 * * Use XK_NO_MOD to match the key alone (no modifiers)
 * appkey value:
 * * 0: no value
 * * > 0: keypad application mode enabled
 * *   = 2: term.numlock = 1
 * * < 0: keypad application mode disabled
 * appcursor value:
 * * 0: no value
 * * > 0: cursor application mode enabled
 * * < 0: cursor application mode disabled
 *
 * Be careful with the order of the definitions because st searches in
 * this table sequentially, so any XK_ANY_MOD must be in the last
 * position for a key.
 */

/*
 * If you want keys other than the X11 function keys (0xFD00 - 0xFFFF)
 * to be mapped below, add them to this array.
 */
static KeySym mappedkeys[] = { -1 };

/*
 * State bits to ignore when matching key or button events.  By default,
 * numlock (Mod2Mask) and keyboard layout (XK_SWITCH_MOD) are ignored.
 */
static uint ignoremod = Mod2Mask|XK_SWITCH_MOD;

/*
 * This is the huge key array which defines all compatibility to the Linux
 * world. Please decide about changes wisely.
 */
static Key key[] = {
    /* keysym           mask            string      appkey appcursor */
    { XK_KP_Home,       ShiftMask,      "\033[2J",       0,   -1},
    { XK_KP_Home,       ShiftMask,      "\033[1;2H",     0,   +1},
    { XK_KP_Home,       XK_ANY_MOD,     "\033[H",        0,   -1},
    { XK_KP_Home,       XK_ANY_MOD,     "\033[1~",       0,   +1},
    { XK_KP_Up,         XK_ANY_MOD,     "\033Ox",       +1,    0},
    { XK_KP_Up,         XK_ANY_MOD,     "\033[A",        0,   -1},
    { XK_KP_Up,         XK_ANY_MOD,     "\033OA",        0,   +1},
    { XK_KP_Down,       XK_ANY_MOD,     "\033Or",       +1,    0},
    { XK_KP_Down,       XK_ANY_MOD,     "\033[B",        0,   -1},
    { XK_KP_Down,       XK_ANY_MOD,     "\033OB",        0,   +1},
    { XK_KP_Left,       XK_ANY_MOD,     "\033Ot",       +1,    0},
    { XK_KP_Left,       XK_ANY_MOD,     "\033[D",        0,   -1},
    { XK_KP_Left,       XK_ANY_MOD,     "\033OD",        0,   +1},
    { XK_KP_Right,      XK_ANY_MOD,     "\033Ov",       +1,    0},
    { XK_KP_Right,      XK_ANY_MOD,     "\033[C",        0,   -1},
    { XK_KP_Right,      XK_ANY_MOD,     "\033OC",        0,   +1},
    { XK_KP_Prior,      ShiftMask,      "\033[5;2~",     0,    0},
    { XK_KP_Prior,      XK_ANY_MOD,     "\033[5~",       0,    0},
    { XK_KP_Begin,      XK_ANY_MOD,     "\033[E",        0,    0},
    { XK_KP_End,        ControlMask,    "\033[J",       -1,    0},
    { XK_KP_End,        ControlMask,    "\033[1;5F",    +1,    0},
    { XK_KP_End,        ShiftMask,      "\033[K",       -1,    0},
    { XK_KP_End,        ShiftMask,      "\033[1;2F",    +1,    0},
    { XK_KP_End,        XK_ANY_MOD,     "\033[4~",       0,    0},
    { XK_KP_Next,       ShiftMask,      "\033[6;2~",     0,    0},
    { XK_KP_Next,       XK_ANY_MOD,     "\033[6~",       0,    0},
    { XK_KP_Insert,     ShiftMask,      "\033[2;2~",    +1,    0},
    { XK_KP_Insert,     ShiftMask,      "\033[4l",      -1,    0},
    { XK_KP_Insert,     ControlMask,    "\033[L",       -1,    0},
    { XK_KP_Insert,     ControlMask,    "\033[2;5~",    +1,    0},
    { XK_KP_Insert,     XK_ANY_MOD,     "\033[4h",      -1,    0},
    { XK_KP_Insert,     XK_ANY_MOD,     "\033[2~",      +1,    0},
    { XK_KP_Delete,     ControlMask,    "\033[M",       -1,    0},
    { XK_KP_Delete,     ControlMask,    "\033[3;5~",    +1,    0},
    { XK_KP_Delete,     ShiftMask,      "\033[2K",      -1,    0},
    { XK_KP_Delete,     ShiftMask,      "\033[3;2~",    +1,    0},
    { XK_KP_Delete,     XK_ANY_MOD,     "\033[P",       -1,    0},
    { XK_KP_Delete,     XK_ANY_MOD,     "\033[3~",      +1,    0},
    { XK_KP_Multiply,   XK_ANY_MOD,     "\033Oj",       +2,    0},
    { XK_KP_Add,        XK_ANY_MOD,     "\033Ok",       +2,    0},
    { XK_KP_Enter,      XK_ANY_MOD,     "\033OM",       +2,    0},
    { XK_KP_Enter,      XK_ANY_MOD,     "\r",           -1,    0},
    { XK_KP_Subtract,   XK_ANY_MOD,     "\033Om",       +2,    0},
    { XK_KP_Decimal,    XK_ANY_MOD,     "\033On",       +2,    0},
    { XK_KP_Divide,     XK_ANY_MOD,     "\033Oo",       +2,    0},
    { XK_KP_0,          XK_ANY_MOD,     "\033Op",       +2,    0},
    { XK_KP_1,          XK_ANY_MOD,     "\033Oq",       +2,    0},
    { XK_KP_2,          XK_ANY_MOD,     "\033Or",       +2,    0},
    { XK_KP_3,          XK_ANY_MOD,     "\033Os",       +2,    0},
    { XK_KP_4,          XK_ANY_MOD,     "\033Ot",       +2,    0},
    { XK_KP_5,          XK_ANY_MOD,     "\033Ou",       +2,    0},
    { XK_KP_6,          XK_ANY_MOD,     "\033Ov",       +2,    0},
    { XK_KP_7,          XK_ANY_MOD,     "\033Ow",       +2,    0},
    { XK_KP_8,          XK_ANY_MOD,     "\033Ox",       +2,    0},
    { XK_KP_9,          XK_ANY_MOD,     "\033Oy",       +2,    0},
    { XK_Up,            ShiftMask,      "\033[1;2A",     0,    0},
    { XK_Up,            Mod1Mask,       "\033[1;3A",     0,    0},
    { XK_Up,         ShiftMask|Mod1Mask,"\033[1;4A",     0,    0},
    { XK_Up,            ControlMask,    "\033[1;5A",     0,    0},
    { XK_Up,      ShiftMask|ControlMask,"\033[1;6A",     0,    0},
    { XK_Up,       ControlMask|Mod1Mask,"\033[1;7A",     0,    0},
    { XK_Up,ShiftMask|ControlMask|Mod1Mask,"\033[1;8A",  0,    0},
    { XK_Up,            XK_ANY_MOD,     "\033[A",        0,   -1},
    { XK_Up,            XK_ANY_MOD,     "\033OA",        0,   +1},
    { XK_Down,          ShiftMask,      "\033[1;2B",     0,    0},
    { XK_Down,          Mod1Mask,       "\033[1;3B",     0,    0},
    { XK_Down,       ShiftMask|Mod1Mask,"\033[1;4B",     0,    0},
    { XK_Down,          ControlMask,    "\033[1;5B",     0,    0},
    { XK_Down,    ShiftMask|ControlMask,"\033[1;6B",     0,    0},
    { XK_Down,     ControlMask|Mod1Mask,"\033[1;7B",     0,    0},
    { XK_Down,ShiftMask|ControlMask|Mod1Mask,"\033[1;8B",0,    0},
    { XK_Down,          XK_ANY_MOD,     "\033[B",        0,   -1},
    { XK_Down,          XK_ANY_MOD,     "\033OB",        0,   +1},
    { XK_Left,          ShiftMask,      "\033[1;2D",     0,    0},
    { XK_Left,          Mod1Mask,       "\033[1;3D",     0,    0},
    { XK_Left,       ShiftMask|Mod1Mask,"\033[1;4D",     0,    0},
    { XK_Left,          ControlMask,    "\033[1;5D",     0,    0},
    { XK_Left,    ShiftMask|ControlMask,"\033[1;6D",     0,    0},
    { XK_Left,     ControlMask|Mod1Mask,"\033[1;7D",     0,    0},
    { XK_Left,ShiftMask|ControlMask|Mod1Mask,"\033[1;8D",0,    0},
    { XK_Left,          XK_ANY_MOD,     "\033[D",        0,   -1},
    { XK_Left,          XK_ANY_MOD,     "\033OD",        0,   +1},
    { XK_Right,         ShiftMask,      "\033[1;2C",     0,    0},
    { XK_Right,         Mod1Mask,       "\033[1;3C",     0,    0},
    { XK_Right,      ShiftMask|Mod1Mask,"\033[1;4C",     0,    0},
    { XK_Right,         ControlMask,    "\033[1;5C",     0,    0},
    { XK_Right,   ShiftMask|ControlMask,"\033[1;6C",     0,    0},
    { XK_Right,    ControlMask|Mod1Mask,"\033[1;7C",     0,    0},
    { XK_Right,ShiftMask|ControlMask|Mod1Mask,"\033[1;8C",0,   0},
    { XK_Right,         XK_ANY_MOD,     "\033[C",        0,   -1},
    { XK_Right,         XK_ANY_MOD,     "\033OC",        0,   +1},
    { XK_ISO_Left_Tab,  ShiftMask,      "\033[Z",        0,    0},
    { XK_Return,        Mod1Mask,       "\033\r",        0,    0},
    { XK_Return,        XK_ANY_MOD,     "\r",            0,    0},
    { XK_Insert,        ShiftMask,      "\033[4l",      -1,    0},
    { XK_Insert,        ShiftMask,      "\033[2;2~",    +1,    0},
    { XK_Insert,        ControlMask,    "\033[L",       -1,    0},
    { XK_Insert,        ControlMask,    "\033[2;5~",    +1,    0},
    { XK_Insert,        XK_ANY_MOD,     "\033[4h",      -1,    0},
    { XK_Insert,        XK_ANY_MOD,     "\033[2~",      +1,    0},
    { XK_Delete,        ControlMask,    "\033[M",       -1,    0},
    { XK_Delete,        ControlMask,    "\033[3;5~",    +1,    0},
    { XK_Delete,        ShiftMask,      "\033[2K",      -1,    0},
    { XK_Delete,        ShiftMask,      "\033[3;2~",    +1,    0},
    { XK_Delete,        XK_ANY_MOD,     "\033[P",       -1,    0},
    { XK_Delete,        XK_ANY_MOD,     "\033[3~",      +1,    0},
    { XK_BackSpace,     XK_NO_MOD,      "\177",          0,    0},
    { XK_BackSpace,     Mod1Mask,       "\033\177",      0,    0},
    { XK_Home,          ShiftMask,      "\033[2J",       0,   -1},
    { XK_Home,          ShiftMask,      "\033[1;2H",     0,   +1},
    { XK_Home,          XK_ANY_MOD,     "\033[H",        0,   -1},
    { XK_Home,          XK_ANY_MOD,     "\033[1~",       0,   +1},
    { XK_End,           ControlMask,    "\033[J",       -1,    0},
    { XK_End,           ControlMask,    "\033[1;5F",    +1,    0},
    { XK_End,           ShiftMask,      "\033[K",       -1,    0},
    { XK_End,           ShiftMask,      "\033[1;2F",    +1,    0},
    { XK_End,           XK_ANY_MOD,     "\033[4~",       0,    0},
    { XK_Prior,         ControlMask,    "\033[5;5~",     0,    0},
    { XK_Prior,         ShiftMask,      "\033[5;2~",     0,    0},
    { XK_Prior,         XK_ANY_MOD,     "\033[5~",       0,    0},
    { XK_Next,          ControlMask,    "\033[6;5~",     0,    0},
    { XK_Next,          ShiftMask,      "\033[6;2~",     0,    0},
    { XK_Next,          XK_ANY_MOD,     "\033[6~",       0,    0},
    { XK_F1,            XK_NO_MOD,      "\033OP" ,       0,    0},
    { XK_F1, /* F13 */  ShiftMask,      "\033[1;2P",     0,    0},
    { XK_F1, /* F25 */  ControlMask,    "\033[1;5P",     0,    0},
    { XK_F1, /* F37 */  Mod4Mask,       "\033[1;6P",     0,    0},
    { XK_F1, /* F49 */  Mod1Mask,       "\033[1;3P",     0,    0},
    { XK_F1, /* F61 */  Mod3Mask,       "\033[1;4P",     0,    0},
    { XK_F2,            XK_NO_MOD,      "\033OQ" ,       0,    0},
    { XK_F2, /* F14 */  ShiftMask,      "\033[1;2Q",     0,    0},
    { XK_F2, /* F26 */  ControlMask,    "\033[1;5Q",     0,    0},
    { XK_F2, /* F38 */  Mod4Mask,       "\033[1;6Q",     0,    0},
    { XK_F2, /* F50 */  Mod1Mask,       "\033[1;3Q",     0,    0},
    { XK_F2, /* F62 */  Mod3Mask,       "\033[1;4Q",     0,    0},
    { XK_F3,            XK_NO_MOD,      "\033OR" ,       0,    0},
    { XK_F3, /* F15 */  ShiftMask,      "\033[1;2R",     0,    0},
    { XK_F3, /* F27 */  ControlMask,    "\033[1;5R",     0,    0},
    { XK_F3, /* F39 */  Mod4Mask,       "\033[1;6R",     0,    0},
    { XK_F3, /* F51 */  Mod1Mask,       "\033[1;3R",     0,    0},
    { XK_F3, /* F63 */  Mod3Mask,       "\033[1;4R",     0,    0},
    { XK_F4,            XK_NO_MOD,      "\033OS" ,       0,    0},
    { XK_F4, /* F16 */  ShiftMask,      "\033[1;2S",     0,    0},
    { XK_F4, /* F28 */  ControlMask,    "\033[1;5S",     0,    0},
    { XK_F4, /* F40 */  Mod4Mask,       "\033[1;6S",     0,    0},
    { XK_F4, /* F52 */  Mod1Mask,       "\033[1;3S",     0,    0},
    { XK_F5,            XK_NO_MOD,      "\033[15~",      0,    0},
    { XK_F5, /* F17 */  ShiftMask,      "\033[15;2~",    0,    0},
    { XK_F5, /* F29 */  ControlMask,    "\033[15;5~",    0,    0},
    { XK_F5, /* F41 */  Mod4Mask,       "\033[15;6~",    0,    0},
    { XK_F5, /* F53 */  Mod1Mask,       "\033[15;3~",    0,    0},
    { XK_F6,            XK_NO_MOD,      "\033[17~",      0,    0},
    { XK_F6, /* F18 */  ShiftMask,      "\033[17;2~",    0,    0},
    { XK_F6, /* F30 */  ControlMask,    "\033[17;5~",    0,    0},
    { XK_F6, /* F42 */  Mod4Mask,       "\033[17;6~",    0,    0},
    { XK_F6, /* F54 */  Mod1Mask,       "\033[17;3~",    0,    0},
    { XK_F7,            XK_NO_MOD,      "\033[18~",      0,    0},
    { XK_F7, /* F19 */  ShiftMask,      "\033[18;2~",    0,    0},
    { XK_F7, /* F31 */  ControlMask,    "\033[18;5~",    0,    0},
    { XK_F7, /* F43 */  Mod4Mask,       "\033[18;6~",    0,    0},
    { XK_F7, /* F55 */  Mod1Mask,       "\033[18;3~",    0,    0},
    { XK_F8,            XK_NO_MOD,      "\033[19~",      0,    0},
    { XK_F8, /* F20 */  ShiftMask,      "\033[19;2~",    0,    0},
    { XK_F8, /* F32 */  ControlMask,    "\033[19;5~",    0,    0},
    { XK_F8, /* F44 */  Mod4Mask,       "\033[19;6~",    0,    0},
    { XK_F8, /* F56 */  Mod1Mask,       "\033[19;3~",    0,    0},
    { XK_F9,            XK_NO_MOD,      "\033[20~",      0,    0},
    { XK_F9, /* F21 */  ShiftMask,      "\033[20;2~",    0,    0},
    { XK_F9, /* F33 */  ControlMask,    "\033[20;5~",    0,    0},
    { XK_F9, /* F45 */  Mod4Mask,       "\033[20;6~",    0,    0},
    { XK_F9, /* F57 */  Mod1Mask,       "\033[20;3~",    0,    0},
    { XK_F10,           XK_NO_MOD,      "\033[21~",      0,    0},
    { XK_F10, /* F22 */ ShiftMask,      "\033[21;2~",    0,    0},
    { XK_F10, /* F34 */ ControlMask,    "\033[21;5~",    0,    0},
    { XK_F10, /* F46 */ Mod4Mask,       "\033[21;6~",    0,    0},
    { XK_F10, /* F58 */ Mod1Mask,       "\033[21;3~",    0,    0},
    { XK_F11,           XK_NO_MOD,      "\033[23~",      0,    0},
    { XK_F11, /* F23 */ ShiftMask,      "\033[23;2~",    0,    0},
    { XK_F11, /* F35 */ ControlMask,    "\033[23;5~",    0,    0},
    { XK_F11, /* F47 */ Mod4Mask,       "\033[23;6~",    0,    0},
    { XK_F11, /* F59 */ Mod1Mask,       "\033[23;3~",    0,    0},
    { XK_F12,           XK_NO_MOD,      "\033[24~",      0,    0},
    { XK_F12, /* F24 */ ShiftMask,      "\033[24;2~",    0,    0},
    { XK_F12, /* F36 */ ControlMask,    "\033[24;5~",    0,    0},
    { XK_F12, /* F48 */ Mod4Mask,       "\033[24;6~",    0,    0},
    { XK_F12, /* F60 */ Mod1Mask,       "\033[24;3~",    0,    0},
    { XK_F13,           XK_NO_MOD,      "\033[1;2P",     0,    0},
    { XK_F14,           XK_NO_MOD,      "\033[1;2Q",     0,    0},
    { XK_F15,           XK_NO_MOD,      "\033[1;2R",     0,    0},
    { XK_F16,           XK_NO_MOD,      "\033[1;2S",     0,    0},
    { XK_F17,           XK_NO_MOD,      "\033[15;2~",    0,    0},
    { XK_F18,           XK_NO_MOD,      "\033[17;2~",    0,    0},
    { XK_F19,           XK_NO_MOD,      "\033[18;2~",    0,    0},
    { XK_F20,           XK_NO_MOD,      "\033[19;2~",    0,    0},
    { XK_F21,           XK_NO_MOD,      "\033[20;2~",    0,    0},
    { XK_F22,           XK_NO_MOD,      "\033[21;2~",    0,    0},
    { XK_F23,           XK_NO_MOD,      "\033[23;2~",    0,    0},
    { XK_F24,           XK_NO_MOD,      "\033[24;2~",    0,    0},
    { XK_F25,           XK_NO_MOD,      "\033[1;5P",     0,    0},
    { XK_F26,           XK_NO_MOD,      "\033[1;5Q",     0,    0},
    { XK_F27,           XK_NO_MOD,      "\033[1;5R",     0,    0},
    { XK_F28,           XK_NO_MOD,      "\033[1;5S",     0,    0},
    { XK_F29,           XK_NO_MOD,      "\033[15;5~",    0,    0},
    { XK_F30,           XK_NO_MOD,      "\033[17;5~",    0,    0},
    { XK_F31,           XK_NO_MOD,      "\033[18;5~",    0,    0},
    { XK_F32,           XK_NO_MOD,      "\033[19;5~",    0,    0},
    { XK_F33,           XK_NO_MOD,      "\033[20;5~",    0,    0},
    { XK_F34,           XK_NO_MOD,      "\033[21;5~",    0,    0},
    { XK_F35,           XK_NO_MOD,      "\033[23;5~",    0,    0},
};

/*
 * Printable characters in ASCII, used to estimate the advance width
 * of single wide characters.
 */
static char ascii_printable[] =
    " !\"#$%&'()*+,-./0123456789:;<=>?"
    "@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_"
    "`abcdefghijklmnopqrstuvwxyz{|}~";

/* macros */
#define IS_SET(flag)            ((win.mode & (flag)) != 0)

typedef XftDraw *Draw;
typedef XftColor Color;
typedef XftGlyphFontSpec GlyphFontSpec;

/* Purely graphic info */
typedef struct {
    int tw, th; /* tty width and height */
    int w, h; /* window width and height */
    int ch; /* char height */
    int cw; /* char width  */
    int mode; /* window state/mode flags */
    int cursor; /* cursor style */
} TermWindow;

typedef struct {
    Display *dpy;
    Colormap cmap;
    Window win;
    Drawable buf;
    GlyphFontSpec *specbuf; /* font spec buffer used for rendering */
    Atom wmdeletewin, netwmpid;
    struct {
        XIM xim;
        XIC xic;
        XPoint spot;
        XVaNestedList spotlist;
    } ime;
    Draw draw;
    Visual *vis;
    XSetWindowAttributes attrs;
    int scr;
} XWindow;

/* Font structure */
#define Font Font_
typedef struct {
    int height;
    int width;
    int ascent;
    int descent;
    int badslant;
    int badweight;
    short lbearing;
    short rbearing;
    XftFont *match;
    FcFontSet *set;
    FcPattern *pattern;
} Font;

/* Drawing Context */
typedef struct {
    Color *col;
    size_t collen;
    Font font, bfont, ifont, ibfont;
    GC gc;
} DC;

static inline ushort sixd_to_16bit(int);
static int xmakeglyphfontspecs(XftGlyphFontSpec *, const Glyph *, int, int, int);
static void xdrawglyphfontspecs(const XftGlyphFontSpec *, Glyph, int, int, int);
static void xdrawglyph(Glyph, int, int);
static void xclear(int, int, int, int);
static int ximopen(Display *);
static void ximinstantiate(Display *, XPointer, XPointer);
static void ximdestroy(XIM, XPointer, XPointer);
static int xicdestroy(XIC, XPointer, XPointer);
static void xinit(int, int);
static void xhints(void);
static int xloadcolor(int, const char *, Color *);
static int xloadfont(Font *, FcPattern *);
static void xloadfonts(const char *);
static void xsetenv(void);

static void expose(XEvent *);
static void visibility(XEvent *);
static void unmap(XEvent *);
static void kpress(XEvent *);
static void cmessage(XEvent *);
static void focus(XEvent *);
static char *kmap(KeySym, uint);
static int match(uint, uint);

static void execsh(char *);
static void sigchld(int);
static int ttynew(char *);
static size_t ttyread(void);
static void ttyresize(void);
static void ttyhangup(void);
static void run(void);

static void (*handler[LASTEvent])(XEvent *) = {
    [KeyPress] = kpress,
    [ClientMessage] = cmessage,
    [VisibilityNotify] = visibility,
    [UnmapNotify] = unmap,
    [Expose] = expose,
    [FocusIn] = focus,
    [FocusOut] = focus,
};

/* Globals */
static DC dc;
static XWindow xw;
static TermWindow win;
static int cmdfd;
static pid_t pid;

/* Font Ring Cache */
enum {
    FRC_NORMAL,
    FRC_ITALIC,
    FRC_BOLD,
    FRC_ITALICBOLD
};

typedef struct {
    XftFont *font;
    int flags;
    Rune unicodep;
} Fontcache;

/* Fontcache is an array now. A new font will be appended to the array. */
static Fontcache *frc = NULL;
static int frclen = 0;
static int frccap = 0;
static double usedfontsize = 0;

void
numlock(const Arg *dummy)
{
    win.mode ^= MODE_NUMLOCK;
}

ushort
sixd_to_16bit(int x)
{
    return x == 0 ? 0 : 0x3737 + 0x2828 * x;
}

int
xloadcolor(int i, const char *name, Color *ncolor)
{
    XRenderColor color = { .alpha = 0xffff };

    if (!name) {
        if (BETWEEN(i, 16, 255)) { /* 256 color */
            if (i < 6*6*6+16) { /* same colors as xterm */
                color.red   = sixd_to_16bit( ((i-16)/36)%6 );
                color.green = sixd_to_16bit( ((i-16)/6) %6 );
                color.blue  = sixd_to_16bit( ((i-16)/1) %6 );
            } else { /* greyscale */
                color.red = 0x0808 + 0x0a0a * (i - (6*6*6+16));
                color.green = color.blue = color.red;
            }
            return XftColorAllocValue(xw.dpy, xw.vis,
                                      xw.cmap, &color, ncolor);
        } else
            name = colorname[i];
    }

    return XftColorAllocName(xw.dpy, xw.vis, xw.cmap, name, ncolor);
}

void
xloadcols(void)
{
    int i;
    static int loaded;
    Color *cp;

    if (loaded) {
        for (cp = dc.col; cp < &dc.col[dc.collen]; ++cp)
            XftColorFree(xw.dpy, xw.vis, xw.cmap, cp);
    } else {
        dc.collen = MAX(LEN(colorname), 256);
        dc.col = xmalloc(dc.collen * sizeof(Color));
    }

    for (i = 0; i < dc.collen; i++)
        if (!xloadcolor(i, NULL, &dc.col[i])) {
            if (colorname[i])
                die("could not allocate color '%s'\n", colorname[i]);
            else
                die("could not allocate color %d\n", i);
        }
    loaded = 1;
}

int
xgetcolor(int x, unsigned char *r, unsigned char *g, unsigned char *b)
{
    if (!BETWEEN(x, 0, dc.collen - 1))
        return 1;

    *r = dc.col[x].color.red >> 8;
    *g = dc.col[x].color.green >> 8;
    *b = dc.col[x].color.blue >> 8;

    return 0;
}

int
xsetcolorname(int x, const char *name)
{
    Color ncolor;

    if (!BETWEEN(x, 0, dc.collen - 1))
        return 1;

    if (!xloadcolor(x, name, &ncolor))
        return 1;

    XftColorFree(xw.dpy, xw.vis, xw.cmap, &dc.col[x]);
    dc.col[x] = ncolor;

    return 0;
}

/*
 * Absolute coordinates.
 */
void
xclear(int x1, int y1, int x2, int y2)
{
    XftDrawRect(xw.draw,
            &dc.col[IS_SET(MODE_REVERSE)? defaultfg : defaultbg],
            x1, y1, x2-x1, y2-y1);
}

void
xhints(void)
{
    XWMHints wm = {.flags = InputHint, .input = 1};
    XSizeHints *sizeh;

    sizeh = XAllocSizeHints();

    sizeh->flags = PMinSize | PMaxSize;
    sizeh->min_width = sizeh->max_width = win.w;
    sizeh->min_height = sizeh->max_height = win.h;

    XSetWMProperties(xw.dpy, xw.win, NULL, NULL, NULL, 0, sizeh, &wm, NULL);
    XFree(sizeh);
}

int
xloadfont(Font *f, FcPattern *pattern)
{
    FcPattern *configured;
    FcPattern *match;
    FcResult result;
    XGlyphInfo extents;
    int wantattr, haveattr;

    /*
     * Manually configure instead of calling XftMatchFont
     * so that we can use the configured pattern for
     * "missing glyph" lookups.
     */
    configured = FcPatternDuplicate(pattern);
    if (!configured)
        return 1;

    FcConfigSubstitute(NULL, configured, FcMatchPattern);
    XftDefaultSubstitute(xw.dpy, xw.scr, configured);

    match = FcFontMatch(NULL, configured, &result);
    if (!match) {
        FcPatternDestroy(configured);
        return 1;
    }

    if (!(f->match = XftFontOpenPattern(xw.dpy, match))) {
        FcPatternDestroy(configured);
        FcPatternDestroy(match);
        return 1;
    }

    if ((XftPatternGetInteger(pattern, "slant", 0, &wantattr) ==
        XftResultMatch)) {
        /*
         * Check if xft was unable to find a font with the appropriate
         * slant but gave us one anyway. Try to mitigate.
         */
        if ((XftPatternGetInteger(f->match->pattern, "slant", 0,
            &haveattr) != XftResultMatch) || haveattr < wantattr) {
            f->badslant = 1;
            fputs("font slant does not match\n", stderr);
        }
    }

    if ((XftPatternGetInteger(pattern, "weight", 0, &wantattr) ==
        XftResultMatch)) {
        if ((XftPatternGetInteger(f->match->pattern, "weight", 0,
            &haveattr) != XftResultMatch) || haveattr != wantattr) {
            f->badweight = 1;
            fputs("font weight does not match\n", stderr);
        }
    }

    XftTextExtentsUtf8(xw.dpy, f->match,
        (const FcChar8 *) ascii_printable,
        strlen(ascii_printable), &extents);

    f->set = NULL;
    f->pattern = configured;

    f->ascent = f->match->ascent;
    f->descent = f->match->descent;
    f->lbearing = 0;
    f->rbearing = f->match->max_advance_width;

    f->height = f->ascent + f->descent;
    f->width = DIVCEIL(extents.xOff, strlen(ascii_printable));

    return 0;
}

void
xloadfonts(const char *fontstr)
{
    FcPattern *pattern;
    double fontval;

    if (fontstr[0] == '-')
        pattern = XftXlfdParse(fontstr, False, False);
    else
        pattern = FcNameParse((const FcChar8 *)fontstr);

    if (!pattern)
        die("can't open font %s\n", fontstr);

    if (FcPatternGetDouble(pattern, FC_PIXEL_SIZE, 0, &fontval) ==
            FcResultMatch) {
        usedfontsize = fontval;
    } else if (FcPatternGetDouble(pattern, FC_SIZE, 0, &fontval) ==
            FcResultMatch) {
        usedfontsize = -1;
    } else {
        /*
         * Default font size is 12, if none given. This is to
         * have a known usedfontsize value.
         */
        FcPatternAddDouble(pattern, FC_PIXEL_SIZE, 12);
        usedfontsize = 12;
    }

    if (xloadfont(&dc.font, pattern))
        die("can't open font %s\n", fontstr);

    if (usedfontsize < 0) {
        FcPatternGetDouble(dc.font.match->pattern,
                           FC_PIXEL_SIZE, 0, &fontval);
        usedfontsize = fontval;
    }

    /* Setting character width and height. */
    win.cw = ceilf(dc.font.width * cwscale);
    win.ch = ceilf(dc.font.height * chscale);

    FcPatternDel(pattern, FC_SLANT);
    FcPatternAddInteger(pattern, FC_SLANT, FC_SLANT_ITALIC);
    if (xloadfont(&dc.ifont, pattern))
        die("can't open font %s\n", fontstr);

    FcPatternDel(pattern, FC_WEIGHT);
    FcPatternAddInteger(pattern, FC_WEIGHT, FC_WEIGHT_BOLD);
    if (xloadfont(&dc.ibfont, pattern))
        die("can't open font %s\n", fontstr);

    FcPatternDel(pattern, FC_SLANT);
    FcPatternAddInteger(pattern, FC_SLANT, FC_SLANT_ROMAN);
    if (xloadfont(&dc.bfont, pattern))
        die("can't open font %s\n", fontstr);

    FcPatternDestroy(pattern);
}

int
ximopen(Display *dpy)
{
    XIMCallback imdestroy = { .client_data = NULL, .callback = ximdestroy };
    XICCallback icdestroy = { .client_data = NULL, .callback = xicdestroy };

    xw.ime.xim = XOpenIM(xw.dpy, NULL, NULL, NULL);
    if (xw.ime.xim == NULL)
        return 0;

    if (XSetIMValues(xw.ime.xim, XNDestroyCallback, &imdestroy, NULL))
        fprintf(stderr, "XSetIMValues: "
                        "Could not set XNDestroyCallback.\n");

    xw.ime.spotlist = XVaCreateNestedList(0, XNSpotLocation, &xw.ime.spot,
                                          NULL);

    if (xw.ime.xic == NULL) {
        xw.ime.xic = XCreateIC(xw.ime.xim, XNInputStyle,
                               XIMPreeditNothing | XIMStatusNothing,
                               XNClientWindow, xw.win,
                               XNDestroyCallback, &icdestroy,
                               NULL);
    }
    if (xw.ime.xic == NULL)
        fprintf(stderr, "XCreateIC: Could not create input context.\n");

    return 1;
}

void
ximinstantiate(Display *dpy, XPointer client, XPointer call)
{
    if (ximopen(dpy))
        XUnregisterIMInstantiateCallback(xw.dpy, NULL, NULL, NULL,
                                         ximinstantiate, NULL);
}

void
ximdestroy(XIM xim, XPointer client, XPointer call)
{
    xw.ime.xim = NULL;
    XRegisterIMInstantiateCallback(xw.dpy, NULL, NULL, NULL,
                                   ximinstantiate, NULL);
    XFree(xw.ime.spotlist);
}

int
xicdestroy(XIC xim, XPointer client, XPointer call)
{
    xw.ime.xic = NULL;
    return 1;
}

void
xinit(int cols, int rows)
{
    XGCValues gcvalues;
    pid_t thispid = getpid();

    if (!(xw.dpy = XOpenDisplay(NULL)))
        die("can't open display\n");
    xw.scr = XDefaultScreen(xw.dpy);
    xw.vis = XDefaultVisual(xw.dpy, xw.scr);

    /* font */
    if (!FcInit())
        die("could not init fontconfig.\n");

    xloadfonts(font);

    /* colors */
    xw.cmap = XDefaultColormap(xw.dpy, xw.scr);
    xloadcols();

    win.tw = cols * win.cw;
    win.th = rows * win.ch;
    win.w = 2 * borderpx + win.tw;
    win.h = 2 * borderpx + win.th;

    /* Events */
    xw.attrs.background_pixel = dc.col[defaultbg].pixel;
    xw.attrs.border_pixel = dc.col[defaultbg].pixel;
    xw.attrs.bit_gravity = NorthWestGravity;
    xw.attrs.event_mask = FocusChangeMask | KeyPressMask | KeyReleaseMask
        | ExposureMask | VisibilityChangeMask | StructureNotifyMask;
    xw.attrs.colormap = xw.cmap;

    xw.win = XCreateWindow(xw.dpy, XRootWindow(xw.dpy, xw.scr), 0, 0,
            win.w, win.h, 0, XDefaultDepth(xw.dpy, xw.scr), InputOutput,
            xw.vis, CWBackPixel | CWBorderPixel | CWBitGravity
            | CWEventMask | CWColormap, &xw.attrs);

    memset(&gcvalues, 0, sizeof(gcvalues));
    gcvalues.graphics_exposures = False;
    dc.gc = XCreateGC(xw.dpy, xw.win, GCGraphicsExposures,
            &gcvalues);
    xw.buf = XCreatePixmap(xw.dpy, xw.win, win.w, win.h,
            DefaultDepth(xw.dpy, xw.scr));
    XSetForeground(xw.dpy, dc.gc, dc.col[defaultbg].pixel);
    XFillRectangle(xw.dpy, xw.buf, dc.gc, 0, 0, win.w, win.h);

    /* font spec buffer */
    xw.specbuf = xmalloc(cols * sizeof(GlyphFontSpec));

    /* Xft rendering context */
    xw.draw = XftDrawCreate(xw.dpy, xw.buf, xw.vis, xw.cmap);

    /* input methods */
    if (!ximopen(xw.dpy)) {
        XRegisterIMInstantiateCallback(xw.dpy, NULL, NULL, NULL,
                                           ximinstantiate, NULL);
    }

    xw.wmdeletewin = XInternAtom(xw.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(xw.dpy, xw.win, &xw.wmdeletewin, 1);

    xw.netwmpid = XInternAtom(xw.dpy, "_NET_WM_PID", False);
    XChangeProperty(xw.dpy, xw.win, xw.netwmpid, XA_CARDINAL, 32,
            PropModeReplace, (uchar *)&thispid, 1);

    win.mode = MODE_NUMLOCK;
    xhints();
    XMapWindow(xw.dpy, xw.win);
    XSync(xw.dpy, False);
}

int
xmakeglyphfontspecs(XftGlyphFontSpec *specs, const Glyph *glyphs, int len, int x, int y)
{
    float winx = borderpx + x * win.cw, winy = borderpx + y * win.ch, xp, yp;
    ushort mode, prevmode = USHRT_MAX;
    Font *font = &dc.font;
    int frcflags = FRC_NORMAL;
    float runewidth = win.cw;
    Rune rune;
    FT_UInt glyphidx;
    FcResult fcres;
    FcPattern *fcpattern, *fontpattern;
    FcFontSet *fcsets[] = { NULL };
    FcCharSet *fccharset;
    int i, f, numspecs = 0;

    for (i = 0, xp = winx, yp = winy + font->ascent; i < len; ++i) {
        /* Fetch rune and mode for current glyph. */
        rune = glyphs[i].u;
        mode = glyphs[i].mode;

        /* Skip dummy wide-character spacing. */
        if (mode == ATTR_WDUMMY)
            continue;

        /* Determine font for glyph if different from previous glyph. */
        if (prevmode != mode) {
            prevmode = mode;
            font = &dc.font;
            frcflags = FRC_NORMAL;
            runewidth = win.cw * ((mode & ATTR_WIDE) ? 2.0f : 1.0f);
            if ((mode & ATTR_ITALIC) && (mode & ATTR_BOLD)) {
                font = &dc.ibfont;
                frcflags = FRC_ITALICBOLD;
            } else if (mode & ATTR_ITALIC) {
                font = &dc.ifont;
                frcflags = FRC_ITALIC;
            } else if (mode & ATTR_BOLD) {
                font = &dc.bfont;
                frcflags = FRC_BOLD;
            }
            yp = winy + font->ascent;
        }

        /* Lookup character index with default font. */
        glyphidx = XftCharIndex(xw.dpy, font->match, rune);
        if (glyphidx) {
            specs[numspecs].font = font->match;
            specs[numspecs].glyph = glyphidx;
            specs[numspecs].x = (short)xp;
            specs[numspecs].y = (short)yp;
            xp += runewidth;
            numspecs++;
            continue;
        }

        /* Fallback on font cache, search the font cache for match. */
        for (f = 0; f < frclen; f++) {
            glyphidx = XftCharIndex(xw.dpy, frc[f].font, rune);
            /* Everything correct. */
            if (glyphidx && frc[f].flags == frcflags)
                break;
            /* We got a default font for a not found glyph. */
            if (!glyphidx && frc[f].flags == frcflags
                    && frc[f].unicodep == rune) {
                break;
            }
        }

        /* Nothing was found. Use fontconfig to find matching font. */
        if (f >= frclen) {
            if (!font->set)
                font->set = FcFontSort(0, font->pattern,
                                       1, 0, &fcres);
            fcsets[0] = font->set;

            /*
             * Nothing was found in the cache. Now use
             * some dozen of Fontconfig calls to get the
             * font for one single character.
             *
             * Xft and fontconfig are design failures.
             */
            fcpattern = FcPatternDuplicate(font->pattern);
            fccharset = FcCharSetCreate();

            FcCharSetAddChar(fccharset, rune);
            FcPatternAddCharSet(fcpattern, FC_CHARSET,
                    fccharset);
            FcPatternAddBool(fcpattern, FC_SCALABLE, 1);

            FcConfigSubstitute(0, fcpattern,
                    FcMatchPattern);
            FcDefaultSubstitute(fcpattern);

            fontpattern = FcFontSetMatch(0, fcsets, 1,
                    fcpattern, &fcres);

            /* Allocate memory for the new cache entry. */
            if (frclen >= frccap) {
                frccap += 16;
                frc = xrealloc(frc, frccap * sizeof(Fontcache));
            }

            frc[frclen].font = XftFontOpenPattern(xw.dpy,
                    fontpattern);
            if (!frc[frclen].font)
                die("XftFontOpenPattern failed seeking fallback font: %s\n",
                    strerror(errno));
            frc[frclen].flags = frcflags;
            frc[frclen].unicodep = rune;

            glyphidx = XftCharIndex(xw.dpy, frc[frclen].font, rune);

            f = frclen;
            frclen++;

            FcPatternDestroy(fcpattern);
            FcCharSetDestroy(fccharset);
        }

        specs[numspecs].font = frc[f].font;
        specs[numspecs].glyph = glyphidx;
        specs[numspecs].x = (short)xp;
        specs[numspecs].y = (short)yp;
        xp += runewidth;
        numspecs++;
    }

    return numspecs;
}

void
xdrawglyphfontspecs(const XftGlyphFontSpec *specs, Glyph base, int len, int x, int y)
{
    int charlen = len * ((base.mode & ATTR_WIDE) ? 2 : 1);
    int winx = borderpx + x * win.cw, winy = borderpx + y * win.ch,
        width = charlen * win.cw;
    Color *fg, *bg, *temp, revfg, revbg;
    XRenderColor colfg, colbg;
    XRectangle r;

    /* Fallback on color display for attributes not supported by the font */
    if (base.mode & ATTR_ITALIC && base.mode & ATTR_BOLD) {
        if (dc.ibfont.badslant || dc.ibfont.badweight)
            base.fg = defaultattr;
    } else if ((base.mode & ATTR_ITALIC && dc.ifont.badslant) ||
        (base.mode & ATTR_BOLD && dc.bfont.badweight)) {
        base.fg = defaultattr;
    }

    fg = &dc.col[base.fg];
    bg = &dc.col[base.bg];

    /* Change basic system colors [0-7] to bright system colors [8-15] */
    if ((base.mode & ATTR_BOLD_FAINT) == ATTR_BOLD && BETWEEN(base.fg, 0, 7))
        fg = &dc.col[base.fg + 8];

    if (IS_SET(MODE_REVERSE)) {
        if (fg == &dc.col[defaultfg]) {
            fg = &dc.col[defaultbg];
        } else {
            colfg.red = ~fg->color.red;
            colfg.green = ~fg->color.green;
            colfg.blue = ~fg->color.blue;
            colfg.alpha = fg->color.alpha;
            XftColorAllocValue(xw.dpy, xw.vis, xw.cmap, &colfg,
                    &revfg);
            fg = &revfg;
        }

        if (bg == &dc.col[defaultbg]) {
            bg = &dc.col[defaultfg];
        } else {
            colbg.red = ~bg->color.red;
            colbg.green = ~bg->color.green;
            colbg.blue = ~bg->color.blue;
            colbg.alpha = bg->color.alpha;
            XftColorAllocValue(xw.dpy, xw.vis, xw.cmap, &colbg,
                    &revbg);
            bg = &revbg;
        }
    }

    if ((base.mode & ATTR_BOLD_FAINT) == ATTR_FAINT) {
        colfg.red = fg->color.red / 2;
        colfg.green = fg->color.green / 2;
        colfg.blue = fg->color.blue / 2;
        colfg.alpha = fg->color.alpha;
        XftColorAllocValue(xw.dpy, xw.vis, xw.cmap, &colfg, &revfg);
        fg = &revfg;
    }

    if (base.mode & ATTR_REVERSE) {
        temp = fg;
        fg = bg;
        bg = temp;
    }

    if (base.mode & ATTR_BLINK && win.mode & MODE_BLINK)
        fg = bg;

    if (base.mode & ATTR_INVISIBLE)
        fg = bg;

    /* Intelligent cleaning up of the borders. */
    if (x == 0) {
        xclear(0, (y == 0)? 0 : winy, borderpx,
            winy + win.ch +
            ((winy + win.ch >= borderpx + win.th)? win.h : 0));
    }
    if (winx + width >= borderpx + win.tw) {
        xclear(winx + width, (y == 0)? 0 : winy, win.w,
            ((winy + win.ch >= borderpx + win.th)? win.h : (winy + win.ch)));
    }
    if (y == 0)
        xclear(winx, 0, winx + width, borderpx);
    if (winy + win.ch >= borderpx + win.th)
        xclear(winx, winy + win.ch, winx + width, win.h);

    /* Clean up the region we want to draw to. */
    XftDrawRect(xw.draw, bg, winx, winy, width, win.ch);

    /* Set the clip region because Xft is sometimes dirty. */
    r.x = 0;
    r.y = 0;
    r.height = win.ch;
    r.width = width;
    XftDrawSetClipRectangles(xw.draw, winx, winy, &r, 1);

    /* Render the glyphs. */
    XftDrawGlyphFontSpec(xw.draw, fg, specs, len);

    /* Render underline and strikethrough. */
    if (base.mode & ATTR_UNDERLINE) {
        XftDrawRect(xw.draw, fg, winx, winy + dc.font.ascent * chscale + 1,
                width, 1);
    }

    if (base.mode & ATTR_STRUCK) {
        XftDrawRect(xw.draw, fg, winx, winy + 2 * dc.font.ascent * chscale / 3,
                width, 1);
    }

    /* Reset clip to none. */
    XftDrawSetClip(xw.draw, 0);
}

void
xdrawglyph(Glyph g, int x, int y)
{
    int numspecs;
    XftGlyphFontSpec spec;

    numspecs = xmakeglyphfontspecs(&spec, &g, 1, x, y);
    xdrawglyphfontspecs(&spec, g, numspecs, x, y);
}

void
xdrawcursor(int cx, int cy, Glyph g, int ox, int oy, Glyph og)
{
    Color drawcol;

    /* remove the old cursor */
    xdrawglyph(og, ox, oy);

    if (IS_SET(MODE_HIDE))
        return;

    /*
     * Select the right color for the right mode.
     */
    g.mode &= ATTR_BOLD|ATTR_ITALIC|ATTR_UNDERLINE|ATTR_STRUCK|ATTR_WIDE;

    if (IS_SET(MODE_REVERSE)) {
        g.mode |= ATTR_REVERSE;
        g.bg = defaultfg;
        drawcol = dc.col[defaultrcs];
        g.fg = defaultcs;
    } else {
        g.fg = defaultbg;
        g.bg = defaultcs;
        drawcol = dc.col[g.bg];
    }

    /* draw the new one */
    switch (win.cursor) {
    case 7: /* st extension */
        g.u = 0x2603; /* snowman (U+2603) */
        /* FALLTHROUGH */
    case 0: /* Blinking Block */
    case 1: /* Blinking Block (Default) */
    case 2: /* Steady Block */
        xdrawglyph(g, cx, cy);
        break;
    case 3: /* Blinking Underline */
    case 4: /* Steady Underline */
        XftDrawRect(xw.draw, &drawcol,
                borderpx + cx * win.cw,
                borderpx + (cy + 1) * win.ch - \
                    cursorthickness,
                win.cw, cursorthickness);
        break;
    case 5: /* Blinking bar */
    case 6: /* Steady bar */
        XftDrawRect(xw.draw, &drawcol,
                borderpx + cx * win.cw,
                borderpx + cy * win.ch,
                cursorthickness, win.ch);
        break;
    }
}

void
xsetenv(void)
{
    char buf[sizeof(long) * 8 + 1];

    snprintf(buf, sizeof(buf), "%lu", xw.win);
    setenv("WINDOWID", buf, 1);
}

int
xstartdraw(void)
{
    return IS_SET(MODE_VISIBLE);
}

void
xdrawline(Line line, int x1, int y1, int x2)
{
    int i, x, ox, numspecs;
    Glyph base, new;
    XftGlyphFontSpec *specs = xw.specbuf;

    numspecs = xmakeglyphfontspecs(specs, &line[x1], x2 - x1, x1, y1);
    i = ox = 0;
    for (x = x1; x < x2 && i < numspecs; x++) {
        new = line[x];
        if (new.mode == ATTR_WDUMMY)
            continue;
        if (i > 0 && ATTRCMP(base, new)) {
            xdrawglyphfontspecs(specs, base, i, ox, y1);
            specs += i;
            numspecs -= i;
            i = 0;
        }
        if (i == 0) {
            ox = x;
            base = new;
        }
        i++;
    }
    if (i > 0)
        xdrawglyphfontspecs(specs, base, i, ox, y1);
}

void
xfinishdraw(void)
{
    XCopyArea(xw.dpy, xw.buf, xw.win, dc.gc, 0, 0, win.w,
            win.h, 0, 0);
    XSetForeground(xw.dpy, dc.gc,
            dc.col[IS_SET(MODE_REVERSE)?
                defaultfg : defaultbg].pixel);
}

void
xximspot(int x, int y)
{
    if (xw.ime.xic == NULL)
        return;

    xw.ime.spot.x = borderpx + x * win.cw;
    xw.ime.spot.y = borderpx + (y + 1) * win.ch;

    XSetICValues(xw.ime.xic, XNPreeditAttributes, xw.ime.spotlist, NULL);
}

void
expose(XEvent *ev)
{
    redraw();
}

void
visibility(XEvent *ev)
{
    XVisibilityEvent *e = &ev->xvisibility;

    MODBIT(win.mode, e->state != VisibilityFullyObscured, MODE_VISIBLE);
}

void
unmap(XEvent *ev)
{
    win.mode &= ~MODE_VISIBLE;
}

void
xsetmode(int set, unsigned int flags)
{
    int mode = win.mode;
    MODBIT(win.mode, set, flags);
    if ((win.mode & MODE_REVERSE) != (mode & MODE_REVERSE))
        redraw();
}

int
xsetcursor(int cursor)
{
    if (!BETWEEN(cursor, 0, 7)) /* 7: st extension */
        return 1;
    win.cursor = cursor;
    return 0;
}

void
xbell(void)
{
    if (bellvolume)
        XkbBell(xw.dpy, xw.win, bellvolume, (Atom)NULL);
}

void
focus(XEvent *ev)
{
    XFocusChangeEvent *e = &ev->xfocus;

    if (e->mode == NotifyGrab)
        return;

    if (ev->type == FocusIn) {
        if (xw.ime.xic)
            XSetICFocus(xw.ime.xic);
    } else {
        if (xw.ime.xic)
            XUnsetICFocus(xw.ime.xic);
    }
}

int
match(uint mask, uint state)
{
    return mask == XK_ANY_MOD || mask == (state & ~ignoremod);
}

char*
kmap(KeySym k, uint state)
{
    Key *kp;
    int i;

    /* Check for mapped keys out of X11 function keys. */
    for (i = 0; i < LEN(mappedkeys); i++) {
        if (mappedkeys[i] == k)
            break;
    }
    if (i == LEN(mappedkeys)) {
        if ((k & 0xFFFF) < 0xFD00)
            return NULL;
    }

    for (kp = key; kp < key + LEN(key); kp++) {
        if (kp->k != k)
            continue;

        if (!match(kp->mask, state))
            continue;

        if (IS_SET(MODE_APPKEYPAD) ? kp->appkey < 0 : kp->appkey > 0)
            continue;
        if (IS_SET(MODE_NUMLOCK) && kp->appkey == 2)
            continue;

        if (IS_SET(MODE_APPCURSOR) ? kp->appcursor < 0 : kp->appcursor > 0)
            continue;

        return kp->s;
    }

    return NULL;
}

void
kpress(XEvent *ev)
{
    XKeyEvent *e = &ev->xkey;
    KeySym ksym = NoSymbol;
    char buf[64], *customkey;
    int len;
    Rune c;
    Status status;
    Shortcut *bp;

    if (IS_SET(MODE_KBDLOCK))
        return;

    if (xw.ime.xic) {
        len = XmbLookupString(xw.ime.xic, e, buf, sizeof buf, &ksym, &status);
        if (status == XBufferOverflow)
            return;
    } else {
        len = XLookupString(e, buf, sizeof buf, &ksym, NULL);
    }
    /* 1. shortcuts */
    for (bp = shortcuts; bp < shortcuts + LEN(shortcuts); bp++) {
        if (ksym == bp->keysym && match(bp->mod, e->state)) {
            bp->func(&(bp->arg));
            return;
        }
    }

    /* 2. custom keys from key[] */
    if ((customkey = kmap(ksym, e->state))) {
        ttywrite(customkey, strlen(customkey), 1);
        return;
    }

    /* 3. composed string from input method */
    if (len == 0)
        return;
    if (len == 1 && e->state & Mod1Mask) {
        if (IS_SET(MODE_8BIT)) {
            if (*buf < 0177) {
                c = *buf | 0x80;
                len = utf8encode(c, buf);
            }
        } else {
            buf[1] = buf[0];
            buf[0] = '\033';
            len = 2;
        }
    }
    ttywrite(buf, len, 1);
}

void
cmessage(XEvent *e)
{
    if (e->xclient.data.l[0] == xw.wmdeletewin) {
        ttyhangup();
        exit(0);
    }
}

void
execsh(char *cmd)
{
    const struct passwd *pw;

    errno = 0;
    if ((pw = getpwuid(getuid())) == NULL) {
        if (errno)
            die("getpwuid: %s\n", strerror(errno));
        else
            die("who are you?\n");
    }

    unsetenv("COLUMNS");
    unsetenv("LINES");
    unsetenv("TERMCAP");
    setenv("LOGNAME", pw->pw_name, 1);
    setenv("USER", pw->pw_name, 1);
    setenv("SHELL", cmd, 1);
    setenv("HOME", pw->pw_dir, 1);
    setenv("TERM", termname, 1);

    signal(SIGCHLD, SIG_DFL);
    signal(SIGHUP, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    signal(SIGALRM, SIG_DFL);

    execv(cmd, (char *[]){cmd, NULL});
    _exit(1);
}

void
sigchld(int a)
{
    int stat, olderrno;
    pid_t p;

    olderrno = errno;
    do {
        p = waitpid(pid, &stat, WNOHANG);
    } while (p < 0 && errno == EINTR);

    if (p < 0)
        _exit(1);

    if (pid != p) {
        errno = olderrno;
        return;
    }

    if ((WIFEXITED(stat) && WEXITSTATUS(stat)) || WIFSIGNALED(stat))
        _exit(1);
    _exit(0);
}

int
ttynew(char *cmd)
{
    int m, s;

    /* seems to work fine on linux, openbsd and freebsd */
    if (openpty(&m, &s, NULL, NULL, NULL) < 0)
        die("openpty failed: %s\n", strerror(errno));

    switch (pid = fork()) {
    case -1:
        die("fork failed: %s\n", strerror(errno));
        break;
    case 0:
        close(m);
        setsid(); /* create a new process group */
        dup2(s, 0);
        dup2(s, 1);
        dup2(s, 2);
        if (ioctl(s, TIOCSCTTY, NULL) < 0)
            die("ioctl TIOCSCTTY failed: %s\n", strerror(errno));
        if (s > 2)
            close(s);
        execsh(cmd);
        break;
    default:
        close(s);
        cmdfd = m;
        signal(SIGCHLD, sigchld);
        break;
    }
    return cmdfd;
}

size_t
ttyread(void)
{
    static char buf[BUFSIZ];
    static int buflen = 0;
    int ret, written;

    /* append read bytes to unprocessed bytes */
    ret = read(cmdfd, buf+buflen, LEN(buf)-buflen);

    switch (ret) {
    case 0:
        exit(0);
    case -1:
        die("couldn't read from shell: %s\n", strerror(errno));
    default:
        buflen += ret;
        written = twrite(buf, buflen, 0);
        buflen -= written;
        /* keep any incomplete UTF-8 byte sequence for the next call */
        if (buflen > 0)
            memmove(buf, buf + written, buflen);
        return ret;
    }
}

void
ttywriteraw(const char *s, size_t n)
{
    fd_set wfd, rfd;
    ssize_t r;
    size_t lim = 256;

    /*
     * Remember that we are using a pty, which might be a modem line.
     * Writing too much will clog the line. That's why we are doing this
     * dance.
     * FIXME: Migrate the world to Plan 9.
     */
    while (n > 0) {
        FD_ZERO(&wfd);
        FD_ZERO(&rfd);
        FD_SET(cmdfd, &wfd);
        FD_SET(cmdfd, &rfd);

        /* Check if we can write. */
        if (pselect(cmdfd+1, &rfd, &wfd, NULL, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            die("select failed: %s\n", strerror(errno));
        }
        if (FD_ISSET(cmdfd, &wfd)) {
            /*
             * Only write the bytes written by ttywrite() or the
             * default of 256. This seems to be a reasonable value
             * for a serial line. Bigger values might clog the I/O.
             */
            if ((r = write(cmdfd, s, (n < lim)? n : lim)) < 0)
                goto write_error;
            if (r < n) {
                /*
                 * We weren't able to write out everything.
                 * This means the buffer is getting full
                 * again. Empty it.
                 */
                if (n < lim)
                    lim = ttyread();
                n -= r;
                s += r;
            } else {
                /* All bytes have been written. */
                break;
            }
        }
        if (FD_ISSET(cmdfd, &rfd))
            lim = ttyread();
    }
    return;

write_error:
    die("write error on tty: %s\n", strerror(errno));
}

void
ttyresize(void)
{
	struct winsize w;

	w.ws_row = win.th / win.ch;
	w.ws_col = win.tw / win.cw;
	w.ws_xpixel = win.tw;
	w.ws_ypixel = win.th;
	if (ioctl(cmdfd, TIOCSWINSZ, &w) < 0)
		fprintf(stderr, "Couldn't set window size: %s\n", strerror(errno));
}

void
ttyhangup(void)
{
	/* Send SIGHUP to shell */
	kill(pid, SIGHUP);
}

void
sendbreak(const Arg *arg)
{
	if (tcsendbreak(cmdfd, 0))
		perror("Error sending break");
}

void
run(void)
{
    XEvent ev;
    fd_set rfd;
    int xfd = XConnectionNumber(xw.dpy), ttyfd, xev, drawing;
    struct timespec seltv, *tv, now, lastblink, trigger;
    double timeout;

    ttyfd = ttynew("/bin/bash");
	ttyresize();

    for (timeout = -1, drawing = 0, lastblink = (struct timespec){0};;) {
        FD_ZERO(&rfd);
        FD_SET(ttyfd, &rfd);
        FD_SET(xfd, &rfd);

        if (XPending(xw.dpy))
            timeout = 0;  /* existing events might not set xfd */

        seltv.tv_sec = timeout / 1E3;
        seltv.tv_nsec = 1E6 * (timeout - 1E3 * seltv.tv_sec);
        tv = timeout >= 0 ? &seltv : NULL;

        if (pselect(MAX(xfd, ttyfd)+1, &rfd, NULL, NULL, tv, NULL) < 0) {
            if (errno == EINTR)
                continue;
            die("select failed: %s\n", strerror(errno));
        }
        clock_gettime(CLOCK_MONOTONIC, &now);

        if (FD_ISSET(ttyfd, &rfd))
            ttyread();

        xev = 0;
        while (XPending(xw.dpy)) {
            xev = 1;
            XNextEvent(xw.dpy, &ev);
            if (XFilterEvent(&ev, None))
                continue;
            if (handler[ev.type])
                (handler[ev.type])(&ev);
        }

        /*
         * To reduce flicker and tearing, when new content or event
         * triggers drawing, we first wait a bit to ensure we got
         * everything, and if nothing new arrives - we draw.
         * We start with trying to wait minlatency ms. If more content
         * arrives sooner, we retry with shorter and shorter periods,
         * and eventually draw even without idle after maxlatency ms.
         * Typically this results in low latency while interacting,
         * maximum latency intervals during `cat huge.txt`, and perfect
         * sync with periodic updates from animations/key-repeats/etc.
         */
        if (FD_ISSET(ttyfd, &rfd) || xev) {
            if (!drawing) {
                trigger = now;
                drawing = 1;
            }
            timeout = (maxlatency - TIMEDIFF(now, trigger)) \
                      / maxlatency * minlatency;
            if (timeout > 0)
                continue;  /* we have time, try to find idle */
        }

        /* idle detected or maxlatency exhausted -> draw */
        timeout = -1;
        if (blinktimeout && tattrset(ATTR_BLINK)) {
            timeout = blinktimeout - TIMEDIFF(now, lastblink);
            if (timeout <= 0) {
                if (-timeout > blinktimeout) /* start visible */
                    win.mode |= MODE_BLINK;
                win.mode ^= MODE_BLINK;
                tsetdirtattr(ATTR_BLINK);
                lastblink = now;
                timeout = blinktimeout;
            }
        }

        draw();
        XFlush(xw.dpy);
        drawing = 0;
    }
}

int
main(void)
{
    int cols = 80, rows = 25;

    xsetcursor(cursorshape);

    setlocale(LC_CTYPE, "");
    XSetLocaleModifiers("");
    tnew(cols, rows);
    xinit(cols, rows);
    xsetenv();
    run();

    return 0;
}
