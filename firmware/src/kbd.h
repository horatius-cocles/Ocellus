/* kbd.h - on-screen keyboard of the console. Pure logic: the same table draws the keys and finds the touch. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define KBD_Y      156
#define KBD_ROW_H  32
#define KBD_KEYS   38
enum { KBD_LOWER = 1, KBD_UPPER, KBD_SYMBOLS };            /* 0 = hidden */
#define KBD_SHIFT  1
#define KBD_SYM    2
#define KBD_ENTER  13
#define KBD_BKSP   8
void kbd_rect(int key, int *x, int *y, int *w, int *h);
int  kbd_code(int page, int key);                          /* character, or one of the codes above */
int  kbd_hit(int x, int y);                                /* key under a touch, -1 = none */
int  kbd_move(int key, int dx, int dy);                    /* neighbour, for the D-pad */
