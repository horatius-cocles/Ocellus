#pragma once
void cli_init(void);
void cli_task(void);
void console_send(const char *s, int n);     /* to the Linux console, from the screen; full firmware only */
