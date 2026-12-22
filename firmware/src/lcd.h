/* lcd.h - display driver. Everything but lcd_backlight and lcd_pins_idle: core 1 only. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
void lcd_pins_idle(void);
void lcd_init(void);                 /* 400 ms; also resets the touch controller */
void lcd_orientation(bool rotated, bool invert);
void lcd_blit(int x, int y, int w, int h, const uint16_t *px, int stride_px);
void lcd_backlight(uint8_t level);
