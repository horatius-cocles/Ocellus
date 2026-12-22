/* leds.c - 5 WS2812: 0 to 3 = "Link", driven by Linux (registers 0x0300 to 0x0326), 4 = "Power", driven by the Pico. */
#include "leds.h"
#include "regs.h"
#include "settings.h"
#include "board.h"
#include "ws2812.pio.h"

#include "pico/stdlib.h"
#include "hardware/pio.h"

static PIO pio = pio0;
static uint sm;
static uint32_t power_rgb;   /* 0xRRGGBB */
static leds_mode_t mode;
static uint32_t mode_value;

void leds_init(void) {
    uint offset = pio_add_program(pio, &ws2812_program);
    sm = (uint)pio_claim_unused_sm(pio, true);
    ws2812_program_init(pio, sm, offset, PIN_LED_DATA, 800000);
}

static inline void put_grb(uint8_t r, uint8_t g, uint8_t b) {
    pio_sm_put_blocking(pio, sm, ((uint32_t)g << 24) | ((uint32_t)r << 16) | ((uint32_t)b << 8));
}

static void rgb565_to_888(uint16_t c, uint8_t *r, uint8_t *g, uint8_t *b) {
    *r = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
    *g = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);
    *b = (uint8_t)((c & 0x1F) * 255 / 31);
}

/* Official patterns: 0 steady, 1 rainbow, 2 fade, 3 blink */
static void apply_pattern(int pattern, uint32_t t_ms, int idx, uint8_t *r, uint8_t *g, uint8_t *b) {
    switch (pattern) {
    case 1: {
        uint32_t h = (t_ms / 8 + (uint32_t)idx * 64) % 768;
        uint8_t x = (uint8_t)(h % 256);
        if (h < 256)      { *r = 255 - x; *g = x;       *b = 0; }
        else if (h < 512) { *r = 0;       *g = 255 - x; *b = x; }
        else              { *r = x;       *g = 0;       *b = 255 - x; }
        break;
    }
    case 2: {
        uint32_t p = t_ms % 2000;
        uint32_t k = p < 1000 ? p : 2000 - p;   /* 0..1000 */
        *r = (uint8_t)(*r * k / 1000); *g = (uint8_t)(*g * k / 1000); *b = (uint8_t)(*b * k / 1000);
        break;
    }
    case 3:
        if ((t_ms / 500) & 1) { *r = *g = *b = 0; }
        break;
    default:
        break;
    }
}

void leds_set_power(uint32_t rgb) { power_rgb = rgb; }
void leds_set_mode(leds_mode_t m, uint32_t v) { mode = m; mode_value = v; }

static void put_rgb(uint32_t rgb, unsigned level) {       /* level: 0 to 255 */
    put_grb((uint8_t)(((rgb >> 16) & 0xFF) * level / 255), (uint8_t)(((rgb >> 8) & 0xFF) * level / 255), (uint8_t)((rgb & 0xFF) * level / 255));
}

void leds_task(void) {
    static const uint8_t LEVEL[4] = { 0, 64, 128, 255 };
    uint32_t t = to_ms_since_boot(get_absolute_time());
    unsigned level = settings.stealth ? 0 : LEVEL[settings.led_level & 3];
    if (mode == LEDS_FIXED) { for (int i = 0; i <= 4; i++) put_rgb(mode_value, 255); return; }   /* torch and test: the user asked for light */
    if (mode == LEDS_GAUGE) {
        for (uint32_t i = 0; i < 4; i++) {
            bool lit = mode_value >= 25 * (i + 1), next = !lit && mode_value >= 25 * i;
            put_rgb(lit || (next && (t / 600) & 1) ? 0x003010 : 0, level);
        }
        put_rgb(power_rgb, (regs_get(REG_LED_BR_POWER) & 0xFF) * level / 255);
        return;
    }
    unsigned br_link = (regs_get(REG_LED_BR_LINK) & 0xFF) * level / 255;
    unsigned br_pow = (regs_get(REG_LED_BR_POWER) & 0xFF) * level / 255;
    for (int i = 0; i < 4; i++) {
        uint8_t r, g, b;
        rgb565_to_888(regs_get((uint16_t)(REG_LED_COLOR_LINK1 + 2 * i)), &r, &g, &b);
        apply_pattern(regs_get((uint16_t)(REG_LED_PATTERN_LINK1 + 2 * i)), t, i, &r, &g, &b);
        put_grb((uint8_t)(r * br_link / 255), (uint8_t)(g * br_link / 255), (uint8_t)(b * br_link / 255));
    }
    put_rgb(power_rgb, br_pow);
}

