/*
 * clock.h - time of day, stopwatch and timer. The board has no battery-backed clock on the Pico side:
 * Linux (register 0x8060) or the command line gives the local time, then the Pico counts on.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
void     clock_set(uint32_t now_ms, uint32_t local_epoch);     /* seconds since 1970, local time */
bool     clock_known(void);
uint32_t clock_epoch(uint32_t now_ms);
void     clock_civil(uint32_t epoch, int *y, int *mo, int *d, int *wday);   /* wday 0 = Sunday */
/* Stopwatch */
void     watch_toggle(uint32_t now_ms);
void     watch_reset(void);
bool     watch_running(void);
uint32_t watch_ms(uint32_t now_ms);
/* Timer */
void     timer_add(int seconds);                               /* only while stopped */
void     timer_toggle(uint32_t now_ms);
void     timer_reset(void);
bool     timer_running(void);
uint32_t timer_left(uint32_t now_ms);                          /* seconds, rounded up */
bool     timer_expired(uint32_t now_ms);                       /* true once */
