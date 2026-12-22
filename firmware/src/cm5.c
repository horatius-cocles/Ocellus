/* cm5.c - see cm5.h */
#include "cm5.h"
#include "board.h"
#include "regs.h"
#include "i2c_sens.h"
#include "expander.h"
#include "bq25798.h"
#include "settings.h"
#include "version.h"
#include "clock.h"
#include "eventlog.h"
#include "ui_text.h"
#ifndef OCELLUS_TEST_FW
#include "cpu_link.h"
#endif

#include "pico/stdlib.h"
#include "pico/runtime_init.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "hardware/adc.h"
#include "hardware/resets.h"
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"

static power_t pw;
static extport_t ext;
static charger_t chg;
static battery_t batt;
static monitor_t mon;
static int alert;
static bool host_seen, vbus_prev;
static uint32_t t_beat, t_reboot;
static bool board_5v, rail, io_on, resumed, resumed_driver;
static bool pulse_int;
static int vsys_mv, temp_dc;
static uint32_t t_tick, t_second;

static uint32_t ms(void) { return to_ms_since_boot(get_absolute_time()); }

/* ---------------- 5 V held across a Pico restart ----------------
 * The scratch registers survive the watchdog. When the Pico resets, R3 turns Q2 off, then R1
 * (220 k) discharges the gate of Q1 (C7 + C10 = 122 nF): Q1 holds for another 10 to 20 ms
 * depending on its threshold. So the pin is taken back here, even before the clocks are set up. TO BE MEASURED. */
#define HOLD_MAGIC 0x51610001u

static void hold_early(void) {
    if (watchdog_hw->scratch[0] != HOLD_MAGIC || watchdog_hw->scratch[1] != ~HOLD_MAGIC) return;
    unreset_block_mask_wait_blocking(RESETS_RESET_IO_BANK0_BITS | RESETS_RESET_PADS_BANK0_BITS);
    gpio_init(PIN_PWR_EN);
    gpio_put(PIN_PWR_EN, 1);
    gpio_set_dir(PIN_PWR_EN, GPIO_OUT);
    resumed = true;
    resumed_driver = watchdog_hw->scratch[2] == HOLD_MAGIC;
}
PICO_RUNTIME_INIT_FUNC_RUNTIME(hold_early, "00350");

static void hold_save(bool on) {
    watchdog_hw->scratch[0] = on ? HOLD_MAGIC : 0;
    watchdog_hw->scratch[1] = on ? ~HOLD_MAGIC : 0;
    if (!on) watchdog_hw->scratch[2] = 0;
}
bool cm5_resumed(void) { return resumed; }

/* ---------------- Readings ---------------- */
/* Same precaution as regs_sample_cm5_rail (erratum E9) */
static bool sample_fault_high(void) {
    gpio_set_input_enabled(PIN_EXT_FAULT_N, true);
    busy_wait_us_32(1);
    bool h = gpio_get(PIN_EXT_FAULT_N);
    gpio_set_input_enabled(PIN_EXT_FAULT_N, false);
    return h;
}

static void read_adc(void) {
    uint32_t v = 0, t = 0;
    adc_select_input(VSYS_ADC_INPUT);
    for (int i = 0; i < 16; i++) v += adc_read();
    adc_select_input(ADC_TEMPERATURE_CHANNEL_NUM);
    for (int i = 0; i < 16; i++) t += adc_read();
    vsys_mv = (int)(v * 3 * 3300 / (16 * 4096));
    float volt = (float)t * 3.3f / (16 * 4096);
    temp_dc = (int)((27.0f - (volt - 0.706f) / 0.001721f) * 10.0f);
}

static host_hint_t host_hint(void) {
    switch (regs_get(REG_CPUSTATE)) {
    case CPU_UNKNOWN: case CPU_BOOTLOADER: return HOST_SILENT;
    case CPU_REBOOT_REQ: return HOST_RUNNING;
    case CPU_POWEROFF_REQ: case CPU_SHUTTING_DOWN: return HOST_GOING_DOWN;
    case CPU_POWERED_OFF: return HOST_POWERED_OFF;
    case CPU_RESTARTING: return HOST_RESTARTING;
    default: return HOST_RUNNING;
    }
}

/* ---------------- Outputs ---------------- */
static void io_connect(bool on) {
    if (on == io_on) return;
    io_on = on;
    if (on) {
        gpio_disable_pulls(PIN_CPU_UART_RX);
        gpio_set_input_enabled(PIN_CPU_UART_RX, true);
        gpio_set_function(PIN_CPU_UART_TX, GPIO_FUNC_UART);
        gpio_set_function(PIN_CPU_UART_RX, GPIO_FUNC_UART);
    } else {
        /* never drive a high level into a CM5 that is off */
        gpio_init(PIN_CPU_UART_TX);
        gpio_init(PIN_CPU_UART_RX);
        gpio_pull_down(PIN_CPU_UART_RX);
        gpio_set_input_enabled(PIN_CPU_UART_RX, false);
    }
#ifndef OCELLUS_TEST_FW
    cpu_link_enable(on);
#endif
    regs_bus_connect(on);
    regs_int_enable(on);
}

static void apply(void) {
    gpio_put(PIN_RPIBOOT, pw.out.rpiboot);
    if (pw.out.pwr_en != gpio_get_out_level(PIN_PWR_EN)) {
        hold_save(pw.out.pwr_en);
        gpio_put(PIN_PWR_EN, pw.out.pwr_en);
    }
    io_connect(pw.out.io_connected);

    /* Pressing the CM5 button: through the front panel; otherwise, if Linux does not have our driver,
     * through INT# (gpio-shutdown overlay on GPIO4), the only way when the main board is tested alone. */
    exp_press_cm5(pw.out.press);
    bool pulse = pw.out.press && !exp_present() && host_hint() == HOST_SILENT;
    if (pulse != pulse_int) { pulse_int = pulse; regs_int_force(pulse); }

    gpio_put(PIN_EXT_PWR_EN, ext.on);
}

static void publish(void) {
    uint16_t f = 0;
    if (chg.valid && chg.batt_present) f |= BATT_FLAG_PRESENT;
    if (batt.low) f |= BATT_FLAG_LOW;
    if (batt.n_crit) f |= BATT_FLAG_CRITICAL;
    if (chg.valid && chg.vbus_present) f |= BATT_FLAG_EXT_POWER;
    if (chg.valid && chg.charging) f |= BATT_FLAG_CHARGING;
    regs_set(REG_PP_BATT_FLAGS, f);
    regs_set(REG_PP_BATT_MV, (uint16_t)chg.vbat_mv);
    regs_set(REG_PP_BATT_MA, (uint16_t)(int16_t)-chg.ibat_ma);
    regs_set(REG_PP_BATT_PCT, batt.pct < 0 ? 0xFFFF : (uint16_t)batt.pct);
    regs_set(REG_PP_VBUS_MV, (uint16_t)chg.vbus_mv);
    regs_set(REG_PP_CHARGE_STATE, chg.chg_stat);
    regs_set(REG_PP_VSYS_MV, (uint16_t)vsys_mv);
    regs_set(REG_PP_UPTIME_S, (uint16_t)(ms() / 1000));
}

/* ---------------- API ---------------- */
static power_in_t inputs(void) {
    return (power_in_t){ .board_5v = board_5v, .rail = rail, .host = host_hint(), .batt_empty = batt.empty };
}

bool cm5_on(bool flash) {
    if (pw.st != PS_OFF) return false;
    regs_host_reset();
    regs_set(REG_SWBUTTONS, 0);
    regs_set(REG_BUTTONS, 0);
    power_in_t in = inputs();
    bool ok = power_on(&pw, ms(), &in, flash);
    if (ok) evlog("%s", flash ? S_EV_FLASH : S_EV_ON); else evlog(S_EV_REFUSED, cm5_why_text(pw.why));
    apply();
    return ok;
}

/* Three paths at once: CM5 button (logind), register read by ocellusd, KEY_POWER */
bool cm5_stop(void) {
    if (!power_stop(&pw, ms())) return false;
    evlog("%s", S_EV_STOP);
    if (pw.st == PS_STOPPING) {
        regs_set(REG_PP_SHUTDOWN_REQ, 1);
        regs_set(REG_SWBUTTONS, SWBTN_POWER);
        regs_raise(REG_INT_INPUT, INT_INPUT_SWBUTTONS);
    }
    apply();
    return true;
}
bool cm5_reboot(void) {
    if (pw.st != PS_ON || pw.flash || !cm5_host_fresh()) return false;
    evlog("%s", S_EV_REBOOT);
    regs_set(REG_PP_SHUTDOWN_REQ, 2);
    t_reboot = ms();
    return true;
}
void cm5_force_off(void) { power_force_off(&pw, ms(), POWER_WHY_FORCED); apply(); }
void cm5_ext(bool on) { ext_request(&ext, ms(), on, pw.st == PS_ON && rail); apply(); }

const power_t *cm5_power(void) { return &pw; }
const extport_t *cm5_extport(void) { return &ext; }
const charger_t *cm5_charger(void) { return &chg; }
const battery_t *cm5_battery(void) { return &batt; }
const monitor_t *cm5_monitor(void) { return &mon; }
int cm5_take_alert(void) { int a = alert; alert = 0; return a; }
bool cm5_host_fresh(void) { return host_seen && ms() - t_beat < 15000; }
void cm5_apply_baud(void) { uart_set_baudrate(CPU_UART, settings.uart_baud); }
void cm5_settings_changed(void) { bq_set_limit(settings.charge_limit); regs_set(REG_PP_CHARGE_LIMIT, settings.charge_limit); }
bool cm5_board_5v(void) { return board_5v; }
bool cm5_rail(void) { return rail; }
int cm5_vsys_mv(void) { return vsys_mv; }
int cm5_pico_temp_dc(void) { return temp_dc; }

const char *cm5_why_text(power_why_t w) {
    switch (w) {
    case POWER_WHY_HALTED:       return S_WHY_HALTED;
    case POWER_WHY_FORCED:       return S_WHY_FORCED;
    case POWER_WHY_NO_RAIL:      return S_WHY_NO_RAIL;
    case POWER_WHY_NO_BOARD:     return S_WHY_NO_BOARD;
    case POWER_WHY_LOW_BATT:     return S_WHY_LOW_BATT;
    case POWER_WHY_STOP_TIMEOUT: return S_WHY_STOP_TIMEOUT;
    case POWER_WHY_TOO_SOON:     return S_WHY_TOO_SOON;
    default:                     return "";
    }
}

void cm5_init(void) {
    if (!resumed) {
        gpio_init(PIN_PWR_EN);
        gpio_put(PIN_PWR_EN, 0);
        gpio_set_dir(PIN_PWR_EN, GPIO_OUT);
    }
    gpio_init(PIN_RPIBOOT);    gpio_put(PIN_RPIBOOT, 0);    gpio_set_dir(PIN_RPIBOOT, GPIO_OUT);
    gpio_init(PIN_EXT_PWR_EN); gpio_put(PIN_EXT_PWR_EN, 0); gpio_set_dir(PIN_EXT_PWR_EN, GPIO_OUT);
    gpio_init(PIN_EXT_FAULT_N);
    gpio_disable_pulls(PIN_EXT_FAULT_N);
    gpio_set_input_enabled(PIN_EXT_FAULT_N, false);

    uart_init(CPU_UART, settings.uart_baud);
    io_on = true;
    io_connect(false);

    adc_init();
    adc_gpio_init(PIN_VSYS_ADC);
    adc_set_temp_sensor_enabled(true);
    read_adc();

    regs_set(REG_PP_FW_VERSION, (OCELLUS_VERSION_MAJOR << 8) | OCELLUS_VERSION_MINOR);
    regs_set(REG_FWUPD_VERSION, (OCELLUS_VERSION_MAJOR << 8) | OCELLUS_VERSION_MINOR);
    board_5v = sample_fault_high();
    rail = regs_sample_cm5_rail();
    batt.pct = -1;
    mon_init(&mon);
    cm5_settings_changed();
    evlog(resumed ? S_EV_RESUMED : S_EV_BOOT, OCELLUS_VERSION_STR);
    power_init(&pw, ms(), resumed);
    if (resumed_driver) regs_resume();
    hold_save(pw.out.pwr_en);
}

void cm5_task(void) {
    uint32_t now = ms();
    if (now - t_tick < 10) return;
    t_tick = now;

    /* No sampling during the press: releasing the line for a moment would restart the Linux debounce
     * (100 ms in gpio-shutdown), which would then never see the press. */
    if (!pulse_int) rail = regs_sample_cm5_rail();
    bool high = sample_fault_high();
    /* With the port on, a low line is a port fault, not an unpowered board */
    if (high || !ext.on) board_5v = high;
    sens_set_powered(board_5v);

    if (regs_events.ext_written) {
        regs_events.ext_written = false;
        ext_request(&ext, now, regs_events.ext_request, pw.st == PS_ON && rail);
    }
    if (regs_events.time_written) {
        regs_events.time_written = false;
        clock_set(now, (uint32_t)regs_get(REG_PP_TIME_HI) << 16 | regs_get(REG_PP_TIME_LO));
    }
    if (regs_events.beat_written) { regs_events.beat_written = false; host_seen = true; t_beat = now; }
    if (regs_events.limit_written) {
        regs_events.limit_written = false;
        settings.charge_limit = (uint8_t)regs_get(REG_PP_CHARGE_LIMIT);
        settings_sanitize();
        cm5_settings_changed();
    }
    if (pw.out.pwr_en && regs_driver()) watchdog_hw->scratch[2] = HOLD_MAGIC;
    bool ext_fault = ext.fault;
    power_state_t before = pw.st;
    power_in_t in = inputs();
    power_tick(&pw, now, &in);
    ext_tick(&ext, now, (pw.st == PS_ON || pw.st == PS_STOPPING) && rail, !high);

    if (before == PS_STOPPING && pw.st != PS_STOPPING) {
        regs_set(REG_PP_SHUTDOWN_REQ, 0);
        regs_set(REG_SWBUTTONS, 0);
    }
    if (pw.st == PS_STOPPING && now - pw.t_state >= 200 && regs_get(REG_SWBUTTONS)) {
        regs_set(REG_SWBUTTONS, 0);                /* end of the KEY_POWER press */
        regs_raise(REG_INT_INPUT, INT_INPUT_SWBUTTONS);
    }
    if (pw.st == PS_STOPPING && host_hint() == HOST_GOING_DOWN) regs_set(REG_PP_SHUTDOWN_REQ, 0);
    /* a restart request that nobody took does not stay armed */
    if (regs_get(REG_PP_SHUTDOWN_REQ) == 2 && (now - t_reboot >= 15000 || host_hint() >= HOST_GOING_DOWN)) regs_set(REG_PP_SHUTDOWN_REQ, 0);
    if (before != PS_OFF && pw.st == PS_OFF) { regs_host_reset(); host_seen = false; evlog(S_EV_OFF, cm5_why_text(pw.why)); }
    if (before == PS_STOPPING && pw.st == PS_ON) evlog("%s", cm5_why_text(pw.why));
    if (ext.fault && !ext_fault) evlog("%s", S_EV_EXT_FAULT);
    apply();
    regs_set(REG_PP_EXT_PORT, (ext.on ? EXT_PORT_ON : 0) | (ext.fault ? EXT_PORT_FAULT : 0));

    if (now - t_second >= 1000) {
        t_second = now;
        read_adc();
        exp_configure();
        bq_poll(&chg);
        if (chg.valid && chg.vbus_present != vbus_prev) {
            vbus_prev = chg.vbus_present;
            if (vbus_prev) evlog(S_EV_PLUG, chg.vbus_mv / 1000, chg.vbus_mv % 1000 / 100); else evlog("%s", S_EV_UNPLUG);
            if (vbus_prev && settings.auto_plug && pw.st == PS_OFF && now > 5000) cm5_on(false);
        }
        switch (batt_update(&batt, &chg, pw.st != PS_OFF)) {
        case BATT_DO_STOP: cm5_stop(); break;
        case BATT_DO_CUT:  power_force_off(&pw, now, POWER_WHY_LOW_BATT); apply(); break;
        default: break;
        }
        int a = mon_second(&mon, &chg, batt.pct, settings.charge_limit);
        if (a) { alert = a; evlog(S_EV_BATT, a); }
        publish();
    }
}
