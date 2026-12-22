/* extport.c - see extport.h. A fault cuts the port until the next explicit request. */
#include "extport.h"

void ext_request(extport_t *e, uint32_t now, bool on, bool cm5_up) {
    e->fault = false;
    e->on = on && cm5_up;          /* both its voltages come from rails that are off with the CM5 */
    e->t_on = now;
    e->low = false;
}

void ext_tick(extport_t *e, uint32_t now, bool cm5_up, bool fault_line_low) {
    if (!e->on) return;
    if (!cm5_up) { e->on = false; return; }
    if (now - e->t_on < EXT_BLANK_MS) return;
    if (!fault_line_low) { e->low = false; return; }
    if (!e->low) { e->low = true; e->t_low = now; return; }
    if (now - e->t_low >= EXT_FAULT_MS) { e->on = false; e->fault = true; }
}
