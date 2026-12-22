/* eventlog.c - see eventlog.h. Core 0 only. */
#include "eventlog.h"
#include <stdarg.h>
#include <stdio.h>
#include "pico/stdlib.h"
static event_t ev[EVLOG_MAX];
static unsigned total;
void evlog(const char *fmt, ...) {
    event_t *e = &ev[total++ % EVLOG_MAX];
    e->s = to_ms_since_boot(get_absolute_time()) / 1000;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->text, sizeof e->text, fmt, ap);
    va_end(ap);
}
int evlog_count(void) { return total < EVLOG_MAX ? (int)total : EVLOG_MAX; }
const event_t *evlog_get(int i) { return &ev[(total - 1 - (unsigned)i) % EVLOG_MAX]; }
