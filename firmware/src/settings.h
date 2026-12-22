/* settings.h - persistent settings (last flash sector). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define ACCENTS 5
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t backlight;        /* 16..255 */
    uint8_t palette;          /* 0 gray, 1 amber, 2 green, 3 cyan */
    uint8_t scale;            /* Linux image: 0 = full width, 1 = x1.5, 2 = 1:1 */
    uint8_t rotate;           /* screen and touch rotated by 180 degrees */
    uint8_t auto_boot;        /* starts the CM5 as soon as the board has power */
    uint8_t sleep_min;        /* screen sleep with the CM5 off: minutes, 0 = never */
    uint8_t vibrate;
    uint8_t invert;           /* INVON: 1 on the Waveshare 3.5" display */
    uint8_t charge_limit;     /* 80, 90 or 100 % */
    uint8_t auto_plug;        /* starts the CM5 when the charger is plugged in */
    uint8_t batt_alert;       /* message and vibration at 20 and 10 % */
    uint8_t led_level;        /* 0 off, 1 low, 2 medium, 3 as asked by Linux */
    uint8_t led_gauge;        /* charge level on the 4 link LEDs while the CM5 is off */
    uint8_t stealth;          /* no LED, no vibration, lowest backlight */
    uint8_t accent;           /* color of the menus */
    uint8_t reserved[3];
    uint16_t snake_best;
    uint32_t uart_baud;
    uint32_t crc;
} settings_t;
extern settings_t settings;
void settings_load(void);
void settings_save(void);
bool settings_changed(void);         /* different from what the flash holds */
void settings_defaults(void);
void settings_sanitize(void);
