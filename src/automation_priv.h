// automation_priv.h - private engine structures (A1). Compiled set = one heap block: header, rules, nodes, pending
// events, string pool. All references are indices/offsets, so the block is position independent.
#pragma once
#include <string.h>
#include "xzg_automation.h"

#ifndef AU_ZB
#define AU_ZB 1
#endif

// node tags: triggers, conditions, actions use disjoint ranges
enum { T_ZB = 1, T_ZBACT, T_ZBAV, T_ZBNET, T_BLE, T_IR, T_RADIO, T_MQTT, T_TIME, T_EVERY, T_BOOT, T_NET, T_MQTTC, T_HEAP, T_RULE,
       T_BUTTON, T_TEMP, T_LINK, T__END };
enum { C_ZB = 32, C_ZBON, C_BLE, C_TIME, C_DAYS, C_VAR, C_RULEON, C_MQTTUP, C_ANY, C_NOT, C_IR, C_TEMP };
enum { A_ZB = 64, A_IR, A_BLE, A_MQTT, A_RRESET, A_WAIT, A_VAR, A_RULE, A_LOG, A_RESTART, A_LED, A_NIGHT, A_MQTTRC };
enum { CM_NONE, CM_EQ, CM_NE, CM_LT, CM_GT, CM_LE, CM_GE, CM_CHG, CM_CROSS };
enum { M_SINGLE, M_RESTART, M_QUEUED };
enum { E_NONE, E_UNSUP, E_REFUSED, E_LIMIT };

#define NF_GRP  1   // dev is a group number (zb action)
#define NF_ARM  2   // `for` armed / heap disarmed
#define NF_LAST 4   // cross: rt holds the last value (float bits)
#define NF_HELD 8   // temp: fired, waits until the value is back past threshold -/+ hyst

// One block. Field use per tag:
//  b1: ep(radio uart)/state/days/filter idx/id/online/up/retain/var-add/any count   b2: ep/ev/qos/on
//  s1: key/name/topic/preset/cmd/text   s2: eq literal/code/set json/payload/var set   s3: proto/mqtt key
//  ir condition: n = IR device id (not dev: au_devs lists zb devices), s1 = state field
//  n: time spec from/at, every s, heap lt, wait s, child index   n2: `for` s, to spec, ble max_age
//  button: b1 = press (0 click 1 double 2 long)   link: b1 = 0 eth / 1 wifi   led: b1 = which, b2 = on (2 toggle)
//  temp trigger/condition: b1 = src (0 board 1 1-Wire), cmp + f = threshold, n = hyst in 0.1 C   night: b2 = on
typedef struct {
    uint8_t tag, cmp, dir, b1;
    uint8_t b2, prop, inst, flag;
    uint8_t numlit, rsv;
    uint16_t s1, s2, s3, kh;
    int32_t n, n2;
    float f;
    uint32_t rt;   // runtime: deadline / last value
    uint64_t dev;
} au_node_t;

typedef struct {
    uint8_t id, on, mode, pslot;
    uint8_t nt, nc, na, ne;
    uint16_t t0, c0, a0, e0, name;
    uint8_t run, step, pend, rate_n, err, waiting, tr_t, tr_c;   // tr_*: trace, AU_TRACE_NONE = none
    uint32_t runs, last, wait_dl, rate_t0, off_until;
    char res[16];
    au_event_t ev;   // context of the current run (templates)
} au_rule_t;
_Static_assert(sizeof(au_rule_t) == 160, "au_rule_t size changed (RAM per rule)");
_Static_assert(T__END <= 32 && AU_K__COUNT <= 32, "tags / kinds fit the masks");

struct au_set {
    uint16_t nr, nn, npend, payload;
    au_rule_t *r;
    au_node_t *nd;
    au_event_t *pev;
    char *pool;
};

extern const au_port_t *au_port;
extern au_set_t *au_S;
extern uint32_t au_drops;
#define AU_P(off) (au_S->pool + (off))
#define AU_CHAIN_MAX 2

bool au_rate_block(au_rule_t *r, uint32_t now);   // automation_limits.c
bool au_cap_take(uint32_t now);
int au_tod(int32_t spec, const struct tm *lt, uint32_t epoch);   // automation_time.c: minute of day, -1 unknown
bool au_window(int32_t from, int32_t to, const struct tm *lt, uint32_t epoch);
uint8_t au_daybit(const struct tm *lt);
bool au_sun(int yday, float lat, float lon, int tz_min, int *rise, int *set);   // automation_sun.c
