/* ui.c - see ui.h. Buttons, touch, backlight, lock, messages. The screens themselves are in screens.c. */
#include "screens.h"
#include "board.h"
#include "clock.h"
#include "cm5.h"
#include "regs.h"
#include "cpu_link.h"
#include "expander.h"
#include "touch.h"
#include "haptic.h"
#include "leds.h"
#include "lcd.h"
#include "settings.h"
#include "ui_text.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"

#define DPAD         (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT)
#define UNLOCK_MS    2000
#define DIM_MS       10000           /* the screen dims before it sleeps */
#define STEALTH_BL   16

ui_model_t shown;
static ui_model_t m;
static bool asleep, dimmed, locked;
static uint32_t t_active;
static volatile bool exp_irq;
static uint16_t keys_prev;
static power_state_t st_prev;
static struct { uint8_t kind; uint32_t until; char text[64]; } toast;
static struct { uint16_t keys; uint32_t keys_until; int x, y; uint32_t tap_until; bool used; } remote;

static uint32_t ms(void) { return to_ms_since_boot(get_absolute_time()); }
static bool off(void) { return cm5_power()->st == PS_OFF; }
static void buzz(int effect) { if (settings.vibrate && !settings.stealth) haptic_play(effect); }

/* ---------------- Backlight ---------------- */
static void backlight(void) {
    if (!cm5_board_5v()) return;
    uint8_t v = settings.stealth ? STEALTH_BL : settings.backlight;
    if (screens_full_light()) v = 255;
    else if (dimmed) v = v / 4 < 6 ? 6 : v / 4;
    lcd_backlight(asleep ? 0 : v);
}
static bool wake(void) {             /* true if the screen was asleep: this gesture only wakes it */
    bool was = asleep;
    t_active = ms();
    if (asleep || dimmed) { asleep = dimmed = false; backlight(); }
    return was;
}

static void backlight_task(void) {
    uint32_t limit, idle = ms() - t_active;
    if (screens_awake()) limit = 0;
    else if (off()) limit = settings.sleep_min * 60000u;
    else {
        uint16_t c = regs_get(REG_BACKLIGHT_CONTROL);
        if (c & 2) { wake(); idle = 0; regs_set(REG_BACKLIGHT_CONTROL, c & ~2u); }
        /* Delay chosen by Linux, in tenths of a second; 0 = always on */
        limit = (c & 1) || scr != S_MAIN ? 0 : regs_get(REG_BACKLIGHT_TIMEOUT) * 100u;
    }
    if (!limit) wake();
    else if (!asleep && idle > limit) { asleep = true; backlight(); }
    else if (!asleep && !dimmed && limit >= 2 * DIM_MS && idle > limit - DIM_MS) { dimmed = true; backlight(); }
}

void ui_settings_changed(void) { backlight(); }

static void save_if_possible(void) {
    /* Writing the flash blocks interrupts for ~50 ms: never while Linux talks to the Pico */
    if (off() && settings_changed()) settings_save();
}

/* ---------------- Messages ---------------- */
void ui_toast(int kind, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(toast.text, sizeof toast.text, fmt, ap);
    va_end(ap);
    toast.kind = kind == 2 ? 2 : 1;
    toast.until = ms() + (kind == 3 ? 10000 : kind == 2 ? 6000 : 3500);
    wake();
}

static void lock(bool on) {
    locked = on;
    screens_go(S_MAIN);
    if (on) ui_toast(1, "%s", S_LK_HOW); else toast.kind = 0;
}

void ui_lock(void) { lock(true); }

/* ---------------- Published model ---------------- */
static void build(uint32_t now) {
    const charger_t *c = cm5_charger();
    memset(&m, 0, sizeof m);
    m.powered = cm5_board_5v();
    m.scale = settings.scale; m.palette = settings.palette; m.accent = settings.accent;
    m.rotate = settings.rotate; m.invert = settings.invert;
    m.batt_pct = (int8_t)cm5_battery()->pct;
    m.batt_low = cm5_battery()->low;
    m.batt_chg = c->valid && c->charging;
    m.on_usb = c->valid && c->vbus_present;
    m.keys = keys_prev;
    m.locked = locked;
    if (clock_known()) {
        uint32_t t = clock_epoch(now) / 60;
        snprintf(m.clock, sizeof m.clock, "%02u:%02u", (unsigned)(t / 60 % 24), (unsigned)(t % 60));
    }
    if (toast.kind && (int32_t)(now - toast.until) < 0) { m.toast_kind = toast.kind; memcpy(m.toast, toast.text, sizeof m.toast); }
    else toast.kind = 0;
    screens_build(&m);
    m.sel = -1;
    if (locked) {                    /* what is on the screen stays visible, without its buttons */
        m.menu_btn = false;
        snprintf(m.state, sizeof m.state, "%s", S_LK_STATE);
    } else if (exp_present() || remote.used) {    /* no D-pad without the front panel: no useless highlight */
        int k = 0, count = 0;
        for (int i = 0; i < m.n; i++) count += ui_active(&m.w[i]);
        if (sel >= count) sel = count ? count - 1 : 0;
        bool dpad = m.view != V_TERM && m.view != V_KEYS;     /* there, the D-pad does something else */
        for (int i = 0; dpad && i < m.n; i++) if (ui_active(&m.w[i]) && k++ == sel) m.sel = (int8_t)i;
    }
    if (memcmp(&m, &shown, sizeof m)) { shown = m; ui_publish(&m); }
}

/* ---------------- D-pad ---------------- */
/* Nearest item in one direction; past the edge, the farthest one on the other side */
static void move(int dx, int dy) {
    if (shown.sel < 0) return;
    const widget_t *a = &shown.w[shown.sel];
    int best = -1, score = 0, rank = 0, ax = a->x + a->w / 2, ay = a->y + a->h / 2;
    for (int i = 0; i < shown.n; i++) {
        const widget_t *b = &shown.w[i];
        if (!ui_active(b)) continue;
        int k = rank++;
        if (i == shown.sel) continue;
        int bx = b->x + b->w / 2 - ax, by = b->y + b->h / 2 - ay;
        int along = dx * bx + dy * by, side = abs(dx ? by : bx);
        if (dx && side > 20) continue;                        /* left and right stay on the same line */
        if (abs(along) < 8) continue;
        int s = along > 0 ? along + 2 * side : 10000 + along + 2 * side;
        if (best < 0 || s < score) { best = k; score = s; }
    }
    if (best >= 0) sel = best;
}

static void key(uint16_t k) {
    if (screens_key(k)) return;
    const widget_t *w = shown.sel >= 0 ? &shown.w[shown.sel] : NULL;
    int dx = !!(k & BTN_RIGHT) - !!(k & BTN_LEFT), dy = !!(k & BTN_DOWN) - !!(k & BTN_UP);
    if (k & BTN_BACK) { if (scr != S_MAIN) screens_act(A_BACK, 0, 0); }
    else if (k & BTN_OK) { if (w) screens_act((action_t)w->action, w->arg, 1); }
    else if (dx && w && w->style == W_ROW_ADJ) screens_act((action_t)w->action, w->arg, dx);
    else if (dx || dy) move(dx, dx ? 0 : dy);
}

/* ---------------- Inputs ---------------- */
static void power_button(uint32_t now) {
    static bool raw, down, long_done;
    static uint32_t t_raw, t_down;
    static bool armed;
    bool b = !gpio_get(PIN_BTN_POWER);
    /* Without the board 5 V, the pull-up of the panel holds the line low: wait until it is seen released */
    if (!cm5_board_5v()) { armed = raw = down = false; t_raw = now; return; }
    if (!armed) { armed = !b; t_raw = now; return; }
    if (b != raw) { raw = b; t_raw = now; }
    if (now - t_raw < 30) return;
    if (raw && !down) { down = true; long_done = false; t_down = now; }
    if (down && raw && !long_done && now - t_down >= 10000) { long_done = true; cm5_force_off(); screens_go(S_MAIN); }
    if (down && !raw) {
        down = false;
        bool slept = wake();
        if (long_done) return;
        if (locked) { lock(false); return; }
        if (scr != S_MAIN) { if (!slept) screens_go(S_MAIN); }
        else if (off()) { if (!slept || now - t_down > 800) cm5_on(false); }
        else if (cm5_power()->st == PS_ON) screens_go(S_MENU);
    }
}

static void send_keys(uint16_t k) {
    if (regs_get(REG_BUTTONS) == k) return;
    regs_set(REG_BUTTONS, k);
    regs_raise(REG_INT_INPUT, INT_INPUT_BUTTONS);
}

static void buttons(uint32_t now) {
    static uint32_t t_next, t_repeat;
    static uint16_t raw;
    uint16_t k;
    if (!exp_irq && (int32_t)(now - t_next) < 0) return;
    exp_irq = false;
    t_next = now + 10;
    if (!exp_read_buttons(&k)) k = 0;
    if (remote.keys) { if ((int32_t)(now - remote.keys_until) < 0) k |= remote.keys; else remote.keys = 0; }
    if (k != raw) { raw = k; return; }                       /* two identical readings */
    bool to_linux = scr == S_MAIN && linux_up() && !locked;
    if (!to_linux) send_keys(0);                             /* nothing stays pressed on the Linux side */
    if (k == keys_prev) {
        if (!to_linux && !locked && (k & DPAD) && scr != S_TEST_KEYS && scr != S_TEST_COLOR && scr != S_TORCH && (int32_t)(now - t_repeat) >= 0) {
            t_repeat = now + 110;
            wake();
            key(k & DPAD);
        }
        return;
    }
    uint16_t edge = k & ~keys_prev;
    keys_prev = k;
    t_repeat = now + 450;
    if (wake()) return;
    if (locked) { if (edge) ui_toast(1, "%s", S_LK_HOW); }
    else if (to_linux) send_keys(k);
    else if (edge) key(edge);
}

void ui_image_rect(int scale, int *x, int *y, int *w, int *h) {
    *w = scale == 0 ? 480 : scale == 1 ? 384 : 256;
    *h = scale == 0 ? 270 : scale == 1 ? 216 : 144;
    *x = (LCD_W - *w) / 2;
    *y = BAR_H + (270 - *h) / 2;
}

/* Touchpad of the Linux driver: 0..1024 x 0..800, pressure 0 = released */
static void send_touch(bool on, int x, int y) {
    int ix, iy, iw, ih;
    ui_image_rect(settings.scale, &ix, &iy, &iw, &ih);
    int tx = (x - ix) * 1024 / iw, ty = (y - iy) * 800 / ih;
    regs_set(REG_TOUCH_X, (uint16_t)(tx < 0 ? 0 : tx > 1024 ? 1024 : tx));
    regs_set(REG_TOUCH_Y, (uint16_t)(ty < 0 ? 0 : ty > 800 ? 800 : ty));
    regs_set(REG_TOUCH_Z, on ? 6000 : 0);
    regs_raise(REG_INT_INPUT, INT_INPUT_TOUCHPAD);
}

static void tap(int x, int y) {
    if (shown.menu_btn && y < BAR_H + 10 && x < 110) { screens_act(A_GO, S_MENU, 0); return; }
    int rank = 0;
    for (int i = 0; i < shown.n; i++) {
        const widget_t *w = &shown.w[i];
        if (!ui_active(w)) continue;
        int k = rank++;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue;
        int d = w->style == W_ROW_ADJ && x >= 240 && x < 354 ? -1 : 1;    /* left half of the value */
        sel = k;
        screens_act((action_t)w->action, w->arg, d);
        return;
    }
}

static bool finger_down(uint32_t now, uint32_t *t_probe, int *x, int *y) {
    static uint32_t inits;
    if (remote.tap_until && (int32_t)(now - remote.tap_until) < 0) { *x = remote.x; *y = remote.y; return true; }
    remote.tap_until = 0;          /* not compared again: the clock wraps after 49 days */
    if (inits != render_lcd_inits()) { inits = render_lcd_inits(); *t_probe = now + 300; }
    if (touch_present()) return touch_poll(x, y);
    if (inits && (int32_t)(now - *t_probe) >= 0) { touch_probe(); *t_probe = now + 2000; }
    return false;
}

static void touch(uint32_t now) {
    static uint32_t t_next, t_probe, t_down;
    static bool prev, to_linux, to_screen;
    static int lx, ly;
    if ((int32_t)(now - t_next) < 0) return;
    t_next = now + 10;
    int x, y;
    bool on = finger_down(now, &t_probe, &x, &y);
    if (on && !prev) {
        prev = true; lx = x; ly = y; to_linux = to_screen = false; t_down = now;
        if (wake()) return;
        if (locked) { ui_toast(1, "%s", S_LK_HOW); return; }
        if (toast.kind && y < 38) { toast.kind = 0; return; }      /* a touch closes the message */
        if (screens_touch(x, y, true)) { to_screen = true; return; }
        int ix, iy, iw, ih;
        ui_image_rect(settings.scale, &ix, &iy, &iw, &ih);
        bool menu_zone = shown.menu_btn && y < BAR_H + 10 && x < 110;
        if (shown.view == V_LINUX && linux_up() && !menu_zone && x >= ix && x < ix + iw && y >= iy && y < iy + ih) {
            to_linux = true;
            send_touch(true, x, y);
        } else tap(x, y);
    } else if (on) {
        if (locked && now - t_down >= UNLOCK_MS) { lock(false); buzz(HAPTIC_CLICK); t_down = now; }
        if (to_linux && !(scr == S_MAIN && linux_up())) { to_linux = false; send_touch(false, lx, ly); }   /* the screen changed under the finger */
        if (x == lx && y == ly) return;
        lx = x; ly = y;
        wake();
        if (to_linux) send_touch(true, x, y);
        else if (to_screen) screens_touch(x, y, false);
    } else if (prev) { prev = false; if (to_linux) { to_linux = false; send_touch(false, lx, ly); } }
}

void ui_inject_keys(uint16_t bits) { remote.used = true; remote.keys = bits; remote.keys_until = ms() + 60; }
void ui_inject_tap(int x, int y) { remote.x = x; remote.y = y; remote.tap_until = ms() + 60; }

/* ---------------- Requests from Linux ---------------- */
static void host_events(uint32_t now) {
    static uint32_t t_frame;
    if (regs_events.backlight_written) {
        regs_events.backlight_written = false;
        uint8_t v = regs_get(REG_BACKLIGHT_LEVEL) & 0xFF;
        if (v) { settings.backlight = v < 16 ? 16 : v; ui_settings_changed(); }
    }
    if (regs_events.haptic_written) { regs_events.haptic_written = false; if (!settings.stealth) haptic_from_reg(regs_get(REG_HAPTIC)); }
    if (regs_events.cpustate_written) {
        regs_events.cpustate_written = false;
        if (regs_get(REG_CPUSTATE) == CPU_RESTARTING) cpu_link_forget_frame();
    }
    /* Truncated image, or never received while Linux is running: ask for it again */
    bool again = cpu_link_take_resend();
    bool missing = !cpu_link_has_frame() && regs_get(REG_CPUSTATE) == CPU_ONLINE && now - t_frame >= 2000;
    if (linux_up() && scr == S_MAIN && (again || missing) && now - t_frame >= 200) {
        t_frame = now;
        regs_raise(REG_INT_SYSTEM, INT_SYSTEM_FRAME);
    }
}

static void power_led(void) {
    const power_t *p = cm5_power();
    leds_set_power(cm5_battery()->low || cm5_extport()->fault ? 0xFF0000 : p->flash && p->st != PS_OFF ? 0x0040FF :
                   p->st == PS_ON ? 0x00FF20 : p->st != PS_OFF ? 0xFFA000 : m.batt_chg ? 0x301800 : 0);
}

void ui_expander_irq(void) { exp_irq = true; }

void ui_init(void) {
    gpio_init(PIN_BTN_POWER); gpio_set_dir(PIN_BTN_POWER, GPIO_IN); gpio_pull_up(PIN_BTN_POWER);
    gpio_init(PIN_EXP_INT_N); gpio_set_dir(PIN_EXP_INT_N, GPIO_IN); gpio_pull_up(PIN_EXP_INT_N);
    t_active = ms();
    m.batt_pct = -1;
    st_prev = PS_OFF;
}

void ui_task(void) {
    static uint32_t t_inits, t_build;
    static screen_t scr_prev;
    static bool auto_done;
    uint32_t now = ms();
    power_button(now);
    buttons(now);
    touch(now);
    host_events(now);
    screens_task(now);
    haptic_task(now);

    int level = cm5_take_alert();
    if (level && settings.batt_alert) { ui_toast(2, S_BA_LOW, level); if (!settings.stealth) haptic_play(15); }

    power_state_t st = cm5_power()->st;
    if (st != st_prev) {
        /* Screens about Linux close with it; the tools stay */
        if (st != PS_ON && (scr <= S_SYSTEM || scr >= S_ASK_FORCE)) screens_go(S_MAIN);
        if (st == PS_OFF) save_if_possible();
        if (st == PS_ON && cm5_power()->why == POWER_WHY_STOP_TIMEOUT) { locked = false; screens_go(S_MAIN); screens_go(S_ASK_FORCE); }
        st_prev = st;
        wake();
    }
    if (scr != scr_prev) { scr_prev = scr; save_if_possible(); }
    /* One attempt only, once the battery is known: no loop if the CM5 fails */
    if (!auto_done && now >= 3000) {
        auto_done = true;
        if (settings.auto_boot && !cm5_resumed() && off()) cm5_on(false);
    }
    if (t_inits != render_lcd_inits()) { t_inits = render_lcd_inits(); asleep = dimmed = false; t_active = now; backlight(); }
    backlight_task();
    power_led();
    if (now != t_build) { t_build = now; build(now); }
}
