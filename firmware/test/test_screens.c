/*
 * Screens and navigation of the full firmware, on a PC: the real ui.c, render.c, gfx.c and regs.c;
 * the CM5, touch and front panel are simulated. Writes each screen as a PPM file to the given folder
 * and checks that no text overflows its frame or overlaps another one.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "gfx.h"
#include "board.h"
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
#include "clock.h"
#include "eventlog.h"
#include "monitor.h"
#include "term.h"
#include "kbd.h"
#include "i2c_sens.h"
#include "cli.h"
#include "screens.h"
#include "pico/stdlib.h"
#include "pico/i2c_slave.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

/* ---------------- Simulated hardware ---------------- */
static uint64_t t_us;
static power_t P; static extport_t E; static charger_t C; static battery_t B = { .pct = -1 };
static bool panel, btn_down, finger, has_frame, board5 = true;
static int fx, fy, bl = -1, n_on, n_stop, n_force, n_flash, n_ext, n_save;
static uint16_t keys;
static uint8_t frame[CPU_FB_SIZE];
static ui_model_t M;
static monitor_t mon; static bool fresh; static int alert, n_reboot, buzzes, leds_mode, limit_set; static uint32_t leds_value;
static char sent[64]; static settings_t in_flash;
settings_t settings;
i2c_inst_t *i2c0, *i2c1;

absolute_time_t get_absolute_time(void) { return t_us; }
void gpio_init(unsigned p) { (void)p; } void gpio_set_dir(unsigned p, bool o) { (void)p; (void)o; }
void gpio_put(unsigned p, bool v) { (void)p; (void)v; } bool gpio_get(unsigned p) { return p == PIN_BTN_POWER ? !btn_down : true; }
void gpio_disable_pulls(unsigned p) { (void)p; } void gpio_set_function(unsigned p, int f) { (void)p; (void)f; }
void gpio_pull_up(unsigned p) { (void)p; } void gpio_set_input_enabled(unsigned p, bool e) { (void)p; (void)e; }
void i2c_write_byte_raw(i2c_inst_t *i, uint8_t v) { (void)i; (void)v; }
unsigned i2c_init(i2c_inst_t *i, unsigned b) { (void)i; return b; }
void i2c_slave_init(i2c_inst_t *i, uint8_t a, i2c_slave_handler_t h) { (void)i; (void)a; (void)h; }
uint32_t test_rx_pop(void) { return 0; } bool test_rx_avail(void) { return false; }

static void st(power_state_t s) { P.st = s; P.t_state = (uint32_t)(t_us / 1000); }
bool cm5_resumed(void) { return false; }
bool cm5_on(bool f) { n_on++; n_flash += f; P.flash = f; P.why = 0; st(PS_ON); return true; }
bool cm5_stop(void) { n_stop++; st(PS_STOPPING); return true; }
void cm5_force_off(void) { n_force++; P.why = POWER_WHY_FORCED; P.flash = false; st(PS_OFF); }
void cm5_ext(bool on) { n_ext++; E.on = on; }
const power_t *cm5_power(void) { return &P; } const extport_t *cm5_extport(void) { return &E; }
const charger_t *cm5_charger(void) { return &C; } const battery_t *cm5_battery(void) { return &B; }
bool cm5_board_5v(void) { return board5; } bool cm5_rail(void) { return P.st == PS_ON; }
int cm5_vsys_mv(void) { return 4870; } int cm5_pico_temp_dc(void) { return 312; }
const char *cm5_why_text(power_why_t w) {
    static const char *const t[] = { "", S_WHY_HALTED, S_WHY_FORCED, S_WHY_NO_RAIL, S_WHY_NO_BOARD, S_WHY_LOW_BATT, S_WHY_STOP_TIMEOUT, S_WHY_TOO_SOON };
    return t[w];
}
bool cpu_link_has_frame(void) { return has_frame; } void cpu_link_forget_frame(void) { has_frame = false; }
bool cpu_link_take_resend(void) { return false; }
cpu_link_stats_t cpu_link_stats(void) { return (cpu_link_stats_t){ 123456, 2, 0 }; }
bool exp_present(void) { return panel; } bool exp_read_buttons(uint16_t *k) { *k = keys; return panel; }
bool touch_present(void) { return true; } bool touch_probe(void) { return true; }
bool touch_poll(int *x, int *y) { *x = fx; *y = fy; return finger; }
void haptic_play(int e) { (void)e; buzzes++; } bool haptic_present(void) { return panel; }
void haptic_from_reg(uint16_t v) { (void)v; } void haptic_task(uint32_t n) { (void)n; }
void leds_set_power(uint32_t c) { (void)c; } void lcd_backlight(uint8_t v) { bl = v; }
void settings_save(void) { n_save++; in_flash = settings; }
bool settings_changed(void) { return memcmp(&settings, &in_flash, sizeof settings) != 0; }
void settings_defaults(void) { settings = (settings_t){ .backlight = 200, .sleep_min = 5, .vibrate = 1, .invert = 1, .charge_limit = 100, .batt_alert = 1, .led_level = 3, .led_gauge = 1 }; }
void settings_sanitize(void) {}
void cm5_apply_baud(void) {}
bool cm5_reboot(void) { n_reboot++; return fresh; }
const monitor_t *cm5_monitor(void) { return &mon; } int cm5_take_alert(void) { int a = alert; alert = 0; return a; }
bool cm5_host_fresh(void) { return fresh; } void cm5_settings_changed(void) { limit_set = settings.charge_limit; }
int sens_scan(uint8_t *f, int max) { (void)max; f[0] = ADDR_EXPANDER; f[1] = ADDR_TOUCH; f[2] = 0x50; f[3] = ADDR_CHARGER; return 4; }
void leds_set_mode(leds_mode_t m, uint32_t v) { leds_mode = m; leds_value = v; }
void console_send(const char *s, int n) { if (strlen(sent) + (size_t)n < sizeof sent) strncat(sent, s, (size_t)n); }
void ui_publish(const ui_model_t *m) { M = *m; } uint32_t render_lcd_inits(void) { return 1; }

/* ---------------- Tools ---------------- */
static void run(int ms) { for (int i = 0; i < ms; i += 5) { t_us += 5000; ui_task(); } }
static void tap(int x, int y) { fx = x; fy = y; finger = true; run(60); finger = false; run(60); }
static void press(uint16_t k) { keys = k; run(60); keys = 0; run(60); }
static void power_btn(int ms) { btn_down = true; run(ms); btn_down = false; run(100); }
static const widget_t *find(const char *label) {
    for (int i = 0; i < M.n; i++) if (!strcmp(M.w[i].label, label)) return &M.w[i];
    return NULL;
}
static bool tap_on(const char *label) {
    const widget_t *w = find(label);
    if (!w) { printf("  missing button: %s\n", label); return false; }
    tap(w->x + w->w - 40, w->y + w->h / 2);
    return true;
}
static bool overlap(const widget_t *a, const widget_t *b) {
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}
static const char *dir;
static void text_from_linux(int slot, int at, const char *s) {        /* as the I2C slave would store it */
    extern void test_regs_text(int offset, const char *s);
    test_regs_text(slot * TEXT_SLOT + at, s);
}
static void shot(const char *name) {
    static int num;
    char path[300];
    run(50);
    for (int i = 0; i < M.n; i++) {
        const widget_t *w = &M.w[i];
        font_id_t f = w->style == W_BIG ? F_BIG : w->style == W_TITLE || w->style == W_CENTER ||
                      (w->style >= W_BTN && w->style <= W_BTN_DANGER && w->h >= 60) ? F_MEDIUM : F_SMALL;
        int need = gfx_width(f, w->label), room = w->w;
        if (w->style >= W_BTN && w->style <= W_BTN_DANGER) room -= 12;
        if (w->style == W_TILE) room -= 6;
        if (w->style == W_ROW) need += 12 + 14 + 10 + gfx_width(f, w->value);
        if (w->style == W_ROW_ADJ) { room = 228; CHECK(gfx_width(f, w->value) <= 170); }
        if (w->style == W_INFO) need += 10 + gfx_width(f, w->value);
        checks++;
        if (need > room || w->x < 0 || w->y < BAR_H || w->x + w->w > LCD_W || w->y + w->h > LCD_H) {
            fails++; printf("FAIL %s: \"%s\" overflows (%d for %d)\n", name, w->label, need, room);
        }
        for (int j = 0; j < i; j++) if (overlap(w, &M.w[j])) { fails++; printf("FAIL %s: \"%s\" overlaps \"%s\"\n", name, w->label, M.w[j].label); }
    }
    CHECK(gfx_width(F_SMALL, M.footer) <= LCD_W);
    CHECK((M.menu_btn ? 110 : 12) + gfx_width(F_SMALL, M.state) < 350);
    gfx_set_palette(M.palette);
    render_draw(&M, has_frame ? frame : NULL);
    if (!dir) return;
    snprintf(path, sizeof path, "%s/%02d-%s.ppm", dir, ++num, name);
    FILE *o = fopen(path, "wb");
    if (!o) { perror(path); fails++; return; }
    fprintf(o, "P6\n%d %d\n255\n", LCD_W, LCD_H);
    for (int y = 0; y < LCD_H; y++) for (int x = 0; x < LCD_W; x++) {
        uint16_t c = gfx_fb[y][x];
        uint8_t p[3] = { (uint8_t)((c >> 11) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31) };
        fwrite(p, 1, 3, o);
    }
    fclose(o);
}

static const char *selected(void) { return M.sel >= 0 ? M.w[M.sel].label : ""; }

int main(int argc, char **argv) {
    dir = argc > 1 ? argv[1] : NULL;
    settings_defaults(); in_flash = settings;
    for (int y = 0; y < CPU_FB_H; y++) for (int x = 0; x < CPU_FB_W; x++)      /* test pattern, not a Linux image */
        frame[y * CPU_FB_W + x] = (x / 16 + y / 16) & 1 ? (uint8_t)(x < 256 ? x : 255) : y < 4 || y >= 140 || x < 4 || x >= 252 ? 255 : 0;
    regs_init();
    term_reset();
    mon_init(&mon);
    ui_init();
    run(100);

    /* 1. Main board alone, no front panel or batteries */
    shot("home-no-batteries");
    CHECK(M.sel == -1 && bl == 200);
    P.external = true; shot("home-j105"); P.external = false;
    for (power_why_t w = POWER_WHY_HALTED; w <= POWER_WHY_TOO_SOON; w++) { P.why = w; shot(w == POWER_WHY_NO_RAIL ? "home-failure" : "home-reason"); }
    P.why = 0;
    CHECK(tap_on(S_BTN_POWER)); shot("power-no-batteries"); CHECK(tap_on(S_BTN_BACK));

    /* 2. Batteries, clock, power history */
    C = (charger_t){ .valid = true, .batt_present = true, .vbus_present = true, .charging = true, .chg_stat = 3,
                     .vbat_mv = 7820, .ibat_ma = 1450, .vbus_mv = 9010, .ibus_ma = 1510, .tdie_dc = 381 };
    B.pct = 71; panel = true;
    for (int i = 0; i < 1000; i++) {
        charger_t c = C;
        c.vbus_present = c.charging = i > 700;
        c.ibat_ma = i > 700 ? 1450 : -(600 + (i * 37 % 400) + (i / 100 % 3) * 500);
        c.vbat_mv = i > 700 ? 7700 + i / 8 : 7900 - i / 3;
        mon_second(&mon, &c, 71, 100);
    }
    clock_set((uint32_t)(t_us / 1000), 1798796580u);
    shot("home"); CHECK(!strcmp(M.clock, "09:43"));
    CHECK(leds_mode == LEDS_GAUGE && leds_value == 71);
    B.pct = 100; shot("home-100"); B.pct = 71;
    CHECK(tap_on(S_BTN_POWER)); shot("power"); CHECK(tap_on(S_P_SHOW_V)); shot("power-voltage"); CHECK(M.u.graph.volts && find(S_P_SHOW_W));
    press(BTN_BACK); CHECK(scr == S_MAIN && n_on == 0);

    /* 3. Menu with Linux off, tools */
    CHECK(tap_on(S_BTN_MENU)); shot("menu-off"); CHECK(find(S_BTN_FLASH) && !find(S_M_STOP));
    CHECK(!strcmp(selected(), S_BTN_START));
    press(BTN_RIGHT); CHECK(!strcmp(selected(), S_BTN_POWER));
    press(BTN_LEFT); press(BTN_LEFT); CHECK(!strcmp(selected(), S_M_TOOLS));       /* wraps on the same line */
    press(BTN_DOWN); CHECK(!strcmp(selected(), S_M_LOCK)); press(BTN_UP);
    press(BTN_OK); shot("tools"); CHECK(!strcmp(M.w[0].label, S_M_TOOLS));
    CHECK(tap_on(S_TL_ABOUT)); shot("about"); CHECK(find(S_I_FW)); CHECK(tap_on(S_BTN_BACK));
    CHECK(tap_on(S_TL_I2C)); shot("i2c"); CHECK(find("0x50") && !strcmp(find("0x50")->value, S_C_OTHER)); press(BTN_BACK);
    CHECK(tap_on(S_TL_TORCH)); shot("torch"); CHECK(bl == 255 && M.view == V_COLOR && leds_mode == LEDS_FIXED);
    run(6 * 60000); CHECK(bl == 255);                        /* no sleep */
    tap(200, 200); CHECK(bl == 200 && leds_mode == LEDS_GAUGE && M.view == V_NONE);
    CHECK(tap_on(S_TL_WATCH)); CHECK(!strcmp(selected(), S_BTN_START)); press(BTN_OK); run(65300); shot("stopwatch");
    CHECK(find(S_W_STOP)); press(BTN_OK); press(BTN_LEFT); press(BTN_OK); CHECK(find("00:00.0")); press(BTN_BACK);
    CHECK(tap_on(S_TL_TIMER)); CHECK(find("05:00")); tap(74, 188); tap(74, 188); CHECK(find("03:00")); shot("timer");
    CHECK(tap_on(S_BTN_START)); press(BTN_BACK); press(BTN_BACK); press(BTN_BACK); CHECK(find(S_BTN_START) && n_on == 0);
    run(181000); CHECK(M.toast_kind == 2 && !strcmp(M.toast, S_TIMER_DONE)); shot("timer-done");
    run(7000); CHECK(!M.toast_kind);

    /* Snake: keys, touch, end */
    tap_on(S_BTN_MENU); tap_on(S_M_TOOLS); CHECK(tap_on(S_TL_SNAKE)); CHECK(M.view == V_SNAKE); shot("snake");
    { int x = M.u.snake.x[0]; run(1000); CHECK(M.u.snake.x[0] == x); }
    press(BTN_UP); run(300); { int y = M.u.snake.y[0]; run(400); CHECK(M.u.snake.y[0] < y); }
    tap(20, 200); { int x = M.u.snake.x[0]; run(400); CHECK(M.u.snake.x[0] < x); }
    run(6000); CHECK(find(S_SN_OVER)); shot("snake-over"); CHECK(tap_on(S_SN_AGAIN)); CHECK(!find(S_SN_OVER));
    press(BTN_BACK);

    /* Self-test */
    CHECK(tap_on(S_TL_TEST)); shot("self-test");
    CHECK(tap_on(S_T_COLORS)); for (int i = 0; i < 6; i++) { CHECK(M.view == V_COLOR); press(BTN_OK); } CHECK(find(S_T_COLORS));
    CHECK(tap_on(S_T_TOUCH)); for (int i = 0; i < 60; i++) { fx = 40 + i * 6; fy = 100 + i * 3; finger = true; run(20); } shot("test-touch");
    CHECK(M.u.trail.n == TRAIL_MAX && M.u.trail.x[TRAIL_MAX - 1] == 394); finger = false; run(50); CHECK(tap_on(S_BTN_BACK));
    CHECK(tap_on(S_T_KEYS)); press(BTN_UP); press(BTN_BACK); keys = BTN_RUN; run(50); shot("test-keys"); CHECK(M.view == V_KEYS && M.keys_seen == (BTN_UP | BTN_BACK | BTN_RUN)); keys = 0; run(50);
    CHECK(tap_on(S_BTN_BACK)); CHECK(tap_on(S_T_LEDS)); run(100); CHECK(leds_mode == LEDS_FIXED && leds_value == 0xFF0000); run(700); CHECK(leds_value == 0x00FF00);
    run(3000); CHECK(leds_mode == LEDS_GAUGE);
    power_btn(100); CHECK(find(S_BTN_START) && n_on == 0);  /* from any other screen, the power button only goes back */

    /* 4. Settings, by touch then with the D-pad */
    CHECK(tap_on(S_BTN_SETTINGS)); shot("settings");
    CHECK(tap_on(S_G_DISPLAY)); shot("settings-display");
    CHECK(settings.scale == 0);
    CHECK(tap_on(S_SET_SCALE)); CHECK(settings.scale == 1);
    { const widget_t *w = find(S_SET_SCALE); tap(270, w->y + 10); CHECK(settings.scale == 0); }
    CHECK(tap_on(S_SET_ROTATE)); CHECK(settings.rotate == 1); CHECK(tap_on(S_SET_ROTATE)); CHECK(settings.rotate == 0);
    for (int i = 1; i <= ACCENTS; i++) { CHECK(tap_on(S_SET_ACCENT)); CHECK(settings.accent == i % ACCENTS); if (i == 1) shot("settings-blue"); }
    press(BTN_UP); press(BTN_UP); CHECK(!strcmp(selected(), S_SET_BRIGHT));
    press(BTN_LEFT); CHECK(settings.backlight == 176 && bl == 176);
    keys = BTN_LEFT; run(1000); keys = 0; run(50); CHECK(settings.backlight < 80);    /* held: repeats */
    settings.backlight = 176; ui_settings_changed();
    press(BTN_DOWN); CHECK(!strcmp(selected(), S_SET_SLEEP));
    press(BTN_UP); press(BTN_UP); CHECK(!strcmp(selected(), S_BTN_BACK));
    int saved = n_save;
    press(BTN_BACK); CHECK(find(S_G_POWER) && n_save == saved + 1);
    CHECK(tap_on(S_G_POWER)); shot("settings-power");
    CHECK(tap_on(S_SET_LIMIT)); CHECK(settings.charge_limit == 80 && limit_set == 80); CHECK(tap_on(S_SET_LIMIT)); CHECK(limit_set == 90);
    CHECK(tap_on(S_SET_PLUG)); CHECK(settings.auto_plug); press(BTN_BACK);
    CHECK(tap_on(S_G_SIGNALS)); shot("settings-signals"); CHECK(tap_on(S_SET_LEDS)); CHECK(settings.led_level == 0); press(BTN_BACK);
    CHECK(tap_on(S_SET_STEALTH)); CHECK(settings.stealth && bl == 16); buzzes = 0; CHECK(tap_on(S_SET_STEALTH)); CHECK(bl == 176);
    CHECK(tap_on(S_SET_RESET)); shot("factory"); CHECK(settings.charge_limit == 90); CHECK(tap_on(S_BTN_CONTINUE));
    CHECK(settings.charge_limit == 100 && limit_set == 100 && settings.backlight == 200 && find(S_G_DISPLAY));
    press(BTN_BACK); CHECK(find(S_BTN_START));

    /* 5. Sleep: dims first, then the first gesture wakes the screen and does nothing else */
    n_on = 0;
    run(5 * 60000 - 5000); CHECK(bl == 50); run(5500); CHECK(bl == 0);
    tap(200, 190); CHECK(bl == 200 && n_on == 0);
    run(5 * 60000 + 500); CHECK(bl == 0);
    power_btn(100); CHECK(bl == 200 && n_on == 0);
    run(5 * 60000 - 5000); CHECK(bl == 50); press(BTN_RIGHT); CHECK(bl == 200);

    /* 6. Low battery */
    B.pct = 20; alert = 20; run(50); CHECK(M.toast_kind == 2); shot("battery-20"); tap(240, 20); CHECK(!M.toast_kind); B.pct = 71;

    /* 7. Start, console, then Linux */
    CHECK(tap_on(S_BTN_START)); CHECK(n_on == 1 && n_flash == 0);
    shot("starting"); run(61000); shot("starting-long");
    CHECK(tap_on(S_WAIT_CONSOLE)); CHECK(M.view == V_TERM);
    { const char *t = "\033[32m[  OK  ]\033[0m Reached target \033[1mMulti-User System\033[0m.\r\n\r\nDebian GNU/Linux 13 ocellus ttyAMA0\r\n\r\n"
                      "ocellus login: pi\r\nPassword:\r\n\033[1;32mpi@ocellus\033[0m:\033[1;34m~ $\033[0m ls\r\n\033[1;34mDocuments\033[0m  \033[1;34mDownloads\033[0m  \033[1;32mocellus-notify\033[0m\r\n"
                      "\033[1;32mpi@ocellus\033[0m:\033[1;34m~ $\033[0m ";
      term_feed((const uint8_t *)t, (uint32_t)strlen(t)); }
    shot("console"); CHECK(M.sel == -1);
    sent[0] = 0; press(BTN_UP); press(BTN_OK); CHECK(!strcmp(sent, "\033[A\r"));
    tap(276, 300); CHECK(!strcmp(sent, "\033[A\r\003"));
    CHECK(tap_on(S_K_KEYBOARD)); CHECK(M.kbd == KBD_LOWER); shot("console-keyboard");
    sent[0] = 0; tap(24, 230); tap(24, 170); tap(24, 170); CHECK(!strcmp(sent, "Qq") && M.kbd == KBD_LOWER);       /* shift, q, q */
    tap(24, 262); CHECK(M.kbd == KBD_SYMBOLS); shot("console-symbols"); tap(24, 262);
    sent[0] = 0; tap(456, 262); tap(456, 230); CHECK(!strcmp(sent, "\r\177"));
    press(BTN_VIEW); CHECK(!M.kbd);
    regs_set(REG_CPUSTATE, CPU_ONLINE); has_frame = true;
    press(BTN_BACK); press(BTN_BACK);
    shot("linux-full-width"); CHECK(M.view == V_LINUX && M.menu_btn);
    settings.scale = 1; shot("linux-x15"); settings.scale = 2; settings.palette = 1; shot("linux-1-1-amber");
    settings.scale = 0; settings.palette = 0;

    /* 8. Touch passed to Linux: center of the image = center of the touchpad */
    fx = 240; fy = BAR_H + 135; finger = true; run(50);
    CHECK(regs_get(REG_TOUCH_X) == 512 && regs_get(REG_TOUCH_Y) == 400 && regs_get(REG_TOUCH_Z) == 6000);
    finger = false; run(50); CHECK(regs_get(REG_TOUCH_Z) == 0);
    keys = BTN_OK; run(60); CHECK(regs_get(REG_BUTTONS) == BTN_OK); keys = 0; run(60); CHECK(regs_get(REG_BUTTONS) == 0);
    fx = 240; finger = true; run(50); power_btn(100); CHECK(regs_get(REG_TOUCH_Z) == 0); finger = false; run(50); power_btn(100);   /* menu opened under the finger */

    /* 9. Menu while Linux is running: keys no longer go to Linux */
    tap(40, 10); shot("menu"); CHECK(find(S_M_STOP) != NULL);
    keys = BTN_DOWN; run(60); CHECK(regs_get(REG_BUTTONS) == 0); keys = 0; run(60);
    CHECK(tap_on(S_M_EXT)); CHECK(n_ext == 1 && E.on); shot("menu-expansion-on"); E.on = false; E.fault = true; shot("menu-overcurrent"); E.fault = false;
    saved = n_save;
    CHECK(tap_on(S_BTN_SETTINGS)); CHECK(tap_on(S_G_DISPLAY)); CHECK(tap_on(S_SET_COLOR)); CHECK(tap_on(S_BTN_BACK)); CHECK(tap_on(S_BTN_BACK));
    CHECK(n_save == saved);                                  /* never write the flash while Linux is running */

    /* 10. Linux service: state, actions, messages */
    CHECK(tap_on(S_M_SYSTEM)); shot("system-no-service"); CHECK(find(S_NO_SERVICE_1)); press(BTN_BACK);
    fresh = true;
    text_from_linux(TEXT_HOSTNAME, 0, "ocellus"); text_from_linux(TEXT_IP, 0, "192.168.1.20"); text_from_linux(TEXT_WIFI, 0, "Livingroom-5G  -52 dBm");
    text_from_linux(TEXT_OS, 0, "Debian 13  6.12.47"); regs_set(REG_PP_HOST_TEMP, 483); regs_set(REG_PP_HOST_LOAD, 12); regs_set(REG_PP_HOST_MEM, 23); regs_set(REG_PP_HOST_DISK, 41);
    CHECK(tap_on(S_M_SYSTEM)); shot("system"); press(BTN_BACK);
    text_from_linux(TEXT_ACTION, 0, "Wi-Fi"); text_from_linux(TEXT_ACTION, ACTION_NAME, "on"); text_from_linux(TEXT_ACTION + 1, 0, "Bluetooth"); text_from_linux(TEXT_ACTION + 1, ACTION_NAME, "off");
    text_from_linux(TEXT_ACTION + 2, 0, "Local AI"); text_from_linux(TEXT_ACTION + 2, ACTION_NAME, "off"); text_from_linux(TEXT_ACTION + 4, 0, "!Update the system");
    CHECK(tap_on(S_M_ACTIONS)); shot("actions");
    CHECK(tap_on("Wi-Fi")); CHECK(regs_get(REG_PP_ACTION) == 1 && M.toast_kind == 1); shot("action-sent");
    CHECK(tap_on("Bluetooth")); CHECK(regs_get(REG_PP_ACTION) == 1 && M.toast_kind == 2);      /* one at a time */
    regs_set(REG_PP_ACTION, 0); regs_set(REG_PP_ACTION_DONE, 1); regs_events.action_done = true; run(50); CHECK(!strcmp(M.toast, "Wi-Fi: done"));
    CHECK(tap_on("Update the system")); shot("action-confirm"); CHECK(regs_get(REG_PP_ACTION) == 0); CHECK(tap_on(S_BTN_CANCEL)); CHECK(regs_get(REG_PP_ACTION) == 0);
    CHECK(tap_on("Local AI")); regs_set(REG_PP_ACTION, 0); run(70000); regs_set(REG_PP_ACTION_DONE, 0xFF00); regs_events.action_done = true; run(50); CHECK(!strcmp(M.toast, S_AT_SILENT));   /* the service restarted meanwhile */
    CHECK(tap_on("Update the system")); CHECK(tap_on(S_BTN_CONTINUE)); CHECK(regs_get(REG_PP_ACTION) == 5 && find("Local AI"));
    run(5200); CHECK(regs_get(REG_PP_ACTION) == 0 && !strcmp(M.toast, S_AT_SILENT));
    text_from_linux(TEXT_NOTE, 0, "The download of the language model is over: 4.7 GB in 11 min"); regs_set(REG_PP_NOTIFY, 1); regs_events.notify_written = true; run(50);
    CHECK(M.toast_kind == 1); shot("message");
    CHECK(!strncmp(evlog_get(0)->text, "The download of the language", 28)); run(10100);
    CHECK(tap_on("Wi-Fi")); regs_set(REG_PP_ACTION, 0);      /* the message of an action is not replaced by "done" */
    text_from_linux(TEXT_NOTE, 0, "Hotspot Ocellus, password abcdefghjkmn"); regs_events.notify_written = true; run(50);
    regs_set(REG_PP_ACTION_DONE, 1); regs_events.action_done = true; run(5000); CHECK(!strncmp(M.toast, "Hotspot", 7)); run(5100); CHECK(!M.toast_kind);
    press(BTN_BACK); CHECK(tap_on(S_M_REBOOT)); CHECK(n_reboot == 1 && M.view == V_LINUX);

    /* 11. Lock: neither the menus nor Linux get anything; two seconds of touch, or the power button */
    run(3600); tap(40, 10); CHECK(tap_on(S_M_LOCK)); shot("locked"); CHECK(M.locked && !M.menu_btn);
    run(4000); CHECK(!M.toast_kind);
    keys = BTN_OK; run(60); CHECK(regs_get(REG_BUTTONS) == 0 && M.toast_kind); keys = 0; run(60);
    tap(240, 160); CHECK(regs_get(REG_TOUCH_Z) == 0 && M.locked);
    fx = 240; fy = 160; finger = true; run(2200); CHECK(!M.locked && regs_get(REG_TOUCH_Z) == 0); finger = false; run(50);
    tap(40, 10); tap_on(S_M_LOCK); CHECK(M.locked); power_btn(100); CHECK(!M.locked && M.view == V_LINUX);

    /* 12. Remote control through USB, without the front panel */
    panel = false; ui_inject_keys(BTN_OK); run(100); CHECK(regs_get(REG_BUTTONS) == 0); ui_inject_tap(40, 10); run(150); CHECK(find(S_M_STOP) && M.sel >= 0);
    panel = true;

    CHECK(tap_on(S_BTN_FORCE)); shot("force-off"); CHECK(n_force == 0);
    CHECK(!strcmp(selected(), S_BTN_CANCEL));
    CHECK(tap_on(S_BTN_CANCEL)); CHECK(n_force == 0 && find(S_M_STOP));
    CHECK(tap_on(S_M_STOP)); CHECK(n_stop == 1);
    shot("stopping"); run(21000); shot("stopping-long");
    saved = n_save;
    P.why = POWER_WHY_HALTED; has_frame = false; regs_set(REG_CPUSTATE, 0); st(PS_OFF); run(50);
    CHECK(n_save == saved + 1);

    /* 13. Linux does not shut down: the cut is offered, not done */
    cm5_on(false); run(50); cm5_stop(); run(50); P.why = POWER_WHY_STOP_TIMEOUT; st(PS_ON); run(50);
    CHECK(find(S_CF_TITLE) != NULL && n_force == 0);
    CHECK(tap_on(S_BTN_FORCE)); CHECK(n_force == 1 && find(S_BTN_START) != NULL);

    /* 14. Flashing: one confirmation first */
    n_on = 0; CHECK(tap_on(S_BTN_MENU)); CHECK(tap_on(S_BTN_FLASH)); shot("flash-confirm"); CHECK(n_flash == 0);
    CHECK(tap_on(S_BTN_CONTINUE)); CHECK(n_flash == 1 && n_on == 1); shot("flashing");
    cm5_force_off(); run(50);

    /* 15. Power button: short = start, short = menu, 10 s = cut */
    n_on = n_force = 0;
    power_btn(100); CHECK(n_on == 1);
    power_btn(100); CHECK(scr == S_MENU && n_force == 0);
    power_btn(10200); CHECK(n_force == 1);
    n_on = 0; board5 = false; btn_down = true; run(500); board5 = true; run(50); btn_down = false; run(200); CHECK(n_on == 0);   /* unpowered panel: not a press */
    power_btn(100); CHECK(n_on == 1); cm5_force_off(); run(50);

    /* 16. Event log, several pages */
    for (int i = 0; i < 20; i++) evlog(i & 1 ? S_EV_OFF : S_EV_ON, S_WHY_STOP_TIMEOUT);
    tap_on(S_BTN_MENU); CHECK(tap_on(S_M_LOG)); shot("log"); CHECK(tap_on(S_L_OLDER)); CHECK(find(S_BTN_BACK)); shot("log-2");

    /* 17. Random touches, keys and button presses: nothing may break (the sanitizers watch), and drawing always works */
    srand(3);
    for (int i = 0; i < 6000; i++) {
        int a = rand() % 10;
        if (a < 5) tap(rand() % 480, rand() % 320);
        else if (a < 9) press((uint16_t)(1u << rand() % 13));
        else if (rand() % 4 == 0) { fresh = !fresh; power_btn(100); }
        if (P.st == PS_STOPPING) st(PS_OFF);
        CHECK(settings.backlight >= 16 && settings.accent < ACCENTS && settings.charge_limit >= 80 && settings.charge_limit <= 100 && scr < S_COUNT);
        if (i % 20 == 0) render_draw(&M, has_frame ? frame : NULL);
    }

    /* 18. After 25 days without a restart, touch still works */
    cm5_force_off(); finger = false; keys = 0; screens_go(S_MAIN); run(100); if (M.locked) power_btn(100);
    ui_inject_tap(1, 319); run(200);
    for (int i = 0; i < 25; i++) { t_us += 86400ull * 1000000; run(100); }
    tap(240, 160); screens_go(S_MAIN); run(50);
    CHECK(tap_on(S_BTN_MENU)); CHECK(scr == S_MENU);

    printf("test_screens: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
