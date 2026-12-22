/* touch.c - see touch.h */
#include "touch.h"
#include "board.h"
#include "i2c_sens.h"
#include "settings.h"
#include "pico/stdlib.h"

#define R_TD_STATUS 0x02
#define R_G_MODE    0xA4   /* 0: INT low as long as a finger is down */
#define R_CHIP_ID   0xA3   /* 0x64 = FT6336U */

static bool ok, down;
static int lx, ly, miss;

/* Orientation deduced from the Waveshare example: MADCTL 0x28 (landscape) and 0x48 (portrait, where
 * touch coordinates are the screen coordinates). */
void touch_map(int tx, int ty, bool rotated, int *x, int *y) {
    int X = ty, Y = LCD_H - 1 - tx;
    if (rotated) { X = LCD_W - 1 - X; Y = LCD_H - 1 - Y; }
    *x = X < 0 ? 0 : X >= LCD_W ? LCD_W - 1 : X;
    *y = Y < 0 ? 0 : Y >= LCD_H ? LCD_H - 1 : Y;
}

bool touch_probe(void) {
    uint8_t id;
    gpio_init(PIN_TOUCH_INT_N);
    if (!sens_powered()) { gpio_disable_pulls(PIN_TOUCH_INT_N); return ok = down = false; }
    gpio_pull_up(PIN_TOUCH_INT_N);
    ok = sens_rd(ADDR_TOUCH, R_CHIP_ID, &id, 1) && id == 0x64 && sens_wr1(ADDR_TOUCH, R_G_MODE, 0);
    down = false; miss = 0;
    return ok;
}
bool touch_present(void) { return ok; }

bool touch_poll(int *x, int *y) {
    *x = lx; *y = ly;
    if (!ok) return false;
    if (gpio_get(PIN_TOUCH_INT_N) && !down) return false;
    uint8_t b[5];                              /* finger count, X high/low, Y high/low */
    if (!sens_rd(ADDR_TOUCH, R_TD_STATUS, b, 5)) {
        if (++miss >= 5) { ok = false; down = false; }
        return down;
    }
    miss = 0;
    int n = b[0] & 0x0F;
    down = n == 1 || n == 2;
    if (down) {
        touch_map(((b[1] & 0x0F) << 8) | b[2], ((b[3] & 0x0F) << 8) | b[4], settings.rotate, &lx, &ly);
        *x = lx; *y = ly;
    }
    return down;
}
