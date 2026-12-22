/* monitor.c - see monitor.h */
#include "monitor.h"
#include "board.h"
#include <string.h>

void mon_init(monitor_t *m) { memset(m, 0, sizeof *m); m->minutes = -1; m->warned = 100; }

static void push(mon_history_t *h, int mw, int mv) {
    if (h->n == MON_POINTS) {
        memmove(&h->mw[0], &h->mw[1], sizeof h->mw - sizeof h->mw[0]);
        memmove(&h->mv[0], &h->mv[1], sizeof h->mv - sizeof h->mv[0]);
        h->n--;
    }
    h->mw[h->n] = (int16_t)(mw > 32767 ? 32767 : mw < -32767 ? -32767 : mw);
    h->mv[h->n] = (int16_t)mv;
    h->n++;
}

int mon_second(monitor_t *m, const charger_t *c, int pct, int full_pct) {
    if (!c->valid || !c->batt_present || pct < 0) { m->have_avg = false; m->minutes = -1; m->sum_n = m->sum_mw = m->sum_mv = 0; return 0; }
    int mw = -c->ibat_ma * c->vbat_mv / 1000;
    if (mw > 0) { m->out_mws += mw; m->out_mwh = (int32_t)(m->out_mws / 3600); }
    else        { m->in_mws -= mw;  m->in_mwh = (int32_t)(m->in_mws / 3600); }
    m->sum_mw += mw; m->sum_mv += c->vbat_mv;
    if (++m->sum_n >= MON_PERIOD_S) { push(&m->h, m->sum_mw / m->sum_n, m->sum_mv / m->sum_n); m->sum_n = m->sum_mw = m->sum_mv = 0; }

    /* Average over about 30 s. It starts again when the current changes direction. */
    int ma16 = c->ibat_ma * 16;
    if (!m->have_avg || (m->avg_ma16 > 0) != (ma16 > 0)) { m->avg_ma16 = ma16; m->have_avg = true; }
    else m->avg_ma16 += (ma16 - m->avg_ma16) / 32;
    int ma = m->avg_ma16 / 16;
    m->minutes = -1;
    if (ma <= -50) m->minutes = pct * BATT_MAH / 100 * 60 / -ma;
    else if (ma >= 100 && pct < full_pct) m->minutes = (full_pct - pct) * BATT_MAH / 100 * 60 / ma;
    if (m->minutes > 99 * 60) m->minutes = -1;

    if (c->vbus_present) { if (pct > 25) m->warned = 100; return 0; }
    int level = pct <= 10 ? 10 : pct <= 20 ? 20 : 100;
    if (level < m->warned) { m->warned = (uint8_t)level; return level; }
    if (pct > 25) m->warned = 100;
    return 0;
}
