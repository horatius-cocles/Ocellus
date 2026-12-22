/*
 * cli.c - Pico USB, two serial ports:
 *   1st: Linux serial console (UART0), any speed on the PC side;
 *   2nd: Pico commands (type "help"). ASCII only.
 */
#include "cli.h"
#include "board.h"
#include "cm5.h"
#include "regs.h"
#include "i2c_sens.h"
#include "expander.h"
#include "settings.h"
#include "version.h"
#include "clock.h"
#include "eventlog.h"
#include "monitor.h"
#include "ui_text.h"
#ifndef OCELLUS_TEST_FW
#include "cpu_link.h"
#include "lcd.h"
#include "touch.h"
#include "haptic.h"
#include "ui.h"
#include "term.h"
#include "gfx.h"
#endif

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/uart.h"
#include "hardware/irq.h"
#include "hardware/watchdog.h"
#include "tusb.h"

/* ---------- Linux console: UART -> ring buffer filled by interrupt -> USB ---------- */
#define RX_BUF 8192
static uint8_t rx_buf[RX_BUF];
static volatile uint32_t rx_head, rx_tail;
#ifndef OCELLUS_TEST_FW
static uint32_t rx_screen;     /* what the screen has read */
#endif

static void uart_rx_irq(void) {
    while (uart_is_readable(CPU_UART)) {
        uint8_t c = (uint8_t)uart_get_hw(CPU_UART)->dr;
        uint32_t next = (rx_head + 1) % RX_BUF;
        if (next != rx_tail) { rx_buf[rx_head] = c; rx_head = next; }
    }
}

#ifndef OCELLUS_TEST_FW
/* Typed on the screen or with the D-pad, sent as fast as the UART accepts */
static char tx_buf[128];
static uint32_t tx_head, tx_tail;
void console_send(const char *s, int n) {
    while (n-- > 0 && tx_head - tx_tail < sizeof tx_buf) tx_buf[tx_head++ % sizeof tx_buf] = *s++;
}
/* The screen reads the same bytes as the USB port, before it frees them */
static void feed_screen(void) {
    uint32_t tail = rx_screen, head = rx_head;
    if (!cm5_power()->out.io_connected) tx_tail = tx_head;
    while (tail != head) {
        uint32_t end = head > tail ? head : RX_BUF;
        term_feed(&rx_buf[tail], end - tail);
        tail = end % RX_BUF;
    }
    rx_screen = tail;
    while (tx_tail != tx_head && uart_is_writable(CPU_UART)) uart_get_hw(CPU_UART)->dr = (uint8_t)tx_buf[tx_tail++ % sizeof tx_buf];
}

/* ---------- Screenshot: runs of (count, color low, color high), a slice at each call ---------- */
static int shot_px = -1;
static void shot_task(void) {
    const uint16_t *px = &gfx_fb[0][0];
    if (!tud_cdc_n_connected(1)) { shot_px = -1; return; }
    while (tud_cdc_n_write_available(1) >= 3 && shot_px < LCD_W * LCD_H) {
        uint16_t c = px[shot_px];
        int n = 1;
        while (n < 255 && shot_px + n < LCD_W * LCD_H && px[shot_px + n] == c) n++;
        uint8_t r[3] = { (uint8_t)n, (uint8_t)c, (uint8_t)(c >> 8) };
        tud_cdc_n_write(1, r, 3);
        shot_px += n;
    }
    tud_cdc_n_write_flush(1);
}
#endif

/* ---------- Commands ---------- */
static bool deaf;              /* the PC keeps the port open without reading: drop the rest of the answer */
static void out(const char *s) {
    if (deaf) { if (!tud_cdc_n_write_available(1)) return; deaf = false; }
    size_t n = strlen(s);
    uint32_t t0 = to_ms_since_boot(get_absolute_time());
    while (n && tud_cdc_n_connected(1)) {      /* the help text exceeds the USB buffer: wait until it drains */
        uint32_t w = tud_cdc_n_write(1, s, n);
        s += w; n -= w;
        tud_cdc_n_write_flush(1);
        if (n) tud_task();
        watchdog_update();
        if (to_ms_since_boot(get_absolute_time()) - t0 > 500) { deaf = true; break; }
    }
}

static void outf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void outf(const char *fmt, ...) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    out(b);
}

static const char *yes_no(bool b) { return b ? S_CLI_YES : S_CLI_NO; }

static void status(void) {
    static const char *st[] = { S_CLI_ST_OFF, S_CLI_ST_STARTING, S_CLI_ST_ON, S_CLI_ST_STOPPING };
    const power_t *p = cm5_power();
    const charger_t *c = cm5_charger();
    const extport_t *e = cm5_extport();
    outf("  CM5        : %s%s\r\n", st[p->st], p->flash ? " (rpiboot)" : "");
    if (p->why) outf("               %s\r\n", cm5_why_text(p->why));
    if (p->external) out(S_CLI_EXTERNAL);
    outf(S_CLI_RAILS_FMT, yes_no(cm5_board_5v()), yes_no(cm5_rail()));
    int v = cm5_vsys_mv(), t = cm5_pico_temp_dc();
    outf(S_CLI_VSYS_FMT, v / 1000, v % 1000 / 10, t / 10);
    if (c->valid) {
        outf(S_CLI_BATT_FMT, c->batt_present ? "" : S_CLI_ABSENT, c->vbat_mv, c->ibat_ma, cm5_battery()->pct);
        outf("  USB-C      : %d mV, %d mA\r\n", c->vbus_mv, c->ibus_ma);
        outf(S_CLI_CHARGE_FMT, c->chg_stat, c->tdie_dc / 10, c->fault0, c->fault1);
    } else out(S_CLI_NO_CHARGER);
    outf(S_CLI_EXT_FMT, yes_no(e->on), e->fault ? S_CLI_EXT_FAULT : "");
    outf(S_CLI_PANEL_FMT, yes_no(exp_present()), regs_get(REG_CPUSTATE));
#ifndef OCELLUS_TEST_FW
    cpu_link_stats_t s = cpu_link_stats();
    outf(S_CLI_FULL_FMT, yes_no(touch_present()), yes_no(haptic_present()),
         (unsigned long)s.frames_ok, (unsigned long)s.frames_short);
#endif
}

static void regs_dump(void) {
    static const uint16_t a[] = { REG_STATUS, REG_CPUSTATE, REG_VERSION, REG_INT_INPUT, REG_INT_SYSTEM,
        REG_MASK_INPUT, REG_MASK_SYSTEM, REG_BUTTONS, REG_SWBUTTONS, REG_BACKLIGHT_LEVEL, REG_PP_BATT_MV,
        REG_PP_BATT_PCT, REG_PP_BATT_FLAGS, REG_PP_VBUS_MV, REG_PP_EXT_PORT, REG_PP_SHUTDOWN_REQ };
    for (unsigned i = 0; i < sizeof a / sizeof a[0]; i++) outf("  0x%04x = 0x%04x\r\n", a[i], regs_get(a[i]));
}

static void show_log(void) {
    uint32_t now = to_ms_since_boot(get_absolute_time()) / 1000;
    for (int i = evlog_count() - 1; i >= 0; i--) {
        const event_t *e = evlog_get(i);
        uint32_t ago = now - e->s;
        outf("  -%02u:%02u:%02u  %s\r\n", (unsigned)(ago / 3600), (unsigned)(ago / 60 % 60), (unsigned)(ago % 60), e->text);
    }
}

static void json(void) {
    static const char *st[] = { "off", "starting", "on", "stopping" };
    const charger_t *c = cm5_charger();
    const monitor_t *q = cm5_monitor();
    outf("{\"version\":\"%s\",\"cm5\":\"%s\",\"rpiboot\":%d,\"linux\":%u,\"service\":%d,\"board_5v\":%d,\"cm5_3v3\":%d,",
         OCELLUS_VERSION_STR, st[cm5_power()->st], cm5_power()->flash, regs_get(REG_CPUSTATE), cm5_host_fresh(), cm5_board_5v(), cm5_rail());
    outf("\"charger\":%d,\"batteries\":%d,\"percent\":%d,\"battery_mv\":%d,\"battery_ma\":%d,\"usb_mv\":%d,\"usb_ma\":%d,",
         c->valid, c->valid && c->batt_present, cm5_battery()->pct, c->vbat_mv, c->ibat_ma, c->vbus_mv, c->ibus_ma);
    outf("\"minutes\":%d,\"used_mwh\":%ld,\"charged_mwh\":%ld,\"charge_limit\":%u,\"expansion\":%d,\"expansion_fault\":%d,\"panel\":%d}\r\n",
         q->minutes, (long)q->out_mwh, (long)q->in_mwh, settings.charge_limit, cm5_extport()->on, cm5_extport()->fault, exp_present());
}

#ifndef OCELLUS_TEST_FW
static uint16_t key_named(const char *n) {
    static const struct { const char *n; uint16_t bit; } K[] = {
        { "up", BTN_UP }, { "down", BTN_DOWN }, { "left", BTN_LEFT }, { "right", BTN_RIGHT }, { "ok", BTN_OK }, { "back", BTN_BACK }, { "view", BTN_VIEW },
        { "escape", BTN_ESCAPE }, { "edit", BTN_EDIT }, { "run", BTN_RUN }, { "tab", BTN_APPSWITCH }, { "power", BTN_POWER_SK }, { "talk", BTN_PTT } };
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) if (!strcmp(n, K[i].n)) return K[i].bit;
    return 0;
}
#endif

static void tried(bool ok) {
    if (ok) out("  ok\r\n");
    else { const char *w = cm5_why_text(cm5_power()->why); outf(S_CLI_REFUSED_FMT, *w ? w : S_CLI_BAD_STATE); }
}

static void exec(char *l) {
    char *cmd = strtok(l, " \t"), *arg = strtok(NULL, " \t");
    if (!cmd) return;
    if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) {
        out("  Ocellus, Pico " OCELLUS_VERSION_STR " " S_CLI_BUILD "\r\n" S_CLI_HELP);
#ifndef OCELLUS_TEST_FW
        out(S_CLI_HELP_FULL);
#endif
    }
    else if (!strcmp(cmd, "status")) status();
    else if (!strcmp(cmd, "on")) tried(cm5_on(false));
    else if (!strcmp(cmd, "flash")) { bool ok = cm5_on(true); tried(ok); if (ok) out(S_CLI_FLASH_HOWTO); }
    else if (!strcmp(cmd, "off")) {
        bool ok = cm5_stop();
        tried(ok);
        if (ok && cm5_power()->st == PS_STOPPING && !exp_present()) out(S_CLI_OFF_HOWTO);
    }
    else if (!strcmp(cmd, "forceoff")) { cm5_force_off(); out("  ok\r\n"); }
    else if (!strcmp(cmd, "ext") && arg) { cm5_ext(atoi(arg)); outf(S_CLI_EXT_FMT, yes_no(cm5_extport()->on), ""); }
    else if (!strcmp(cmd, "regs")) regs_dump();
    else if (!strcmp(cmd, "log")) show_log();
    else if (!strcmp(cmd, "json")) json();
    else if (!strcmp(cmd, "reboot")) tried(cm5_reboot());
    else if (!strcmp(cmd, "time") && arg) { clock_set(to_ms_since_boot(get_absolute_time()), (uint32_t)strtoul(arg, NULL, 10)); out("  ok\r\n"); }
    else if (!strcmp(cmd, "limit") && arg) {
        settings.charge_limit = (uint8_t)atoi(arg);
        settings_sanitize();
        cm5_settings_changed();
        outf("  %u %%\r\n", settings.charge_limit);
    }
    else if (!strcmp(cmd, "scan")) {
        uint8_t f[16];
        int n = sens_scan(f, 16);
        out("  I2C:");
        for (int i = 0; i < n; i++) outf(" 0x%02x", f[i]);
        out(n ? "\r\n" : S_CLI_NOTHING);
    }
    else if (!strcmp(cmd, "baud") && arg) {
        settings.uart_baud = (uint32_t)strtoul(arg, NULL, 10);
        settings_sanitize();
        outf("  %u baud\r\n", uart_set_baudrate(CPU_UART, settings.uart_baud));
    }
#ifndef OCELLUS_TEST_FW
    else if (!strcmp(cmd, "autoboot") && arg) { settings.auto_boot = atoi(arg) != 0; out("  ok\r\n"); }
    else if (!strcmp(cmd, "bl") && arg) { settings.backlight = (uint8_t)atoi(arg); settings_sanitize(); ui_settings_changed(); }
    else if (!strcmp(cmd, "invert") && arg) { settings.invert = atoi(arg) != 0; ui_settings_changed(); }
    else if (!strcmp(cmd, "rotate") && arg) { settings.rotate = atoi(arg) != 0; ui_settings_changed(); }
    else if (!strcmp(cmd, "buzz") && arg) haptic_play(atoi(arg));
    else if (!strcmp(cmd, "key") && arg && key_named(arg)) { ui_inject_keys(key_named(arg)); out("  ok\r\n"); }
    else if (!strcmp(cmd, "tap") && arg) { char *y = strtok(NULL, " \t"); ui_inject_tap(atoi(arg), y ? atoi(y) : 0); out("  ok\r\n"); }
    else if (!strcmp(cmd, "shot")) { outf("SHOT %d %d RLE\r\n", LCD_W, LCD_H); shot_px = 0; }
#endif
    else if (!strcmp(cmd, "defaults")) {
        settings_defaults();
        uart_set_baudrate(CPU_UART, settings.uart_baud);
        cm5_settings_changed();
#ifndef OCELLUS_TEST_FW
        ui_settings_changed();
#endif
        out("  ok\r\n");
    }
    else if (!strcmp(cmd, "save")) {
        /* Writing the flash blocks interrupts for ~50 ms: not while Linux is running */
        if (cm5_power()->st == PS_OFF) { settings_save(); out("  ok\r\n"); } else out(S_CLI_SAVE_OFF);
    }
    else if (!strcmp(cmd, "bootsel")) {
        if (cm5_power()->st != PS_OFF) out(S_CLI_BOOTSEL_NO);
        else { sleep_ms(50); reset_usb_boot(0, 0); }
    }
    else out(S_CLI_UNKNOWN);
}

void cli_init(void) {
    tud_init(0);
    int irq = CPU_UART == uart0 ? UART0_IRQ : UART1_IRQ;
    irq_set_exclusive_handler(irq, uart_rx_irq);
    irq_set_enabled(irq, true);
    uart_set_irq_enables(CPU_UART, true, false);
}

void cli_task(void) {
    static char line[96];
    static int len;
    static bool greeted;
    tud_task();
#ifndef OCELLUS_TEST_FW
    feed_screen();
#endif

    if (rx_head != rx_tail) {
        if (tud_cdc_n_connected(0)) {
            while (rx_head != rx_tail && tud_cdc_n_write_available(0)) {
                uint32_t end = rx_head > rx_tail ? rx_head : RX_BUF, n = end - rx_tail;
                uint32_t room = tud_cdc_n_write_available(0);
                if (n > room) n = room;
                tud_cdc_n_write(0, &rx_buf[rx_tail], n);
                rx_tail = (rx_tail + n) % RX_BUF;
            }
            tud_cdc_n_write_flush(0);
        } else rx_tail = rx_head;              /* nobody is listening */
        /* Port open but not read: the oldest bytes go, so that the console on the screen keeps running */
        uint32_t used = (rx_head + RX_BUF - rx_tail) % RX_BUF;
        if (used > RX_BUF * 3 / 4) rx_tail = (rx_tail + used - RX_BUF / 2) % RX_BUF;
    }
    /* PC -> Linux, never blocking the loop: take only what the UART accepts */
    while (uart_is_writable(CPU_UART) && tud_cdc_n_available(0)) {
        int c = tud_cdc_n_read_char(0);
        if (c >= 0 && cm5_power()->out.io_connected) uart_get_hw(CPU_UART)->dr = (uint8_t)c;
    }

    if (!tud_cdc_n_connected(1)) { greeted = false; return; }
    if (!greeted) { greeted = true; len = 0; out("\r\nOcellus " OCELLUS_VERSION_STR " " S_CLI_BUILD S_CLI_TYPE_HELP "\r\nocellus> "); }
#ifndef OCELLUS_TEST_FW
    if (shot_px >= 0) {
        shot_task();
        if (shot_px < LCD_W * LCD_H) return;
        shot_px = -1;
        out("\r\nocellus> ");
    }
#endif
    while (tud_cdc_n_available(1)) {
        int c = tud_cdc_n_read_char(1);
        if (c == '\r' || c == '\n') {
            if (!len && c == '\n') continue;   /* CR LF */
            out("\r\n");
            line[len] = 0;
            exec(line);
            len = 0;
#ifndef OCELLUS_TEST_FW
            if (shot_px >= 0) return;          /* the prompt comes after the picture */
#endif
            out("ocellus> ");
        } else if ((c == 0x7F || c == 0x08) && len) { len--; out("\b \b"); }
        else if (c >= 0x20 && c < 0x7F && len < (int)sizeof line - 1) {
            char e[2] = { (char)c, 0 };
            line[len++] = (char)c;
            out(e);
        }
    }
}
