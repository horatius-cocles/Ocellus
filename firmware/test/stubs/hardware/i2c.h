#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct i2c_inst i2c_inst_t;
extern i2c_inst_t *i2c0, *i2c1;
void i2c_write_byte_raw(i2c_inst_t *i2c, uint8_t v);
unsigned i2c_init(i2c_inst_t *i2c, unsigned baud);
