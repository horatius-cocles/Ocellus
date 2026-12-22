/* expander.c - TCA9555, see expander.h */
#include "expander.h"
#include "board.h"
#include "i2c_sens.h"
#include "regs.h"

#define R_IN0  0x00
#define R_OUT0 0x02
#define R_POL0 0x04
#define R_CFG0 0x06

/* Port order of the front panel (hardware/front_panel/netlist.csv) */
static const uint16_t EXP_TO_REG[13] = {
    BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_OK, BTN_BACK, BTN_APPSWITCH, BTN_PTT,   /* P0.0..7 */
    BTN_ESCAPE, BTN_VIEW, BTN_EDIT, BTN_RUN, BTN_POWER_SK,                             /* P1.0..4 */
};
static bool ok;
static bool pressed_now;

bool exp_configure(void) {
    uint16_t out = pressed_now ? (1u << EXP_BIT_PWRBTN) : 0;
    uint16_t cfg = (uint16_t)~(1u << EXP_BIT_PWRBTN);
    uint8_t o[2] = { (uint8_t)out, (uint8_t)(out >> 8) }, z[2] = { 0, 0 };
    uint8_t c[2] = { (uint8_t)cfg, (uint8_t)(cfg >> 8) };
    /* The output FIRST: the chip starts with its output registers at 1, that is "pressed" */
    ok = sens_wr(ADDR_EXPANDER, R_OUT0, o, 2) && sens_wr(ADDR_EXPANDER, R_POL0, z, 2) &&
         sens_wr(ADDR_EXPANDER, R_CFG0, c, 2);
    return ok;
}
bool exp_present(void) { return ok; }

bool exp_read_buttons(uint16_t *reg_bits) {
    uint8_t v[2];
    if (!ok || !sens_rd(ADDR_EXPANDER, R_IN0, v, 2)) return false;
    uint16_t p = (uint16_t)~(v[0] | (v[1] << 8)) & EXP_BUTTON_MASK;
    uint16_t r = 0;
    for (int i = 0; i < 13; i++) if (p & (1u << i)) r |= EXP_TO_REG[i];
    *reg_bits = r;
    return true;
}

bool exp_press_cm5(bool pressed) {
    if (pressed == pressed_now) return ok;
    pressed_now = pressed;
    return exp_configure();
}
