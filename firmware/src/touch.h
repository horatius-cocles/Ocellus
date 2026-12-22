/* touch.h - FT6336U, one finger, 480 x 320 screen coordinates. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
bool touch_probe(void);          /* after the display reset, 300 ms start-up time */
bool touch_present(void);
/* Every 10 ms. Returns true while a finger is down. */
bool touch_poll(int *x, int *y);
/* Pure conversion, tested on a PC: portrait panel -> landscape screen */
void touch_map(int tx, int ty, bool rotated, int *x, int *y);
