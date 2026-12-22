/*
 * Ocellus - full firmware of the Pico 2.
 * Core 0: CM5 power, buttons, touch, I2C registers, frame reception, USB.
 * Core 1: drawing and sending to the display.
 * Also works with the main board + display alone: missing parts are reported, not blocking.
 */
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/watchdog.h"
#include "board.h"
#include "cm5.h"
#include "regs.h"
#include "cpu_link.h"
#include "i2c_sens.h"
#include "settings.h"
#include "haptic.h"
#include "leds.h"
#include "lcd.h"
#include "ui.h"
#include "cli.h"
#include "term.h"

static void gpio_irq(uint gpio, uint32_t events) {
    if (gpio == PIN_CPU_FRAME_ACT_N) cpu_link_gpio_irq(events);
    else if (gpio == PIN_EXP_INT_N) ui_expander_irq();
}

int main(void) {
    settings_load();
    regs_init();
    cpu_link_init();
    sens_init();
    haptic_init();
    lcd_pins_idle();
    leds_init();
    cm5_init();
    term_reset();
    ui_init();
    gpio_set_irq_enabled_with_callback(PIN_EXP_INT_N, GPIO_IRQ_EDGE_FALL, true, &gpio_irq);
    regs_start();
    cli_init();
    render_start();
    watchdog_enable(2000, true);

    uint32_t t_leds = 0;
    for (;;) {
        watchdog_update();
        cli_task();
        cm5_task();
        ui_task();
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (now - t_leds >= 20) { t_leds = now; if (cm5_board_5v()) leds_task(); }
    }
}
