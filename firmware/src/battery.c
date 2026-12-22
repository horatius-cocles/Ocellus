/* battery.c - see battery.h */
#include "battery.h"
#include "board.h"

int batt_cell_pct(int cell_mv) {
    static const int16_t mv[] = { 3100, 3500, 3650, 3750, 3850, 4000, 4150 };
    static const int8_t  pc[] = {    0,    5,   20,   40,   60,   80,  100 };
    if (cell_mv <= mv[0]) return 0;
    for (int i = 1; i < 7; i++)
        if (cell_mv <= mv[i])
            return pc[i - 1] + (pc[i] - pc[i - 1]) * (cell_mv - mv[i - 1]) / (mv[i] - mv[i - 1]);
    return 100;
}

batt_action_t batt_update(battery_t *b, const charger_t *c, bool cm5_on) {
    if (!c->valid || !c->batt_present) {
        /* No battery board, or running from USB-C alone: no protection to apply */
        b->pct = -1; b->low = b->empty = false; b->n_low = b->n_crit = 0;
        return BATT_DO_NOTHING;
    }
    b->pct = batt_cell_pct(c->vbat_mv / BATT_CELLS);
    bool on_batt = !c->vbus_present;
    b->low = on_batt && c->vbat_mv < BATT_MV_LOW;
    b->empty = on_batt && c->vbat_mv < BATT_MV_SHUTDOWN;
    if (!cm5_on || !on_batt) { b->n_low = b->n_crit = 0; return BATT_DO_NOTHING; }
    /* A current surge drops the voltage for a moment: consecutive readings are required */
    b->n_low  = c->vbat_mv < BATT_MV_SHUTDOWN ? b->n_low + 1 : 0;
    b->n_crit = c->vbat_mv < BATT_MV_CRITICAL ? b->n_crit + 1 : 0;
    if (b->n_crit >= BATT_CRIT_SAMPLES) return BATT_DO_CUT;
    if (b->n_low == BATT_LOW_SAMPLES) return BATT_DO_STOP;
    return BATT_DO_NOTHING;
}
