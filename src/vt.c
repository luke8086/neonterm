/*
 * Copyright (c) 2026 luke8086
 * Copyright (c) the st authors
 * Distributed under the terms of MIT License
 *
 * File: vt.c - Terminal emulation
 *
 * Derived from st (https://st.suckless.org), see licenses/NEONTERM.TXT
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "./vt.h"

/* Arbitrary sizes */
#define UTF_INVALID   0xFFFD
#define UTF_SIZ       4
#define ESC_BUF_SIZ   (128*UTF_SIZ)
#define ESC_ARG_SIZ   16
#define STR_BUF_SIZ   ESC_BUF_SIZ

/* macros */
#define LEN(a)                  (sizeof(a) / sizeof(a)[0])
#define BETWEEN(x, a, b)        ((a) <= (x) && (x) <= (b))
#define DEFAULT(a, b)           (a) = (a) ? (a) : (b)
#define LIMIT(x, a, b)          (x) = (x) < (a) ? (a) : (x) > (b) ? (b) : (x)
#define MODBIT(x, set, bit)     ((set) ? ((x) |= (bit)) : ((x) &= ~(bit)))
#define IS_SET(flag)            ((term->mode & (flag)) != 0)
#define ISCONTROLC0(c)          ((c) <= 0x1f || (c) == 0x7f)
#define ISCONTROLC1(c)          (BETWEEN(c, 0x80, 0x9f))
#define ISCONTROL(c)            (ISCONTROLC0(c) || ISCONTROLC1(c))

enum term_mode {
    VT_MODE_WRAP        = 1 << 0,
    VT_MODE_INSERT      = 1 << 1,
    VT_MODE_ALTSCREEN   = 1 << 2,
    VT_MODE_CRLF        = 1 << 3
};

enum cursor_movement {
    CURSOR_SAVE,
    CURSOR_LOAD
};

enum cursor_state {
    CURSOR_DEFAULT  = 0,
    CURSOR_WRAPNEXT = 1,
    CURSOR_ORIGIN   = 2
};

enum charset {
    CS_GRAPHIC0,
    CS_GRAPHIC1,
    CS_UK,
    CS_USA,
    CS_MULTI,
    CS_GER,
    CS_FIN
};

enum escape_state {
    ESC_START      = 1,
    ESC_CSI        = 2,
    ESC_STR        = 4,  /* DCS, OSC, PM, APC */
    ESC_ALTCHARSET = 8,
    ESC_STR_END    = 16, /* a final string was encountered */
    ESC_TEST       = 32, /* Enter in test mode */
    ESC_UTF8       = 64
};

typedef struct {
    vt_cell_st attr; /* current char attributes */
    int x;
    int y;
    char state;
} cursor_st;

/* CSI Escape sequence structs */
/* ESC '[' [[ [<priv>] <arg> [;]] <mode> [<mode>]] */
typedef struct {
    char buf[ESC_BUF_SIZ]; /* raw string */
    size_t len;            /* raw string length */
    char priv;
    int arg[ESC_ARG_SIZ];
    int narg;              /* nb of args */
    char mode[2];
} csi_seq_st;

/* STR Escape sequence structs */
/* ESC type [[ [<priv>] <arg> [;]] <mode>] ESC '\' */
typedef struct {
    char type;             /* ESC type ... */
    char buf[STR_BUF_SIZ]; /* raw string */
    size_t len;            /* raw string length */
} str_seq_st;

/* A scroll to be done by directly moving pixels */
typedef struct {
    int top;
    int bot;
    int n; /* up if positive, down if negative */
} scroll_st;

/* Internal representation of the screen */
struct vt_term_st {
    int row;                /* nb row */
    int col;                /* nb col */
    vt_cell_st **line;      /* screen */
    vt_cell_st **alt;       /* alternate screen */
    int *dirty;             /* dirtyness of lines */
    scroll_st scroll;       /* scroll since the last draw, if n != 0 */
    cursor_st c;            /* cursor */
    int ocx;                /* old cursor col */
    int ocy;                /* old cursor row */
    int top;                /* top scroll limit */
    int bot;                /* bottom scroll limit */
    int mode;               /* terminal mode flags */
    int esc;                /* escape state flags */
    char trantbl[4];        /* charset table translation */
    int charset;            /* current charset */
    int icharset;           /* selected charset for sequence */
    int *tabs;
    vt_rune_t lastc;        /* last printed char outside of sequence, 0 if control */
    cursor_st saved_c[2];   /* cursors saved by DECSC, main and alt screen */
    csi_seq_st csi;
    str_seq_st str;
    vt_config_st config;
};

static void *xmalloc(vt_term_st *, size_t);

static void csidump(vt_term_st *);
static void csihandle(vt_term_st *);
static void csiparse(vt_term_st *);
static void csireset(vt_term_st *);
static int eschandle(vt_term_st *, unsigned char);
static void strdump(vt_term_st *);
static void strhandle(vt_term_st *);
static void strreset(vt_term_st *);

static void tclearregion(vt_term_st *, int, int, int, int);
static void tcursor(vt_term_st *, int);
static void tdeletechar(vt_term_st *, int);
static void tdeleteline(vt_term_st *, int);
static void tinsertblank(vt_term_st *, int);
static void tinsertblankline(vt_term_st *, int);
static void tmoveto(vt_term_st *, int, int);
static void tmoveato(vt_term_st *, int, int);
static void tnewline(vt_term_st *, int);
static void tputtab(vt_term_st *, int);
static void tputc(vt_term_st *, vt_rune_t);
static void treset(vt_term_st *);
static void tscrollup(vt_term_st *, int, int);
static void tscrolldown(vt_term_st *, int, int);
static void tsetattr(vt_term_st *, const int *, int);
static void tsetchar(vt_term_st *, vt_rune_t, const vt_cell_st *, int, int);
static void tsetdirt(vt_term_st *, int, int);
static int trecordscroll(vt_term_st *, int, int);
static void tsetscroll(vt_term_st *, int, int);
static void tswapscreen(vt_term_st *);
static void tsetmode(vt_term_st *, int, int, const int *, int);
static void tfulldirt(vt_term_st *);
static void tcontrolcode(vt_term_st *, unsigned char);
static void tdectest(vt_term_st *, char );
static int tdefcolor(vt_term_st *, const int *, int *, int);
static void tdeftran(vt_term_st *, char);
static void tstrsequence(vt_term_st *, unsigned char);

static void drawregion(vt_term_st *, int, int, int, int);

static size_t utf8decode(const char *, vt_rune_t *, size_t);
static vt_rune_t utf8decodebyte(char, size_t *);
static size_t utf8encode(vt_rune_t, char *);
static char utf8encodebyte(vt_rune_t, size_t);
static size_t utf8validate(vt_rune_t *, size_t);

/* identification sequence returned in DA and DECID */
static char *vtiden = "\033[?6c";

/* identification sequence returned in DA2, meaning VT100 */
static char *vtiden2 = "\033[>0;0;0c";

/*
 * spaces per tab
 *
 * Make sure your kernel is not expanding tabs. When running `stty
 * -a` »tab0« should appear. You can tell the terminal to not expand tabs by
 *  running following command:
 *
 *      stty tabs
 */
static unsigned int tabspaces = 8; /* must be > 0 */

/*
 * Default colors (colorname index)
 * foreground, background
 */
static unsigned int defaultfg = 258;
static unsigned int defaultbg = 259;

static const uint8_t utfbyte[UTF_SIZ + 1] = {0x80,    0, 0xC0, 0xE0, 0xF0};
static const uint8_t utfmask[UTF_SIZ + 1] = {0xC0, 0x80, 0xE0, 0xF0, 0xF8};
static const vt_rune_t utfmin[UTF_SIZ + 1] = {       0,    0,  0x80,  0x800,  0x10000};
static const vt_rune_t utfmax[UTF_SIZ + 1] = {0x10FFFF, 0x7F, 0x7FF, 0xFFFF, 0x10FFFF};

static void *
xmalloc(vt_term_st *term, size_t len)
{
    void *p = malloc(len);

    if (!p) {
        term->config.abort("malloc: %s\n", strerror(errno));
    }

    return p;
}

static size_t
utf8decode(const char *c, vt_rune_t *u, size_t clen)
{
    size_t i, j, len, type;
    vt_rune_t udecoded;

    *u = UTF_INVALID;
    if (!clen)
        return 0;
    udecoded = utf8decodebyte(c[0], &len);
    if (!BETWEEN(len, 1, UTF_SIZ))
        return 1;
    for (i = 1, j = 1; i < clen && j < len; ++i, ++j) {
        udecoded = (udecoded << 6) | utf8decodebyte(c[i], &type);
        if (type != 0)
            return j;
    }
    if (j < len)
        return 0;
    *u = udecoded;
    utf8validate(u, len);

    return len;
}

static vt_rune_t
utf8decodebyte(char c, size_t *i)
{
    for (*i = 0; *i < LEN(utfmask); ++(*i))
        if (((uint8_t)c & utfmask[*i]) == utfbyte[*i])
            return (uint8_t)c & ~utfmask[*i];

    return 0;
}

static size_t
utf8encode(vt_rune_t u, char *c)
{
    size_t len, i;

    len = utf8validate(&u, 0);
    if (len > UTF_SIZ)
        return 0;

    for (i = len - 1; i != 0; --i) {
        c[i] = utf8encodebyte(u, 0);
        u >>= 6;
    }
    c[0] = utf8encodebyte(u, len);

    return len;
}

static char
utf8encodebyte(vt_rune_t u, size_t i)
{
    return utfbyte[i] | (u & ~utfmask[i]);
}

static size_t
utf8validate(vt_rune_t *u, size_t i)
{
    if (!BETWEEN(*u, utfmin[i], utfmax[i]) || BETWEEN(*u, 0xD800, 0xDFFF))
        *u = UTF_INVALID;
    for (i = 1; *u > utfmax[i]; ++i)
        ;

    return i;
}

size_t
vt_utf8_encode(vt_rune_t u, char *c)
{
    return utf8encode(u, c);
}

size_t
vt_utf8_decode(const char *c, vt_rune_t *u, size_t clen)
{
    size_t len = utf8decode(c, u, clen);

    return *u == UTF_INVALID ? 0 : len;
}

void
vt_tty_write(vt_term_st *term, const char *s, size_t n)
{
    const char *next;

    if (!IS_SET(VT_MODE_CRLF)) {
        term->config.tty_write_raw(s, n);
        return;
    }

    /* This is similar to how the kernel handles ONLCR for ttys */
    while (n > 0) {
        if (*s == '\r') {
            next = s + 1;
            term->config.tty_write_raw("\r\n", 2);
        } else {
            next = memchr(s, '\r', n);
            DEFAULT(next, s + n);
            term->config.tty_write_raw(s, next - s);
        }
        n -= next - s;
        s = next;
    }
}

static void
tsetdirt(vt_term_st *term, int top, int bot)
{
    int i;

    if (term->row <= 0)
        return;

    LIMIT(top, 0, term->row-1);
    LIMIT(bot, 0, term->row-1);

    for (i = top; i <= bot; i++)
        term->dirty[i] = 1;
}

static void
tfulldirt(vt_term_st *term)
{
    tsetdirt(term, 0, term->row-1);
    term->scroll.n = 0;
}

static int
trecordscroll(vt_term_st *term, int orig, int n)
{
    scroll_st *s = &term->scroll;
    int height = term->bot - orig + 1;

    if (s->n == 0) {
        term->dirty[term->ocy] = 1;

        s->top = orig;
        s->bot = term->bot;
        s->n = n;

        return 1;
    }

    if (s->top == orig && s->bot == term->bot && (s->n > 0) == (n > 0)) {
        s->n += n;
        LIMIT(s->n, -height, height);

        return 1;
    }

    return 0;
}

static void
tcursor(vt_term_st *term, int mode)
{
    int alt = IS_SET(VT_MODE_ALTSCREEN);

    if (mode == CURSOR_SAVE) {
        term->saved_c[alt] = term->c;
    } else if (mode == CURSOR_LOAD) {
        term->c = term->saved_c[alt];
        tmoveto(term, term->saved_c[alt].x, term->saved_c[alt].y);
    }
}

static void
treset(vt_term_st *term)
{
    int i;

    memset(&term->c, 0, sizeof(term->c));
    term->c.attr.fg = defaultfg;
    term->c.attr.bg = defaultbg;

    memset(term->tabs, 0, term->col * sizeof(*term->tabs));
    for (i = tabspaces; i < term->col; i += tabspaces)
        term->tabs[i] = 1;
    term->top = 0;
    term->bot = term->row - 1;
    term->mode = VT_MODE_WRAP;
    memset(term->trantbl, CS_USA, sizeof(term->trantbl));
    term->charset = 0;

    for (i = 0; i < 2; i++) {
        tmoveto(term, 0, 0);
        tcursor(term, CURSOR_SAVE);
        tclearregion(term, 0, 0, term->col-1, term->row-1);
        tswapscreen(term);
    }
}

vt_term_st *
vt_init(const vt_config_st *cfg)
{
    int col = cfg->col;
    int row = cfg->row;
    vt_term_st *term;
    int i;

    term = malloc(sizeof(*term));

    if (!term) {
        cfg->abort("malloc: %s\n", strerror(errno));
    }

    memset(term, 0, sizeof(*term));
    term->config = *cfg;
    term->c.attr.fg = defaultfg;
    term->c.attr.bg = defaultbg;
    term->col = col;
    term->row = row;
    term->line = xmalloc(term, row * sizeof(vt_cell_st *));
    term->alt = xmalloc(term, row * sizeof(vt_cell_st *));
    term->dirty = xmalloc(term, row * sizeof(*term->dirty));
    term->tabs = xmalloc(term, col * sizeof(*term->tabs));

    for (i = 0; i < row; i++) {
        term->line[i] = xmalloc(term, col * sizeof(vt_cell_st));
        term->alt[i] = xmalloc(term, col * sizeof(vt_cell_st));
    }

    treset(term);

    return term;
}

static void
tswapscreen(vt_term_st *term)
{
    vt_cell_st **tmp = term->line;

    term->line = term->alt;
    term->alt = tmp;
    term->mode ^= VT_MODE_ALTSCREEN;
    tfulldirt(term);
}

static void
tscrolldown(vt_term_st *term, int orig, int n)
{
    int i, moved, tempdirty;
    vt_cell_st *temp;

    LIMIT(n, 0, term->bot-orig+1);

    moved = trecordscroll(term, orig, -n);
    if (!moved) {
        tsetdirt(term, orig, term->bot-n);
    }
    tclearregion(term, 0, term->bot-n+1, term->col-1, term->bot);

    for (i = term->bot; i >= orig+n; i--) {
        temp = term->line[i];
        term->line[i] = term->line[i-n];
        term->line[i-n] = temp;
        if (moved) {
            tempdirty = term->dirty[i];
            term->dirty[i] = term->dirty[i-n];
            term->dirty[i-n] = tempdirty;
        }
    }
}

static void
tscrollup(vt_term_st *term, int orig, int n)
{
    int i, moved, tempdirty;
    vt_cell_st *temp;

    LIMIT(n, 0, term->bot-orig+1);

    moved = trecordscroll(term, orig, n);
    tclearregion(term, 0, orig, term->col-1, orig+n-1);
    if (!moved) {
        tsetdirt(term, orig+n, term->bot);
    }

    for (i = orig; i <= term->bot-n; i++) {
        temp = term->line[i];
        term->line[i] = term->line[i+n];
        term->line[i+n] = temp;
        if (moved) {
            tempdirty = term->dirty[i];
            term->dirty[i] = term->dirty[i+n];
            term->dirty[i+n] = tempdirty;
        }
    }
}

static void
tnewline(vt_term_st *term, int first_col)
{
    int y = term->c.y;

    if (y == term->bot) {
        tscrollup(term, term->top, 1);
    } else {
        y++;
    }
    tmoveto(term, first_col ? 0 : term->c.x, y);
}

static void
csiparse(vt_term_st *term)
{
    char *p = term->csi.buf, *np;
    long int v;
    int sep = ';'; /* colon or semi-colon, but not both */

    term->csi.narg = 0;
    if (*p == '?' || *p == '>' || *p == '<' || *p == '=') {
        term->csi.priv = *p;
        p++;
    }

    term->csi.buf[term->csi.len] = '\0';
    while (p < term->csi.buf+term->csi.len) {
        np = NULL;
        v = strtol(p, &np, 10);
        if (np == p)
            v = 0;
        /*
         * Cap params at 10000. It should be enough for any real situation,
         * and small enough that adding it to a coordinate won't overflow
         * a 16-bit int.
         */
        if (v > 10000)
            v = 10000;
        /* Params can't be negative */
        if (v < 0)
            v = 0;
        term->csi.arg[term->csi.narg++] = v;
        p = np;
        if (sep == ';' && *p == ':')
            sep = ':'; /* allow override to colon once */
        if (*p != sep || term->csi.narg == ESC_ARG_SIZ)
            break;
        p++;
    }
    term->csi.mode[0] = *p++;
    term->csi.mode[1] = (p < term->csi.buf+term->csi.len) ? *p : '\0';
}

/* for absolute user moves, when decom is set */
static void
tmoveato(vt_term_st *term, int x, int y)
{
    tmoveto(term, x, y + ((term->c.state & CURSOR_ORIGIN) ? term->top: 0));
}

static void
tmoveto(vt_term_st *term, int x, int y)
{
    int miny, maxy;

    if (term->c.state & CURSOR_ORIGIN) {
        miny = term->top;
        maxy = term->bot;
    } else {
        miny = 0;
        maxy = term->row - 1;
    }
    term->c.state &= ~CURSOR_WRAPNEXT;
    term->c.x = LIMIT(x, 0, term->col-1);
    term->c.y = LIMIT(y, miny, maxy);
}

static void
tsetchar(vt_term_st *term, vt_rune_t u, const vt_cell_st *attr, int x, int y)
{
    static const char *vt100_0[62] = { /* 0x41 - 0x7e */
        "↑", "↓", "→", "←", "█", "▚", "☃", /* A - G */
        0, 0, 0, 0, 0, 0, 0, 0, /* H - O */
        0, 0, 0, 0, 0, 0, 0, 0, /* P - W */
        0, 0, 0, 0, 0, 0, 0, " ", /* X - _ */
        "◆", "▒", "␉", "␌", "␍", "␊", "°", "±", /* ` - g */
        "␤", "␋", "┘", "┐", "┌", "└", "┼", "⎺", /* h - o */
        "⎻", "─", "⎼", "⎽", "├", "┤", "┴", "┬", /* p - w */
        "│", "≤", "≥", "π", "≠", "£", "·", /* x - ~ */
    };

    /*
     * The table is proudly stolen from rxvt.
     */
    if (term->trantbl[term->charset] == CS_GRAPHIC0 &&
       BETWEEN(u, 0x41, 0x7e) && vt100_0[u - 0x41])
        utf8decode(vt100_0[u - 0x41], &u, UTF_SIZ);

    if (term->line[y][x].mode & VT_ATTR_WIDE) {
        if (x+1 < term->col) {
            term->line[y][x+1].u = ' ';
            term->line[y][x+1].mode &= ~VT_ATTR_WDUMMY;
        }
    } else if (term->line[y][x].mode & VT_ATTR_WDUMMY) {
        if (x > 0) {
            term->line[y][x-1].u = ' ';
            term->line[y][x-1].mode &= ~VT_ATTR_WIDE;
        }
    }

    term->dirty[y] = 1;
    term->line[y][x] = *attr;
    term->line[y][x].u = u;
}

static void
tclearregion(vt_term_st *term, int x1, int y1, int x2, int y2)
{
    int x, y, temp;
    vt_cell_st *gp;

    if (x1 > x2)
        temp = x1, x1 = x2, x2 = temp;
    if (y1 > y2)
        temp = y1, y1 = y2, y2 = temp;

    LIMIT(x1, 0, term->col-1);
    LIMIT(x2, 0, term->col-1);
    LIMIT(y1, 0, term->row-1);
    LIMIT(y2, 0, term->row-1);

    for (y = y1; y <= y2; y++) {
        term->dirty[y] = 1;
        for (x = x1; x <= x2; x++) {
            gp = &term->line[y][x];
            gp->fg = term->c.attr.fg;
            gp->bg = term->c.attr.bg;
            gp->mode = 0;
            gp->u = ' ';
        }
    }
}

static void
tdeletechar(vt_term_st *term, int n)
{
    int dst, src, size;
    vt_cell_st *line;

    LIMIT(n, 0, term->col - term->c.x);

    dst = term->c.x;
    src = term->c.x + n;
    size = term->col - src;
    line = term->line[term->c.y];

    memmove(&line[dst], &line[src], size * sizeof(vt_cell_st));
    tclearregion(term, term->col-n, term->c.y, term->col-1, term->c.y);
}

static void
tinsertblank(vt_term_st *term, int n)
{
    int dst, src, size;
    vt_cell_st *line;

    LIMIT(n, 0, term->col - term->c.x);

    dst = term->c.x + n;
    src = term->c.x;
    size = term->col - dst;
    line = term->line[term->c.y];

    memmove(&line[dst], &line[src], size * sizeof(vt_cell_st));
    tclearregion(term, src, term->c.y, dst - 1, term->c.y);
}

static void
tinsertblankline(vt_term_st *term, int n)
{
    if (BETWEEN(term->c.y, term->top, term->bot))
        tscrolldown(term, term->c.y, n);
}

static void
tdeleteline(vt_term_st *term, int n)
{
    if (BETWEEN(term->c.y, term->top, term->bot))
        tscrollup(term, term->c.y, n);
}

static int
tdefcolor(vt_term_st *term, const int *attr, int *npar, int l)
{
    int idx = -1;
    int r, g, b;
    uint8_t rgb[3];

    switch (attr[*npar + 1]) {
    case 2: /* direct color in RGB space */
        if (*npar + 4 >= l) {
            term->config.debug("vt: Missing parameters in SGR %d\n",
                attr[*npar]);
            break;
        }
        r = attr[*npar + 2];
        g = attr[*npar + 3];
        b = attr[*npar + 4];
        *npar += 4;
        if (!BETWEEN(r, 0, 255) || !BETWEEN(g, 0, 255) || !BETWEEN(b, 0, 255)) {
            term->config.debug("vt: Bad SGR RGB colour (%d,%d,%d)\n", r, g, b);
        } else {
            rgb[0] = r;
            rgb[1] = g;
            rgb[2] = b;
            idx = term->config.nearest_color(rgb);
        }
        break;
    case 5: /* indexed color */
        if (*npar + 2 >= l) {
            term->config.debug("vt: Missing parameters in SGR %d\n",
                attr[*npar]);
            break;
        }
        *npar += 2;
        if (!BETWEEN(attr[*npar], 0, 255))
            term->config.debug("vt: Bad SGR colour index %d\n", attr[*npar]);
        else
            idx = attr[*npar];
        break;
    case 0: /* implemented defined (only foreground) */
    case 1: /* transparent */
    case 3: /* direct color in CMY space */
    case 4: /* direct color in CMYK space */
    default:
        term->config.debug("vt: Unknown SGR %d colour type %d\n",
            attr[*npar], attr[*npar + 1]);
        break;
    }

    return idx;
}

static void
tsetattr(vt_term_st *term, const int *attr, int l)
{
    int i;
    int idx;

    for (i = 0; i < l; i++) {
        switch (attr[i]) {
        case 0:
            term->c.attr.mode &= ~(
                VT_ATTR_BOLD       |
                VT_ATTR_FAINT      |
                VT_ATTR_ITALIC     |
                VT_ATTR_UNDERLINE  |
                VT_ATTR_REVERSE    |
                VT_ATTR_INVISIBLE  |
                VT_ATTR_STRUCK     );
            term->c.attr.fg = defaultfg;
            term->c.attr.bg = defaultbg;
            break;
        case 1:
            term->c.attr.mode |= VT_ATTR_BOLD;
            break;
        case 2:
            term->c.attr.mode |= VT_ATTR_FAINT;
            break;
        case 3:
            term->c.attr.mode |= VT_ATTR_ITALIC;
            break;
        case 4:
        case 21: /* double underline */
            term->c.attr.mode |= VT_ATTR_UNDERLINE;
            break;
        case 5: /* slow blink, unsupported */
        case 6: /* rapid blink, unsupported */
            break;
        case 7:
            term->c.attr.mode |= VT_ATTR_REVERSE;
            break;
        case 8:
            term->c.attr.mode |= VT_ATTR_INVISIBLE;
            break;
        case 9:
            term->c.attr.mode |= VT_ATTR_STRUCK;
            break;
        case 22:
            term->c.attr.mode &= ~(VT_ATTR_BOLD | VT_ATTR_FAINT);
            break;
        case 23:
            term->c.attr.mode &= ~VT_ATTR_ITALIC;
            break;
        case 24:
            term->c.attr.mode &= ~VT_ATTR_UNDERLINE;
            break;
        case 25: /* blink off, unsupported */
            break;
        case 27:
            term->c.attr.mode &= ~VT_ATTR_REVERSE;
            break;
        case 28:
            term->c.attr.mode &= ~VT_ATTR_INVISIBLE;
            break;
        case 29:
            term->c.attr.mode &= ~VT_ATTR_STRUCK;
            break;
        case 38:
            if ((idx = tdefcolor(term, attr, &i, l)) >= 0)
                term->c.attr.fg = idx;
            break;
        case 39: /* set foreground color to default */
            term->c.attr.fg = defaultfg;
            break;
        case 48:
            if ((idx = tdefcolor(term, attr, &i, l)) >= 0)
                term->c.attr.bg = idx;
            break;
        case 49: /* set background color to default */
            term->c.attr.bg = defaultbg;
            break;
        case 58:
            /* This starts a sequence to change the color of
             * "underline" pixels. We don't support that and
             * instead eat up a following "5;n" or "2;r;g;b". */
            tdefcolor(term, attr, &i, l);
            break;
        case 59: /* reset underline color (IGNORED) */
            break;
        default:
            if (BETWEEN(attr[i], 30, 37)) {
                term->c.attr.fg = attr[i] - 30;
            } else if (BETWEEN(attr[i], 40, 47)) {
                term->c.attr.bg = attr[i] - 40;
            } else if (BETWEEN(attr[i], 90, 97)) {
                term->c.attr.fg = attr[i] - 90 + 8;
            } else if (BETWEEN(attr[i], 100, 107)) {
                term->c.attr.bg = attr[i] - 100 + 8;
            } else {
                term->config.debug("vt: Unknown SGR %d in ", attr[i]);
                csidump(term);
            }
            break;
        }
    }
}

static void
tsetscroll(vt_term_st *term, int t, int b)
{
    int temp;

    LIMIT(t, 0, term->row-1);
    LIMIT(b, 0, term->row-1);
    if (t > b) {
        temp = t;
        t = b;
        b = temp;
    }
    term->top = t;
    term->bot = b;
}

static void
tsetmode(vt_term_st *term, int priv, int set, const int *args, int narg)
{
    int alt; const int *lim;

    for (lim = args + narg; args < lim; ++args) {
        if (priv) {
            switch (*args) {
            case 1: /* DECCKM -- Cursor key */
                term->config.set_mode(set, VT_MODE_APPCURSOR);
                break;
            case 5: /* DECSCNM -- Reverse video */
                term->config.set_mode(set, VT_MODE_REVERSE);
                break;
            case 6: /* DECOM -- Origin */
                MODBIT(term->c.state, set, CURSOR_ORIGIN);
                tmoveato(term, 0, 0);
                break;
            case 7: /* DECAWM -- Auto wrap */
                MODBIT(term->mode, set, VT_MODE_WRAP);
                break;
            case 0:  /* Error (IGNORED) */
            case 2:  /* DECANM -- ANSI/VT52 (IGNORED) */
            case 3:  /* DECCOLM -- Column  (IGNORED) */
            case 4:  /* DECSCLM -- Scroll (IGNORED) */
            case 8:  /* DECARM -- Auto repeat (IGNORED) */
            case 18: /* DECPFF -- Printer feed (IGNORED) */
            case 19: /* DECPEX -- Printer extent (IGNORED) */
            case 42: /* DECNRCM -- National characters (IGNORED) */
            case 12: /* att610 -- Start blinking cursor (IGNORED) */
                break;
            case 25: /* DECTCEM -- Text Cursor Enable Mode */
                term->config.set_mode(!set, VT_MODE_HIDE);
                break;
            case 9:    /* X10 mouse compatibility mode (IGNORED) */
            case 1000: /* 1000: report button press (IGNORED) */
            case 1001: /* 1001: mouse highlight mode (IGNORED) */
            case 1002: /* 1002: report motion on button press (IGNORED) */
            case 1003: /* 1003: enable all mouse motions (IGNORED) */
            case 1004: /* 1004: send focus events to tty (IGNORED) */
            case 1005: /* 1005: UTF-8 mouse mode (IGNORED) */
            case 1006: /* 1006: extended reporting mode (IGNORED) */
            case 1007: /* 1007: alternate scroll mode (IGNORED) */
            case 1015: /* 1015: urxvt mangled mouse mode (IGNORED) */
            case 1016: /* 1016: SGR-Pixels mouse mode (IGNORED) */
                break;
            case 1034: /* 1034: enable 8-bit mode for keyboard input (IGNORED) */
                break;
            case 1049: /* swap screen & set/restore cursor as xterm */
                tcursor(term, (set) ? CURSOR_SAVE : CURSOR_LOAD);
                /* FALLTHROUGH */
            case 47: /* swap screen buffer */
            case 1047: /* swap screen buffer */
                alt = IS_SET(VT_MODE_ALTSCREEN);
                if (alt) {
                    tclearregion(term, 0, 0, term->col-1,
                            term->row-1);
                }
                if (set ^ alt) /* set is always 1 or 0 */
                    tswapscreen(term);
                if (*args != 1049)
                    break;
                /* FALLTHROUGH */
            case 1048: /* save/restore cursor (like DECSC/DECRC) */
                tcursor(term, (set) ? CURSOR_SAVE : CURSOR_LOAD);
                break;
            case 2004: /* 2004: bracketed paste mode (IGNORED) */
                break;
            case 2026: /* 2026: synchronized output (IGNORED) */
            case 2027: /* 2027: grapheme clustering (IGNORED) */
            case 2031: /* 2031: colour scheme notifications (IGNORED) */
            case 2048: /* 2048: in-band resize notifications (IGNORED) */
            case 5522: /* 5522: kitty clipboard paste events (IGNORED) */
            case 7727: /* 7727: mintty application escape key (IGNORED) */
            case 9001: /* 9001: win32-input-mode (IGNORED) */
                break;
            default:
                term->config.debug(
                    "vt: Unknown DEC private mode %d\n",
                    *args);
                break;
            }
        } else {
            switch (*args) {
            case 0:  /* Error (IGNORED) */
                break;
            case 2:
                term->config.set_mode(set, VT_MODE_KBDLOCK);
                break;
            case 4:  /* IRM -- Insertion-replacement */
                MODBIT(term->mode, set, VT_MODE_INSERT);
                break;
            case 12: /* SRM -- Send/Receive (IGNORED) */
                break;
            case 20: /* LNM -- Linefeed/new line */
                MODBIT(term->mode, set, VT_MODE_CRLF);
                break;
            default:
                term->config.debug(
                    "vt: Unknown mode %d\n",
                    *args);
                break;
            }
        }
    }
}

static void
csihandle(vt_term_st *term)
{
    char buf[40];
    int len;

    if (term->csi.priv == '>') {
        switch (term->csi.mode[0]) {
        case 'c': /* DA2 -- Secondary Device Attributes */
            if (term->csi.arg[0] != 0) {
                goto unknown;
            }
            vt_tty_write(term, vtiden2, strlen(vtiden2));
            return;
        case 'm': /* XTMODKEYS -- Set key modifier options (IGNORED) */
        case 'q': /* XTVERSION -- Report version (IGNORED) */
        case 'u': /* kitty keyboard -- Push flags (IGNORED) */
            return;
        }
        goto unknown;
    }

    if (term->csi.priv == '<') {
        switch (term->csi.mode[0]) {
        case 'u': /* kitty keyboard -- Pop flags (IGNORED) */
            return;
        }
        goto unknown;
    }

    if (term->csi.priv == '=') {
        switch (term->csi.mode[0]) {
        case 'c': /* DA3 -- Tertiary Device Attributes (IGNORED) */
        case 'u': /* kitty keyboard -- Set flags (IGNORED) */
            return;
        }
        goto unknown;
    }

    if (term->csi.priv == '?') {
        switch (term->csi.mode[0]) {
        case 'h': /* DECSET -- DEC Private Mode Set */
            tsetmode(term, 1, 1, term->csi.arg, term->csi.narg);
            return;
        case 'l': /* DECRST -- DEC Private Mode Reset */
            tsetmode(term, 1, 0, term->csi.arg, term->csi.narg);
            return;
        case 'S': /* XTSMGRAPHICS (IGNORED) */
        case 'm': /* XTQMODKEYS -- Query key modifier options (IGNORED) */
        case 's': /* XTSAVE -- Save DEC private modes (IGNORED) */
        case 'r': /* XTRESTORE -- Restore DEC private modes (IGNORED) */
        case 'u': /* kitty keyboard -- Query flags (IGNORED) */
            return;
        case 'n': /* DSR -- Device Status Report */
            if (term->csi.arg[0] == 996) {
                /* colour scheme query (IGNORED) */
                return;
            }
            break;
        case '$':
            if (term->csi.mode[1] == 'p') {
                /* DECRQM -- Request mode (IGNORED) */
                return;
            }
            break;
        }
        goto unknown;
    }

    if (term->csi.priv) {
        goto unknown;
    }

    switch (term->csi.mode[0]) {
    case '@': /* ICH -- Insert <n> blank char */
        DEFAULT(term->csi.arg[0], 1);
        tinsertblank(term, term->csi.arg[0]);
        return;
    case 'A': /* CUU -- Cursor <n> Up */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, term->c.x, term->c.y-term->csi.arg[0]);
        return;
    case 'B': /* CUD -- Cursor <n> Down */
    case 'e': /* VPR --Cursor <n> Down */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, term->c.x, term->c.y+term->csi.arg[0]);
        return;
    case 'c': /* DA -- Device Attributes */
        if (term->csi.arg[0] == 0)
            vt_tty_write(term, vtiden, strlen(vtiden));
        return;
    case 'b': /* REP -- if last char is printable print it <n> more times */
        LIMIT(term->csi.arg[0], 1, term->row * term->col);
        if (term->lastc)
            while (term->csi.arg[0]-- > 0)
                tputc(term, term->lastc);
        return;
    case 'C': /* CUF -- Cursor <n> Forward */
    case 'a': /* HPR -- Cursor <n> Forward */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, term->c.x+term->csi.arg[0], term->c.y);
        return;
    case 'D': /* CUB -- Cursor <n> Backward */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, term->c.x-term->csi.arg[0], term->c.y);
        return;
    case 'E': /* CNL -- Cursor <n> Down and first col */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, 0, term->c.y+term->csi.arg[0]);
        return;
    case 'F': /* CPL -- Cursor <n> Up and first col */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, 0, term->c.y-term->csi.arg[0]);
        return;
    case 'g': /* TBC -- Tabulation clear */
        switch (term->csi.arg[0]) {
        case 0: /* clear current tab stop */
            term->tabs[term->c.x] = 0;
            return;
        case 3: /* clear all the tabs */
            memset(term->tabs, 0, term->col * sizeof(*term->tabs));
            return;
        }
        break;
    case 'G': /* CHA -- Move to <col> */
    case '`': /* HPA */
        DEFAULT(term->csi.arg[0], 1);
        tmoveto(term, term->csi.arg[0]-1, term->c.y);
        return;
    case 'H': /* CUP -- Move to <row> <col> */
    case 'f': /* HVP */
        DEFAULT(term->csi.arg[0], 1);
        DEFAULT(term->csi.arg[1], 1);
        tmoveato(term, term->csi.arg[1]-1, term->csi.arg[0]-1);
        return;
    case 'I': /* CHT -- Cursor Forward Tabulation <n> tab stops */
        DEFAULT(term->csi.arg[0], 1);
        tputtab(term, term->csi.arg[0]);
        return;
    case 'J': /* ED -- Clear screen */
        switch (term->csi.arg[0]) {
        case 0: /* below */
            tclearregion(term, term->c.x, term->c.y, term->col-1, term->c.y);
            if (term->c.y < term->row-1) {
                tclearregion(term, 0, term->c.y+1, term->col-1,
                        term->row-1);
            }
            return;
        case 1: /* above */
            if (term->c.y > 0)
                tclearregion(term, 0, 0, term->col-1, term->c.y-1);
            tclearregion(term, 0, term->c.y, term->c.x, term->c.y);
            return;
        case 2: /* all */
            tclearregion(term, 0, 0, term->col-1, term->row-1);
            return;
        case 3: /* scrollback (IGNORED) */
            return;
        }
        break;
    case 'K': /* EL -- Clear line */
        switch (term->csi.arg[0]) {
        case 0: /* right */
            tclearregion(term, term->c.x, term->c.y, term->col-1,
                    term->c.y);
            return;
        case 1: /* left */
            tclearregion(term, 0, term->c.y, term->c.x, term->c.y);
            return;
        case 2: /* all */
            tclearregion(term, 0, term->c.y, term->col-1, term->c.y);
            return;
        }
        return;
    case 'S': /* SU -- Scroll <n> line up */
        DEFAULT(term->csi.arg[0], 1);
        tscrollup(term, term->top, term->csi.arg[0]);
        return;
    case 'T': /* SD -- Scroll <n> line down */
        DEFAULT(term->csi.arg[0], 1);
        tscrolldown(term, term->top, term->csi.arg[0]);
        return;
    case 'L': /* IL -- Insert <n> blank lines */
        DEFAULT(term->csi.arg[0], 1);
        tinsertblankline(term, term->csi.arg[0]);
        return;
    case 'l': /* RM -- Reset Mode */
        tsetmode(term, 0, 0, term->csi.arg, term->csi.narg);
        return;
    case 'M': /* DL -- Delete <n> lines */
        DEFAULT(term->csi.arg[0], 1);
        tdeleteline(term, term->csi.arg[0]);
        return;
    case 'X': /* ECH -- Erase <n> char */
        DEFAULT(term->csi.arg[0], 1);
        tclearregion(term, term->c.x, term->c.y,
                term->c.x + term->csi.arg[0] - 1, term->c.y);
        return;
    case 'P': /* DCH -- Delete <n> char */
        DEFAULT(term->csi.arg[0], 1);
        tdeletechar(term, term->csi.arg[0]);
        return;
    case 'Z': /* CBT -- Cursor Backward Tabulation <n> tab stops */
        DEFAULT(term->csi.arg[0], 1);
        tputtab(term, -term->csi.arg[0]);
        return;
    case 'd': /* VPA -- Move to <row> */
        DEFAULT(term->csi.arg[0], 1);
        tmoveato(term, term->c.x, term->csi.arg[0]-1);
        return;
    case 'h': /* SM -- Set terminal mode */
        tsetmode(term, 0, 1, term->csi.arg, term->csi.narg);
        return;
    case 'm': /* SGR -- Terminal attribute (color) */
        tsetattr(term, term->csi.arg, term->csi.narg);
        return;
    case 'n': /* DSR -- Device Status Report */
        switch (term->csi.arg[0]) {
        case 5: /* Status Report "OK" `0n` */
            vt_tty_write(term, "\033[0n", sizeof("\033[0n") - 1);
            return;
        case 6: /* Report Cursor Position (CPR) "<row>;<column>R" */
            len = snprintf(buf, sizeof(buf), "\033[%i;%iR",
                           term->c.y+1, term->c.x+1);
            vt_tty_write(term, buf, len);
            return;
        }
        break;
    case 'r': /* DECSTBM -- Set Scrolling Region */
        DEFAULT(term->csi.arg[0], 1);
        DEFAULT(term->csi.arg[1], term->row);
        tsetscroll(term, term->csi.arg[0]-1, term->csi.arg[1]-1);
        tmoveato(term, 0, 0);
        return;
    case 's': /* DECSC -- Save cursor position (ANSI.SYS) */
        tcursor(term, CURSOR_SAVE);
        return;
    case 't': /* XTWINOPS -- Window manipulation */
        switch (term->csi.arg[0]) {
        case 14: /* report text area size in pixels (IGNORED) */
        case 16: /* report character cell size in pixels (IGNORED) */
        case 18: /* report text area size in characters (IGNORED) */
        case 22: /* push title on stack (IGNORED) */
        case 23: /* pop title from stack (IGNORED) */
            return;
        }
        break;
    case 'u': /* DECRC -- Restore cursor position (ANSI.SYS) */
        tcursor(term, CURSOR_LOAD);
        return;
    case ' ':
        switch (term->csi.mode[1]) {
        case 'q': /* DECSCUSR -- Set Cursor Style */
            if (term->config.set_cursor(term->csi.arg[0]))
                break;
            return;
        }
        break;
    case '%':
        if (term->csi.mode[1] == 'm') {
            /* vim's compatibility probe (IGNORED) */
            return;
        }
        break;
    }

unknown:
    term->config.debug("vt: Unknown CSI ");
    csidump(term);
}

static void
csidump(vt_term_st *term)
{
    size_t i;
    unsigned int c;

    term->config.debug("ESC[");
    for (i = 0; i < term->csi.len; i++) {
        c = term->csi.buf[i] & 0xff;
        if (isprint(c)) {
            term->config.debug("%c", c);
        } else if (c == '\n') {
            term->config.debug("(\\n)");
        } else if (c == '\r') {
            term->config.debug("(\\r)");
        } else if (c == 0x1b) {
            term->config.debug("(\\e)");
        } else {
            term->config.debug("(%02x)", c);
        }
    }
    term->config.debug("\n");
}

static void
csireset(vt_term_st *term)
{
    memset(&term->csi, 0, sizeof(term->csi));
}

static void
strhandle(vt_term_st *term)
{
    int par;

    term->esc &= ~(ESC_STR_END|ESC_STR);
    term->str.buf[term->str.len] = '\0';
    par = atoi(term->str.buf);

    switch (term->str.type) {
    case ']': /* OSC -- Operating System Command */
        switch (par) {
        case 0: /* icon name and window title (IGNORED) */
        case 1: /* icon name (IGNORED) */
        case 2: /* window title (IGNORED) */
        case 52: /* manipulate selection data (IGNORED) */
        case 10: /* set dynamic VT100 text foreground color (IGNORED) */
        case 11: /* set dynamic VT100 text background color (IGNORED) */
        case 12: /* set dynamic text cursor color (IGNORED) */
        case 4: /* color set (IGNORED) */
        case 104: /* color reset (IGNORED) */
        case 110: /* reset dynamic VT100 text foreground color (IGNORED) */
        case 111: /* reset dynamic VT100 text background color (IGNORED) */
        case 112: /* reset dynamic text cursor color (IGNORED) */
        case 7: /* current directory (IGNORED) */
        case 9: /* notification, progress (IGNORED) */
        case 133: /* shell prompt and command marks (IGNORED) */
        case 3008: /* systemd hierarchical context (IGNORED) */
        case 8: /* hyperlink (IGNORED) */
        case 22: /* mouse pointer shape (IGNORED) */
        case 72: /* kitty drag and drop (IGNORED) */
        case 777: /* rxvt notification (IGNORED) */
        case 1337: /* iTerm2 commands (IGNORED) */
        case 7501: /* Claude Code probe (IGNORED) */
            return;
        }
        break;
    case 'k': /* old title set compatibility */
    case 'P': /* DCS -- Device Control String */
    case '_': /* APC -- Application Program Command */
    case '^': /* PM -- Privacy Message */
        return;
    }

    term->config.debug("vt: Unknown OSC ");
    strdump(term);
}

static void
strdump(vt_term_st *term)
{
    size_t i;
    unsigned int c;

    term->config.debug("ESC%c", term->str.type);
    for (i = 0; i < term->str.len; i++) {
        c = term->str.buf[i] & 0xff;
        if (c == '\0') {
            term->config.debug("\n");
            return;
        } else if (isprint(c)) {
            term->config.debug("%c", c);
        } else if (c == '\n') {
            term->config.debug("(\\n)");
        } else if (c == '\r') {
            term->config.debug("(\\r)");
        } else if (c == 0x1b) {
            term->config.debug("(\\e)");
        } else {
            term->config.debug("(%02x)", c);
        }
    }
    term->config.debug("ESC\\\n");
}

static void
strreset(vt_term_st *term)
{
    term->str.type = 0;
    term->str.len = 0;
}

static void
tputtab(vt_term_st *term, int n)
{
    int x = term->c.x;

    if (n > 0) {
        while (x < term->col && n--)
            for (++x; x < term->col && !term->tabs[x]; ++x)
                /* nothing */ ;
    } else if (n < 0) {
        while (x > 0 && n++)
            for (--x; x > 0 && !term->tabs[x]; --x)
                /* nothing */ ;
    }
    term->c.x = LIMIT(x, 0, term->col-1);
}

static void
tdeftran(vt_term_st *term, char ascii)
{
    static char cs[] = "0B";
    static int vcs[] = {CS_GRAPHIC0, CS_USA};
    char *p;

    if (ascii == '\0' || (p = strchr(cs, ascii)) == NULL) {
        term->config.debug("vt: Unknown charset ESC %c %c\n",
            "()*+"[term->icharset], ascii);
    } else {
        term->trantbl[term->icharset] = vcs[p - cs];
    }
}

static void
tdectest(vt_term_st *term, char c)
{
    int x, y;

    if (c == '8') { /* DEC screen alignment test. */
        for (x = 0; x < term->col; ++x) {
            for (y = 0; y < term->row; ++y)
                tsetchar(term, 'E', &term->c.attr, x, y);
        }
    }
}

static void
tstrsequence(vt_term_st *term, unsigned char c)
{
    strreset(term);
    term->str.type = c;
    term->esc |= ESC_STR;
}

static void
tcontrolcode(vt_term_st *term, unsigned char ascii)
{
    switch (ascii) {
    case '\t':   /* HT */
        tputtab(term, 1);
        return;
    case '\b':   /* BS */
        tmoveto(term, term->c.x-1, term->c.y);
        return;
    case '\r':   /* CR */
        tmoveto(term, 0, term->c.y);
        return;
    case '\f':   /* LF */
    case '\v':   /* VT */
    case '\n':   /* LF */
        /* go to first col if the mode is set */
        tnewline(term, IS_SET(VT_MODE_CRLF));
        return;
    case '\a':   /* BEL */
        if (term->esc & ESC_STR_END) {
            /* backwards compatibility to xterm */
            strhandle(term);
        } else {
            term->config.bell();
        }
        break;
    case '\033': /* ESC */
        csireset(term);
        term->esc &= ~(ESC_CSI|ESC_ALTCHARSET|ESC_TEST);
        term->esc |= ESC_START;
        return;
    case '\016': /* SO (LS1 -- Locking shift 1) */
    case '\017': /* SI (LS0 -- Locking shift 0) */
        term->charset = 1 - (ascii - '\016');
        return;
    case '\032': /* SUB */
        tsetchar(term, '?', &term->c.attr, term->c.x, term->c.y);
        /* FALLTHROUGH */
    case '\030': /* CAN */
        csireset(term);
        break;
    case '\005': /* ENQ (IGNORED) */
    case '\000': /* NUL (IGNORED) */
    case '\021': /* XON (IGNORED) */
    case '\023': /* XOFF (IGNORED) */
    case 0177:   /* DEL (IGNORED) */
        return;
    }
    /* only CAN, SUB and \a interrupt a sequence */
    term->esc &= ~(ESC_STR_END|ESC_STR);
}

/*
 * returns 1 when the sequence is finished and it hasn't to read
 * more characters for this sequence, otherwise 0
 */
static int
eschandle(vt_term_st *term, unsigned char ascii)
{
    switch (ascii) {
    case '[':
        term->esc |= ESC_CSI;
        return 0;
    case '#':
        term->esc |= ESC_TEST;
        return 0;
    case '%':
        term->esc |= ESC_UTF8;
        return 0;
    case 'P': /* DCS -- Device Control String */
    case '_': /* APC -- Application Program Command */
    case '^': /* PM -- Privacy Message */
    case ']': /* OSC -- Operating System Command */
    case 'k': /* old title set compatibility */
        tstrsequence(term, ascii);
        return 0;
    case 'n': /* LS2 -- Locking shift 2 */
    case 'o': /* LS3 -- Locking shift 3 */
        term->charset = 2 + (ascii - 'n');
        break;
    case '(': /* GZD4 -- set primary charset G0 */
    case ')': /* G1D4 -- set secondary charset G1 */
    case '*': /* G2D4 -- set tertiary charset G2 */
    case '+': /* G3D4 -- set quaternary charset G3 */
        term->icharset = ascii - '(';
        term->esc |= ESC_ALTCHARSET;
        return 0;
    case 'D': /* IND -- Linefeed */
        if (term->c.y == term->bot) {
            tscrollup(term, term->top, 1);
        } else {
            tmoveto(term, term->c.x, term->c.y+1);
        }
        break;
    case 'E': /* NEL -- Next line */
        tnewline(term, 1); /* always go to first col */
        break;
    case 'H': /* HTS -- Horizontal tab stop */
        term->tabs[term->c.x] = 1;
        break;
    case 'M': /* RI -- Reverse index */
        if (term->c.y == term->top) {
            tscrolldown(term, term->top, 1);
        } else {
            tmoveto(term, term->c.x, term->c.y-1);
        }
        break;
    case 'Z': /* DECID -- Identify Terminal */
        vt_tty_write(term, vtiden, strlen(vtiden));
        break;
    case 'c': /* RIS -- Reset to initial state */
        treset(term);
        term->config.set_mode(0, VT_MODE_HIDE);
        break;
    case '=': /* DECPAM -- Application keypad */
        term->config.set_mode(1, VT_MODE_APPKEYPAD);
        break;
    case '>': /* DECPNM -- Normal keypad */
        term->config.set_mode(0, VT_MODE_APPKEYPAD);
        break;
    case '7': /* DECSC -- Save Cursor */
        tcursor(term, CURSOR_SAVE);
        break;
    case '8': /* DECRC -- Restore Cursor */
        tcursor(term, CURSOR_LOAD);
        break;
    case '\\': /* ST -- String Terminator */
        if (term->esc & ESC_STR_END)
            strhandle(term);
        break;
    default:
        term->config.debug("vt: Unknown sequence ESC '%c' (0x%02X)\n",
            isprint(ascii)? ascii:'.', (unsigned char) ascii);
        break;
    }
    return 1;
}

static void
tputc(vt_term_st *term, vt_rune_t u)
{
    char c[UTF_SIZ];
    int control;
    int width, len;
    vt_cell_st *gp;

    control = ISCONTROL(u);
    if (u < 127) {
        c[0] = u;
        width = len = 1;
    } else {
        len = utf8encode(u, c);
        if (!control)
            width = term->config.wcwidth(u);
    }

    /*
     * STR sequence must be checked before anything else
     * because it uses all following characters until it
     * receives a ESC, a SUB, a ST or any other C1 control
     * character.
     */
    if (term->esc & ESC_STR) {
        if (u == '\a' || u == 030 || u == 032 || u == 033 ||
           ISCONTROLC1(u)) {
            term->esc &= ~(ESC_START|ESC_STR);
            term->esc |= ESC_STR_END;
            goto check_control_code;
        }

        if (term->str.len+len >= sizeof(term->str.buf)) {
            return;
        }

        memmove(&term->str.buf[term->str.len], c, len);
        term->str.len += len;
        return;
    }

check_control_code:
    /*
     * Actions of control codes must be performed as soon they arrive
     * because they can be embedded inside a control sequence, and
     * they must not cause conflicts with sequences.
     */
    if (control) {
        /* in UTF-8 mode ignore handling C1 control characters */
        if (ISCONTROLC1(u))
            return;
        tcontrolcode(term, u);
        /*
         * control codes are not shown ever
         */
        if (!term->esc)
            term->lastc = 0;
        return;
    } else if (term->esc & ESC_START) {
        if (term->esc & ESC_CSI) {
            term->csi.buf[term->csi.len++] = u;
            if (BETWEEN(u, 0x40, 0x7E)
                    || term->csi.len >= \
                    sizeof(term->csi.buf)-1) {
                term->esc = 0;
                csiparse(term);
                csihandle(term);
            }
            return;
        } else if (term->esc & ESC_UTF8) {
            /* ignore */
        } else if (term->esc & ESC_ALTCHARSET) {
            tdeftran(term, u);
        } else if (term->esc & ESC_TEST) {
            tdectest(term, u);
        } else {
            if (!eschandle(term, u))
                return;
            /* sequence already finished */
        }
        term->esc = 0;
        /*
         * All characters which form part of a sequence are not
         * printed
         */
        return;
    }

    gp = &term->line[term->c.y][term->c.x];
    if (IS_SET(VT_MODE_WRAP) && (term->c.state & CURSOR_WRAPNEXT)) {
        gp->mode |= VT_ATTR_WRAP;
        tnewline(term, 1);
        gp = &term->line[term->c.y][term->c.x];
    }

    if (IS_SET(VT_MODE_INSERT) && term->c.x+width < term->col) {
        memmove(gp+width, gp, (term->col - term->c.x - width) * sizeof(vt_cell_st));
        gp->mode &= ~VT_ATTR_WIDE;
    }

    if (term->c.x+width > term->col) {
        if (IS_SET(VT_MODE_WRAP))
            tnewline(term, 1);
        else
            tmoveto(term, term->col - width, term->c.y);
        gp = &term->line[term->c.y][term->c.x];
    }

    tsetchar(term, u, &term->c.attr, term->c.x, term->c.y);
    term->lastc = u;

    if (width == 2) {
        gp->mode |= VT_ATTR_WIDE;
        if (term->c.x+1 < term->col) {
            if ((gp[1].mode & VT_ATTR_WIDE) && term->c.x+2 < term->col) {
                gp[2].u = ' ';
                gp[2].mode &= ~VT_ATTR_WDUMMY;
            }
            gp[1].u = '\0';
            gp[1].mode = VT_ATTR_WDUMMY;
        }
    }
    if (term->c.x+width < term->col) {
        tmoveto(term, term->c.x+width, term->c.y);
    } else {
        term->c.state |= CURSOR_WRAPNEXT;
    }
}

int
vt_write(vt_term_st *term, const char *buf, int buflen)
{
    int charsize;
    vt_rune_t u;
    int n;

    for (n = 0; n < buflen; n += charsize) {
        /* process a complete utf8 char */
        charsize = utf8decode(buf + n, &u, buflen - n);
        if (charsize == 0)
            break;
        tputc(term, u);
    }
    return n;
}

static void
drawregion(vt_term_st *term, int x1, int y1, int x2, int y2)
{
    int y;

    for (y = y1; y < y2; y++) {
        if (!term->dirty[y])
            continue;

        term->dirty[y] = 0;
        term->config.draw_line(term->line[y], x1, y, x2);
    }
}

void
vt_draw(vt_term_st *term)
{
    int cx = term->c.x;
    scroll_st *s = &term->scroll;

    if (!term->config.start_draw())
        return;

    /* adjust cursor position */
    LIMIT(term->ocx, 0, term->col-1);
    LIMIT(term->ocy, 0, term->row-1);
    if (term->ocx > 0 && (term->line[term->ocy][term->ocx].mode & VT_ATTR_WDUMMY))
        term->ocx--;
    if (cx > 0 && (term->line[term->c.y][cx].mode & VT_ATTR_WDUMMY))
        cx--;

    if (s->n != 0 && abs(s->n) <= s->bot - s->top) {
        term->config.scroll(s->top, s->bot, s->n);
    }
    s->n = 0;

    drawregion(term, 0, 0, term->col, term->row);
    term->config.draw_cursor(cx, term->c.y, term->line[term->c.y][cx],
            term->ocx, term->ocy, term->line[term->ocy][term->ocx]);
    term->ocx = cx;
    term->ocy = term->c.y;
    term->config.finish_draw();
}

void
vt_redraw(vt_term_st *term)
{
    tfulldirt(term);
    vt_draw(term);
}
