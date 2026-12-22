/* eventlog.h - what happened since the Pico started: last 64 events, shown on the screen and by "log". */
#pragma once
#include <stdint.h>
#define EVLOG_MAX 64
typedef struct { uint32_t s; char text[44]; } event_t;       /* s: seconds since the start */
void evlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int  evlog_count(void);
const event_t *evlog_get(int i);                              /* 0 = newest */
