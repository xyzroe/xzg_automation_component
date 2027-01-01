// automation_eval.c - matching, conditions, action runner, wait/mode state machine, deadlines, status (A1).
// Auto task only. No allocation: all run state lives in the compiled set or in the statics below.
#include <stdio.h>
#include <stdlib.h>
#include "automation_priv.h"

const au_port_t *au_port;
au_set_t *au_S;
#define S au_S
#define P au_port

static struct { uint64_t dev; uint8_t on; } s_av[8];   // zb availability cache
static uint8_t s_avn;
static struct { uint64_t dev; uint8_t id; } s_zbset[8];   // loop guard: the last rule that set each device
static uint8_t s_zbsn;
static void zbset_mark(uint64_t dev, uint8_t id)
{
    int i = 0;
    while (i < s_zbsn && s_zbset[i].dev != dev) i++;
    if (i == s_zbsn) { if (s_zbsn < 8) s_zbsn++; else i = 7; }   // full: the newest takes the last slot
    for (; i > 0; i--) s_zbset[i] = s_zbset[i - 1];                // most recent first
    s_zbset[0].dev = dev;
    s_zbset[0].id = id;
}
static struct { char name[12]; char val[16]; } s_var[AU_VARS];
static uint32_t s_min;                                  // last processed wall minute
static char s_buf[260], s_top[260];

static const char *const s_ename[] = {"", "err:unsupported", "err:refused", "err:limit"};

static uint32_t now(void) { return P->now_ms ? P->now_ms() : 0; }

static bool num(const char *v, float *x)
{
    char t[32], *e;
    size_t n = strlen(v);
    if (n >= 2 && v[0] == '"' && v[n - 1] == '"') {   // "21.0" compares as number too
        if (n - 2 >= sizeof t) return false;
        memcpy(t, v + 1, n - 2);
        t[n - 2] = 0;
        v = t;
    }
    if (!*v) return false;
    *x = strtof(v, &e);
    return !*e;
}

// trig: no comparator = chg (val != old when old known)
static bool cmp_ok(const au_node_t *n, const char *v, const char *old)
{
    float x, o;
    bool isn = num(v, &x);
    switch (n->cmp) {
    case CM_EQ:
    case CM_NE: {
        const char *l = AU_P(n->s2);
        float lf;
        bool eq;
        if (n->numlit) eq = isn && x == n->f;
        else if (isn && v[0] != '"' && l[0] == '"' && num(l, &lf)) eq = x == lf;   // plain number (gw 0/1, temp) vs "0" literal
        else eq = !strcmp(v, l);
        if (!n->numlit && isn && (!strcmp(l, "true") || !strcmp(l, "false"))) eq = (x != 0) == (l[0] == 't');   // BLE on/off reads 1/0
        return n->cmp == CM_EQ ? eq : !eq;
    }
    case CM_LT: return isn && x < n->f;
    case CM_GT: return isn && x > n->f;
    case CM_LE: return isn && x <= n->f;
    case CM_GE: return isn && x >= n->f;
    case CM_CROSS:
        if (!isn || !old || !num(old, &o)) return false;
        return (n->dir != 2 && o < n->f && x >= n->f) || (n->dir != 1 && o >= n->f && x < n->f);
    default: return !old || !*old || strcmp(v, old);
    }
}

// value still holds at `for` expiry (cross: on the side it crossed to)
static bool cmp_hold(const au_node_t *n, const char *v)
{
    float x;
    if (n->cmp == CM_CROSS) return num(v, &x) && (n->dir == 2 ? x < n->f : x >= n->f);
    return n->cmp == CM_NONE || n->cmp == CM_CHG || cmp_ok(n, v, NULL);
}

static au_rule_t *rule_by_id(uint8_t id)
{
    for (int i = 0; S && i < S->nr; i++)
        if (S->r[i].id == id) return &S->r[i];
    return NULL;
}

static int var_find(const char *name)
{
    for (int i = 0; i < AU_VARS; i++)
        if (s_var[i].name[0] && !strcmp(s_var[i].name, name)) return i;
    return -1;
}

static const char *unq(const char *v, char *b, size_t n)   // JSON literal -> text without string quotes
{
    size_t l = strlen(v);
    if (l < 2 || v[0] != '"' || v[l - 1] != '"') return v;
    snprintf(b, n, "%.*s", (int)(l - 2), v + 1);
    return b;
}

static void devtxt(const au_event_t *e, char *b, size_t n)
{
    if (e->src == AU_SRC_BLE) {
        uint64_t d = e->dev;
        snprintf(b, n, "%02x:%02x:%02x:%02x:%02x:%02x", (int)(d >> 40 & 255), (int)(d >> 32 & 255), (int)(d >> 24 & 255),
                 (int)(d >> 16 & 255), (int)(d >> 8 & 255), (int)(d & 255));
    } else
        snprintf(b, n, "0x%016llx", (unsigned long long)e->dev);
}

static const char *tpl(const char *t, const au_event_t *e)
{
    size_t cap = S->payload + 1u < sizeof s_buf ? S->payload + 1u : sizeof s_buf, o = 0;
    char tmp[34], name[24];
    while (*t && o + 1 < cap) {
        const char *end = t[0] == '{' && t[1] == '{' ? strstr(t + 2, "}}") : NULL;
        const char *v = NULL;
        if (end && end - t - 2 < (int)sizeof name) {
            snprintf(name, sizeof name, "%.*s", (int)(end - t - 2), t + 2);
            if (!strcmp(name, "val")) v = unq(e->val, tmp, sizeof tmp);
            else if (!strcmp(name, "old")) v = unq(e->old, tmp, sizeof tmp);
            else if (!strcmp(name, "key")) v = e->key;
            else if (!strcmp(name, "dev")) { devtxt(e, tmp, sizeof tmp); v = tmp; }
            else if (!strncmp(name, "var.", 4)) {
                int i = var_find(name + 4);
                v = i < 0 ? "" : unq(s_var[i].val, tmp, sizeof tmp);
            }
        }
        if (v) {
            while (*v && o + 1 < cap) s_buf[o++] = *v++;
            t = end + 2;
        } else
            s_buf[o++] = *t++;
    }
    s_buf[o] = 0;
    return s_buf;
}

static void av_update(const au_event_t *e)
{
    int i;
    for (i = 0; i < s_avn && s_av[i].dev != e->dev; i++) {}
    if (i == s_avn) {
        if (s_avn < 8) s_avn++;
        else memmove(s_av, s_av + 1, sizeof s_av - sizeof s_av[0]), i = 7;
    }
    s_av[i].dev = e->dev;
    s_av[i].on = e->kind == AU_K_ONLINE || e->kind == AU_K_JOINED;
}

/* ---------------------------------------------------------------- conditions */

static bool cond(const au_node_t *n);

// v (may be NULL): the value read, as JSON literal text, for au_engine_check
static bool condv(const au_node_t *n, char *v, size_t vn)
{
    char b[32];
    uint32_t age = 0;
    bool ok;
    b[0] = 0;
    switch (n->tag) {
    case C_ZB: ok = P->zb_get && P->zb_get(n->dev, AU_P(n->s1), b, sizeof b, &age) && cmp_hold(n, b); break;
    case C_BLE: {
        float x;
        ok = P->ble_get && P->ble_get(n->dev, n->prop, n->inst, &x, &age);
        if (ok) snprintf(b, sizeof b, "%g", (double)x);
        ok = ok && !(n->n2 && age > (uint32_t)n->n2) && cmp_hold(n, b);
        break;
    }
    case C_VAR: {
        int i = var_find(AU_P(n->s1));
        if (i >= 0) snprintf(b, sizeof b, "%s", s_var[i].val);
        ok = i >= 0 && cmp_hold(n, s_var[i].val);
        break;
    }
    case C_IR: ok = P->ir_get && P->ir_get((uint16_t)n->n, AU_P(n->s1), b, sizeof b) && cmp_hold(n, b); break;
    case C_GW: ok = P->gw_get && P->gw_get(AU_P(n->s1), b, sizeof b) && cmp_hold(n, b); break;
    default: return cond(n);
    }
    if (v && vn) snprintf(v, vn, "%s", b);
    return ok;
}

static bool cond(const au_node_t *n)
{
    char b[32];
    uint32_t age = 0;
    struct tm lt;
    uint32_t ep;
    switch (n->tag) {
    case C_ZB: return P->zb_get && P->zb_get(n->dev, AU_P(n->s1), b, sizeof b, &age) && cmp_hold(n, b);
    case C_ZBON:
        for (int i = 0; i < s_avn; i++)
            if (s_av[i].dev == n->dev) return s_av[i].on == n->b1;
        return (P->zb_get && P->zb_get(n->dev, "", b, sizeof b, &age) && age < 3600) == n->b1;
    case C_BLE: {
        float v;
        if (!P->ble_get || !P->ble_get(n->dev, n->prop, n->inst, &v, &age) || (n->n2 && age > (uint32_t)n->n2)) return false;
        snprintf(b, sizeof b, "%g", (double)v);
        return cmp_hold(n, b);
    }
    case C_TIME: return P->wall && P->wall(&lt, &ep) && au_window(n->n, n->n2, &lt, ep);
    case C_DAYS: return P->wall && P->wall(&lt, &ep) && (au_daybit(&lt) & n->b1);
    case C_VAR: {
        int i = var_find(AU_P(n->s1));
        return i >= 0 && cmp_hold(n, s_var[i].val);
    }
    case C_RULEON: {
        au_rule_t *r = rule_by_id(n->b1);
        return (r && r->on) == n->b2;
    }
    case C_MQTTUP: return (P->mqtt_up && P->mqtt_up()) == n->b1;
    case C_IR: return P->ir_get && P->ir_get((uint16_t)n->n, AU_P(n->s1), b, sizeof b) && cmp_hold(n, b);
    case C_GW: return condv(n, NULL, 0);
    case C_ANY:
        for (int i = 0; i < n->b1; i++)
            if (cond(&S->nd[n->n + i])) return true;
        return false;
    case C_NOT: return !cond(&S->nd[n->n]);
    default: return false;
    }
}

/* ---------------------------------------------------------------- actions */

static int var_store(const char *name, const char *text)
{
    int i = var_find(name);
    for (int j = 0; i < 0 && j < AU_VARS; j++)
        if (!s_var[j].name[0]) { i = j; snprintf(s_var[i].name, sizeof s_var[i].name, "%s", name); }
    if (i < 0) return E_LIMIT;
    float x;
    if (num(text, &x) && text[0] != '"') snprintf(s_var[i].val, sizeof s_var[i].val, "%s", text);
    else if (!strcmp(text, "true") || !strcmp(text, "false") || text[0] == '"') snprintf(s_var[i].val, sizeof s_var[i].val, "%s", text);
    else snprintf(s_var[i].val, sizeof s_var[i].val, "\"%.13s\"", text);
    return E_NONE;
}

static int act(au_rule_t *r, const au_node_t *n)
{
    int rc = -1;
    switch (n->tag) {
    case A_ZB: {
        uint64_t d = n->dev;
        if (!P->zb_set) return E_UNSUP;
        if (n->flag & NF_GRP) d = P->zb_group ? P->zb_group((uint16_t)n->dev) : 0;
        if (d) rc = P->zb_set(d, n->b2, tpl(AU_P(n->s2), &r->ev));
        if (d && !(n->flag & NF_GRP)) zbset_mark(d, r->id);
        break;
    }
    case A_IR:
        if (!P->ir_cmd) return E_UNSUP;
        if (n->b1) {   // virtual device: "press" / "set" with the JSON built at load (templates allowed in set values)
            const char *j = tpl(AU_P(n->s2), &r->ev);
            rc = P->ir_cmd(AU_P(n->s1), j, (int)strlen(j));
        }
        else rc = n->s1 ? P->ir_cmd(AU_P(n->s1), NULL, 0) : P->ir_cmd("send", AU_P(n->s2), (int)strlen(AU_P(n->s2)));
        break;
    case A_BLE:
        if (!P->ble_cmd) return E_UNSUP;
        rc = P->ble_cmd(AU_P(n->s1), AU_P(n->s2), (int)strlen(AU_P(n->s2)));
        break;
    case A_MQTT: {
        const char *t = AU_P(n->s1), *base = P->mqtt_base ? P->mqtt_base() : NULL;
        if (!P->mqtt_pub) return E_UNSUP;
        if (t[0] == '~' && t[1] == '/') {
            if (!base || !*base) return E_REFUSED;
            snprintf(s_top, sizeof s_top, "%s/%s", base, t + 2);
            t = s_top;
        }
        rc = P->mqtt_pub(t, tpl(AU_P(n->s2), &r->ev), n->b2, n->b1);
        break;
    }
    case A_RRESET:
        if (!P->radio_reset) return E_UNSUP;
        rc = P->radio_reset(n->b1);
        break;
    case A_VAR:
        if (n->b1) {
            int i = var_find(AU_P(n->s1));
            float x = 0;
            char b[16];
            if (i >= 0) num(s_var[i].val, &x);
            snprintf(b, sizeof b, "%g", (double)(x + n->f));
            return var_store(AU_P(n->s1), b);
        }
        return var_store(AU_P(n->s1), tpl(AU_P(n->s2), &r->ev));
    case A_RULE: {
        au_rule_t *q = rule_by_id(n->b1);
        if (!q) return E_REFUSED;
        au_engine_enable(n->b1, n->b2 == 2 ? !q->on : n->b2);
        return E_NONE;
    }
    case A_LOG:
        if (P->log) P->log(r->id, tpl(AU_P(n->s1), &r->ev));
        return E_NONE;
    case A_RESTART:
        if (!P->restart) return E_UNSUP;
        rc = P->restart();
        break;
    default: return E_UNSUP;
    }
    return rc < 0 ? E_REFUSED : E_NONE;
}

/* ---------------------------------------------------------------- run state machine */

static void start(au_rule_t *r, const au_event_t *e, int depth, bool force, uint8_t tt);

static void finish(au_rule_t *r, const char *res, int depth)
{
    snprintf(r->res, sizeof r->res, "%s", res);
    r->run = 0;
    if (P->state) P->state(r->id, r->res, r->tr_t, r->tr_c);
    if (!strcmp(res, "ok") && depth < AU_CHAIN_MAX) {
        au_event_t ce;
        memset(&ce, 0, sizeof ce);
        ce.src = AU_SRC_RULE;
        ce.kind = AU_K_RULE_DONE;
        ce.ep = r->id;
        ce.t = now();
        snprintf(ce.val, sizeof ce.val, "%u", r->id);
        for (int i = 0; i < S->nr; i++) {
            au_rule_t *q = &S->r[i];
            for (int j = 0; j < q->nt; j++) {
                const au_node_t *t = &S->nd[q->t0 + j];
                if (t->tag == T_RULE && t->b1 == r->id && q != r && q->on && !au_rate_block(q, ce.t)) {
                    if (q->run && q->mode == M_SINGLE) break;
                    start(q, &ce, depth + 1, false, (uint8_t)j);
                    break;
                }
            }
        }
    }
    if (r->pend && !r->run && r->pslot != 0xFF) {
        au_event_t e = S->pev[r->pslot];   // oldest first; the second one moves up
        if (--r->pend) S->pev[r->pslot] = S->pev[r->pslot + 1];
        uint8_t tt = (uint8_t)(e.flags >> 5);   // trigger index + 1 kept in the free flag bits of the queued copy
        e.flags &= 0x1F;
        start(r, &e, 0, false, tt ? (uint8_t)(tt - 1) : AU_TRACE_NONE);
    }
}

static void steps(au_rule_t *r, int depth)
{
    uint8_t cnt = r->run == 2 ? r->ne : r->na;
    uint16_t base = r->run == 2 ? r->e0 : r->a0;
    if (P->running) P->running(r->id);
    while (r->run && r->step < cnt) {
        const au_node_t *n = &S->nd[base + r->step++];
        if (n->tag == A_WAIT) {
            r->wait_dl = (now() + (uint32_t)n->n * 1000u);
            r->waiting = 1;
            if (P->running) P->running(0);
            return;
        }
        if (!au_cap_take(now())) {   // over the global cap: the action is skipped, say so once per run
            if (!r->err) {
                r->err = E_LIMIT;
                if (P->log) {
                    au_tune_t tu; au_engine_tune_get(&tu);
                    char m[48]; snprintf(m, sizeof m, "action cap %u/s: actions skipped", (unsigned)tu.cap_s);
                    P->log(r->id, m);
                }
            }
            continue;
        }
        int e = act(r, n);
        if (e && !r->err) r->err = (uint8_t)e;
    }
    if (P->running) P->running(0);
    if (r->run) finish(r, r->err ? s_ename[r->err] : "ok", depth);
}

static void start(au_rule_t *r, const au_event_t *e, int depth, bool force, uint8_t tt)
{
    uint32_t ep = 0;
    struct tm lt;
    if (r->run) {
        if (!force && r->mode == M_QUEUED) {
            if (r->pend < 2 && r->pslot != 0xFF) {   // a third pending event is dropped
                au_event_t *q = &S->pev[r->pslot + r->pend++];
                *q = *e;
                q->flags = (uint8_t)((q->flags & 0x1F) | (tt < 7 ? (tt + 1) << 5 : 0));
            }
            return;
        }
        if (!force && r->mode == M_SINGLE) return;
        r->run = 0;   // restart (or manual run) aborts the current run
    }
    r->ev = *e;
    r->waiting = 0;
    r->step = 0;
    r->err = 0;
    r->run = 1;
    r->tr_t = tt;
    r->tr_c = AU_TRACE_NONE;
    if (!force) {
        bool ok = true;
        for (int i = 0; ok && i < r->nc; i++)
            if (!(ok = cond(&S->nd[r->c0 + i]))) r->tr_c = (uint8_t)i;
        if (!ok) {
            if (!r->ne) { r->run = 0; finish(r, "cond", AU_CHAIN_MAX); return; }
            r->run = 2;
        }
    }
    r->runs++;
    r->last = P->wall && P->wall(&lt, &ep) ? ep : 0;
    steps(r, depth);
}

static void fire(au_rule_t *r, const au_event_t *e, int tt)
{
    if (!r->on || au_rate_block(r, now())) return;
    start(r, e, 0, false, (uint8_t)tt);
}

/* ---------------------------------------------------------------- triggers */

// loop guard: a report that comes back from a set made by rules (AU_F_ORIGIN_AUTO) does not trigger the rule that made the
// last set of this device; other rules see it ("turn off 2 min after a rule turned it on" works)
static bool own_set(const au_rule_t *r, uint64_t dev)
{
    for (int i = 0; i < s_zbsn; i++)
        if (s_zbset[i].dev == dev) return s_zbset[i].id == r->id;
    return false;
}

static bool hit(const au_rule_t *r, au_node_t *n, const au_event_t *e)
{
    const char *old = e->old;
    char ob[20];
    switch (n->tag) {
    case T_ZB:
    case T_BLE:
        if (e->kind != AU_K_VALUE || e->dev != n->dev) return false;
        if (n->tag == T_ZB && (e->src != AU_SRC_ZB || e->key_h != n->kh || strcmp(e->key, AU_P(n->s1)))) return false;
        if (n->tag == T_BLE && (e->src != AU_SRC_BLE || e->prop != n->prop || e->inst != n->inst)) return false;
        if ((e->flags & AU_F_ORIGIN_AUTO) && own_set(r, e->dev)) return false;
        goto value;
    case T_GW:   // gateway property: same comparators and `for` as a zb value
        if (e->src != AU_SRC_SYS || e->kind != AU_K_GW || e->key_h != n->kh || strcmp(e->key, AU_P(n->s1))) return false;
        if (!e->old[0]) old = NULL;   // first value: no previous one
    value:
        if (!cmp_ok(n, e->val, old)) {
            if (n->n2 && !cmp_hold(n, e->val)) n->flag &= (uint8_t)~NF_ARM;   // opposite value cancels `for`
            return false;
        }
        if (n->n2) {
            if (!(n->flag & NF_ARM)) { n->flag |= NF_ARM; n->rt = now() + (uint32_t)n->n2 * 1000u; }
            return false;
        }
        return true;
    case T_ZBACT:
        return e->src == AU_SRC_ZB && e->kind == AU_K_ACTION && e->dev == n->dev && e->key_h == n->kh &&
               !strcmp(e->key, AU_P(n->s1)) && (n->cmp == CM_NONE || cmp_ok(n, e->val, NULL));
    case T_ZBAV: return e->src == AU_SRC_ZB && e->kind == AU_K_ONLINE + n->b1 && e->dev == n->dev;
    case T_ZBNET: return e->src == AU_SRC_ZB && e->kind == AU_K_NET;
    case T_IR:
        if (e->kind != AU_K_IR) return false;
        if (n->s1) return !strcmp(e->key, AU_P(n->s1));
        for (const char *a = e->old, *b = AU_P(n->s3);; a++, b++) {
            if ((*a | 32) != (*b | 32)) return false;
            if (!*a) break;
        }
        if (!n->s2) return true;
        for (const char *a = e->val, *b = AU_P(n->s2);; a++, b++) {
            if ((*a | 32) != (*b | 32)) return false;
            if (!*a) return true;
        }
    case T_RADIO: return e->kind == AU_K_RADIO_INFO + n->b2 && (!n->b1 || n->b1 == e->ep);
    case T_MQTT:
        if (e->kind != AU_K_MQTT_MSG || e->ep != n->b1) return false;
        if (n->cmp == CM_CROSS) {
            bool had = n->flag & NF_LAST;
            float x;
            memcpy(&x, &n->rt, sizeof x);
            snprintf(ob, sizeof ob, "%g", (double)x);
            old = had ? ob : NULL;
            if (num(e->val, &x)) { memcpy(&n->rt, &x, sizeof x); n->flag |= NF_LAST; }
        } else
            old = NULL;
        return cmp_ok(n, e->val, old);
    case T_BOOT: return e->kind == AU_K_BOOT;
    case T_NET: return e->kind == AU_K_NET_UP + n->b1;
    case T_MQTTC: return e->kind == AU_K_MQTT_UP + n->b1;
    case T_HEAP: {
        long v;
        if (e->kind != AU_K_HEAP) return false;
        v = strtol(e->val, NULL, 10);
        if (v >= (long)n->n + 4096) n->flag &= (uint8_t)~NF_ARM;
        if (v >= n->n || (n->flag & NF_ARM)) return false;
        n->flag |= NF_ARM;
        return true;
    }
    default: return false;
    }
}

/* ---------------------------------------------------------------- public engine API */

void au_engine_init(const au_port_t *p) { P = p; memset(s_av, 0, sizeof s_av); s_avn = 0; s_zbsn = 0; }

/* Logic signature of a rule (FNV-1a): mode plus every block of when/if/do/else with the pool strings behind it. Not part of it:
 * id, name, on (rename / enable toggle keep the counters), runtime fields (flag, rt). Computed on demand at swap, nothing stored. */
static uint32_t sig_u(uint32_t h, uint32_t v) { for (int i = 0; i < 4; i++, v >>= 8) h = (h ^ (v & 0xFF)) * 16777619u; return h; }
static uint32_t sig_s(uint32_t h, const au_set_t *s, uint16_t off)
{
    for (const char *p = s->pool + off;; p++) {
        h = (h ^ (uint8_t)*p) * 16777619u;
        if (!*p) return h;
    }
}
static uint32_t sig_nodes(uint32_t h, const au_set_t *s, int first, int cnt)
{
    for (int i = first; i < first + cnt; i++) {
        const au_node_t *n = &s->nd[i];
        int kids = n->tag == C_ANY || n->tag == C_NOT;   // n = index of the children, not a value
        float f = n->f;
        uint32_t fb;
        memcpy(&fb, &f, sizeof fb);
        h = sig_u(h, (uint32_t)n->tag | (uint32_t)n->cmp << 8 | (uint32_t)n->dir << 16 | (uint32_t)n->b1 << 24);
        h = sig_u(h, (uint32_t)n->b2 | (uint32_t)n->prop << 8 | (uint32_t)n->inst << 16 | (uint32_t)n->numlit << 24);
        h = sig_u(sig_u(sig_u(h, kids ? 0 : (uint32_t)n->n), (uint32_t)n->n2), fb);
        h = sig_u(sig_u(h, (uint32_t)n->dev), (uint32_t)(n->dev >> 32));
        h = sig_s(sig_s(sig_s(h, s, n->s1), s, n->s2), s, n->s3);
        if (kids) h = sig_nodes(h, s, n->n, n->b1);
    }
    return h;
}
static uint32_t rule_sig(const au_set_t *s, const au_rule_t *r)
{
    uint32_t h = sig_u(2166136261u, r->mode);
    h = sig_nodes(h, s, r->t0, r->nt);
    h = sig_nodes(h, s, r->c0, r->nc);
    h = sig_nodes(h, s, r->a0, r->na);
    return sig_nodes(h, s, r->e0, r->ne);
}

void au_engine_swap(au_set_t *s)
{
    uint32_t t = now();
    for (int i = 0; s && S && i < s->nr; i++) {
        au_rule_t *o = rule_by_id(s->r[i].id);
        if (o && rule_sig(S, o) == rule_sig(s, &s->r[i])) {   // same id AND same logic; otherwise it starts at zero (#357)
            s->r[i].runs = o->runs;
            s->r[i].last = o->last;
            memcpy(s->r[i].res, o->res, sizeof o->res);
            s->r[i].tr_t = o->tr_t;
            s->r[i].tr_c = o->tr_c;
        }
    }
    for (int i = 0; s && i < s->nn; i++)
        if (s->nd[i].tag == T_EVERY) s->nd[i].rt = t + (uint32_t)s->nd[i].n * 1000u;
    if (P && P->running) P->running(0);
    au_free(S);
    S = s;
}

void au_engine_event(const au_event_t *e)
{
    if (!e) return;
    if (e->src == AU_SRC_ZB && e->kind >= AU_K_ONLINE && e->kind <= AU_K_LEFT) av_update(e);
    for (int i = 0; S && i < S->nr; i++) {
        au_rule_t *r = &S->r[i];
        if (!r->on) continue;
        for (int j = 0; j < r->nt; j++)
            if (hit(r, &S->nd[r->t0 + j], e)) { fire(r, e, j); break; }
    }
}

static bool due(uint32_t t, uint32_t dl) { return (int32_t)(t - dl) >= 0; }

uint32_t au_engine_tick(uint32_t t)
{
    uint32_t next = 1000;
    struct tm lt;
    uint32_t ep = 0, stamp = 0;
    bool clk = S && P->wall && P->wall(&lt, &ep);
    if (clk && ep / 60 != s_min) stamp = s_min = ep / 60;
    for (int i = 0; S && i < S->nr; i++) {
        au_rule_t *r = &S->r[i];
        if (r->run && r->waiting) {
            if (due(t, r->wait_dl)) { r->waiting = 0; steps(r, 0); }
            else if (r->wait_dl - t < next) next = r->wait_dl - t;
        }
        for (int j = 0; j < r->nt; j++) {
            au_node_t *n = &S->nd[r->t0 + j];
            au_event_t e;
            bool go = false;
            memset(&e, 0, sizeof e);
            e.t = t;
            e.src = AU_SRC_TIME;
            e.kind = AU_K_TICK;
            if (n->tag == T_EVERY) {
                if (due(t, n->rt)) { n->rt = t + (uint32_t)n->n * 1000u; go = true; }
                else if (n->rt - t < next) next = n->rt - t;
            } else if (n->tag == T_TIME && stamp) {
                go = (au_daybit(&lt) & n->b1) && au_tod(n->n, &lt, ep) == lt.tm_hour * 60 + lt.tm_min;
            } else if (n->n2 && (n->flag & NF_ARM)) {   // `for`
                if (!due(t, n->rt)) { if (n->rt - t < next) next = n->rt - t; continue; }
                n->flag &= (uint8_t)~NF_ARM;
                e.dev = n->dev;
                if (n->tag == T_GW) {   // still holds: re-read the value now
                    e.src = AU_SRC_SYS;
                    e.kind = AU_K_GW;
                    snprintf(e.key, sizeof e.key, "%s", AU_P(n->s1));
                    e.key_h = n->kh;
                    go = P->gw_get && P->gw_get(e.key, e.val, sizeof e.val) && cmp_hold(n, e.val);
                } else if (n->tag == T_ZB) {
                    e.src = AU_SRC_ZB;
                    e.kind = AU_K_VALUE;
                    snprintf(e.key, sizeof e.key, "%s", AU_P(n->s1));
                    e.key_h = n->kh;
                    uint32_t age;
                    go = P->zb_get && P->zb_get(n->dev, e.key, e.val, sizeof e.val, &age) && cmp_hold(n, e.val);
                } else {
                    float v;
                    uint32_t age;
                    e.src = AU_SRC_BLE;
                    e.kind = AU_K_VALUE;
                    e.prop = n->prop;
                    e.inst = n->inst;
                    go = P->ble_get && P->ble_get(n->dev, n->prop, n->inst, &v, &age);
                    if (go) { snprintf(e.val, sizeof e.val, "%g", (double)v); go = cmp_hold(n, e.val); }
                }
            }
            if (go && r->on) { fire(r, &e, j); break; }
        }
    }
    return next ? next : 1;
}

bool au_engine_run(uint8_t id)
{
    au_rule_t *r = rule_by_id(id);
    au_event_t e;
    if (!r) return false;
    memset(&e, 0, sizeof e);
    e.src = AU_SRC_SYS;
    e.t = now();
    start(r, &e, 0, true, AU_TRACE_NONE);
    return true;
}

bool au_engine_enable(uint8_t id, bool on)
{
    au_rule_t *r = rule_by_id(id);
    if (!r) return false;
    r->on = on;
    r->off_until = 0;
    if (!on) { r->run = 0; r->pend = 0; r->waiting = 0; }
    if (P->save_enabled) P->save_enabled(id, on);
    return true;
}

uint32_t au_engine_drops(void) { return au_drops; }

size_t au_engine_status_json(char *out, size_t n)
{
    size_t o = 1;
    if (n < 3) { if (n) *out = 0; return 0; }
    out[0] = '[';
    for (int i = 0; S && i < S->nr; i++) {
        const au_rule_t *r = &S->r[i];
        char el[160], nm[52], tr[28] = "";
        size_t k = 0;
        for (const char *p = AU_P(r->name); *p && k + 3 < sizeof nm; p++) {
            if (*p == '"' || *p == '\\') nm[k++] = '\\';
            nm[k++] = (unsigned char)*p < 0x20 ? ' ' : *p;
        }
        nm[k] = 0;
        bool has = r->res[0] || r->run;   // a run in progress (e.g. in a wait) already has its trigger
        if (has && r->tr_t != AU_TRACE_NONE) snprintf(tr, sizeof tr, ",\"tt\":%u", r->tr_t);
        if (has && r->tr_c != AU_TRACE_NONE)
            snprintf(tr + strlen(tr), sizeof tr - strlen(tr), ",\"tc\":%u", r->tr_c);
        if (r->run) snprintf(tr + strlen(tr), sizeof tr - strlen(tr), ",\"run\":1");
        int l = snprintf(el, sizeof el, "%s{\"id\":%u,\"name\":\"%s\",\"on\":%s,\"runs\":%lu,\"last\":%lu,\"res\":\"%s\"%s}",
                         i ? "," : "", r->id, nm, r->on ? "true" : "false", (unsigned long)r->runs,
                         (unsigned long)r->last, r->res, tr);
        if (l < 0 || o + (size_t)l + 2 > n) break;
        memcpy(out + o, el, (size_t)l);
        o += (size_t)l;
    }
    out[o++] = ']';
    out[o] = 0;
    return o;
}

/* ---------------------------------------------------------------- condition check (dry run) */

typedef struct { char *o; size_t n, l; bool full; } jb_t;

static void jput(jb_t *b, const char *t)
{
    size_t k = strlen(t);
    if (b->full || b->l + k + 1 > b->n) { b->full = true; return; }
    memcpy(b->o + b->l, t, k + 1);
    b->l += k;
}

static void jcheck(jb_t *b, uint16_t first, int cnt)
{
    jput(b, "[");
    for (int i = 0; i < cnt; i++) {
        const au_node_t *n = &S->nd[first + i];
        char v[32], el[64];
        v[0] = 0;
        bool ok = condv(n, v, sizeof v);
        snprintf(el, sizeof el, "%s{\"i\":%d,\"ok\":%s", i ? "," : "", i, ok ? "true" : "false");
        jput(b, el);
        if (v[0]) {   // JSON-escaped text of the literal, at most 15 chars
            char e[40];
            size_t k = 0;
            for (const char *p = v; *p && p - v < 15; p++) {
                if (*p == '"' || *p == '\\') e[k++] = '\\';
                e[k++] = (unsigned char)*p < 0x20 ? ' ' : *p;
            }
            e[k] = 0;
            jput(b, ",\"v\":\"");
            jput(b, e);
            jput(b, "\"");
        }
        if (n->tag == C_ANY || n->tag == C_NOT) {
            jput(b, ",\"of\":");
            jcheck(b, (uint16_t)n->n, n->tag == C_ANY ? n->b1 : 1);
        }
        jput(b, "}");
    }
    jput(b, "]");
}

int au_engine_check(uint8_t id, char *out, size_t n)
{
    au_rule_t *r = rule_by_id(id);
    if (!r) return -1;
    jb_t b = {out, n, 0, !out || !n};
    if (out && n) out[0] = 0;
    jcheck(&b, r->c0, r->nc);
    if (b.full) { if (out && n) out[0] = 0; return -2; }
    return (int)b.l;
}
