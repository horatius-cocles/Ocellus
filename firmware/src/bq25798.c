/*
 * bq25798.c - registers from the TI datasheet SLUSDV2 and the Adafruit_BQ25798 library.
 * U101 of the battery board (hardware/battery/netlist.csv); not tried on real hardware yet.
 *
 * The BQ25798 watchdog (40 s) is fed on every pass. If the Pico stops, it expires and the chip goes
 * back to its default settings (8.4 V, chosen by R101), which is a safe state. The measurement bits
 * and the charge limit are therefore checked again on every pass.
 */
#include "bq25798.h"
#include "board.h"
#include "i2c_sens.h"
#include <string.h>

#define R_VREG      0x01   /* charge voltage limit, 10 mV steps */
#define R_CTRL1     0x10   /* bit 3: WD_RST, reads 0 */
#define R_CTRL5     0x14   /* bit 5: EN_IBAT, discharge current measurement */
#define R_STATUS0   0x1B   /* status bits; bit 0: VBUS present */
#define R_FAULT0    0x20
#define R_ADC_CTRL  0x2E   /* bit 7 : ADC_EN */
#define R_IBUS      0x31
#define R_IBAT      0x33
#define R_VBUS      0x35
#define R_VBAT      0x3B
#define R_VSYS      0x3D
#define R_TDIE      0x41
#define R_PART      0x48   /* bits 5..3 = 3 */

static bool rd16(uint8_t reg, int *v) {        /* high byte first */
    uint8_t b[2];
    if (!sens_rd(ADDR_CHARGER, reg, b, 2)) return false;
    *v = (int16_t)((b[0] << 8) | b[1]);
    return true;
}

static bool set_bit(uint8_t reg, uint8_t bit, bool *was) {
    uint8_t v;
    if (!sens_rd(ADDR_CHARGER, reg, &v, 1)) return false;
    *was = v & bit;
    return *was || sens_wr1(ADDR_CHARGER, reg, v | bit);
}

static int limit_mv = CHARGE_MV_FULL;
void bq_set_limit(int percent) { limit_mv = percent <= 80 ? 8000 : percent <= 90 ? 8200 : CHARGE_MV_FULL; }

/* Lowers the charge voltage, or puts back the 8.4 V after having lowered it. A pack made of two
 * lithium cells never gets more than 8.4 V: any other value found here is left alone. */
static bool apply_limit(void) {
    int v;
    if (!rd16(R_VREG, &v)) return false;
    v = (v & 0x7FF) * 10;
    if (v == limit_mv || (v != 8000 && v != 8200 && v != CHARGE_MV_FULL)) return true;
    uint8_t b[2] = { (uint8_t)((limit_mv / 10) >> 8), (uint8_t)(limit_mv / 10) };
    return sens_wr(ADDR_CHARGER, R_VREG, b, 2);
}

bool bq_poll(charger_t *c) {
    uint8_t part, ctrl1, s[5], f[2];
    bool adc_was, ibat_was;
    int ibus, tdie;
    memset(c, 0, sizeof *c);
    if (!sens_rd(ADDR_CHARGER, R_PART, &part, 1) || ((part >> 3) & 7) != 3) return false;
    if (!sens_rd(ADDR_CHARGER, R_CTRL1, &ctrl1, 1) || !sens_wr1(ADDR_CHARGER, R_CTRL1, ctrl1 | 1u << 3)) return false;
    if (!apply_limit()) return false;
    if (!set_bit(R_CTRL5, 1u << 5, &ibat_was) || !set_bit(R_ADC_CTRL, 1u << 7, &adc_was)) return false;
    if (!sens_rd(ADDR_CHARGER, R_STATUS0, s, 5) || !sens_rd(ADDR_CHARGER, R_FAULT0, f, 2)) return false;
    if (!rd16(R_VBAT, &c->vbat_mv) || !rd16(R_IBAT, &c->ibat_ma) || !rd16(R_VBUS, &c->vbus_mv) ||
        !rd16(R_IBUS, &ibus) || !rd16(R_VSYS, &c->vsys_mv) || !rd16(R_TDIE, &tdie)) return false;
    c->ibus_ma = ibus;
    c->tdie_dc = tdie * 5;                     /* 0.5 C steps */
    c->vbus_present = s[0] & 1;                /* VBUS_PRESENT_STAT */
    c->chg_stat = s[1] >> 5;                   /* CHG_STAT */
    c->charging = c->chg_stat >= 1 && c->chg_stat <= 6;
    c->batt_present = s[2] & 1;                /* VBAT_PRESENT_STAT */
    c->fault0 = f[0]; c->fault1 = f[1];
    c->valid = adc_was;                        /* measurements have been running since the previous pass */
    return c->valid;
}
