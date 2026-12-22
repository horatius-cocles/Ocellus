/* cm5.h - ties the pure logic (power, extport, battery) to the pins and the bus. Core 0. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "power.h"
#include "extport.h"
#include "battery.h"
#include "monitor.h"

bool cm5_resumed(void);              /* the Pico restarted while the CM5 was running */
void cm5_init(void);
void cm5_task(void);                 /* call continuously; acts every 10 ms */

bool cm5_on(bool flash);
bool cm5_stop(void);
bool cm5_reboot(void);               /* asks the Linux service for a restart */
void cm5_force_off(void);
void cm5_ext(bool on);

const power_t   *cm5_power(void);
const extport_t *cm5_extport(void);
const charger_t *cm5_charger(void);
const battery_t *cm5_battery(void);
const monitor_t *cm5_monitor(void);
int  cm5_take_alert(void);           /* battery level to announce (20 or 10), once; 0 = none */
bool cm5_host_fresh(void);           /* the Linux service answered during the last 15 s */
void cm5_apply_baud(void);          /* speed of the Linux console, from the settings */
void cm5_settings_changed(void);
bool cm5_board_5v(void);             /* board 5 V present (read on EXT_FAULT) */
bool cm5_rail(void);                 /* CM5 3.3 V present (read on CPU_INT_N) */
int  cm5_vsys_mv(void);
int  cm5_pico_temp_dc(void);         /* tenths of a degree */
const char *cm5_why_text(power_why_t w);
