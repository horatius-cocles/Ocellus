/*
 * haptic.c - vibration motor switched by the Pico: HAPTIC_G high = Q5 of the front panel conducts.
 * R23 on the front panel keeps the motor off while the Pico pin floats (restart, no firmware).
 * Linux and the menus use DRV2605 effect numbers; without that chip, only their length is kept.
 */
#include "haptic.h"
#include "board.h"
#include "i2c_sens.h"
#include "expander.h"
#include "pico/stdlib.h"

static bool running;
static uint32_t t_stop;

static uint32_t now(void) { return to_ms_since_boot(get_absolute_time()); }
static void motor(bool on) { running = on; gpio_put(PIN_HAPTIC, on); }

void haptic_init(void) {
    gpio_init(PIN_HAPTIC);
    motor(false);
    gpio_set_dir(PIN_HAPTIC, GPIO_OUT);
}

/* The motor cannot be detected: it is assumed to be there when the front panel answers */
bool haptic_present(void) { return sens_powered() && exp_present(); }

/* Length of a whole effect. ASSUMPTIONS, to be tuned by feel: a motor needs a few tens of ms to spin up. */
static uint32_t effect_ms(int effect) {
    switch (effect) {
    case HAPTIC_TICK: return 25;
    case 15:          return 750;    /* "750 ms Alert 100%" */
    case 16:          return 1000;   /* "1000 ms Alert 100%" */
    default:          return 45;
    }
}

static void run_for(uint32_t ms) {
    if (!haptic_present()) return;
    t_stop = now() + ms;
    motor(true);
}

void haptic_play(int effect) {
    if (effect >= 1 && effect <= 123) run_for(effect_ms(effect));
}

/* bit 15: play; bits 14..8: effect; bits 7..0: duration in ms (0 and 1 = whole effect) */
void haptic_from_reg(uint16_t v) {
    int effect = (v >> 8) & 0x7F;
    if (!(v & 0x8000)) motor(false);
    else if ((v & 0xFF) > 1 && effect >= 1 && effect <= 123) run_for(v & 0xFF);
    else haptic_play(effect);
}

void haptic_task(uint32_t now_ms) {
    if (running && ((int32_t)(now_ms - t_stop) >= 0 || !haptic_present())) motor(false);
}
