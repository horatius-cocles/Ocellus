/* Pure logic of the firmware on a PC: console, keyboard, power history, clock, timer, event log, game, console drawing. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "board.h"
#include "term.h"
#include "kbd.h"
#include "monitor.h"
#include "clock.h"
#include "eventlog.h"
#include "snake.h"
#include "pico/stdlib.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint64_t t_us;
absolute_time_t get_absolute_time(void) { return t_us; }

static void feed(const char *s) { term_feed((const uint8_t *)s, (uint32_t)strlen(s)); }
static bool row(int y, const char *s) {
    char b[TERM_COLS + 1];
    memcpy(b, term.ch[y], TERM_COLS); b[TERM_COLS] = 0;
    for (int i = TERM_COLS - 1; i >= 0 && b[i] == ' '; i--) b[i] = 0;
    if (strcmp(b, s)) { printf("  row %d: \"%s\", expected \"%s\"\n", y, b, s); return false; }
    return true;
}

static void t_term(void) {
    term_reset();
    feed("login: pi\r\nPassword:"); CHECK(row(0, "login: pi") && row(1, "Password:") && term.cx == 9 && term.cy == 1);
    feed("\033[2J\033[H\033[1;31mred\033[0m plain"); CHECK(row(0, "red plain") && term.at[0][0] == 9 && term.at[0][4] == 7);
    feed("\r\033[K12345\033[3D\033[P"); CHECK(row(0, "1245"));
    feed("\033[2@"); CHECK(row(0, "12  45"));
    /* Full line: the cursor waits, the next character goes to the next line */
    term_reset(); for (int i = 0; i < TERM_COLS; i++) feed("x"); CHECK(term.cy == 0 && term.cx == TERM_COLS - 1);
    feed("\r\ny"); CHECK(term.cy == 1 && row(1, "y"));
    /* Scrolling, whole screen then region */
    term_reset(); for (int i = 0; i < 20; i++) { char b[16]; snprintf(b, sizeof b, "%sl%d", i ? "\r\n" : "", i); feed(b); }
    CHECK(row(0, "l4") && row(15, "l19"));
    feed("\033[2;4r\033[4;1H\n"); CHECK(row(0, "l4") && row(1, "l6") && row(2, "l7") && row(3, "") && row(4, "l8"));
    feed("\033[2;1H\033M"); CHECK(row(1, "") && row(2, "l6") && row(3, "l7"));
    feed("\033[r");
    /* UTF-8, title, unknown sequences, colors on 256 */
    term_reset(); feed("\033]0;cut short\r\nok"); CHECK(term.cy == 1 && term.cx == 2);
    term_reset(); feed("\303\251\342\224\200\342\202\254\033]0;title\007ok\033[38;5;200mz\033[48;2;1;2;3mq\033(B!");
    CHECK(term.ch[0][0] == 0xE9 && term.ch[0][1] == '-' && term.ch[0][2] == '?' && !memcmp(&term.ch[0][3], "okzq!", 5));
    feed("\033[?1h"); CHECK(term_app_keys()); feed("\033[?1l"); CHECK(!term_app_keys());
    feed("\033[?25l"); CHECK(!term.cursor_on);
    /* Random bytes: never outside the screen (the address sanitizer watches) */
    srand(1); term_reset();
    for (int i = 0; i < 300000; i++) {
        static const char S[] = "\033[;?0123456789ABCDEFGHJKLMPSTXrsudmhl@\n\r\t\b";
        uint8_t c = rand() % 3 ? (uint8_t)S[rand() % (int)(sizeof S - 1)] : (uint8_t)rand();
        term_feed(&c, 1);
        if (term.cx >= TERM_COLS || term.cy >= TERM_ROWS) { CHECK(!"cursor outside"); break; }
    }
    term_reset();
}

static void t_kbd(void) {
    int cover = 0;
    for (int k = 0; k < KBD_KEYS; k++) {
        int x, y, w, h;
        kbd_rect(k, &x, &y, &w, &h); cover += w * h;
        CHECK(x >= 0 && x + w <= 480 && y + h <= 284 && kbd_hit(x, y) == k && kbd_hit(x + w - 1, y + h - 1) == k);
        for (int p = KBD_LOWER; p <= KBD_SYMBOLS; p++) CHECK(kbd_code(p, k) != 0);
    }
    CHECK(cover == 480 * 128);
    bool have[128] = { false };                             /* every printable character can be typed */
    for (int p = KBD_LOWER; p <= KBD_SYMBOLS; p++) for (int k = 0; k < KBD_KEYS; k++) have[kbd_code(p, k) & 127] = true;
    for (int c = 32; c < 127; c++) if (!have[c]) { printf("  missing: %c\n", c); CHECK(!"character"); }
    CHECK(kbd_move(0, -1, 0) == 9 && kbd_move(9, 1, 0) == 0 && kbd_move(0, 0, 1) == 10 && kbd_move(4, 0, -1) == 34 && kbd_move(37, 1, 0) == 30);
}

static void t_monitor(void) {
    static monitor_t m;
    charger_t c = { .valid = true, .batt_present = true, .vbat_mv = 7400, .ibat_ma = -1000 };
    int said = 0;
    mon_init(&m); CHECK(m.minutes == -1);
    for (int i = 0; i < 3600; i++) said += mon_second(&m, &c, 50, 100);
    CHECK(said == 0 && m.out_mwh == 7400 && m.in_mwh == 0 && m.h.n == MON_POINTS && m.h.mw[MON_POINTS - 1] == 7400);
    CHECK(m.minutes == BATT_MAH / 2 * 60 / 1000);
    CHECK(mon_second(&m, &c, 20, 100) == 20 && mon_second(&m, &c, 19, 100) == 0 && mon_second(&m, &c, 10, 100) == 10 && mon_second(&m, &c, 9, 100) == 0);
    c.vbus_present = true; c.ibat_ma = 1000; mon_second(&m, &c, 9, 80);
    CHECK(m.minutes == (80 - 9) * BATT_MAH / 100 * 60 / 1000);
    mon_second(&m, &c, 80, 80); CHECK(m.minutes == -1);
    mon_second(&m, &c, 30, 80); c.vbus_present = false; c.ibat_ma = -500; CHECK(mon_second(&m, &c, 20, 80) == 20);   /* announced again after a charge */
    c.valid = false; CHECK(mon_second(&m, &c, 20, 80) == 0 && m.minutes == -1);
}

static void t_clock(void) {
    int y, mo, d, w;
    clock_civil(1798761600u, &y, &mo, &d, &w); CHECK(y == 2027 && mo == 1 && d == 1 && w == 5);
    clock_civil(951782400u, &y, &mo, &d, &w); CHECK(y == 2000 && mo == 2 && d == 29 && w == 2);
    CHECK(!clock_known()); clock_set(0xFFFFFF00u, 1000); CHECK(clock_known());
    CHECK(clock_epoch(0xFFFFFF00u + 5000) == 1005 && clock_epoch(0xFFFFFF00u + 5999) == 1005 && clock_epoch(0xFFFFFF00u + 6000) == 1006);
    watch_toggle(1000); CHECK(watch_running() && watch_ms(2500) == 1500); watch_toggle(3000); CHECK(watch_ms(9000) == 2000);
    watch_toggle(10000); CHECK(watch_ms(10500) == 2500); watch_reset(); CHECK(!watch_running() && watch_ms(1) == 0);
    CHECK(timer_left(0) == 300); timer_add(-1000); CHECK(timer_left(0) == 0); timer_toggle(0); CHECK(!timer_running());
    timer_add(10); timer_toggle(100); CHECK(timer_running() && timer_left(100) == 10 && timer_left(9200) == 1 && !timer_expired(10099));
    timer_toggle(5100); CHECK(timer_left(99999) == 5); timer_toggle(20000);
    CHECK(timer_expired(25000) && !timer_expired(25001) && !timer_running() && timer_left(0) > 0);
}

static void t_log(void) {
    CHECK(evlog_count() == 0);
    for (int i = 0; i < 70; i++) { t_us = (uint64_t)i * 1000000; evlog("event %d, a rather long text that has to be cut somewhere", i); }
    CHECK(evlog_count() == EVLOG_MAX && evlog_get(0)->s == 69 && !strncmp(evlog_get(63)->text, "event 6,", 8));
}

static void t_snake(void) {
    static snake_t s;
    snake_new(&s, 42); int x = s.x[0];
    snake_step(&s); CHECK(s.x[0] == x);                      /* waits for the first move */
    snake_turn(&s, DIR_LEFT); snake_step(&s); CHECK(s.x[0] == x + 1 && !s.over);   /* no U-turn */
    s.food_x = (uint8_t)(x + 2); s.food_y = s.y[0]; snake_step(&s); CHECK(s.score == 1 && s.len == 5);
    for (int i = 0; i < 40; i++) snake_step(&s);
    CHECK(s.over);
    /* Every cell in a loop: fills the grid and ends there, without a free cell for the food */
    snake_new(&s, 7);
    for (int i = 0; i < 400000 && !s.over; i++) {
        int hx = s.x[0], hy = s.y[0];
        snake_dir_t d;                                       /* cycle: first row to the left, the other rows in zigzag */
        if (hy == 0) d = hx == 0 ? DIR_DOWN : DIR_LEFT;
        else if (hx & 1) d = hy == 1 && hx < SNAKE_W - 1 ? DIR_RIGHT : DIR_UP;
        else d = hy == SNAKE_H - 1 ? DIR_RIGHT : DIR_DOWN;
        snake_turn(&s, d); snake_step(&s);
    }
    CHECK(s.over && s.len == SNAKE_W * SNAKE_H);
}

int main(void) {
    t_term(); t_kbd(); t_monitor(); t_clock(); t_log(); t_snake();
    printf("test_logic: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
