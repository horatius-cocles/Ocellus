/* extport.h - expansion port J10: on, off, fault. Pure logic (test/test_power.c). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define EXT_BLANK_MS  60   /* module capacitors charging: the TPS2553 limits, not a real fault */
#define EXT_FAULT_MS  20
typedef struct { bool on, fault; uint32_t t_on, t_low; bool low; } extport_t;
void ext_request(extport_t *e, uint32_t now, bool on, bool cm5_up);
void ext_tick(extport_t *e, uint32_t now, bool cm5_up, bool fault_line_low);
