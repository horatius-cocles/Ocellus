/*
 * Ocellus - TEST firmware for the main board alone (no front panel, display or batteries).
 * It turns the CM5 on and off cleanly, relays its serial console and gives the voltages known
 * to the Pico, all over the Pico's USB. Nothing starts without a command.
 *
 * Green LED of the Pico: 1 flash = waiting, no board 5 V; 2 = ready, CM5 off;
 * steady = CM5 running; fast blinking = starting or shutting down; 3 flashes = refusal,
 * failure or fault (see "status").
 */
#include "pico/stdlib.h"
#include "hardware/watchdog.h"
#include "board.h"
#include "cm5.h"
#include "regs.h"
#include "i2c_sens.h"
#include "settings.h"
#include "cli.h"

static bool led_level(uint32_t t) {
    const power_t *p = cm5_power();
    int flashes = !cm5_board_5v() ? 1 : 2;
    if (p->st == PS_ON) return true;
    if (p->st != PS_OFF) return (t / 100) & 1;
    if (p->external || (p->why != POWER_WHY_NONE && p->why != POWER_WHY_HALTED && p->why != POWER_WHY_FORCED)) flashes = 3;
    t %= 2000;
    return t < (uint32_t)flashes * 300 && t % 300 < 120;
}

/* Power button (pin 8 of J13, to ground): short press = on or clean shutdown, 10 s = cut */
static void button_task(uint32_t now) {
    static bool raw, down, acted;
    static uint32_t t_raw, t_down;
    bool b = !gpio_get(PIN_BTN_POWER);
    if (b != raw) { raw = b; t_raw = now; }
    if (now - t_raw < 30) return;
    if (raw && !down) { down = true; acted = false; t_down = now; }
    if (down && raw && !acted && now - t_down >= 10000) { acted = true; cm5_force_off(); }
    if (down && !raw) {
        down = false;
        if (!acted) { if (cm5_power()->st == PS_OFF) cm5_on(false); else cm5_stop(); }
    }
}

int main(void) {
    settings_load();
    regs_init();
    sens_init();
    cm5_init();
    gpio_init(PIN_BTN_POWER); gpio_pull_up(PIN_BTN_POWER);
    gpio_init(PIN_PICO_LED);  gpio_set_dir(PIN_PICO_LED, GPIO_OUT);
    regs_start();
    cli_init();
    watchdog_enable(2000, true);
    for (;;) {
        watchdog_update();
        cli_task();
        cm5_task();
        uint32_t now = to_ms_since_boot(get_absolute_time());
        button_task(now);
        gpio_put(PIN_PICO_LED, led_level(now));
    }
}
