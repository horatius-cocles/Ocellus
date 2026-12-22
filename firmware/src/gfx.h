/* gfx.h - drawing into a 480 x 320 RGB565 image in memory. Core 1 (or PC test). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "board.h"
typedef enum { F_SMALL = 0, F_MEDIUM, F_BIG } font_id_t;
/* Same order as ICONS in tools/gen_fonts.py */
typedef enum { IC_LINUX = 0, IC_START, IC_STOP, IC_RESTART, IC_GEAR, IC_WIFI, IC_INFO, IC_CONSOLE, IC_POWER, IC_CHIP, IC_PLUG, IC_TOOLS,
               IC_LOCK, IC_FLASH, IC_LIST, IC_TORCH, IC_WATCH, IC_TIMER, IC_SNAKE, IC_TEST, IC_CUT, IC_SCREEN, IC_BELL, IC_BATTERY, IC_COUNT } icon_t;
extern uint16_t gfx_fb[LCD_H][LCD_W];
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
void gfx_fill(int x, int y, int w, int h, uint16_t c);
void gfx_round(int x, int y, int w, int h, int r, uint16_t c);   /* filled rectangle with rounded corners */
int  gfx_text(int x, int y, font_id_t f, const char *utf8, uint16_t c);   /* y = top of the line; returns the width */
int  gfx_width(font_id_t f, const char *utf8);
int  gfx_height(font_id_t f);
void gfx_icon(int x, int y, icon_t i, uint16_t c);
void gfx_cell(int x, int y, uint8_t latin1, uint16_t fg, uint16_t bg);     /* fixed cell of 8 x 16, for the console */
/* Linux image (258 x 144, one byte per pixel), smoothly enlarged */
void gfx_set_palette(int tint);
void gfx_linux_image(const uint8_t *src, int x, int y, int w, int h);
