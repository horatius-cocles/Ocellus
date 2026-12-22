/* bq25798.h - charger on the battery board, 0x6B. */
#pragma once
#include "battery.h"
/* Full read, once per second. The charge current and the cell count stay those set by the resistors
 * of the battery board; only the measurements and the charge limit are written. */
bool bq_poll(charger_t *c);
/* Battery care: 80 % = 8.00 V, 90 % = 8.20 V, 100 % = 8.40 V. Applied by the next bq_poll. */
void bq_set_limit(int percent);
