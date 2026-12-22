/* settings.c - see settings.h. */
#include "settings.h"
#include "board.h"
#include <stddef.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/flash.h"
#include "hardware/flash.h"

#ifdef OCELLUS_TEST_FW              /* the settings of one firmware do not carry over to the other */
#define SETTINGS_MAGIC   0x5161E002u
#else
#define SETTINGS_MAGIC   0x5161C002u
#endif
#define SETTINGS_VERSION 2
#define SETTINGS_OFFSET  (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
settings_t settings;

static uint32_t crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(c & 1));
    }
    return ~c;
}

void settings_defaults(void) {
    memset(&settings, 0, sizeof settings);
    settings.magic = SETTINGS_MAGIC;
    settings.version = SETTINGS_VERSION;
    settings.backlight = 200;
    settings.sleep_min = 2;
    settings.vibrate = 1;
    settings.invert = 1;
    settings.charge_limit = 100;
    settings.batt_alert = 1;
    settings.led_level = 3;
    settings.led_gauge = 1;
#ifdef OCELLUS_TEST_FW
    settings.uart_baud = CPU_UART_BAUD_RPIOS;
#else
    settings.uart_baud = CPU_UART_BAUD_LINUX;
#endif
}

void settings_sanitize(void) {
    if (settings.backlight < 16) settings.backlight = 16;      /* never store a black screen */
    settings.palette &= 3;
    if (settings.scale > 2) settings.scale = 0;
    settings.rotate = !!settings.rotate;
    settings.auto_boot = !!settings.auto_boot;
    settings.vibrate = !!settings.vibrate;
    settings.invert = !!settings.invert;
    settings.auto_plug = !!settings.auto_plug;
    settings.batt_alert = !!settings.batt_alert;
    settings.led_gauge = !!settings.led_gauge;
    settings.stealth = !!settings.stealth;
    if (settings.led_level > 3) settings.led_level = 3;
    if (settings.accent >= ACCENTS) settings.accent = 0;
    if (settings.charge_limit != 80 && settings.charge_limit != 90) settings.charge_limit = 100;
    if (settings.sleep_min > 60) settings.sleep_min = 60;
    if (settings.uart_baud < 9600 || settings.uart_baud > 3000000) settings.uart_baud = CPU_UART_BAUD_LINUX;
}

void settings_load(void) {
    const settings_t *f = (const settings_t *)(XIP_BASE + SETTINGS_OFFSET);
    if (f->magic == SETTINGS_MAGIC && f->version == SETTINGS_VERSION &&
        f->crc == crc32((const uint8_t *)f, offsetof(settings_t, crc))) {
        memcpy(&settings, f, sizeof settings);
        settings_sanitize();
    } else settings_defaults();
}

bool settings_changed(void) {
    return memcmp(&settings, (const void *)(XIP_BASE + SETTINGS_OFFSET), offsetof(settings_t, crc)) != 0;
}

static void do_write(void *param) {
    (void)param;
    static uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xFF, sizeof page);
    memcpy(page, &settings, sizeof settings);
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, page, FLASH_PAGE_SIZE);
}

void settings_save(void) {
    settings_sanitize();
    settings.crc = crc32((const uint8_t *)&settings, offsetof(settings_t, crc));
    flash_safe_execute(do_write, NULL, 500);   /* pauses core 1, masks interrupts */
}
