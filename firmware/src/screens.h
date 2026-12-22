/* screens.h - between ui.c (inputs) and screens.c (content). Core 0. */
#pragma once
#include "ui.h"

typedef enum {
    S_MAIN = 0, S_MENU, S_TOOLS, S_ACTIONS, S_SYSTEM, S_CONSOLE, S_POWER, S_LOG, S_ABOUT, S_I2C,
    S_SETTINGS, S_SET_DISPLAY, S_SET_POWER, S_SET_SIGNALS,
    S_TEST, S_TEST_COLOR, S_TEST_TOUCH, S_TEST_KEYS, S_TORCH, S_WATCH, S_TIMER, S_SNAKE,
    S_ASK_FORCE, S_ASK_FLASH, S_ASK_ACTION, S_ASK_RESET, S_COUNT
} screen_t;
typedef enum {
    A_NONE = 0, A_GO, A_BACK, A_START, A_STOP, A_REBOOT, A_FLASH, A_FORCE, A_EXT, A_LOCK,       /* arg of A_GO: screen */
    A_BRIGHT, A_SCALE, A_COLOR, A_ACCENT, A_ROTATE, A_SLEEP, A_AUTO, A_PLUG, A_LIMIT, A_ALERT,
    A_VIBRATE, A_LEDS, A_GAUGE, A_STEALTH, A_RESET,
    A_RUN, A_KBD, A_SEND, A_GRAPH, A_PAGE, A_SCAN, A_NEXT_COLOR, A_TEST_LEDS, A_TEST_MOTOR,
    A_WATCH, A_WATCH_RESET, A_TIMER, A_TIMER_ADD, A_TIMER_RESET, A_SNAKE_NEW
} action_t;

extern screen_t scr;
extern int sel;                       /* rank among the active items */
extern ui_model_t shown;              /* last published model */

static inline bool ui_active(const widget_t *w) { return w->style >= W_BTN; }
void screens_build(ui_model_t *m);    /* fills view, widgets, state and footer */
void screens_act(action_t a, int arg, int d);
void screens_go(screen_t s);
void screens_back(void);
/* A key or a touch the screen handles itself. false = normal navigation */
bool screens_key(uint16_t edge);
bool screens_touch(int x, int y, bool first);
void screens_task(uint32_t now);      /* timer, snake, answers from Linux */
bool screens_full_light(void);        /* torch: full backlight, no sleep */
bool screens_awake(void);             /* stopwatch, game, test: no sleep */
bool linux_up(void);
