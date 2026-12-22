/* PC tests of power.c, extport.c and battery.c: a fake CM5 in simulated time (10 ms steps). */
#include <stdio.h>
#include <string.h>
#include "power.h"
#include "extport.h"
#include "battery.h"
#include "board.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d (%s): %s\n", __LINE__, name, #c); } } while (0)
static const char *name;

/* ---- Fake CM5 ---- */
static power_t p;
static power_in_t in;
static uint32_t now;
static bool halted, linux_up;                 /* halted: PMIC in standby, 5 V present */
static uint32_t t_5v, boot_ms, stop_ms, t_stop;
static bool stopping, ignores_button, no_rail, drivers;
static int presses, unsafe_io, press_while_off;
static bool was_press;
static uint32_t press_len, max_press;
static int low_steps;

static void cm5_step(void) {
    static bool prev;
    if (p.out.pwr_en && !prev) { t_5v = now; halted = stopping = linux_up = false; }
    prev = p.out.pwr_en;
    bool powered = p.out.pwr_en && in.board_5v;
    in.rail = powered && !halted && !no_rail && now - t_5v >= 60;
    if (!powered) linux_up = stopping = false;
    if (in.rail && !p.flash && now - t_5v >= boot_ms) linux_up = true;
    if (p.out.press && !was_press) {
        presses++;
        if (!in.rail) { press_while_off++; halted = false; }          /* would turn the CM5 back on */
        else if (linux_up && !ignores_button) { stopping = true; t_stop = now; }
    }
    press_len = p.out.press ? press_len + 10 : 0;
    if (press_len > max_press) max_press = press_len;
    was_press = p.out.press;
    if (stopping && now - t_stop >= stop_ms) { halted = true; stopping = linux_up = false; }
    in.host = !drivers || !linux_up ? HOST_SILENT : stopping ? HOST_GOING_DOWN : HOST_RUNNING;
    /* when the 3.3 V drops, the I/Os must be isolated on the next pass (10 ms) */
    low_steps = p.out.io_connected && !in.rail ? low_steps + 1 : 0;
    if (low_steps > 1) unsafe_io++;
    if (p.st == PS_OFF && (p.out.pwr_en || p.out.press || p.out.io_connected || p.out.rpiboot)) unsafe_io++;
}
static void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) { now += 10; power_tick(&p, now, &in); cm5_step(); } }
static void fresh(const char *n) {
    name = n; memset(&in, 0, sizeof in); in.board_5v = true;
    halted = linux_up = stopping = ignores_button = no_rail = drivers = was_press = false;
    presses = unsafe_io = press_while_off = 0; press_len = max_press = 0; boot_ms = 15000; stop_ms = 6000;
    now += 100000; power_init(&p, now, false); cm5_step(); run(3000);
}

static void power_tests(void) {
    fresh("on then clean shutdown, no driver");
    CHECK(p.st == PS_OFF && !p.out.pwr_en);
    CHECK(power_on(&p, now, &in, false));
    CHECK(p.out.pwr_en && !p.out.io_connected && !p.out.rpiboot);
    run(50);  CHECK(p.st == PS_STARTING && !p.out.io_connected);
    run(200); CHECK(p.st == PS_ON && p.out.io_connected);
    run(60000);
    CHECK(power_stop(&p, now)); run(3000);
    CHECK(p.st == PS_STOPPING && p.out.pwr_en);          /* 5 V kept while Linux shuts down */
    run(5000);
    CHECK(p.st == PS_OFF && !p.out.pwr_en && p.why == POWER_WHY_HALTED);
    CHECK(presses == 1 && max_press + 10 >= PWR_PRESS_MS && max_press <= PWR_PRESS_MS && !unsafe_io && !press_while_off);

    fresh("two starts close together");
    power_on(&p, now, &in, false); run(1000); power_force_off(&p, now, POWER_WHY_FORCED); run(500);
    CHECK(!power_on(&p, now, &in, false) && p.why == POWER_WHY_TOO_SOON);
    run(2000); CHECK(power_on(&p, now, &in, false));

    fresh("slow shutdown, driver loaded: a single press");
    drivers = true; stop_ms = 40000;
    power_on(&p, now, &in, false); run(30000); power_stop(&p, now); run(39000);
    CHECK(p.st == PS_STOPPING && p.out.pwr_en && presses == 1);
    run(3000); CHECK(p.st == PS_OFF && !press_while_off);

    fresh("Linux stuck: never cut automatically");
    ignores_button = true;
    power_on(&p, now, &in, false); run(30000); power_stop(&p, now); run(95000);
    CHECK(p.st == PS_ON && p.out.pwr_en && p.why == POWER_WHY_STOP_TIMEOUT && presses == 2);
    power_force_off(&p, now, POWER_WHY_FORCED); CHECK(p.st == PS_OFF && !p.out.pwr_en);

    fresh("poweroff typed in Linux");
    power_on(&p, now, &in, false); run(30000); halted = true; run(4000);
    CHECK(p.st == PS_ON && !p.out.io_connected);
    run(2000); CHECK(p.st == PS_OFF && p.why == POWER_WHY_HALTED);

    fresh("restart: 3.3 V gone for 2 s");
    power_on(&p, now, &in, false); run(30000); halted = true; run(2000); halted = false; run(2000);
    CHECK(p.st == PS_ON && p.out.io_connected && !unsafe_io);

    fresh("silent CM5: cut after 3 s");
    no_rail = true; power_on(&p, now, &in, false); run(2900); CHECK(p.out.pwr_en);
    run(300); CHECK(p.st == PS_OFF && !p.out.pwr_en && p.why == POWER_WHY_NO_RAIL);

    fresh("refusals");
    in.board_5v = false; CHECK(!power_on(&p, now, &in, false) && p.why == POWER_WHY_NO_BOARD);
    in.board_5v = true; in.batt_empty = true;
    CHECK(!power_on(&p, now, &in, false) && p.why == POWER_WHY_LOW_BATT && !p.out.pwr_en);

    fresh("rpiboot");
    CHECK(power_on(&p, now, &in, true) && p.out.rpiboot); run(3000); CHECK(p.st == PS_ON && p.out.rpiboot);
    run(1000); CHECK(!p.out.rpiboot && p.out.pwr_en);
    power_stop(&p, now); CHECK(p.st == PS_OFF);

    fresh("Pico restarts while Linux is running");
    power_on(&p, now, &in, false); run(30000);
    power_init(&p, now, true); CHECK(p.out.pwr_en); run(100);
    CHECK(p.st == PS_ON && p.out.pwr_en && p.out.io_connected);

    fresh("J105 bridged");
    for (int i = 0; i < 300; i++) { now += 10; in.rail = true; power_tick(&p, now, &in); }
    CHECK(p.external && !p.out.io_connected);

    fresh("board 5 V lost");
    power_on(&p, now, &in, false); run(30000); in.board_5v = false; run(2000);
    CHECK(p.st == PS_OFF && p.why == POWER_WHY_NO_BOARD && !p.out.pwr_en);

    fresh("counter wrap-around");
    now = 0xFFFFFFFFu - 2000; power_init(&p, now, false); power_on(&p, now, &in, false); run(30000);
    CHECK(p.st == PS_ON); power_stop(&p, now); run(9000); CHECK(p.st == PS_OFF);

    fresh("driver: powered-off, 3.3 V still there");
    power_on(&p, now, &in, false); run(30000); power_stop(&p, now);
    for (int i = 0; i < 400; i++) { now += 10; in.host = HOST_POWERED_OFF; in.rail = true; power_tick(&p, now, &in); }
    CHECK(p.st == PS_OFF && p.why == POWER_WHY_HALTED);
}

static void ext_tests(void) {
    extport_t e = {0};
    name = "expansion port";
    ext_request(&e, 1000, true, false); CHECK(!e.on);                 /* CM5 off: refused */
    ext_request(&e, 1000, true, true);  CHECK(e.on);
    ext_tick(&e, 1030, true, true); ext_tick(&e, 1050, true, true); CHECK(e.on);   /* current surge */
    ext_tick(&e, 1070, true, false); CHECK(e.on);
    ext_tick(&e, 2000, true, true); ext_tick(&e, 2010, true, true); CHECK(e.on);
    ext_tick(&e, 2020, true, true); CHECK(!e.on && e.fault);
    ext_tick(&e, 3000, true, false); CHECK(!e.on && e.fault);          /* does not come back on by itself */
    ext_request(&e, 4000, true, true); CHECK(e.on && !e.fault);
    ext_tick(&e, 4100, false, false); CHECK(!e.on);
}

static void batt_tests(void) {
    battery_t b = {0};
    charger_t c = { .valid = true, .batt_present = true, .vbat_mv = 7600 };
    name = "batteries";
    CHECK(batt_update(&b, &c, true) == BATT_DO_NOTHING && b.pct == 50 && !b.low);
    c.vbat_mv = 6100;
    for (int i = 1; i <= 4; i++) CHECK(batt_update(&b, &c, true) == BATT_DO_NOTHING);
    CHECK(batt_update(&b, &c, true) == BATT_DO_STOP && b.empty);
    c.vbat_mv = 5900;
    for (int i = 1; i < BATT_CRIT_SAMPLES; i++) CHECK(batt_update(&b, &c, true) == BATT_DO_NOTHING);
    CHECK(batt_update(&b, &c, true) == BATT_DO_CUT);
    c.vbus_present = true; CHECK(batt_update(&b, &c, true) == BATT_DO_NOTHING && !b.empty);   /* external power */
    c.vbus_present = false; c.batt_present = false; c.vbat_mv = 0;
    CHECK(batt_update(&b, &c, true) == BATT_DO_NOTHING && b.pct == -1 && !b.empty);           /* USB-C alone */
    CHECK(batt_cell_pct(4200) == 100 && batt_cell_pct(3000) == 0);
}

int main(void) {
    power_tests(); ext_tests(); batt_tests();
    printf("test_power: %d checks, %d failure(s)\n", checks, fails);
    return fails != 0;
}
