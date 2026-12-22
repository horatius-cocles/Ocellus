/* leds.h - WS2812 LEDs of the front panel. */
#pragma once
#include <stdint.h>
typedef enum { LEDS_LINUX = 0, LEDS_GAUGE, LEDS_FIXED } leds_mode_t;
void leds_init(void);
void leds_task(void);                /* every 20 ms, only if the front panel is powered */
void leds_set_power(uint32_t rgb);   /* "Power" LED */
/* The 4 "Link" LEDs: as asked by Linux, charge gauge (value = %), or one color (value = 0xRRGGBB, also on "Power") */
void leds_set_mode(leds_mode_t mode, uint32_t value);
