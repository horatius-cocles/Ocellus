/*
 * I2C drivers against fake chips: BQ25798, TCA9555, FT6336U. The fake chips follow my
 * reading of the datasheets: this test finds code errors, not a misread datasheet.
 */
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "bq25798.h"
#include "expander.h"
#include "touch.h"
#include "haptic.h"
#include "regs.h"
#include "i2c_sens.h"
#include "settings.h"
#include "pico/stdlib.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

settings_t settings;
static uint8_t R[128][256];
static bool here[128], motor, int_low, power = true;
static struct { uint8_t a, r, v; } log_[256];
static int nlog;
static uint64_t t_us;
absolute_time_t get_absolute_time(void) { return t_us; }
void gpio_init(unsigned p) { (void)p; } void gpio_set_dir(unsigned p, bool o) { (void)p; (void)o; }
void gpio_put(unsigned p, bool v) { if (p == PIN_HAPTIC) motor = v; }
bool gpio_get(unsigned p) { return p == PIN_TOUCH_INT_N ? !int_low : true; }
void gpio_pull_up(unsigned p) { (void)p; } void gpio_disable_pulls(unsigned p) { (void)p; }
bool sens_powered(void) { return power; }
static bool answers(uint8_t a) { return power && here[a]; }
bool sens_rd(uint8_t a, uint8_t r, uint8_t *d, int n) { if (!answers(a)) return false; memcpy(d, &R[a][r], (size_t)n); return true; }
bool sens_wr(uint8_t a, uint8_t r, const uint8_t *d, int n) {
    if (!answers(a)) return false;
    for (int i = 0; i < n; i++) { R[a][r + i] = d[i]; if (nlog < 256) { log_[nlog].a = a; log_[nlog].r = (uint8_t)(r + i); log_[nlog++].v = d[i]; } }
    return true;
}
bool sens_wr1(uint8_t a, uint8_t r, uint8_t v) { return sens_wr(a, r, &v, 1); }
static void be16(uint8_t r, int v) { R[ADDR_CHARGER][r] = (uint8_t)(v >> 8); R[ADDR_CHARGER][r + 1] = (uint8_t)v; }

static void t_charger(void) {
    charger_t c;
    uint8_t *r = R[ADDR_CHARGER];
    CHECK(!bq_poll(&c) && !c.valid);                                /* absent */
    here[ADDR_CHARGER] = true;
    CHECK(!bq_poll(&c));                                            /* wrong part number */
    CHECK(nlog == 0);                                               /* ... and nothing written to it */
    r[0x01] = 0x03; r[0x02] = 0x48;                                 /* 8.40 V, set by the resistor */
    r[0x10] = 0x85; r[0x48] = 3 << 3; r[0x14] = 0x16; r[0x2E] = 0x30; r[0x1B] = 1; r[0x1C] = 3 << 5; r[0x1D] = 1;
    be16(0x31, 1500); be16(0x33, -850); be16(0x35, 9012); be16(0x3B, 7421); be16(0x3D, 7500); be16(0x41, 73);
    CHECK(!bq_poll(&c));                                            /* measurements only just started */
    CHECK(r[0x14] == 0x36 && r[0x2E] == 0xB0);
    CHECK(bq_poll(&c) && c.valid && c.batt_present && c.vbus_present && c.charging && c.chg_stat == 3);
    CHECK(c.vbat_mv == 7421 && c.ibat_ma == -850 && c.vbus_mv == 9012 && c.ibus_ma == 1500 && c.vsys_mv == 7500 && c.tdie_dc == 365);
    r[0x1C] = 7 << 5; bq_poll(&c); CHECK(!c.charging && c.chg_stat == 7);
    for (int i = 0; i < nlog; i++) CHECK(log_[i].r == 0x10 || log_[i].r == 0x14 || log_[i].r == 0x2E);   /* no charge setting */
    int n = nlog; bq_poll(&c); CHECK(nlog == n + 1 && log_[n].r == 0x10 && log_[n].v == 0x8D);   /* only the watchdog of the charger is fed, its other bits kept */
    r[0x10] = 0x85;
    bq_set_limit(80); bq_poll(&c); CHECK((r[1] << 8 | r[2]) == 800);
    bq_set_limit(90); bq_poll(&c); CHECK((r[1] << 8 | r[2]) == 820);
    bq_set_limit(120); bq_poll(&c); CHECK((r[1] << 8 | r[2]) == 840);   /* never above 8.40 V */
    bq_set_limit(80); bq_poll(&c); r[1] = 0x03; r[2] = 0x48; bq_poll(&c); CHECK((r[1] << 8 | r[2]) == 800);   /* the charger restarted: written again */
    r[1] = 0x01; r[2] = 0xA4; bq_poll(&c); CHECK((r[1] << 8 | r[2]) == 420);   /* not a 2-cell setting: left alone */
    r[1] = 0x03; r[2] = 0x48; bq_set_limit(100);
}

static void t_expander(void) {
    uint8_t *r = R[ADDR_EXPANDER];
    uint16_t k = 0;
    r[2] = r[3] = r[6] = r[7] = 0xFF; r[0] = r[1] = 0xFF;           /* power-on state */
    CHECK(!exp_configure() && !exp_present() && !exp_read_buttons(&k));
    here[ADDR_EXPANDER] = true; nlog = 0;
    CHECK(exp_configure());
    CHECK(log_[0].r == 2 && log_[1].r == 3 && !(log_[1].v & 0x20));  /* output at 0 BEFORE it becomes an output */
    CHECK(r[6] == 0xFF && r[7] == 0xDF);
    CHECK(exp_read_buttons(&k) && k == 0);
    r[0] = 0xFF & ~(1 << 0) & ~(1 << 4); CHECK(exp_read_buttons(&k) && k == (BTN_UP | BTN_OK));
    r[0] = 0xFF; r[1] = 0xFF & ~(1 << 3); CHECK(exp_read_buttons(&k) && k == BTN_RUN);
    r[1] = 0x1F; CHECK(exp_read_buttons(&k) && k == 0);              /* the output is not a button */
    CHECK(exp_press_cm5(true) && r[3] == 0x20 && r[2] == 0);
    CHECK(exp_configure() && r[3] == 0x20);                         /* the periodic call keeps the press */
    CHECK(exp_press_cm5(false) && r[3] == 0);
}

static void t_touch(void) {
    int x, y;
    uint8_t *r = R[ADDR_TOUCH];
    /* The four corners: portrait 320 x 480 -> landscape 480 x 320 */
    touch_map(319, 0, false, &x, &y);   CHECK(x == 0 && y == 0);
    touch_map(0, 479, false, &x, &y);   CHECK(x == 479 && y == 319);
    touch_map(319, 0, true, &x, &y);    CHECK(x == 479 && y == 319);
    touch_map(4000, 4000, false, &x, &y); CHECK(x == 479 && y == 0);
    CHECK(!touch_probe());
    here[ADDR_TOUCH] = true; r[0xA3] = 0x64; r[0xA4] = 1;
    CHECK(touch_probe() && r[0xA4] == 0);
    CHECK(!touch_poll(&x, &y));
    int_low = true; r[2] = 1; r[3] = 0x80; r[4] = 100; r[5] = 0x01; r[6] = 0x2C;     /* X = 100, Y = 300 */
    CHECK(touch_poll(&x, &y) && x == 300 && y == 219);
    r[2] = 0; int_low = false; CHECK(!touch_poll(&x, &y) && x == 300);
    int_low = true; r[2] = 1; CHECK(touch_poll(&x, &y));
    here[ADDR_TOUCH] = false; for (int i = 0; i < 5; i++) touch_poll(&x, &y);
    CHECK(!touch_present() && !touch_poll(&x, &y));                 /* unplugged: the finger lifts */
}

static void t_haptic(void) {
    haptic_init(); CHECK(!motor);
    here[ADDR_EXPANDER] = false; exp_configure(); haptic_play(HAPTIC_CLICK); CHECK(!motor);   /* no front panel */
    here[ADDR_EXPANDER] = true; exp_configure(); CHECK(haptic_present());
    haptic_from_reg(0x8000 | (24 << 8) | 100); CHECK(motor);
    haptic_task(99); CHECK(motor); haptic_task(100); CHECK(!motor);
    haptic_from_reg(0x8000 | (1 << 8)); CHECK(motor); haptic_task(44); CHECK(motor); haptic_task(45); CHECK(!motor);
    haptic_from_reg(0x8000 | (16 << 8) | 1); haptic_task(999); CHECK(motor); haptic_task(1000); CHECK(!motor);
    haptic_from_reg(0x8000 | (24 << 8) | 200); haptic_from_reg(0); CHECK(!motor);
    haptic_from_reg(0x8000 | 100); CHECK(!motor);                       /* effect 0 does not exist */
    haptic_play(HAPTIC_TICK); power = false; exp_configure(); haptic_task(1); CHECK(!motor); power = true;
}

int main(void) {
    t_charger(); t_expander(); t_touch(); t_haptic();
    printf("test_bus: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
