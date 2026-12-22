/* kbd.c - see kbd.h */
#include "kbd.h"

/* 4 rows of 10 cells of 48 pixels; the space bar takes 3 cells */
static const char PAGE[3][KBD_KEYS + 1] = {
    "qwertyuiop" "asdfghjkl'" "\001zxcvbnm.\b" "\002/-_ ,;\r",
    "QWERTYUIOP" "ASDFGHJKL\"" "\001ZXCVBNM.\b" "\002/-_ ,;\r",
    "1234567890" "!@#$%^&*()" "<+=~`|\\?:\b" "\002>[{ }]\r",
};
void kbd_rect(int k, int *x, int *y, int *w, int *h) {
    int row = k / 10, col = k % 10;
    *w = 48; *h = KBD_ROW_H;
    if (row == 3 && col == 4) *w = 144;
    else if (row == 3 && col > 4) col += 2;
    *x = col * 48; *y = KBD_Y + row * KBD_ROW_H;
}
int kbd_code(int page, int k) { return (uint8_t)PAGE[page - 1][k]; }
int kbd_hit(int px, int py) {
    for (int k = 0; k < KBD_KEYS; k++) {
        int x, y, w, h;
        kbd_rect(k, &x, &y, &w, &h);
        if (px >= x && px < x + w && py >= y && py < y + h) return k;
    }
    return -1;
}
int kbd_move(int k, int dx, int dy) {
    int x, y, w, h;
    kbd_rect(k, &x, &y, &w, &h);
    int cx = x + w / 2, cy = y + h / 2;
    if (dx) cx = (dx > 0 ? x + w + 24 : x - 24 + 480) % 480;
    if (dy) cy = KBD_Y + (cy - KBD_Y + dy * KBD_ROW_H + 4 * KBD_ROW_H) % (4 * KBD_ROW_H);
    int n = kbd_hit(cx, cy);
    return n < 0 ? k : n;
}
