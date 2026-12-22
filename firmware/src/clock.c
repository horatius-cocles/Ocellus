/* clock.c - see clock.h. Pure logic (test/test_logic.c). */
#include "clock.h"

static uint32_t base_epoch, base_ms;
static bool known;
/* The millisecond counter wraps after 49 days: the base moves along */
uint32_t clock_epoch(uint32_t now) {
    uint32_t s = (now - base_ms) / 1000;
    base_epoch += s; base_ms += s * 1000;
    return base_epoch;
}
void clock_set(uint32_t now, uint32_t e) { base_epoch = e; base_ms = now; known = true; }
bool clock_known(void) { return known; }

void clock_civil(uint32_t epoch, int *y, int *mo, int *d, int *wday) {
    uint32_t days = epoch / 86400;
    *wday = (int)((days + 4) % 7);
    uint32_t z = days + 719468, era = z / 146097, doe = z - era * 146097;      /* Howard Hinnant's algorithm */
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *mo = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yoe + era * 400) + (*mo <= 2);
}

static bool w_on; static uint32_t w_t0, w_acc;
void watch_toggle(uint32_t now) { if (w_on) w_acc += now - w_t0; else w_t0 = now; w_on = !w_on; }
void watch_reset(void) { w_on = false; w_acc = 0; }
bool watch_running(void) { return w_on; }
uint32_t watch_ms(uint32_t now) { return w_acc + (w_on ? now - w_t0 : 0); }

static bool t_on; static uint32_t t_left_ms = 5 * 60000, t_t0, t_set_ms = 5 * 60000;
void timer_add(int s) {
    if (t_on) return;
    int64_t v = (int64_t)t_left_ms + s * 1000;
    t_left_ms = t_set_ms = (uint32_t)(v < 0 ? 0 : v > 99 * 3600000LL ? 99 * 3600000LL : v);
}
void timer_toggle(uint32_t now) {
    if (t_on) { uint32_t e = now - t_t0; t_left_ms = e < t_left_ms ? t_left_ms - e : 0; t_on = false; }
    else if (t_left_ms) { t_t0 = now; t_on = true; }
}
void timer_reset(void) { t_on = false; t_left_ms = t_set_ms; }
bool timer_running(void) { return t_on; }
uint32_t timer_left(uint32_t now) {
    uint32_t e = t_on ? now - t_t0 : 0;
    return e < t_left_ms ? (t_left_ms - e + 999) / 1000 : 0;
}
bool timer_expired(uint32_t now) {
    if (!t_on || now - t_t0 < t_left_ms) return false;
    timer_reset();
    return true;
}
