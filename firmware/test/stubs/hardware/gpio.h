#pragma once
#include <stdbool.h>
#define GPIO_OUT 1
#define GPIO_IN 0
#define GPIO_FUNC_I2C 3
void gpio_init(unsigned); void gpio_set_dir(unsigned, bool); void gpio_put(unsigned, bool);
bool gpio_get(unsigned);
void gpio_disable_pulls(unsigned); void gpio_set_function(unsigned, int);
void gpio_pull_up(unsigned); void gpio_set_input_enabled(unsigned, bool);
