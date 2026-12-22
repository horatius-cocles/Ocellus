/* i2c_sens.h - I2C1 bus: expander, touch, charger. Core 0 only. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
void sens_init(void);
/* Its pull-ups and chips run from the board 5 V: without it, every transfer fails at once */
void sens_set_powered(bool on);
bool sens_powered(void);
bool sens_rd(uint8_t addr, uint8_t reg, uint8_t *d, int n);
bool sens_wr(uint8_t addr, uint8_t reg, const uint8_t *d, int n);
bool sens_wr1(uint8_t addr, uint8_t reg, uint8_t v);
int  sens_scan(uint8_t *found, int max);
