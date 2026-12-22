/*
 * monitor.h - power history: graph, energy, remaining time, low-battery warnings. Pure logic,
 * called once per second (test/test_logic.c).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "battery.h"
#define MON_POINTS   180          /* one point every 5 s: 15 minutes */
#define MON_PERIOD_S 5
typedef struct {
    int16_t mw[MON_POINTS];       /* power taken from the cells, negative while charging */
    int16_t mv[MON_POINTS];       /* pack voltage */
    uint16_t n;                   /* valid points, the newest is last */
} mon_history_t;
typedef struct {
    mon_history_t h;
    int32_t avg_ma16;             /* slow average of the battery current x 16: + = charging */
    int32_t out_mwh, in_mwh;      /* energy since the Pico started */
    int64_t out_mws, in_mws;
    int minutes;                  /* to empty or to full, -1 = unknown */
    uint8_t warned;               /* lowest level already announced: 100, 20 or 10 */
    int sum_mw, sum_mv, sum_n;
    bool have_avg;
} monitor_t;
void mon_init(monitor_t *m);
/* Returns the level to announce (20 or 10), 0 when there is nothing to say. full_pct: charge limit. */
int mon_second(monitor_t *m, const charger_t *c, int pct, int full_pct);
