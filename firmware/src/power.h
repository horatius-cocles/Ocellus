/*
 * power.h - CM5 power sequence. PURE state machine: no SDK dependency, tested on a PC
 * (test/test_power.c). cm5.c feeds it the inputs and applies the outputs.
 *
 *   OFF --on--> STARTING --CM5 3.3 V present--> ON --stop--> STOPPING --3.3 V gone--> OFF
 *                  | no 3.3 V after 3 s: cut, POWER_WHY_NO_RAIL
 *
 * The CM5's 3.3 V proves that it runs or that it has shut down: this works with any Linux, even
 * without the Ocellus driver. It drops on halt when the EEPROM of the CM5 has POWER_OFF_ON_HALT=1:
 * the build guide has it set explicitly.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum { PS_OFF = 0, PS_STARTING, PS_ON, PS_STOPPING } power_state_t;

typedef enum {
    POWER_WHY_NONE = 0,
    POWER_WHY_HALTED,        /* Linux shut down: 5 V cut */
    POWER_WHY_FORCED,        /* cut on request */
    POWER_WHY_NO_RAIL,       /* CM5 3.3 V never came up */
    POWER_WHY_NO_BOARD,      /* refused: the board has no 5 V */
    POWER_WHY_LOW_BATT,      /* refused or cut: batteries empty */
    POWER_WHY_STOP_TIMEOUT,  /* Linux did not stop in time; the CM5 stays powered */
    POWER_WHY_TOO_SOON       /* refused: 5 V cut less than 2 s ago */
} power_why_t;

/* States written by the Linux driver to register 0x0040 that matter here */
typedef enum { HOST_SILENT = 0, HOST_RUNNING, HOST_GOING_DOWN, HOST_POWERED_OFF, HOST_RESTARTING } host_hint_t;

#define PWR_RAIL_TIMEOUT_MS     3000   /* 5 V -> CM5 3.3 V */
#define PWR_RAIL_STABLE_MS      20     /* before connecting the I/Os */
#define PWR_MIN_OFF_MS          2000   /* capacitor discharge: clean CM5 restart */
#define PWR_HALT_CONFIRM_MS     1000   /* 3.3 V gone, shutdown requested */
#define PWR_HALT_ALONE_MS       5000   /* 3.3 V gone without a request (poweroff typed in Linux) */
#define PWR_RESTART_MS          15000  /* 3.3 V gone during an announced restart */
#define PWR_POWERED_OFF_MS      3000   /* driver says "powered-off" but the 3.3 V is still there */
#define PWR_PRESS_MS            200    /* short press; more than 5 s = forced CM5 power-off */
#define PWR_PRESS_AGAIN_MS      8000   /* second press: the Raspberry Pi OS desktop asks for confirmation */
#define PWR_STOP_TIMEOUT_MS     90000
#define PWR_RPIBOOT_HOLD_MS     3000   /* nRPIBOOT held low after the 3.3 V comes up */

typedef struct {
    bool board_5v;      /* the board has its 5 V */
    bool rail;          /* CM5 3.3 V present */
    host_hint_t host;
    bool batt_empty;    /* batteries below the shutdown threshold and no external power */
} power_in_t;

typedef struct {
    bool pwr_en;        /* CM5 5 V */
    bool rpiboot;       /* nRPIBOOT to ground */
    bool io_connected;  /* the Pico outputs may drive the CM5 */
    bool press;         /* CM5 button pressed */
} power_out_t;

typedef struct {
    power_state_t st;
    power_why_t why;
    power_out_t out;
    bool external;      /* CM5 3.3 V present although the Pico has cut the power: J105 pads bridged */
    bool flash;         /* started to flash the eMMC */
    uint32_t t_state, t_rail_change, t_off, t_host_off;
    bool rail_prev, rail_seen, host_off_seen, was_on;
    uint8_t presses;
} power_t;

void power_init(power_t *p, uint32_t now, bool resume_on);
/* false = refused, reason in p->why */
bool power_on(power_t *p, uint32_t now, const power_in_t *in, bool flash);
bool power_stop(power_t *p, uint32_t now);
void power_force_off(power_t *p, uint32_t now, power_why_t why);
void power_tick(power_t *p, uint32_t now, const power_in_t *in);
