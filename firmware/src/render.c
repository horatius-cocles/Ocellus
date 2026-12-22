/* render.c - core 1: draws the model published by ui.c and sends it to the display. */
#include "ui.h"
#include "kbd.h"
#include "regs.h"
#include "settings.h"
#include "gfx.h"
#include "ui_text.h"
#include <stdio.h>
#include <string.h>

#define C_BG     rgb565(10, 12, 16)
#define C_BAR    rgb565(24, 28, 36)
#define C_PANEL  rgb565(38, 44, 56)
#define C_FG     rgb565(240, 242, 246)
#define C_DIM    rgb565(158, 166, 180)
#define C_ORANGE rgb565(255, 140, 26)
#define C_DARK   rgb565(20, 12, 0)
#define C_RED    rgb565(200, 48, 48)
#define C_GREEN  rgb565(64, 200, 104)

static uint16_t accent;
static void set_accent(int i) {
    static const uint8_t A[ACCENTS][3] = { { 255, 140, 26 }, { 90, 170, 255 }, { 90, 210, 120 }, { 255, 130, 190 }, { 240, 242, 246 } };
    const uint8_t *a = A[i % ACCENTS];
    accent = rgb565(a[0], a[1], a[2]);
}

static void centered(int x, int w, int y, int h, font_id_t f, const char *s, uint16_t c) {
    gfx_text(x + (w - gfx_width(f, s)) / 2, y + (h - gfx_height(f)) / 2, f, s, c);
}

static void draw_bar(const ui_model_t *m) {
    gfx_fill(0, 0, LCD_W, BAR_H, C_BAR);
    int x = 12;
    if (m->menu_btn) {
        for (int i = 0; i < 3; i++) gfx_fill(12, 8 + i * 5, 16, 2, C_FG);
        gfx_text(36, 4, F_SMALL, S_BTN_MENU, C_FG);
        x = 110;
    }
    gfx_text(x, 4, F_SMALL, m->state, m->menu_btn ? C_DIM : C_FG);
    centered(220, 80, 0, BAR_H, F_SMALL, m->clock, C_FG);
    int bx = LCD_W - 42;
    gfx_round(bx, 8, 28, 13, 3, C_DIM);
    gfx_fill(bx + 2, 10, 24, 9, C_BAR);
    gfx_fill(bx + 28, 12, 2, 5, C_DIM);
    if (m->batt_pct >= 0) {
        char t[12];
        gfx_fill(bx + 3, 11, 22 * m->batt_pct / 100, 7, m->batt_low ? C_RED : m->batt_chg ? C_ORANGE : C_GREEN);
        snprintf(t, sizeof t, "%s%d%%", m->batt_chg ? "+ " : "", m->batt_pct);
        gfx_text(bx - 8 - gfx_width(F_SMALL, t), 4, F_SMALL, t, m->batt_low ? C_RED : C_FG);
    } else if (m->on_usb) gfx_text(bx - 8 - gfx_width(F_SMALL, "USB-C"), 4, F_SMALL, "USB-C", C_DIM);
}

static void draw_widget(const widget_t *w, bool sel) {
    font_id_t f = F_SMALL;
    switch ((style_t)w->style) {
    case W_TEXT:  gfx_text(w->x, w->y, F_SMALL, w->label, C_FG); break;
    case W_DIM:   gfx_text(w->x, w->y, F_SMALL, w->label, C_DIM); break;
    case W_WARN:  gfx_text(w->x, w->y, F_SMALL, w->label, C_ORANGE); break;
    case W_TITLE: gfx_text(w->x, w->y, F_MEDIUM, w->label, C_FG); break;
    case W_BIG:   gfx_text(w->x, w->y, F_BIG, w->label, C_FG); break;
    case W_CENTER:     centered(w->x, w->w, w->y, w->h, F_MEDIUM, w->label, C_FG); break;
    case W_CENTER_DIM: centered(w->x, w->w, w->y, w->h, F_SMALL, w->label, C_DIM); break;
    case W_BTN: case W_BTN_MAIN: case W_BTN_DANGER: {
        uint16_t bg = w->style == W_BTN_MAIN ? accent : w->style == W_BTN_DANGER ? C_RED : C_PANEL;
        if (sel) { gfx_round(w->x - 3, w->y - 3, w->w + 6, w->h + 6, 11, C_FG); gfx_round(w->x - 1, w->y - 1, w->w + 2, w->h + 2, 9, C_BG); }
        gfx_round(w->x, w->y, w->w, w->h, 8, bg);
        if (w->h >= 60) f = F_MEDIUM;
        centered(w->x, w->w, w->y, w->h, f, w->label, w->style == W_BTN_MAIN ? C_DARK : C_FG);
        break;
    }
    case W_TILE: {
        uint16_t fg = sel ? C_DARK : C_FG;
        gfx_round(w->x, w->y, w->w, w->h, 8, sel ? accent : C_PANEL);
        gfx_icon(w->x + (w->w - 36) / 2, w->y + 7, (icon_t)w->icon, sel ? C_DARK : accent);
        centered(w->x, w->w, w->y + 46, 24, F_SMALL, w->label, fg);
        if (w->value[0] == '1' || w->value[0] == '!') gfx_round(w->x + w->w - 18, w->y + 8, 10, 10, 5, w->value[0] == '1' ? C_GREEN : C_RED);
        break;
    }
    case W_ROW: case W_ROW_ADJ: {
        int ty = w->y + (w->h - gfx_height(F_SMALL)) / 2;
        uint16_t fg = sel ? C_DARK : C_FG;
        gfx_round(w->x, w->y, w->w, w->h, 6, sel ? accent : C_PANEL);
        gfx_text(w->x + 12, ty, F_SMALL, w->label, fg);
        if (w->style == W_ROW_ADJ) {           /* arrows: left half = less, right half = more */
            int cy = w->y + w->h / 2;
            for (int i = 0; i < 7; i++) {
                gfx_fill(252 + i, cy - i, 1, 2 * i + 1, fg);
                gfx_fill(454 - i, cy - i, 1, 2 * i + 1, fg);
            }
            centered(264, 180, w->y, w->h, F_SMALL, w->value, fg);
        } else gfx_text(w->x + w->w - 14 - gfx_width(F_SMALL, w->value), ty, F_SMALL, w->value, sel ? C_DARK : C_DIM);
        break;
    }
    case W_INFO:
        gfx_text(w->x, w->y, F_SMALL, w->label, C_DIM);
        gfx_text(w->x + w->w - gfx_width(F_SMALL, w->value), w->y, F_SMALL, w->value, C_FG);
        break;
    }
}

static void draw_footer(const ui_model_t *m) {
    gfx_fill(0, 298, LCD_W, 22, C_BG);
    centered(0, LCD_W, 298, 22, F_SMALL, m->footer, C_DIM);
}

static void draw_image(const ui_model_t *m, const uint8_t *frame) {
    int x, y, w, h;
    ui_image_rect(m->scale, &x, &y, &w, &h);
    if (frame) gfx_linux_image(frame, x, y, w, h);
    else centered(0, LCD_W, 150, 28, F_SMALL, S_WAIT_1, C_DIM);
}

/* ---------------- Power graph ---------------- */
#define G_X   16
#define G_Y   78
#define G_W   448
#define G_H   124
static void draw_graph(const ui_model_t *m) {
    const int16_t *v = m->u.graph.v;
    int n = m->u.graph.n, lo = m->u.graph.volts ? 32767 : 0, hi = m->u.graph.volts ? -32768 : 0;
    char b[16];
    gfx_round(G_X, G_Y, G_W, G_H, 6, C_BAR);
    if (n < 2) { centered(G_X, G_W, G_Y, G_H, F_SMALL, S_P_WAIT, C_DIM); return; }
    for (int i = 0; i < n; i++) { if (v[i] < lo) lo = v[i]; if (v[i] > hi) hi = v[i]; }
    int margin = m->u.graph.volts ? 50 : 500;                  /* a flat curve stays flat */
    if (hi - lo < margin) { hi += margin / 2; if (lo || m->u.graph.volts) lo -= margin / 2; }
    int span = hi - lo, py = 0;
    #define YOF(val) (G_Y + G_H - 7 - ((val) - lo) * (G_H - 14) / span)
    int zero = m->u.graph.volts ? G_Y + G_H - 1 : YOF(0);
    gfx_fill(G_X, zero, G_W, 1, C_DIM);
    for (int x = 0; x < G_W; x++) {                            /* the newest point is always on the right */
        int i = n - 1 - (G_W - 1 - x) * (MON_POINTS - 1) / (G_W - 1);
        if (i < 0) continue;
        int y = YOF(v[i]), from = py && py < y ? py : y, to = py && py > y ? py : y;
        int top = y < zero ? y : zero;
        gfx_fill(G_X + x, top, 1, (y < zero ? zero - y : y - zero) + 1, C_PANEL);
        gfx_fill(G_X + x, from - 1, 1, to - from + 3, !m->u.graph.volts && v[i] < 0 ? C_GREEN : accent);
        py = y;
    }
    #undef YOF
    for (int k = 0; k < 2; k++) {
        int q = k ? lo : hi, a = q < 0 ? -q : q;
        if (m->u.graph.volts) snprintf(b, sizeof b, S_V, a / 1000, a % 1000 / 10);
        else snprintf(b, sizeof b, "%s%d.%d W", q < 0 ? "+" : "", a / 1000, a % 1000 / 100);
        int ty = k ? G_Y + G_H - 25 : G_Y + 4;
        gfx_round(G_X + 4, ty, gfx_width(F_SMALL, b) + 10, 21, 4, C_BG);     /* readable over the curve */
        gfx_text(G_X + 9, ty, F_SMALL, b, C_FG);
    }
}

/* ---------------- Console ---------------- */
static const uint8_t ANSI[16][3] = {
    { 0, 0, 0 }, { 205, 60, 60 }, { 60, 190, 90 }, { 210, 170, 50 }, { 80, 130, 240 }, { 190, 90, 200 }, { 50, 180, 200 }, { 220, 222, 226 },
    { 110, 116, 128 }, { 255, 110, 110 }, { 120, 240, 140 }, { 255, 225, 100 }, { 130, 175, 255 }, { 240, 140, 250 }, { 120, 235, 250 }, { 255, 255, 255 } };
static uint16_t ansi(int i) { return rgb565(ANSI[i][0], ANSI[i][1], ANSI[i][2]); }

/* With the keyboard, only the 8 rows around the cursor fit */
static int term_top(const ui_model_t *m) {
    int top = m->u.term.cy - 7;
    return !m->kbd || top < 0 ? 0 : top > 8 ? 8 : top;
}
static int term_rows(const ui_model_t *m) { return m->kbd ? 8 : TERM_ROWS; }
static void draw_term_row(const ui_model_t *m, int r) {
    const term_screen_t *t = &m->u.term;
    int row = term_top(m) + r;
    for (int c = 0; c < TERM_COLS; c++) {
        bool cur = t->cursor_on && row == t->cy && c == t->cx;
        uint16_t fg = ansi(t->at[row][c] & 15), bg = ansi(t->at[row][c] >> 4);
        gfx_cell(c * 8, BAR_H + r * 16, t->ch[row][c], cur ? bg : fg, cur ? accent : bg);
    }
}
static void draw_keyboard(const ui_model_t *m) {
    for (int k = 0; k < KBD_KEYS; k++) {
        int x, y, w, h, c = kbd_code(m->kbd, k);
        kbd_rect(k, &x, &y, &w, &h);
        bool sel = m->kbd_sel == k;
        bool big = c == KBD_ENTER, on = c == KBD_SHIFT && m->kbd == KBD_UPPER;
        gfx_round(x + 2, y + 2, w - 4, h - 4, 5, sel || big ? accent : on ? C_FG : C_PANEL);
        char b[8] = { (char)c, 0 };
        const char *t = c == KBD_SHIFT ? "Aa" : c == KBD_SYM ? (m->kbd == KBD_SYMBOLS ? "abc" : "123") : c == KBD_BKSP ? "Del" : c == KBD_ENTER ? "Enter" : c == ' ' ? "space" : b;
        centered(x, w, y, h, F_SMALL, t, sel || big || on ? C_DARK : C_FG);
    }
}

/* ---------------- Game, tests, messages ---------------- */
static void draw_snake(const ui_model_t *m) {
    gfx_fill(0, BAR_H, LCD_W, SNAKE_H * 16, C_BAR);
    for (int i = m->u.snake.len - 1; i >= 0; i--)
        gfx_round(m->u.snake.x[i] * 16 + 1, BAR_H + m->u.snake.y[i] * 16 + 1, 14, 14, i ? 3 : 6, i ? accent : C_FG);
    gfx_round(m->u.snake.food_x * 16 + 3, BAR_H + m->u.snake.food_y * 16 + 3, 10, 10, 5, C_RED);
    centered(0, LCD_W, BAR_H + SNAKE_H * 16, 20, F_SMALL, m->footer, C_DIM);
}
static void draw_trail(const ui_model_t *m) {
    for (int i = 0; i < m->u.trail.n; i++) {
        int x = m->u.trail.x[i], y = m->u.trail.y[i];
        gfx_fill(x - 3, y - 3, 7, 7, accent);
        if (i == m->u.trail.n - 1) { gfx_fill(0, y, LCD_W, 1, C_FG); gfx_fill(x, BAR_H, 1, LCD_H - BAR_H, C_FG); }
    }
}
static void draw_keys(const ui_model_t *m) {
    static const struct { uint16_t bit; int16_t x, y; const char *t; } K[] = {      /* same places as on the front panel */
        { BTN_UP, 78, 92, "Up" }, { BTN_LEFT, 14, 138, "Left" }, { BTN_OK, 78, 138, "OK" }, { BTN_RIGHT, 142, 138, "Right" }, { BTN_DOWN, 78, 184, "Down" },
        { BTN_ESCAPE, 222, 104, "Esc" }, { BTN_VIEW, 285, 104, "View" }, { BTN_EDIT, 348, 104, "Edit" }, { BTN_RUN, 411, 104, "Run" },
        { BTN_BACK, 222, 172, "Back" }, { BTN_PTT, 285, 172, "PTT" }, { BTN_APPSWITCH, 348, 172, "Apps" }, { BTN_POWER_SK, 411, 172, "Soft" } };
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) {
        bool now = m->keys & K[i].bit, seen = m->keys_seen & K[i].bit;
        gfx_round(K[i].x, K[i].y, 58, 42, 8, now ? accent : seen ? C_GREEN : C_PANEL);
        centered(K[i].x, 58, K[i].y, 42, F_SMALL, K[i].t, now || seen ? C_DARK : C_FG);
    }
    centered(0, LCD_W, 280, 22, F_SMALL, S_T_KEYS_HELP, C_DIM);
}
/* One or two lines, cut at a space */
static void draw_toast(const ui_model_t *m) {
    char a[64], *b = a + strlen(m->toast);
    memcpy(a, m->toast, sizeof a);
    const char *rest = "";
    while (gfx_width(F_SMALL, a) > 424) {
        b = strrchr(a, ' ');
        if (!b) break;
        *b = 0;
    }
    if (m->toast[strlen(a)]) rest = m->toast + strlen(a) + 1;
    int h = *rest ? 58 : 36;
    uint16_t c = m->toast_kind == 2 ? C_RED : accent;
    gfx_round(18, 1, 444, h, 9, c);          /* over the status bar: hides as little as possible */
    gfx_round(20, 3, 440, h - 4, 7, C_PANEL);
    centered(20, 440, 3, *rest ? 27 : 32, F_SMALL, a, C_FG);
    if (*rest) centered(20, 440, 28, 27, F_SMALL, rest, C_FG);
}

static bool full_view(const ui_model_t *m) { return m->view == V_COLOR; }
void render_draw(const ui_model_t *m, const uint8_t *frame) {
    set_accent(m->accent);
    if (full_view(m)) gfx_fill(0, 0, LCD_W, LCD_H, m->color);
    else {
        gfx_fill(0, BAR_H, LCD_W, LCD_H - BAR_H, C_BG);
        draw_bar(m);
    }
    switch ((view_t)m->view) {
    case V_LINUX: draw_image(m, frame); draw_footer(m); break;
    case V_GRAPH: draw_graph(m); break;
    case V_TERM:
        for (int r = 0; r < term_rows(m); r++) draw_term_row(m, r);
        if (m->kbd) draw_keyboard(m);
        break;
    case V_SNAKE: draw_snake(m); break;
    case V_TOUCH: draw_trail(m); break;
    case V_KEYS: draw_keys(m); break;
    default: break;
    }
    for (int i = 0; i < m->n; i++) draw_widget(&m->w[i], i == m->sel);
    if (m->toast_kind) draw_toast(m);
}

/* What changed between two models of the same screen: nothing but the bar, or nothing but the text of the console */
bool render_same_body(const ui_model_t *a, const ui_model_t *b) {
    return a->view == b->view && a->scale == b->scale && a->accent == b->accent && !a->toast_kind && !b->toast_kind &&
           a->kbd == b->kbd && a->kbd_sel == b->kbd_sel && a->sel == b->sel && a->n == b->n && !memcmp(a->w, b->w, sizeof a->w);
}
uint32_t render_term_changes(const ui_model_t *a, const ui_model_t *b) {
    uint32_t rows = 0;
    const term_screen_t *t = &a->u.term, *u = &b->u.term;
    int top = term_top(a), old = term_top(b);
    bool cursor = t->cx != u->cx || t->cy != u->cy || t->cursor_on != u->cursor_on;
    for (int r = 0; r < term_rows(a); r++) {
        int i = top + r, j = old + r;
        if (memcmp(t->ch[i], u->ch[j], TERM_COLS) || memcmp(t->at[i], u->at[j], TERM_COLS) || (cursor && (i == t->cy || j == u->cy))) rows |= 1u << r;
    }
    return rows;
}

#ifndef OCELLUS_HOST_TEST
#include "lcd.h"
#include "cpu_link.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/sync.h"

static critical_section_t cs;
static ui_model_t shared;
static volatile uint32_t inits;

void ui_publish(const ui_model_t *m) {
    critical_section_enter_blocking(&cs);
    uint32_t seq = shared.seq + 1;
    shared = *m;
    shared.seq = seq;
    critical_section_exit(&cs);
}
void ui_snapshot(ui_model_t *m) {
    critical_section_enter_blocking(&cs);
    *m = shared;
    critical_section_exit(&cs);
}
uint32_t render_lcd_inits(void) { return inits; }

static void push(int y, int h) { lcd_blit(0, y, LCD_W, h, &gfx_fb[y][0], LCD_W); }

static void core1_main(void) {
    static ui_model_t m, prev;
    const uint8_t *frame = NULL;
    bool lcd_on = false;
    int palette = -1;
    multicore_lockout_victim_init();               /* makes flash writes from core 0 safe */
    for (;;) {
        ui_snapshot(&m);
        if (!m.powered) {
            if (lcd_on) { lcd_pins_idle(); lcd_on = false; }
            sleep_ms(20);
            continue;
        }
        bool all = false, fresh = false;
        if (!lcd_on) {
            lcd_init();
            gfx_fill(0, 0, LCD_W, LCD_H, C_BG);
            lcd_on = all = fresh = true;
        }
        if (all || m.rotate != prev.rotate || m.invert != prev.invert) { lcd_orientation(m.rotate, m.invert); all = true; }
        if (m.palette != palette) { gfx_set_palette(m.palette); palette = m.palette; all = true; }

        const uint8_t *f = cpu_link_take_frame();
        if (f) frame = f;
        if (!cpu_link_has_frame()) frame = NULL;    /* CM5 off or restarted */

        if (all || m.seq != prev.seq) {
            bool same = !all && !f && render_same_body(&m, &prev);
            /* Over the Linux image, a battery change redraws only the bar and the footer */
            if (same && m.view == V_LINUX) { draw_bar(&m); push(0, BAR_H); draw_footer(&m); push(298, 22); }
            /* Console: only the rows that changed */
            else if (same && m.view == V_TERM) {
                uint32_t rows = render_term_changes(&m, &prev);
                draw_bar(&m); push(0, BAR_H);
                for (int r = 0; r < TERM_ROWS; r++) if (rows >> r & 1) {
                    int k = r;
                    for (; r < TERM_ROWS && (rows >> r & 1); r++) draw_term_row(&m, r);
                    push(BAR_H + k * 16, (r - k) * 16);
                }
            } else { render_draw(&m, frame); push(0, LCD_H); }
        } else if (f && m.view == V_LINUX && m.toast_kind) {
            render_draw(&m, frame); push(0, LCD_H);
        } else if (f && m.view == V_LINUX) {
            int x, y, w, h;
            ui_image_rect(m.scale, &x, &y, &w, &h);
            gfx_linux_image(f, x, y, w, h);
            lcd_blit(x, y, w, h, &gfx_fb[y][x], LCD_W);
        } else sleep_us(500);
        if (fresh) inits++;                         /* the image is there: the backlight may come on */
        prev = m;
    }
}

void render_start(void) {
    critical_section_init(&cs);
    multicore_launch_core1(core1_main);
}
#endif
