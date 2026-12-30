// automation_limits.c - per-rule rate limit (default 10 runs / 10 s -> off 60 s) and global action cap (default 20/s) (A1),
// both set at runtime with au_engine_tune().
// Chaining depth is AU_CHAIN_MAX (automation_eval.c); the loop-guard echo cache lives in the glue.
#include <stdio.h>
#include "automation_priv.h"

uint32_t au_drops;
static uint32_t s_cap_t0, s_cap_n;
static au_tune_t s_tune = AU_TUNE_DEFAULT;

static uint32_t clampu(uint32_t v, uint32_t lo, uint32_t hi, uint32_t def) { return v == 0 ? def : v < lo ? lo : v > hi ? hi : v; }

void au_engine_tune(const au_tune_t *t)
{
    const au_tune_t d = AU_TUNE_DEFAULT;
    if (!t) { s_tune = d; return; }
    s_tune.rate_n = (uint8_t)clampu(t->rate_n, 1, 100, d.rate_n);
    s_tune.rate_win_s = (uint8_t)clampu(t->rate_win_s, 1, 255, d.rate_win_s);
    s_tune.rate_off_s = (uint16_t)clampu(t->rate_off_s, 1, 3600, d.rate_off_s);
    s_tune.cap_s = (uint8_t)clampu(t->cap_s, 1, 100, d.cap_s);
}

void au_engine_tune_get(au_tune_t *t) { *t = s_tune; }

bool au_rate_block(au_rule_t *r, uint32_t now)
{
    if (r->off_until) {
        if ((int32_t)(now - r->off_until) < 0) return true;
        r->off_until = 0;
    }
    if (now - r->rate_t0 >= (uint32_t)s_tune.rate_win_s * 1000u) { r->rate_t0 = now; r->rate_n = 0; }
    if (++r->rate_n <= s_tune.rate_n) return false;
    r->off_until = (now + (uint32_t)s_tune.rate_off_s * 1000u) | 1;
    r->rate_n = 0;
    strcpy(r->res, "rate");
    r->tr_t = r->tr_c = AU_TRACE_NONE;   // no run: no trace
    if (au_port->log) {
        char m[40];
        snprintf(m, sizeof m, "rate limit, off %u s", (unsigned)s_tune.rate_off_s);
        au_port->log(r->id, m);
    }
    if (au_port->state) au_port->state(r->id, r->res, r->tr_t, r->tr_c);
    return true;
}

bool au_cap_take(uint32_t now)
{
    if (now - s_cap_t0 >= 1000) { s_cap_t0 = now; s_cap_n = 0; }
    if (++s_cap_n <= s_tune.cap_s) return true;
    au_drops++;
    return false;
}
