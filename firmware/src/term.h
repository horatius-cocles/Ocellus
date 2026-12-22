/*
 * term.h - small terminal for the Linux serial console: 60 columns x 16 rows, 16 colors.
 * Understands the usual ANSI / VT100 sequences (cursor, erase, insert, delete, scroll region,
 * colors). Pure logic, tested on a PC (test/test_logic.c).
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define TERM_COLS 60
#define TERM_ROWS 16
typedef struct {
    uint8_t ch[TERM_ROWS][TERM_COLS];     /* Latin-1 */
    uint8_t at[TERM_ROWS][TERM_COLS];     /* low 4 bits: text color, high 4 bits: background */
    uint8_t cx, cy;
    uint8_t cursor_on;
} term_screen_t;
extern term_screen_t term;
void term_reset(void);
void term_feed(const uint8_t *s, uint32_t n);
bool term_app_keys(void);                 /* arrows are sent as ESC O x instead of ESC [ x */
