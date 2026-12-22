/* expander.h - 13 buttons and the press on the CM5 power button. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
/* (Re)configures the expander; call every second, so that it survives being unplugged */
bool exp_configure(void);
bool exp_present(void);
bool exp_read_buttons(uint16_t *reg_bits);   /* BTN_xxx bits of regs.h */
bool exp_press_cm5(bool pressed);
