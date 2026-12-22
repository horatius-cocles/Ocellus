/* power.c - see power.h */
#include "power.h"
#include <string.h>

/* Durations by unsigned subtraction: correct even when the counter wraps (49 days) */
static bool since(uint32_t now, uint32_t t, uint32_t ms) { return (uint32_t)(now - t) >= ms; }

static void enter(power_t *p, power_state_t s, uint32_t now) { p->st = s; p->t_state = now; }

static void cut(power_t *p, uint32_t now, power_why_t why) {
    memset(&p->out, 0, sizeof p->out);
    p->why = why;
    p->flash = false;
    p->host_off_seen = false;
    p->t_off = now;
    p->was_on = true;
    enter(p, PS_OFF, now);
}

void power_init(power_t *p, uint32_t now, bool resume_on) {
    memset(p, 0, sizeof *p);
    p->t_rail_change = now;
    enter(p, PS_OFF, now);
    if (resume_on) {            /* the Pico restarted while the CM5 was running: cut nothing */
        p->out.pwr_en = true;
        enter(p, PS_STARTING, now);
    }
}

bool power_on(power_t *p, uint32_t now, const power_in_t *in, bool flash) {
    if (p->st != PS_OFF) return false;
    if (!in->board_5v)  { p->why = POWER_WHY_NO_BOARD; return false; }
    if (in->batt_empty) { p->why = POWER_WHY_LOW_BATT; return false; }
    if (p->was_on && !since(now, p->t_off, PWR_MIN_OFF_MS)) { p->why = POWER_WHY_TOO_SOON; return false; }
    memset(&p->out, 0, sizeof p->out);
    p->why = POWER_WHY_NONE;
    p->flash = flash;
    p->out.rpiboot = flash;     /* set before the 5 V */
    p->out.pwr_en = true;
    p->rail_seen = false;
    p->host_off_seen = false;
    enter(p, PS_STARTING, now);
    return true;
}

bool power_stop(power_t *p, uint32_t now) {
    if (p->st == PS_STARTING) { cut(p, now, POWER_WHY_FORCED); return true; }  /* nothing has started yet */
    if (p->st != PS_ON) return false;
    if (p->flash) { cut(p, now, POWER_WHY_FORCED); return true; }              /* no Linux to shut down */
    p->why = POWER_WHY_NONE;
    p->presses = 0;
    enter(p, PS_STOPPING, now);
    return true;
}

void power_force_off(power_t *p, uint32_t now, power_why_t why) {
    if (p->st != PS_OFF) cut(p, now, why);
}

/* A press only makes sense with the CM5 powered: on a CM5 that is off, it would turn it back on. */
static void press_task(power_t *p, uint32_t now, const power_in_t *in) {
    uint32_t t = now - p->t_state;
    bool confirmed = in->host >= HOST_GOING_DOWN;
    bool first  = t < PWR_PRESS_MS;
    bool second = t >= PWR_PRESS_AGAIN_MS && t < PWR_PRESS_AGAIN_MS + PWR_PRESS_MS && !confirmed;
    p->out.press = p->st == PS_STOPPING && in->rail && (first || second);
}

void power_tick(power_t *p, uint32_t now, const power_in_t *in) {
    if (in->rail != p->rail_prev) { p->rail_prev = in->rail; p->t_rail_change = now; }
    uint32_t steady = now - p->t_rail_change;
    p->external = p->st == PS_OFF && in->rail && since(now, p->t_state, 1000) && steady >= 500;

    /* The board loses its 5 V (batteries unplugged): the CM5 is already off, reset everything */
    if (p->st != PS_OFF && !in->board_5v && !in->rail && steady >= PWR_HALT_CONFIRM_MS) {
        cut(p, now, POWER_WHY_NO_BOARD);
        return;
    }

    switch (p->st) {
    case PS_OFF:
        break;
    case PS_STARTING:
        if (in->rail && steady >= PWR_RAIL_STABLE_MS) {
            p->rail_seen = true;
            p->out.io_connected = true;
            enter(p, PS_ON, now);
        } else if (since(now, p->t_state, PWR_RAIL_TIMEOUT_MS)) {
            cut(p, now, POWER_WHY_NO_RAIL);
        }
        break;
    case PS_ON:
    case PS_STOPPING: {
        if (p->out.rpiboot && since(now, p->t_state, PWR_RPIBOOT_HOLD_MS)) p->out.rpiboot = false;
        /* 3.3 V gone = CM5 off or restarting: never drive current into its inputs */
        p->out.io_connected = in->rail && steady >= PWR_RAIL_STABLE_MS;
        if (!in->rail) {
            uint32_t limit = p->st == PS_STOPPING ? PWR_HALT_CONFIRM_MS
                           : in->host == HOST_RESTARTING ? PWR_RESTART_MS : PWR_HALT_ALONE_MS;
            if (steady >= limit) { cut(p, now, POWER_WHY_HALTED); return; }
        }
        if (in->host == HOST_POWERED_OFF) {
            if (!p->host_off_seen) { p->host_off_seen = true; p->t_host_off = now; }
            else if (since(now, p->t_host_off, PWR_POWERED_OFF_MS)) { cut(p, now, POWER_WHY_HALTED); return; }
        } else p->host_off_seen = false;
        if (p->st == PS_STOPPING && since(now, p->t_state, PWR_STOP_TIMEOUT_MS)) {
            p->why = POWER_WHY_STOP_TIMEOUT;      /* never cut automatically: the user decides */
            enter(p, PS_ON, now);
        }
        break;
    }
    }
    press_task(p, now, in);
}
