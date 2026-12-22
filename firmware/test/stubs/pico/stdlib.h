#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef unsigned int uint;
typedef uint64_t absolute_time_t;
absolute_time_t get_absolute_time(void);
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000); }
static inline void busy_wait_us_32(uint32_t us) { (void)us; }
static inline void sleep_us(uint64_t us) { (void)us; }
#include "hardware/gpio.h"
