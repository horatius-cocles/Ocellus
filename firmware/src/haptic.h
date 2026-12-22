/* haptic.h - vibration motor of the front panel, driven directly by a pin. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define HAPTIC_CLICK   1    /* DRV2605 "Strong Click - 100%" */
#define HAPTIC_TICK    24   /* DRV2605 "Sharp Tick 1 - 100%" */
void haptic_init(void);
bool haptic_present(void);
void haptic_play(int effect);
void haptic_from_reg(uint16_t v);   /* Linux register 0x0400 */
void haptic_task(uint32_t now_ms);
