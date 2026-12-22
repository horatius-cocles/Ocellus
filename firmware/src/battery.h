/* battery.h - charge level, thresholds and protection decisions. Pure logic (test/test_power.c). */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool valid;            /* charger present and read correctly */
    bool batt_present;
    bool vbus_present;
    bool charging;
    int vbat_mv, ibat_ma;  /* ibat: + = charging, - = discharging */
    int vbus_mv, ibus_ma, vsys_mv, tdie_dc;   /* tdie in tenths of a degree */
    uint8_t chg_stat;      /* BQ25798 CHG_STAT, 0 to 7 */
    uint8_t fault0, fault1;
} charger_t;

typedef enum { BATT_DO_NOTHING = 0, BATT_DO_STOP, BATT_DO_CUT } batt_action_t;

typedef struct {
    int pct;               /* 0..100, -1 = unknown */
    bool low, empty;       /* empty: refuses to start the CM5 */
    int n_low, n_crit;
} battery_t;

int batt_cell_pct(int cell_mv);
/* Once per second */
batt_action_t batt_update(battery_t *b, const charger_t *c, bool cm5_on);
