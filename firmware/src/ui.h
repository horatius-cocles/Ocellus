/*
 * ui.h - user interface of the Pico.
 *   ui.c      core 0: keys, touch, backlight, lock, messages
 *   screens.c core 0: content of every screen and what the buttons do
 *   render.c  core 1: draws the published model
 * Touches are looked up in the published list: what is drawn is what reacts.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "term.h"
#include "monitor.h"
#include "snake.h"

#define BAR_H       28      /* status bar */
#define UI_MAX      20
typedef enum { W_TEXT = 0, W_DIM, W_WARN, W_TITLE, W_BIG, W_CENTER, W_CENTER_DIM, W_INFO,
               W_BTN, W_BTN_MAIN, W_BTN_DANGER, W_TILE, W_ROW, W_ROW_ADJ } style_t;   /* W_BTN and above: active */

typedef struct {
    int16_t x, y, w, h;
    uint8_t style, action, arg, icon;
    char label[60];
    char value[40];
} widget_t;

/* What fills the screen besides the widgets */
typedef enum { V_NONE = 0, V_LINUX, V_GRAPH, V_TERM, V_SNAKE, V_COLOR, V_TOUCH, V_KEYS } view_t;
#define TRAIL_MAX 48
typedef struct {
    uint32_t seq;
    bool powered;                   /* display powered */
    bool menu_btn;                  /* Menu button in the bar */
    bool locked;
    uint8_t view;
    uint8_t scale, palette, rotate, invert, accent;
    int8_t batt_pct;                /* -1 = unknown */
    bool batt_low, batt_chg, on_usb;
    char state[28];
    char clock[8];                  /* "" = time unknown */
    char footer[60];                /* below the Linux image */
    uint8_t toast_kind;             /* 0 = none, 1 = message, 2 = warning */
    char toast[64];
    uint8_t kbd, kbd_sel;           /* on-screen keyboard: page (0 = hidden) and key under the D-pad */
    uint16_t color;                 /* V_COLOR */
    uint16_t keys, keys_seen;       /* V_KEYS */
    int8_t sel;                     /* item selected with the D-pad, -1 = none */
    uint8_t n;
    widget_t w[UI_MAX];
    union {
        term_screen_t term;
        struct { int16_t v[MON_POINTS]; uint16_t n; bool volts; } graph;
        struct { uint8_t x[SNAKE_W * SNAKE_H], y[SNAKE_W * SNAKE_H]; int16_t len; uint8_t food_x, food_y; } snake;
        struct { int16_t x[TRAIL_MAX], y[TRAIL_MAX]; uint8_t n; } trail;
    } u;
} ui_model_t;

void ui_init(void);
void ui_task(void);                 /* core 0, continuously */
void ui_expander_irq(void);
void ui_settings_changed(void);
void ui_image_rect(int scale, int *x, int *y, int *w, int *h);
void ui_lock(void);
/* kind: 1 = message, 2 = warning, 3 = message from Linux, shown longer */
void ui_toast(int kind, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* Remote control through USB (tools/ocellusctl.py) */
void ui_inject_keys(uint16_t reg_bits);
void ui_inject_tap(int x, int y);

/* Exchange between cores */
void ui_publish(const ui_model_t *m);
void ui_snapshot(ui_model_t *m);
void render_start(void);            /* starts core 1 */
uint32_t render_lcd_inits(void);    /* number of display start-ups: the touch controller was reset */
/* Drawing only, also used by test/test_screens.c */
void render_draw(const ui_model_t *m, const uint8_t *frame);
bool render_same_body(const ui_model_t *a, const ui_model_t *b);
uint32_t render_term_changes(const ui_model_t *now, const ui_model_t *before);   /* one bit per row on the screen */
