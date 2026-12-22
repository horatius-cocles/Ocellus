/* screens.c - content of every screen and what its buttons do. See ui.h and screens.h. */
#include "screens.h"
#include "board.h"
#include "cli.h"
#include "clock.h"
#include "cm5.h"
#include "cpu_link.h"
#include "eventlog.h"
#include "expander.h"
#include "gfx.h"
#include "haptic.h"
#include "i2c_sens.h"
#include "kbd.h"
#include "leds.h"
#include "regs.h"
#include "settings.h"
#include "touch.h"
#include "ui_text.h"
#include "version.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

screen_t scr;
int sel;
static ui_model_t *m;
static uint8_t sel_of[S_COUNT];              /* where the D-pad was, to find it again when coming back */
static uint8_t came_from[S_COUNT];           /* the screen "Back" returns to */
static int page;                             /* event log */
static bool volts;                           /* graph: voltage instead of power */
static uint8_t kbd_page, kbd_sel;
static uint8_t i2c_found[16]; static int i2c_n = -1;
static uint8_t test_color;
static uint16_t keys_seen;
static struct { int16_t x[TRAIL_MAX], y[TRAIL_MAX]; uint8_t n; } trail;
static snake_t snake; static uint32_t t_snake;
static uint8_t action_asked, action_wait; static uint32_t t_action;
static bool action_spoke;                     /* the running action has sent its own message */
static uint32_t t_led_test;

static uint32_t ms(void) { return to_ms_since_boot(get_absolute_time()); }
static bool off(void) { return cm5_power()->st == PS_OFF; }
bool linux_up(void) { return cm5_power()->st == PS_ON && regs_get(REG_CPUSTATE) >= CPU_KERNEL_INIT; }
bool screens_full_light(void) { return scr == S_TORCH; }
bool screens_awake(void) { return scr == S_TORCH || scr == S_SNAKE || scr == S_TEST_KEYS || scr == S_TEST_TOUCH || (scr == S_WATCH && watch_running()) || (scr == S_TIMER && timer_running()); }

/* ---------------- Building blocks ---------------- */
static widget_t *add(style_t s, action_t a, int x, int y, int w, int h, const char *label) {
    if (m->n >= UI_MAX) return &m->w[UI_MAX - 1];
    widget_t *i = &m->w[m->n++];
    memset(i, 0, sizeof *i);
    i->x = (int16_t)x; i->y = (int16_t)y; i->w = (int16_t)w; i->h = (int16_t)h; i->style = (uint8_t)s; i->action = (uint8_t)a;
    snprintf(i->label, sizeof i->label, "%s", label);
    return i;
}
static void button(style_t s, action_t a, int arg, int x, int y, int w, int h, const char *label) { add(s, a, x, y, w, h, label)->arg = (uint8_t)arg; }

static void title(const char *t) {
    add(W_TITLE, A_NONE, 16, 36, 200, 28, t);
    add(W_BTN, A_BACK, 356, 34, 112, 34, S_BTN_BACK);
}
static void row(int i, style_t s, action_t a, int arg, const char *label, const char *value) {
    widget_t *w = add(s, a, 12, 74 + i * 40, 456, 37, label);
    w->arg = (uint8_t)arg;
    snprintf(w->value, sizeof w->value, "%s", value);
}
static void info(int y, const char *label, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void info(int y, const char *label, const char *fmt, ...) {
    widget_t *w = add(W_INFO, A_NONE, 16, y, 448, 22, label);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(w->value, sizeof w->value, fmt, ap);
    va_end(ap);
}
static int tile_n;
static widget_t *tile(icon_t ic, action_t a, int arg, const char *label) {
    int i = tile_n++;
    widget_t *w = add(W_TILE, a, 12 + i % 4 * 116, 74 + i / 4 * 82, 108, 74, label);
    w->icon = (uint8_t)ic; w->arg = (uint8_t)arg;
    return w;
}
static const char *yes_no(bool b) { return b ? S_YES : S_NO; }

static void ask(const char *t, const char *l1, const char *l2, const char *go_, action_t a, int arg) {
    add(W_TITLE, A_NONE, 24, 60, 430, 28, t);
    add(W_TEXT, A_NONE, 24, 106, 430, 22, l1);
    add(W_TEXT, A_NONE, 24, 132, 430, 22, l2);
    add(W_BTN, A_BACK, 24, 210, 208, 64, S_BTN_CANCEL);           /* default choice: do nothing */
    button(W_BTN_DANGER, a, arg, 248, 210, 208, 64, go_);
}

static void duration(char *b, size_t n, int minutes) {
    if (minutes < 0) snprintf(b, n, "--");
    else if (minutes < 60) snprintf(b, n, S_MIN_FMT, (unsigned)minutes);
    else snprintf(b, n, S_H_MIN_FMT, minutes / 60, minutes % 60);
}

/* ---------------- Home and Linux ---------------- */
static void screen_home(void) {
    const charger_t *c = cm5_charger();
    const power_t *p = cm5_power();
    char b[60], d[20];
    if (cm5_battery()->pct >= 0) {
        snprintf(b, sizeof b, "%d%%", cm5_battery()->pct);
        add(W_BIG, A_NONE, 24, 36, 200, 74, b);
        add(W_TEXT, A_NONE, 250, 46, 210, 22, c->chg_stat == 7 ? S_FULL : c->charging ? S_CHARGING :
            c->vbus_present ? S_ON_USB : S_ON_BATT);
        snprintf(b, sizeof b, S_V, c->vbat_mv / 1000, c->vbat_mv % 1000 / 10);
        add(W_DIM, A_NONE, 250, 70, 210, 22, b);
        if (cm5_monitor()->minutes >= 0) {
            duration(d, sizeof d, cm5_monitor()->minutes);
            snprintf(b, sizeof b, c->charging ? S_TO_FULL : S_TO_EMPTY, d);
            add(W_DIM, A_NONE, 250, 94, 210, 22, b);
        }
    } else {
        add(W_TITLE, A_NONE, 24, 50, 430, 28, "Ocellus");
        add(W_DIM, A_NONE, 24, 82, 430, 22, S_NO_BATT);
    }
    if (p->external) add(W_WARN, A_NONE, 24, 124, 440, 22, S_EXTERNAL);
    else if (p->why) add(p->why == POWER_WHY_HALTED || p->why == POWER_WHY_FORCED ? W_DIM : W_WARN, A_NONE, 24, 124, 440, 22, cm5_why_text(p->why));
    add(W_BTN_MAIN, A_START, 24, 158, 432, 72, S_BTN_START);
    button(W_BTN, A_GO, S_MENU, 24, 246, 136, 54, S_BTN_MENU);
    button(W_BTN, A_GO, S_POWER, 172, 246, 136, 54, S_BTN_POWER);
    button(W_BTN, A_GO, S_SETTINGS, 320, 246, 136, 54, S_BTN_SETTINGS);
}

static void screen_running(void) {
    const power_t *p = cm5_power();
    char b[60];
    uint32_t s = (ms() - p->t_state) / 1000;
    if (p->flash) {
        add(W_TITLE, A_NONE, 24, 64, 430, 28, S_FLASH_1);
        add(W_TEXT, A_NONE, 24, 108, 430, 22, S_FLASH_2);
        add(W_TEXT, A_NONE, 24, 134, 430, 22, S_FLASH_3);
        button(W_BTN_DANGER, A_GO, S_ASK_FORCE, 24, 210, 432, 64, S_M_STOP);
        return;
    }
    if (p->st == PS_STOPPING) {
        add(W_CENTER, A_NONE, 0, 110, 480, 28, S_STOP_1);
        snprintf(b, sizeof b, S_WAIT_FMT, (unsigned)s);
        add(W_CENTER_DIM, A_NONE, 0, 142, 480, 22, b);
        add(W_CENTER_DIM, A_NONE, 0, 168, 480, 22, S_STOP_2);
        if (s >= 20) button(W_BTN_DANGER, A_GO, S_ASK_FORCE, 130, 226, 220, 54, S_BTN_FORCE);
        return;
    }
    int cs = regs_get(REG_CPUSTATE);
    if (cpu_link_has_frame() || cs == CPU_ONLINE) {
        const charger_t *c = cm5_charger();
        m->view = V_LINUX;
        if (!c->valid || !c->batt_present) snprintf(m->footer, sizeof m->footer, "%s", S_NO_BATT);
        else snprintf(m->footer, sizeof m->footer, S_BATT_LINE_FMT, c->vbat_mv / 1000, c->vbat_mv % 1000 / 10, c->ibat_ma);
        return;
    }
    add(W_CENTER, A_NONE, 0, 90, 480, 28, S_WAIT_1);
    snprintf(b, sizeof b, S_WAIT_FMT, (unsigned)s);
    add(W_CENTER_DIM, A_NONE, 0, 122, 480, 22, b);
    if (s >= 60) add(W_CENTER_DIM, A_NONE, 0, 156, 480, 22, S_WAIT_LONG);
    button(W_BTN, A_GO, S_CONSOLE, 130, 210, 220, 54, S_WAIT_CONSOLE);
}

static void screen_menu(void) {
    const extport_t *e = cm5_extport();
    title(S_T_MENU);
    tile_n = 0;
    if (off()) {
        tile(IC_START, A_START, 0, S_BTN_START);
        tile(IC_POWER, A_GO, S_POWER, S_BTN_POWER);
        tile(IC_CONSOLE, A_GO, S_CONSOLE, S_M_CONSOLE);
        tile(IC_TOOLS, A_GO, S_TOOLS, S_M_TOOLS);
        tile(IC_GEAR, A_GO, S_SETTINGS, S_BTN_SETTINGS);
        tile(IC_LIST, A_GO, S_LOG, S_M_LOG);
        tile(IC_FLASH, A_GO, S_ASK_FLASH, S_BTN_FLASH);
        tile(IC_LOCK, A_LOCK, 0, S_M_LOCK);
        return;
    }
    tile(IC_LINUX, A_GO, S_MAIN, S_M_LINUX);
    tile(IC_WIFI, A_GO, S_ACTIONS, S_M_ACTIONS);
    tile(IC_CONSOLE, A_GO, S_CONSOLE, S_M_CONSOLE);
    tile(IC_CHIP, A_GO, S_SYSTEM, S_M_SYSTEM);
    tile(IC_POWER, A_GO, S_POWER, S_BTN_POWER);
    snprintf(tile(IC_PLUG, A_EXT, 0, S_M_EXT)->value, 8, "%s", e->fault ? "!" : e->on ? "1" : "0");
    tile(IC_TOOLS, A_GO, S_TOOLS, S_M_TOOLS);
    tile(IC_GEAR, A_GO, S_SETTINGS, S_BTN_SETTINGS);
    tile(IC_LOCK, A_LOCK, 0, S_M_LOCK);
    tile(IC_RESTART, A_REBOOT, 0, S_M_REBOOT);
    tile(IC_STOP, A_STOP, 0, S_M_STOP);
    tile(IC_CUT, A_GO, S_ASK_FORCE, S_BTN_FORCE);
}

static void screen_tools(void) {
    title(S_M_TOOLS);
    tile_n = 0;
    tile(IC_TORCH, A_GO, S_TORCH, S_TL_TORCH);
    tile(IC_WATCH, A_GO, S_WATCH, S_TL_WATCH);
    tile(IC_TIMER, A_GO, S_TIMER, S_TL_TIMER);
    tile(IC_SNAKE, A_GO, S_SNAKE, S_TL_SNAKE);
    tile(IC_CHIP, A_SCAN, 0, S_TL_I2C);
    tile(IC_TEST, A_GO, S_TEST, S_TL_TEST);
    tile(IC_LIST, A_GO, S_LOG, S_M_LOG);
    tile(IC_INFO, A_GO, S_ABOUT, S_TL_ABOUT);
}

/* ---------------- Linux: actions, state, console ---------------- */
static bool action_text(int i, char name[ACTION_NAME], char state[TEXT_SLOT - ACTION_NAME]) {
    regs_text((TEXT_ACTION + i) * TEXT_SLOT, ACTION_NAME, name);
    regs_text((TEXT_ACTION + i) * TEXT_SLOT + ACTION_NAME, TEXT_SLOT - ACTION_NAME, state);
    return name[0] != 0;
}
static const char *bare(const char *name) { return name[0] == '!' ? name + 1 : name; }

static void screen_actions(void) {
    char n[ACTION_NAME], s[TEXT_SLOT - ACTION_NAME];
    int k = 0;
    title(S_M_ACTIONS);
    for (int i = 0; i < ACTIONS_MAX && cm5_host_fresh(); i++) {
        if (!action_text(i, n, s)) continue;
        widget_t *w = add(W_ROW, A_RUN, 12 + k % 2 * 232, 74 + k / 2 * 40, 224, 37, bare(n));
        w->arg = (uint8_t)(i + 1);
        snprintf(w->value, sizeof w->value, "%s", s);
        k++;
    }
    if (!k) { add(W_TEXT, A_NONE, 24, 110, 430, 22, S_NO_SERVICE_1); add(W_DIM, A_NONE, 24, 136, 430, 22, S_NO_SERVICE_2); }
}

static void screen_system(void) {
    char t[TEXT_SLOT];
    title(S_M_SYSTEM);
    if (!cm5_host_fresh()) { add(W_TEXT, A_NONE, 24, 110, 430, 22, S_NO_SERVICE_1); add(W_DIM, A_NONE, 24, 136, 430, 22, S_NO_SERVICE_2); return; }
    regs_text(TEXT_HOSTNAME * TEXT_SLOT, TEXT_SLOT, t); info(78, S_Y_NAME, "%s", t);
    regs_text(TEXT_IP * TEXT_SLOT, TEXT_SLOT, t);       info(107, S_Y_IP, "%s", t[0] ? t : "--");
    regs_text(TEXT_WIFI * TEXT_SLOT, TEXT_SLOT, t);     info(136, S_Y_WIFI, "%s", t[0] ? t : "--");
    regs_text(TEXT_OS * TEXT_SLOT, TEXT_SLOT, t);       info(165, S_Y_OS, "%s", t);
    int c = (int16_t)regs_get(REG_PP_HOST_TEMP);
    info(194, S_Y_CPU, "%d %%   %d.%d °C", regs_get(REG_PP_HOST_LOAD), c / 10, c % 10);
    info(223, S_Y_MEM, "%d %% / %d %%", regs_get(REG_PP_HOST_MEM), regs_get(REG_PP_HOST_DISK));
    uint16_t f = regs_get(REG_PP_HOST_FLAGS);
    info(252, S_Y_LIMITS, "%s", f & HOST_FLAG_UNDERVOLT ? S_Y_UNDERVOLT : f & (HOST_FLAG_THROTTLED | HOST_FLAG_HOT) ? S_Y_HOT : f & HOST_FLAG_CAPPED ? S_Y_CAPPED : S_Y_NONE);
}

static void screen_console(void) {
    m->view = V_TERM;
    m->u.term = term;
    m->kbd = kbd_page; m->kbd_sel = kbd_sel;
    static const struct { const char *t; uint8_t a, arg; int16_t x, w; } B[] = {
        { S_K_KEYBOARD, A_KBD, 0, 4, 100 }, { "Tab", A_SEND, 9, 110, 60 }, { "Esc", A_SEND, 27, 176, 60 },
        { "Ctrl C", A_SEND, 3, 242, 72 }, { "Ctrl D", A_SEND, 4, 320, 72 }, { S_BTN_BACK, A_BACK, 0, 398, 78 } };
    for (unsigned i = 0; i < sizeof B / sizeof B[0]; i++) button(W_BTN, (action_t)B[i].a, B[i].arg, B[i].x, 288, B[i].w, 29, B[i].t);
}

/* ---------------- Power, log, about ---------------- */
static void screen_power(void) {
    const monitor_t *q = cm5_monitor();
    const charger_t *c = cm5_charger();
    char d[20];
    title(S_BTN_POWER);
    button(W_BTN, A_GRAPH, 0, 228, 34, 120, 34, volts ? S_P_SHOW_W : S_P_SHOW_V);
    m->view = V_GRAPH;
    m->u.graph.volts = volts;
    m->u.graph.n = q->h.n;
    memcpy(m->u.graph.v, volts ? q->h.mv : q->h.mw, sizeof m->u.graph.v);
    int mw = -c->ibat_ma * c->vbat_mv / 1000, a = mw < 0 ? -mw : mw;
    if (c->valid && c->batt_present) info(212, S_P_NOW, S_V "   %+d mA   %s%d.%d W", c->vbat_mv / 1000, c->vbat_mv % 1000 / 10, c->ibat_ma, mw > 0 ? "-" : "+", a / 1000, a % 1000 / 100);
    else info(212, S_P_NOW, "%s", S_NO_BATT);
    duration(d, sizeof d, q->minutes);
    info(237, c->charging ? S_P_FULL_IN : S_P_LEFT, "%s", d);
    info(262, S_P_ENERGY, "%d.%d Wh / %d.%d Wh", (int)q->out_mwh / 1000, (int)q->out_mwh % 1000 / 100, (int)q->in_mwh / 1000, (int)q->in_mwh % 1000 / 100);
    if (c->valid && c->vbus_present) info(287, S_I_USBC, S_V "   %d mA   %d °C", c->vbus_mv / 1000, c->vbus_mv % 1000 / 10, c->ibus_ma, c->tdie_dc / 10);
    else info(287, S_I_USBC, "%s", c->valid ? S_P_UNPLUGGED : "--");
}

static void stamp(char *b, size_t n, uint32_t s) {
    uint32_t now = ms() / 1000;
    if (clock_known()) { uint32_t t = clock_epoch(ms()) - (now - s); snprintf(b, n, "%02u:%02u:%02u", (unsigned)(t / 3600 % 24), (unsigned)(t / 60 % 60), (unsigned)(t % 60)); }
    else snprintf(b, n, "+%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
}
static void screen_log(void) {
    char b[16];
    title(S_M_LOG);
    int count = evlog_count(), pages = (count + 7) / 8;
    if (page >= pages) page = 0;
    if (pages > 1) button(W_BTN, A_PAGE, 0, 228, 34, 120, 34, page + 1 < pages ? S_L_OLDER : S_L_NEWEST);
    for (int i = 0; i < 8 && page * 8 + i < count; i++) {
        const event_t *e = evlog_get(page * 8 + i);
        stamp(b, sizeof b, e->s);
        info(78 + i * 28, e->text, "%s", b);
    }
}

static void screen_about(void) {
    cpu_link_stats_t s = cpu_link_stats();
    int v = cm5_vsys_mv();
    title(S_TL_ABOUT);
    info(78, S_I_FW, "%s", OCELLUS_VERSION_STR);
    info(107, S_I_BUILD, "%s", __DATE__);
    info(136, S_I_RAILS, "%s / %s", yes_no(cm5_board_5v()), yes_no(cm5_rail()));
    info(165, S_I_PICO, S_V "   %d °C", v / 1000, v % 1000 / 10, cm5_pico_temp_dc() / 10);
    info(194, S_I_PARTS, "%s / %s / %s", yes_no(exp_present()), yes_no(touch_present()), yes_no(cm5_charger()->valid));
    info(223, S_I_FRAMES, "%lu / %lu", (unsigned long)s.frames_ok, (unsigned long)s.frames_short);
    uint32_t up = ms() / 1000;
    info(252, S_I_UPTIME, "%u:%02u:%02u", (unsigned)(up / 3600), (unsigned)(up / 60 % 60), (unsigned)(up % 60));
    add(W_DIM, A_NONE, 16, 284, 448, 22, S_I_LICENSE);
}

static const char *chip_name(uint8_t a) {
    return a == ADDR_EXPANDER ? S_C_KEYS : a == ADDR_TOUCH ? S_C_TOUCH : a == ADDR_CHARGER ? S_C_CHARGER : S_C_OTHER;
}
static void screen_i2c(void) {
    title(S_TL_I2C);
    add(W_BTN, A_SCAN, 228, 34, 120, 34, S_C_AGAIN);
    char b[8];
    if (i2c_n <= 0) add(W_TEXT, A_NONE, 24, 110, 430, 22, S_C_NOTHING);
    for (int i = 0; i < i2c_n && i < 8; i++) { snprintf(b, sizeof b, "0x%02X", i2c_found[i]); info(78 + i * 28, b, "%s", chip_name(i2c_found[i])); }
}

/* ---------------- Settings ---------------- */
static void screen_settings(void) {
    title(S_BTN_SETTINGS);
    row(0, W_ROW, A_GO, S_SET_DISPLAY, S_G_DISPLAY, ">");
    row(1, W_ROW, A_GO, S_SET_POWER, S_G_POWER, ">");
    row(2, W_ROW, A_GO, S_SET_SIGNALS, S_G_SIGNALS, ">");
    row(3, W_ROW, A_STEALTH, 0, S_SET_STEALTH, settings.stealth ? S_ON : S_OFF);
    row(4, W_ROW, A_GO, S_ASK_RESET, S_SET_RESET, "");
}
static void screen_set_display(void) {
    static const char *const sc[] = { S_SC_FULL, S_SC_15, S_SC_1 };
    static const char *const pal[] = { S_PAL_0, S_PAL_1, S_PAL_2, S_PAL_3 };
    static const char *const acc[ACCENTS] = { S_AC_0, S_AC_1, S_AC_2, S_AC_3, S_AC_4 };
    char b[16];
    title(S_G_DISPLAY);
    snprintf(b, sizeof b, "%d%%", settings.backlight * 100 / 255);
    row(0, W_ROW_ADJ, A_BRIGHT, 0, S_SET_BRIGHT, b);
    if (settings.sleep_min) snprintf(b, sizeof b, S_MIN_FMT, settings.sleep_min); else snprintf(b, sizeof b, "%s", S_NEVER);
    row(1, W_ROW_ADJ, A_SLEEP, 0, S_SET_SLEEP, b);
    row(2, W_ROW_ADJ, A_ACCENT, 0, S_SET_ACCENT, acc[settings.accent % ACCENTS]);
    row(3, W_ROW_ADJ, A_SCALE, 0, S_SET_SCALE, sc[settings.scale % 3]);
    row(4, W_ROW_ADJ, A_COLOR, 0, S_SET_COLOR, pal[settings.palette & 3]);
    row(5, W_ROW_ADJ, A_ROTATE, 0, S_SET_ROTATE, yes_no(settings.rotate));
}
static void screen_set_power(void) {
    char b[16];
    title(S_G_POWER);
    row(0, W_ROW_ADJ, A_AUTO, 0, S_SET_AUTO, yes_no(settings.auto_boot));
    row(1, W_ROW_ADJ, A_PLUG, 0, S_SET_PLUG, yes_no(settings.auto_plug));
    snprintf(b, sizeof b, "%u%%", settings.charge_limit);
    row(2, W_ROW_ADJ, A_LIMIT, 0, S_SET_LIMIT, b);
    row(3, W_ROW_ADJ, A_ALERT, 0, S_SET_ALERT, yes_no(settings.batt_alert));
    add(W_DIM, A_NONE, 16, 246, 448, 22, S_LIMIT_1);
    add(W_DIM, A_NONE, 16, 270, 448, 22, S_LIMIT_2);
}
static void screen_set_signals(void) {
    static const char *const lev[] = { S_OFF, S_LV_LOW, S_LV_MED, S_LV_FULL };
    title(S_G_SIGNALS);
    row(0, W_ROW_ADJ, A_VIBRATE, 0, S_SET_VIBRATE, yes_no(settings.vibrate));
    row(1, W_ROW_ADJ, A_LEDS, 0, S_SET_LEDS, lev[settings.led_level & 3]);
    row(2, W_ROW_ADJ, A_GAUGE, 0, S_SET_GAUGE, yes_no(settings.led_gauge));
}

/* ---------------- Tools ---------------- */
static void screen_test(void) {
    title(S_TL_TEST);
    row(0, W_ROW, A_GO, S_TEST_COLOR, S_T_COLORS, ">");
    row(1, W_ROW, A_GO, S_TEST_TOUCH, S_T_TOUCH, touch_present() ? ">" : S_T_MISSING);
    row(2, W_ROW, A_GO, S_TEST_KEYS, S_T_KEYS, exp_present() ? ">" : S_T_MISSING);
    row(3, W_ROW, A_TEST_LEDS, 0, S_T_LEDS, "");
    row(4, W_ROW, A_TEST_MOTOR, 0, S_T_MOTOR, "");
}
static void screen_watch(void) {
    uint32_t t = watch_ms(ms());
    char b[24];
    title(S_TL_WATCH);
    snprintf(b, sizeof b, "%02u:%02u.%u", (unsigned)(t / 60000), (unsigned)(t / 1000 % 60), (unsigned)(t / 100 % 10));
    add(W_BIG, A_NONE, 100, 100, 300, 74, b);
    add(W_BTN, A_WATCH_RESET, 24, 220, 208, 64, S_W_RESET);
    add(W_BTN_MAIN, A_WATCH, 248, 220, 208, 64, watch_running() ? S_W_STOP : S_BTN_START);
}
static void screen_timer(void) {
    uint32_t t = timer_left(ms());
    char b[24];
    title(S_TL_TIMER);
    if (t >= 3600) snprintf(b, sizeof b, "%u:%02u:%02u", (unsigned)(t / 3600), (unsigned)(t / 60 % 60), (unsigned)(t % 60));
    else snprintf(b, sizeof b, "%02u:%02u", (unsigned)(t / 60), (unsigned)(t % 60));
    add(W_BIG, A_NONE, t >= 3600 ? 110 : 150, 84, 300, 74, b);
    if (!timer_running()) {
        static const char *const L[] = { "-1 min", "+10 s", "+1 min", "+10 min" };
        for (int i = 0; i < 4; i++) button(W_BTN, A_TIMER_ADD, i, 24 + i * 110, 166, 102, 44, L[i]);
    }
    add(W_BTN, A_TIMER_RESET, 24, 224, 208, 64, S_W_RESET);
    add(W_BTN_MAIN, A_TIMER, 248, 224, 208, 64, timer_running() ? S_W_PAUSE : S_BTN_START);
}
static void screen_snake(void) {
    m->view = V_SNAKE;
    memcpy(m->u.snake.x, snake.x, sizeof snake.x);
    memcpy(m->u.snake.y, snake.y, sizeof snake.y);
    m->u.snake.len = (int16_t)snake.len; m->u.snake.food_x = snake.food_x; m->u.snake.food_y = snake.food_y;
    snprintf(m->footer, sizeof m->footer, S_SN_SCORE, snake.score, settings.snake_best);
    if (snake.over) {
        add(W_CENTER, A_NONE, 0, 90, 480, 28, S_SN_OVER);
        add(W_BTN_MAIN, A_SNAKE_NEW, 110, 150, 124, 54, S_SN_AGAIN);
        add(W_BTN, A_BACK, 246, 150, 124, 54, S_BTN_BACK);
    } else if (!snake.started) add(W_CENTER_DIM, A_NONE, 0, 210, 480, 22, S_SN_START);
}

static const char *state_text(void) {
    const power_t *p = cm5_power();
    if (p->flash) return S_ST_FLASH;
    switch (p->st) {
    case PS_OFF: return S_ST_OFF;
    case PS_STOPPING: return S_ST_STOPPING;
    case PS_STARTING: return S_ST_STARTING;
    default: break;
    }
    int c = regs_get(REG_CPUSTATE);
    return c < CPU_KERNEL_INIT ? S_ST_STARTING : c == CPU_KERNEL_INIT ? S_ST_KERNEL :
           c >= CPU_POWEROFF_REQ && c <= CPU_POWERED_OFF ? S_ST_STOPPING : S_ST_ONLINE;
}

void screens_build(ui_model_t *model) {
    static const uint16_t COLORS[] = { 0xF800, 0x07E0, 0x001F, 0xFFFF, 0x0000, 0x8410 };
    m = model;
    snprintf(m->state, sizeof m->state, "%s", state_text());
    m->menu_btn = scr == S_MAIN && cm5_power()->st == PS_ON && !cm5_power()->flash;
    char n[ACTION_NAME], s[TEXT_SLOT - ACTION_NAME];
    switch (scr) {
    case S_MAIN: if (off()) screen_home(); else screen_running(); break;
    case S_MENU: screen_menu(); break;
    case S_TOOLS: screen_tools(); break;
    case S_ACTIONS: screen_actions(); break;
    case S_SYSTEM: screen_system(); break;
    case S_CONSOLE: screen_console(); break;
    case S_POWER: screen_power(); break;
    case S_LOG: screen_log(); break;
    case S_ABOUT: screen_about(); break;
    case S_I2C: screen_i2c(); break;
    case S_SETTINGS: screen_settings(); break;
    case S_SET_DISPLAY: screen_set_display(); break;
    case S_SET_POWER: screen_set_power(); break;
    case S_SET_SIGNALS: screen_set_signals(); break;
    case S_TEST: screen_test(); break;
    case S_TEST_COLOR: m->view = V_COLOR; m->color = COLORS[test_color % 6]; break;
    case S_TORCH: m->view = V_COLOR; m->color = 0xFFFF; break;
    case S_TEST_TOUCH:
        m->view = V_TOUCH;
        memcpy(&m->u.trail, &trail, sizeof trail);
        title(S_T_TOUCH);
        break;
    case S_TEST_KEYS: m->view = V_KEYS; m->keys_seen = keys_seen; title(S_T_KEYS); break;
    case S_WATCH: screen_watch(); break;
    case S_TIMER: screen_timer(); break;
    case S_SNAKE: screen_snake(); break;
    case S_ASK_FORCE: ask(S_CF_TITLE, S_CF_1, S_CF_2, S_BTN_FORCE, A_FORCE, 0); break;
    case S_ASK_FLASH: ask(S_FL_TITLE, S_FL_1, S_FL_2, S_BTN_CONTINUE, A_FLASH, 0); break;
    case S_ASK_RESET: ask(S_RS_TITLE, S_RS_1, S_RS_2, S_BTN_CONTINUE, A_RESET, 0); break;
    case S_ASK_ACTION:
        if (!action_asked || !action_text(action_asked - 1, n, s)) snprintf(n, sizeof n, "--");
        ask(bare(n), S_AS_1, S_AS_2, S_BTN_CONTINUE, A_RUN, action_asked);
        break;
    default: break;
    }
}

/* ---------------- Actions ---------------- */
void screens_go(screen_t s) {
    if (s >= S_COUNT) return;
    screen_t from = scr;
    bool back = s == S_MAIN || came_from[scr] == s, asking = s >= S_ASK_FORCE;
    if (!back) { sel_of[scr] = (uint8_t)sel; came_from[s] = (uint8_t)scr; }
    scr = s;
    /* Coming back: same place. Going in: rank 0 is "Back" when there is a title, so start from the first useful item */
    sel = back ? sel_of[s] : (asking || s == S_SNAKE || s == S_CONSOLE) ? 0 : (s == S_WATCH || s == S_TIMER) ? UI_MAX : 1;   /* there, the last one: Start */
    if (from == S_TORCH || s == S_TORCH || from == S_TEST) leds_set_mode(s == S_TORCH ? LEDS_FIXED : LEDS_LINUX, 0xFFFFFF);
    t_led_test = 0;
    if (s == S_TEST_COLOR) test_color = 0;
    if (s == S_TEST_TOUCH) trail.n = 0;
    if (s == S_TEST_KEYS) keys_seen = 0;
    if (s == S_LOG) page = 0;
    if (s == S_SNAKE) snake_new(&snake, ms());
    if (s == S_CONSOLE && !touch_present()) kbd_page = 0;
    ui_settings_changed();                                   /* backlight of the torch */
    if (s == S_MAIN && linux_up()) regs_raise(REG_INT_SYSTEM, INT_SYSTEM_FRAME);   /* Linux sends its image again */
}
void screens_back(void) { if (scr != S_MAIN) screens_go((screen_t)came_from[scr]); }

static int cycle(int v, int d, int n) { return (v + d + n) % n; }

static bool adjust(action_t a, int d) {
    static const uint8_t SLEEP[] = { 1, 2, 5, 10, 30, 0 };
    switch (a) {
    case A_BRIGHT: { int v = settings.backlight + d * 24; settings.backlight = (uint8_t)(v < 16 ? 16 : v > 255 ? 255 : v); break; }
    case A_SCALE:   settings.scale = (uint8_t)cycle(settings.scale, d, 3); break;
    case A_COLOR:   settings.palette = (uint8_t)cycle(settings.palette, d, 4); break;
    case A_ACCENT:  settings.accent = (uint8_t)cycle(settings.accent, d, ACCENTS); break;
    case A_LEDS:    settings.led_level = (uint8_t)cycle(settings.led_level, d, 4); break;
    case A_LIMIT:   settings.charge_limit = (uint8_t)(80 + 10 * cycle((settings.charge_limit - 80) / 10, d, 3)); cm5_settings_changed(); break;
    case A_AUTO:    settings.auto_boot = !settings.auto_boot; break;
    case A_PLUG:    settings.auto_plug = !settings.auto_plug; break;
    case A_ALERT:   settings.batt_alert = !settings.batt_alert; break;
    case A_ROTATE:  settings.rotate = !settings.rotate; break;
    case A_VIBRATE: settings.vibrate = !settings.vibrate; break;
    case A_GAUGE:   settings.led_gauge = !settings.led_gauge; break;
    case A_STEALTH: settings.stealth = !settings.stealth; break;
    case A_SLEEP: {
        int i = 0;
        while (i < 5 && SLEEP[i] != settings.sleep_min) i++;
        settings.sleep_min = SLEEP[cycle(i, d, 6)];
        break;
    }
    default: return false;
    }
    ui_settings_changed();
    return true;
}

static void run_action(int id) {
    char n[ACTION_NAME], s[TEXT_SLOT - ACTION_NAME];
    if (id < 1 || id > ACTIONS_MAX || !action_text(id - 1, n, s)) { screens_go(S_ACTIONS); return; }
    if (n[0] == '!' && scr != S_ASK_ACTION) { action_asked = (uint8_t)id; screens_go(S_ASK_ACTION); return; }
    if (scr == S_ASK_ACTION) screens_go(S_ACTIONS);
    if (action_wait) { ui_toast(2, "%s", S_AT_BUSY); return; }
    action_spoke = false;
    regs_set(REG_PP_ACTION, (uint16_t)id);
    action_wait = (uint8_t)id; t_action = ms();
    ui_toast(1, S_AT_SENT, bare(n));
}

static void scan(void) { i2c_n = sens_scan(i2c_found, 16); }

void screens_act(action_t a, int arg, int d) {
    uint32_t now = ms();
    if (settings.vibrate && !settings.stealth && a != A_TEST_MOTOR) haptic_play(HAPTIC_TICK);
    switch (a) {
    case A_NONE: break;
    case A_GO:     screens_go((screen_t)arg); break;
    case A_BACK:   screens_back(); break;
    case A_START:  screens_go(S_MAIN); cm5_on(false); break;
    case A_STOP:   screens_go(S_MAIN); cm5_stop(); break;
    case A_REBOOT: if (cm5_reboot()) { screens_go(S_MAIN); ui_toast(1, "%s", S_EV_REBOOT); } else ui_toast(2, "%s", S_NO_SERVICE_1); break;
    case A_FLASH:  screens_go(S_MAIN); cm5_on(true); break;
    case A_FORCE:  cm5_force_off(); screens_go(S_MAIN); break;
    case A_LOCK:   ui_lock(); break;
    case A_EXT:    cm5_ext(!cm5_extport()->on); break;
    case A_RESET:  settings_defaults(); cm5_settings_changed(); cm5_apply_baud(); screens_back(); ui_settings_changed(); break;
    case A_RUN:    run_action(arg); break;
    case A_KBD:    kbd_page = kbd_page ? 0 : KBD_LOWER; break;
    case A_SEND:   { char c = (char)arg; console_send(&c, 1); break; }
    case A_GRAPH:  volts = !volts; break;
    case A_PAGE:   page++; break;
    case A_SCAN:   scan(); if (scr != S_I2C) screens_go(S_I2C); break;
    case A_TEST_LEDS:  t_led_test = now ? now : 1; break;
    case A_TEST_MOTOR: haptic_play(15); break;
    case A_WATCH:       watch_toggle(now); break;
    case A_WATCH_RESET: watch_reset(); break;
    case A_TIMER:       timer_toggle(now); break;
    case A_TIMER_RESET: timer_reset(); break;
    case A_TIMER_ADD: { static const int16_t S[] = { -60, 10, 60, 600 }; timer_add(S[arg & 3]); break; }
    case A_SNAKE_NEW:   snake_new(&snake, now); break;
    default: adjust(a, d); break;
    }
}

/* ---------------- Keys and touches used by the screen itself ---------------- */
static void type(int key) {
    int c = kbd_code(kbd_page, key);
    if (c == KBD_SHIFT) kbd_page = kbd_page == KBD_LOWER ? KBD_UPPER : KBD_LOWER;
    else if (c == KBD_SYM) kbd_page = kbd_page == KBD_SYMBOLS ? KBD_LOWER : KBD_SYMBOLS;
    else {
        char ch = c == KBD_BKSP ? 0x7F : (char)c;
        console_send(&ch, 1);
        if (kbd_page == KBD_UPPER) kbd_page = KBD_LOWER;     /* one capital at a time */
    }
    if (settings.vibrate && !settings.stealth) haptic_play(HAPTIC_TICK);
}

bool screens_key(uint16_t k) {
    int dx = !!(k & BTN_RIGHT) - !!(k & BTN_LEFT), dy = !!(k & BTN_DOWN) - !!(k & BTN_UP);
    switch (scr) {
    case S_CONSOLE: {
        if (k & BTN_VIEW) { kbd_page = kbd_page ? 0 : KBD_LOWER; return true; }
        if (kbd_page && (dx || dy)) { kbd_sel = (uint8_t)kbd_move(kbd_sel, dx, dy); return true; }
        if (kbd_page && (k & BTN_OK)) { type(kbd_sel); return true; }
        char seq[4] = { 27, term_app_keys() ? 'O' : '[', 0, 0 };
        seq[2] = k & BTN_UP ? 'A' : k & BTN_DOWN ? 'B' : k & BTN_RIGHT ? 'C' : k & BTN_LEFT ? 'D' : 0;
        if (seq[2]) console_send(seq, 3);
        else if (k & BTN_OK) console_send("\r", 1);
        else if (k & BTN_ESCAPE) console_send("\033", 1);
        else if (k & BTN_APPSWITCH) console_send("\t", 1);
        else if (k & BTN_EDIT) console_send("\003", 1);
        else return false;
        return true;
    }
    case S_SNAKE:
        if (snake.over || !(dx || dy)) return false;
        snake_turn(&snake, dy < 0 ? DIR_UP : dy > 0 ? DIR_DOWN : dx > 0 ? DIR_RIGHT : DIR_LEFT);
        return true;
    case S_TEST_KEYS: keys_seen |= k; return true;            /* even Back: leave by touch or with the power button */
    case S_TEST_COLOR: if (k & BTN_BACK || ++test_color >= 6) screens_back(); return true;
    case S_TORCH: screens_back(); return true;
    default: return false;
    }
}

bool screens_touch(int x, int y, bool first) {
    switch (scr) {
    case S_CONSOLE: {
        int key = kbd_page && first ? kbd_hit(x, y) : -1;
        if (key >= 0) { kbd_sel = (uint8_t)key; type(key); }
        return key >= 0;
    }
    case S_SNAKE: {
        if (snake.over) return false;
        if (first) {                                          /* turn towards the finger, seen from the head */
            int dx = x - (snake.x[0] * 16 + 8), dy = y - BAR_H - (snake.y[0] * 16 + 8);
            bool h = snake.dir == DIR_UP || snake.dir == DIR_DOWN;   /* the useful axis is the other one */
            snake_turn(&snake, h ? (dx > 0 ? DIR_RIGHT : DIR_LEFT) : (dy > 0 ? DIR_DOWN : DIR_UP));
        }
        return true;
    }
    case S_TEST_TOUCH:
        if (y < 72 && x > 340) return false;                  /* Back */
        if (trail.n == TRAIL_MAX) { memmove(trail.x, trail.x + 1, sizeof trail.x - 2); memmove(trail.y, trail.y + 1, sizeof trail.y - 2); trail.n--; }
        trail.x[trail.n] = (int16_t)x; trail.y[trail.n++] = (int16_t)y;
        return true;
    case S_TEST_COLOR: if (first && ++test_color >= 6) screens_back(); return true;
    case S_TORCH: if (first) screens_back(); return true;
    default: return false;
    }
}

/* ---------------- Background work ---------------- */
void screens_task(uint32_t now) {
    static uint8_t rings;
    static uint32_t t_ring;
    if (timer_expired(now)) { ui_toast(2, "%s", S_TIMER_DONE); evlog("%s", S_TIMER_DONE); rings = 3; t_ring = now; }
    if (rings && (int32_t)(now - t_ring) >= 0) { rings--; t_ring = now + 1200; if (!settings.stealth) haptic_play(15); }

    if (scr == S_SNAKE && snake.started && !snake.over && now - t_snake >= (uint32_t)snake_period_ms(&snake)) {
        t_snake = now;
        int before = snake.score;
        snake_step(&snake);
        if (snake.score != before && settings.vibrate && !settings.stealth) haptic_play(HAPTIC_TICK);
        if (snake.over && snake.score > settings.snake_best) settings.snake_best = (uint16_t)snake.score;
        if (snake.over) sel = 0;
    }
    if (t_led_test) {
        static const uint32_t C[] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF };
        uint32_t i = (now - t_led_test) / 700;
        if (i < 4) leds_set_mode(LEDS_FIXED, C[i]); else { t_led_test = 0; leds_set_mode(LEDS_LINUX, 0); }
    } else if (scr != S_TORCH) {
        bool gauge = off() && settings.led_gauge && cm5_charger()->valid && cm5_charger()->charging;
        leds_set_mode(gauge ? LEDS_GAUGE : LEDS_LINUX, gauge ? (uint32_t)cm5_battery()->pct : 0);
    }

    char n[ACTION_NAME], s[TEXT_SLOT - ACTION_NAME];
    if (regs_events.action_done) {
        regs_events.action_done = false;
        uint16_t v = regs_get(REG_PP_ACTION_DONE);
        int id = v & 0xFF;
        if (action_wait && id == action_wait && action_text(id - 1, n, s)) {
            action_wait = 0;
            if (v >> 8 || !action_spoke) ui_toast(v >> 8 ? 2 : 1, v >> 8 ? S_AT_FAILED : S_AT_DONE, bare(n));   /* its own message stays */
            evlog(v >> 8 ? S_AT_FAILED : S_AT_DONE, bare(n));
        } else if (!id && action_wait) { action_wait = 0; ui_toast(2, "%s", S_AT_SILENT); }     /* the service restarted */
    }
    if (action_wait && (!cm5_host_fresh() || now - t_action > (regs_get(REG_PP_ACTION) ? 5000u : 30 * 60000u))) {
        action_wait = 0;
        regs_set(REG_PP_ACTION, 0);
        ui_toast(2, "%s", S_AT_SILENT);
    }
    if (regs_events.notify_written) {
        char t[2 * TEXT_SLOT];
        regs_events.notify_written = false;
        regs_text(TEXT_NOTE * TEXT_SLOT, sizeof t, t);
        ui_toast(regs_get(REG_PP_NOTIFY) == 2 ? 2 : 3, "%s", t);
        evlog("%s", t);
        action_spoke = action_wait != 0;
        if (!settings.stealth && settings.vibrate) haptic_play(HAPTIC_CLICK);
    }
}
