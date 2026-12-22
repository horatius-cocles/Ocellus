/* term.c - see term.h */
#include "term.h"
#include <string.h>

#define DEFAULT_AT 0x07
term_screen_t term;
static enum { ST_TEXT, ST_ESC, ST_CSI, ST_OSC, ST_OSC_ESC, ST_SKIP1 } st;
static int par[8], npar;
static bool priv, app_keys, wrap_next, inverse, bold;
static uint8_t fg = 7, bg, top, bottom = TERM_ROWS - 1, save_x, save_y;
static uint32_t cp;                       /* UTF-8 character being received */
static int cp_left;

static uint8_t attr(void) {
    uint8_t f = bold && fg < 8 ? fg + 8 : fg;
    return inverse ? (uint8_t)(f << 4 | bg) : (uint8_t)(bg << 4 | f);
}
static void blank(int y, int x0, int x1) {          /* x1 excluded */
    if (x0 < x1) { memset(&term.ch[y][x0], ' ', (size_t)(x1 - x0)); memset(&term.at[y][x0], bg << 4 | 7, (size_t)(x1 - x0)); }
}
static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Moves the rows y0..y1 up by n (down when n is negative) and blanks what appears */
static void scroll(int y0, int y1, int n) {
    int h = y1 - y0 + 1, a = n < 0 ? -n : n;
    if (h <= 0 || !a) return;
    if (a > h) a = h;
    size_t keep = (size_t)(h - a) * TERM_COLS;
    if (n > 0) { memmove(term.ch[y0], term.ch[y0 + a], keep); memmove(term.at[y0], term.at[y0 + a], keep); }
    else { memmove(term.ch[y0 + a], term.ch[y0], keep); memmove(term.at[y0 + a], term.at[y0], keep); }
    for (int i = 0; i < a; i++) blank(n > 0 ? y1 - i : y0 + i, 0, TERM_COLS);
}

void term_reset(void) {
    fg = 7; bg = 0; bold = inverse = app_keys = wrap_next = false;
    top = 0; bottom = TERM_ROWS - 1; save_x = save_y = 0; st = ST_TEXT; cp_left = 0;
    for (int y = 0; y < TERM_ROWS; y++) blank(y, 0, TERM_COLS);
    memset(term.at, DEFAULT_AT, sizeof term.at);
    term.cx = term.cy = 0; term.cursor_on = 1;
}
bool term_app_keys(void) { return app_keys; }

static void line_feed(void) {
    if (term.cy == bottom) scroll(top, bottom, 1);
    else if (term.cy < TERM_ROWS - 1) term.cy++;
}

/* The font covers Latin-1; frames and blocks used by full-screen programs get a close character */
static uint8_t to_latin1(uint32_t c) {
    if (c < 0x100) return (uint8_t)c;
    if (c == 0x2500 || c == 0x2501 || c == 0x2550) return '-';
    if (c == 0x2502 || c == 0x2503 || c == 0x2551) return '|';
    if (c > 0x2500 && c < 0x2580) return '+';
    if (c >= 0x2580 && c < 0x25A0) return '#';
    if (c == 0x2018 || c == 0x2019) return '\'';
    if (c == 0x201C || c == 0x201D) return '"';
    if (c == 0x2013 || c == 0x2014) return '-';
    if (c == 0x2022 || c == 0x25CF) return 0xB7;
    return '?';
}

static void put(uint32_t c) {
    if (wrap_next) { term.cx = 0; line_feed(); wrap_next = false; }
    term.ch[term.cy][term.cx] = to_latin1(c);
    term.at[term.cy][term.cx] = attr();
    if (term.cx < TERM_COLS - 1) term.cx++; else wrap_next = true;
}

static void sgr(void) {
    for (int i = 0; i < npar; i++) {
        int p = par[i];
        if (p == 0) { fg = 7; bg = 0; bold = inverse = false; }
        else if (p == 1) bold = true;
        else if (p == 22) bold = false;
        else if (p == 7) inverse = true;
        else if (p == 27) inverse = false;
        else if (p >= 30 && p <= 37) fg = (uint8_t)(p - 30);
        else if (p == 39) fg = 7;
        else if (p >= 40 && p <= 47) bg = (uint8_t)(p - 40);
        else if (p == 49) bg = 0;
        else if (p >= 90 && p <= 97) fg = (uint8_t)(p - 82);
        else if (p >= 100 && p <= 107) bg = (uint8_t)(p - 92);
        else if (p == 38 || p == 48) {              /* 256 or 16 million colors: keep the first 16, skip the rest */
            if (i + 2 < npar && par[i + 1] == 5) {
                if (par[i + 2] < 16) { if (p == 38) fg = (uint8_t)par[i + 2]; else bg = (uint8_t)par[i + 2]; }
                i += 2;
            } else if (i + 1 < npar && par[i + 1] == 2) i += 4;
        }
    }
}

static void csi(uint8_t c) {
    int n = par[0] > 0 ? par[0] : 1, m = npar > 1 && par[1] > 0 ? par[1] : 1;
    int x = term.cx, y = term.cy;
    if (priv) {
        if (c == 'h' || c == 'l') for (int i = 0; i < npar; i++) {
            if (par[i] == 25) term.cursor_on = c == 'h';
            if (par[i] == 1) app_keys = c == 'h';
            if (par[i] == 1049 || par[i] == 47) { for (int r = 0; r < TERM_ROWS; r++) blank(r, 0, TERM_COLS); }
        }
        return;
    }
    if (c != 'm') wrap_next = false;
    switch (c) {
    case 'A': term.cy = (uint8_t)clamp(y - n, y >= top ? top : 0, TERM_ROWS - 1); break;
    case 'B': case 'e': term.cy = (uint8_t)clamp(y + n, 0, y <= bottom ? bottom : TERM_ROWS - 1); break;
    case 'C': case 'a': term.cx = (uint8_t)clamp(x + n, 0, TERM_COLS - 1); break;
    case 'D': term.cx = (uint8_t)clamp(x - n, 0, TERM_COLS - 1); break;
    case 'E': term.cx = 0; term.cy = (uint8_t)clamp(y + n, 0, TERM_ROWS - 1); break;
    case 'F': term.cx = 0; term.cy = (uint8_t)clamp(y - n, 0, TERM_ROWS - 1); break;
    case 'G': case '`': term.cx = (uint8_t)clamp(n - 1, 0, TERM_COLS - 1); break;
    case 'd': term.cy = (uint8_t)clamp(n - 1, 0, TERM_ROWS - 1); break;
    case 'H': case 'f': term.cy = (uint8_t)clamp(n - 1, 0, TERM_ROWS - 1); term.cx = (uint8_t)clamp(m - 1, 0, TERM_COLS - 1); break;
    case 'J':
        if (par[0] == 0) { blank(y, x, TERM_COLS); for (int r = y + 1; r < TERM_ROWS; r++) blank(r, 0, TERM_COLS); }
        else if (par[0] == 1) { for (int r = 0; r < y; r++) blank(r, 0, TERM_COLS); blank(y, 0, x + 1); }
        else for (int r = 0; r < TERM_ROWS; r++) blank(r, 0, TERM_COLS);
        break;
    case 'K': blank(y, par[0] == 0 ? x : 0, par[0] == 1 ? x + 1 : TERM_COLS); break;
    case 'L': if (y >= top && y <= bottom) scroll(y, bottom, -n); break;
    case 'M': if (y >= top && y <= bottom) scroll(y, bottom, n); break;
    case 'S': scroll(top, bottom, n); break;
    case 'T': scroll(top, bottom, -n); break;
    case 'P': case '@': case 'X': {
        n = clamp(n, 1, TERM_COLS - x);
        size_t keep = (size_t)(TERM_COLS - x - n);
        if (c == 'P') { memmove(&term.ch[y][x], &term.ch[y][x + n], keep); memmove(&term.at[y][x], &term.at[y][x + n], keep); blank(y, TERM_COLS - n, TERM_COLS); }
        else if (c == '@') { memmove(&term.ch[y][x + n], &term.ch[y][x], keep); memmove(&term.at[y][x + n], &term.at[y][x], keep); blank(y, x, x + n); }
        else blank(y, x, x + n);
        break;
    }
    case 'r': {
        int t = n - 1, b = npar > 1 && par[1] > 0 ? par[1] - 1 : TERM_ROWS - 1;
        b = clamp(b, 0, TERM_ROWS - 1);
        if (t < b) { top = (uint8_t)t; bottom = (uint8_t)b; term.cx = term.cy = 0; }
        break;
    }
    case 's': save_x = term.cx; save_y = term.cy; break;
    case 'u': term.cx = save_x; term.cy = save_y; break;
    case 'm': sgr(); break;
    default: break;
    }
}

static void byte(uint8_t c) {
    if (c == 0x1B && st != ST_OSC) { st = ST_ESC; cp_left = 0; return; }
    switch (st) {
    case ST_ESC:
        st = ST_TEXT;
        if (c == '[') { st = ST_CSI; memset(par, 0, sizeof par); npar = 1; priv = false; }
        else if (c == ']' || c == 'P') st = ST_OSC;
        else if (c == '(' || c == ')' || c == '#') st = ST_SKIP1;
        else if (c == '7') { save_x = term.cx; save_y = term.cy; }
        else if (c == '8') { term.cx = save_x; term.cy = save_y; wrap_next = false; }
        else if (c == 'M') { if (term.cy == top) scroll(top, bottom, -1); else if (term.cy) term.cy--; }
        else if (c == 'D') line_feed();
        else if (c == 'E') { term.cx = 0; line_feed(); }
        else if (c == 'c') term_reset();
        return;
    case ST_SKIP1: st = ST_TEXT; return;
    case ST_OSC:                                    /* window title and the like: ends with BEL or ESC \ */
        if (c == '\r' || c == '\n') { st = ST_TEXT; goto control; }   /* cut short: do not swallow what follows */
        if (c == 7) st = ST_TEXT; else if (c == 0x1B) st = ST_OSC_ESC;
        return;
    case ST_OSC_ESC: st = ST_TEXT; return;
    case ST_CSI:
        if (c >= '0' && c <= '9') { if (par[npar - 1] < 10000) par[npar - 1] = par[npar - 1] * 10 + c - '0'; }
        else if (c == ';' || c == ':') { if (npar < 8) npar++; else par[7] = 0; }
        else if (c == '?' || c == '>' || c == '=') priv = true;
        else if (c >= 0x40 && c <= 0x7E) { st = ST_TEXT; csi(c); }
        else if (c < 0x20) goto control;
        return;
    default: break;
    }
control:
    if (c < 0x20 || c == 0x7F) {
        cp_left = 0;
        if (c == '\r') { term.cx = 0; wrap_next = false; }
        else if (c == '\n' || c == 0x0B || c == 0x0C) { line_feed(); wrap_next = false; }
        else if (c == '\b') { if (term.cx) term.cx--; wrap_next = false; }
        else if (c == '\t') term.cx = (uint8_t)clamp((term.cx | 7) + 1, 0, TERM_COLS - 1);
        return;
    }
    if (c < 0x80) { cp_left = 0; put(c); return; }
    if ((c & 0xC0) == 0x80) {
        if (cp_left > 0) { cp = cp << 6 | (c & 0x3F); if (!--cp_left) put(cp); }
        return;
    }
    if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; cp_left = 1; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; cp_left = 2; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; cp_left = 3; }
}

void term_feed(const uint8_t *s, uint32_t n) { while (n--) byte(*s++); }
