// test_hw.c - 0.5.0: gateway device (`gw` trigger / condition, port gw_get), trace (tt / tc), au_engine_check,
// removed pre-release blocks (button temp link led night mqtt_reconnect) rejected, compatibility with v0.4.2 rule files.
#include "harness.h"
#include "cJSON.h"

#define R(body) "{\"v\":1,\"rules\":[" body "]}"
#define LOGDO "\"do\":[{\"a\":\"log\",\"text\":\"fired {{val}}\"}]"

static int perr(const char *json, uint32_t mask, int code, const char *path)
{
    au_err_t e;
    au_set_t *s = compile_s(json, mask, &e);
    int ok = !s && e.code == code && (!path || path_ok(e.path, path));
    if (!ok) fprintf(stderr, "  [%s] want %s %s, got %s path=\"%s\" msg=\"%s\"\n", g_test, au_err_name(code), path ? path : "",
                     s ? "OK" : au_err_name(e.code), e.path, e.msg);
    au_free(s);
    return ok;
}
#define ERR(js, code, path) CHECK(perr(js, AU_BLK_ALL, code, path))
#define OKC(js) do { au_err_t _e; au_set_t *_s = compile_s(js, AU_BLK_ALL, &_e); \
    if (!_s) fprintf(stderr, "  [%s] %s %s %s\n", g_test, au_err_name(_e.code), _e.path, _e.msg); CHECK(_s); au_free(_s); } while (0)

static void ev_gw(const char *key, const char *val, const char *old)
{
    au_event_t e; mkev(&e, AU_SRC_SYS, AU_K_GW);
    snprintf(e.key, sizeof e.key, "%s", key); e.key_h = au_hash(e.key);
    snprintf(e.val, sizeof e.val, "%s", val); snprintf(e.old, sizeof e.old, "%s", old ? old : "");
    gw_put(key, val);
    au_engine_event(&e);
}

TEST(t_parse_gw)
{
    OKC(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"temp\",\"gt\":60,\"for\":30},{\"t\":\"gw\",\"key\":\"eth\",\"eq\":0},"
          "{\"t\":\"gw\",\"key\":\"mqtt\"},{\"t\":\"gw\",\"key\":\"temp2\",\"cross\":5,\"dir\":\"down\"}],"
          "\"if\":[{\"c\":\"gw\",\"key\":\"wlan\",\"eq\":1},{\"c\":\"gw\",\"key\":\"vpn\"},{\"c\":\"gw\",\"key\":\"ap\",\"ne\":1}]," LOGDO "}"));
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"gw\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].key");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"cpu\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].key");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":1}]," LOGDO "}"), AU_E_TYPE, "rules[0].when[0].key");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"temp\",\"gt\":\"x\"}]," LOGDO "}"), AU_E_TYPE, "rules[0].when[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"gw\",\"key\":\"nope\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].if[0].key");
    // gw needs no mask bit
    au_err_t e;
    au_set_t *s = compile_s(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"eth\"}],\"if\":[{\"c\":\"gw\",\"key\":\"temp\",\"gt\":1}]," LOGDO "}"), 0, &e);
    CHECK(s);
    CHECK(au_subs(s) & (1u << AU_K_GW));
    au_free(s);
}

TEST(t_removed_blocks)
{
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"button\"}]," LOGDO "}"), AU_E_UNKNOWN_BLOCK, "rules[0].when[0]");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":60}]," LOGDO "}"), AU_E_UNKNOWN_BLOCK, "rules[0].when[0]");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"link\",\"to\":\"wifi\"}]," LOGDO "}"), AU_E_UNKNOWN_BLOCK, "rules[0].when[0]");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"temp\",\"gt\":1}]," LOGDO "}"), AU_E_UNKNOWN_BLOCK, "rules[0].if[0]");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\",\"on\":true}]}"), AU_E_UNKNOWN_BLOCK, "rules[0].do[0]");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"night\",\"on\":true}]}"), AU_E_UNKNOWN_BLOCK, "rules[0].do[0]");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"mqtt_reconnect\"}]}"), AU_E_UNKNOWN_BLOCK, "rules[0].do[0]");
    CHECK_EQ_INT(AU_BLK_ALL, 0x3F);
}

TEST(t_compat_v042)
{
    size_t n; char *js = read_file(FIXTURE_V042, &n);
    au_err_t e;
    au_set_t *s = au_compile(js, n, &L_SMALL, AU_BLK_ALL, &e);
    CHECK(s); CHECK_EQ_INT(au_rule_count(s), 5);
    CHECK(!(au_subs(s) & (1u << AU_K_GW)));
    au_free(s);
    free(js);
    js = read_file(EXAMPLE_JSON, &n);
    s = au_compile(js, n, &L_SMALL, AU_BLK_ALL, &e);
    if (!s) fprintf(stderr, "  example: %s %s %s\n", au_err_name(e.code), e.path, e.msg);
    CHECK(s); CHECK_EQ_INT(au_rule_count(s), 6);
    CHECK(au_subs(s) & (1u << AU_K_GW));
    au_free(s);
    free(js);
}

TEST(t_gw_num_crossing)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"temp\",\"cross\":60,\"dir\":\"up\"}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"gw\",\"key\":\"temp2\",\"gt\":60}]," LOGDO "}"));
    ev_gw("temp", "59.0", "58.0"); CHECK_EQ_INT(count_res(1, "ok"), 0);
    ev_gw("temp", "61.0", "59.0"); CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK(has_log(1, "fired 61.0"));
    ev_gw("temp", "62.0", "61.0"); CHECK_EQ_INT(count_res(1, "ok"), 1);   // still above: no new crossing
    ev_gw("temp", "59.5", "62.0"); CHECK_EQ_INT(count_res(1, "ok"), 1);   // down: dir up only
    ev_gw("temp", "60.5", "59.5"); CHECK_EQ_INT(count_res(1, "ok"), 2);
    ev_gw("temp", "70.0", ""); CHECK_EQ_INT(count_res(1, "ok"), 2);       // first value: nothing crossed
    CHECK_EQ_INT(count_res(2, "ok"), 0);                                // other key does not match
    // gt (as zb): every reported change above the threshold fires; absent old allowed
    ev_gw("temp2", "59.0", ""); CHECK_EQ_INT(count_res(2, "ok"), 0);
    ev_gw("temp2", "61.0", "59.0"); ev_gw("temp2", "61.5", "61.0"); CHECK_EQ_INT(count_res(2, "ok"), 2);
}

TEST(t_gw_binary)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"eth\",\"eq\":0}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"gw\",\"key\":\"mqtt\"}]," LOGDO "}"));
    ev_gw("eth", "0", "1"); CHECK_EQ_INT(count_res(1, "ok"), 1);
    ev_gw("eth", "1", "0"); CHECK_EQ_INT(count_res(1, "ok"), 1);
    ev_gw("eth", "0", "1"); CHECK_EQ_INT(count_res(1, "ok"), 2);
    // no comparator = any change
    ev_gw("mqtt", "0", "1"); ev_gw("mqtt", "1", "0"); CHECK_EQ_INT(count_res(2, "ok"), 2);
    ev_gw("mqtt", "1", "1"); CHECK_EQ_INT(count_res(2, "ok"), 2);   // same value: no change
    ev_zb(D1, "eth", "0", "1", 0); CHECK_EQ_INT(count_res(1, "ok"), 2);   // zb key with the same name: not gw
}

TEST(t_gw_string_literal)
{
    // issue #357: "eq":"0" must behave as "eq":0 (docs/AUTOMATIONS.md), trigger and condition
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"eth\",\"eq\":\"0\"}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"gw\",\"key\":\"eth\",\"ne\":\"0\"}]," LOGDO "},"
           "{\"id\":3,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"gw\",\"key\":\"eth\",\"eq\":\"0\"}]," LOGDO "}"));
    ev_gw("eth", "1", "0"); CHECK_EQ_INT(count_res(1, "ok"), 0); CHECK_EQ_INT(count_res(2, "ok"), 1);
    ev_gw("eth", "0", "1"); CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK_EQ_INT(count_res(2, "ok"), 1);
    // zb string value keeps exact text compare
    ev_zb(D1, "eth", "0", "1", 0); CHECK_EQ_INT(count_res(1, "ok"), 1);
    ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(count_res(3, "ok"), 1);   // condition: eth is 0
    ev_gw("eth", "1", "0"); clear_rec(); ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(count_res(3, "cond"), 1);
}

TEST(t_gw_for)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"gw\",\"key\":\"temp\",\"gt\":60,\"for\":30}]," LOGDO "}"));
    ev_gw("temp", "61.0", "59.0"); advance(10000); CHECK_EQ_INT(count_res(1, "ok"), 0);
    ev_gw("temp", "58.0", "61.0"); advance(30000); CHECK_EQ_INT(count_res(1, "ok"), 0);   // back under: cancelled
    ev_gw("temp", "62.0", "58.0"); advance(31000); CHECK_EQ_INT(count_res(1, "ok"), 1);   // held 30 s
    CHECK(has_log(1, "fired 62.0"));
    // value changed via getter only (no event) before the deadline: re-read refuses
    ev_gw("temp", "59.0", "62.0"); ev_gw("temp", "63.0", "59.0"); gw_put("temp", "50.0");
    advance(31000); CHECK_EQ_INT(count_res(1, "ok"), 1);
}

TEST(t_gw_condition)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"gw\",\"key\":\"temp\",\"gt\":30},{\"c\":\"gw\",\"key\":\"eth\",\"eq\":1}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"gw\",\"key\":\"temp2\",\"lt\":100}]," LOGDO "},"
           "{\"id\":3,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"gw\",\"key\":\"temp2\"}]," LOGDO "}"));
    ev_sys(AU_K_BOOT, NULL);
    CHECK_EQ_INT(count_res(1, "ok"), 1);
    CHECK_EQ_INT(count_res(2, "cond"), 1);   // temp2 absent -> false
    CHECK_EQ_INT(count_res(3, "cond"), 1);
    gw_put("eth", "0"); gw_put("temp2", "21.5"); clear_rec(); ev_sys(AU_K_BOOT, NULL);
    CHECK_EQ_INT(count_res(1, "cond"), 1); CHECK_EQ_INT(count_res(2, "ok"), 1); CHECK_EQ_INT(count_res(3, "ok"), 1);
    g_port.gw_get = NULL; au_engine_init(&g_port); clear_rec(); ev_sys(AU_K_BOOT, NULL);   // no getter -> false
    CHECK_EQ_INT(count_res(2, "cond"), 1);
}

static int jint(cJSON *o, const char *k) { cJSON *i = cJSON_GetObjectItem(o, k); return cJSON_IsNumber(i) ? i->valueint : -1; }

TEST(t_trace)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"},{\"t\":\"net\",\"state\":\"up\"},{\"t\":\"gw\",\"key\":\"ap\"}],"
           "\"if\":[{\"c\":\"gw\",\"key\":\"temp\",\"gt\":0},{\"c\":\"gw\",\"key\":\"temp2\",\"gt\":30},{\"c\":\"mqtt_up\"}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"every\",\"s\":10}]," LOGDO "}"));
    char out[512];
    au_engine_status_json(out, sizeof out);
    CHECK(!strstr(out, "\"tt\"") && !strstr(out, "\"tc\""));   // never ran: no trace
    ev_gw("ap", "1", "0");   // trigger 2, condition 1 false
    CHECK_EQ_INT(count_res(1, "cond"), 1); CHECK_EQ_INT(g_tt, 2); CHECK_EQ_INT(g_tc, 1);
    au_engine_status_json(out, sizeof out);
    cJSON *a = cJSON_Parse(out), *r1 = cJSON_GetArrayItem(a, 0);
    CHECK_EQ_INT(jint(r1, "tt"), 2); CHECK_EQ_INT(jint(r1, "tc"), 1);
    cJSON_Delete(a);
    gw_put("temp2", "35.0"); ev_sys(AU_K_NET_UP, NULL);   // all held
    CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK_EQ_INT(g_tt, 1); CHECK_EQ_INT(g_tc, AU_TRACE_NONE);
    au_engine_status_json(out, sizeof out);
    a = cJSON_Parse(out); r1 = cJSON_GetArrayItem(a, 0);
    CHECK_EQ_INT(jint(r1, "tt"), 1); CHECK(!cJSON_GetObjectItem(r1, "tc"));
    cJSON_Delete(a);
    au_engine_run(1);   // manual run: no trigger
    CHECK_EQ_INT(g_tt, AU_TRACE_NONE); CHECK_EQ_INT(g_tc, AU_TRACE_NONE);
    au_engine_status_json(out, sizeof out);
    a = cJSON_Parse(out); r1 = cJSON_GetArrayItem(a, 0);
    CHECK(!cJSON_GetObjectItem(r1, "tt")); CHECK(!cJSON_GetObjectItem(r1, "tc"));
    cJSON_Delete(a);
    advance(11000);     // tick trigger: index 0
    CHECK_EQ_INT(count_res(2, "ok"), 1); CHECK_EQ_INT(g_tt, 0);
    // trace survives a reload of the same rule (same id, same logic); a changed rule starts clean (#357)
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}]," LOGDO "}"));
    ev_sys(AU_K_BOOT, NULL);
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}]," LOGDO "}"));
    au_engine_status_json(out, sizeof out);
    a = cJSON_Parse(out); r1 = cJSON_GetArrayItem(a, 0);
    CHECK_EQ_INT(jint(r1, "tt"), 0);
    cJSON_Delete(a);
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"log\",\"text\":\"other\"}]}"));
    au_engine_status_json(out, sizeof out);
    a = cJSON_Parse(out); r1 = cJSON_GetArrayItem(a, 0);
    CHECK(!cJSON_GetObjectItem(r1, "tt"));
    cJSON_Delete(a);
}

TEST(t_trace_queued_chain)
{
    LOAD(R("{\"id\":1,\"mode\":\"queued\",\"when\":[{\"t\":\"boot\"},{\"t\":\"gw\",\"key\":\"ap\"}],\"do\":[{\"a\":\"wait\",\"s\":5}]},"
           "{\"id\":2,\"when\":[{\"t\":\"boot\"},{\"t\":\"rule\",\"id\":1}]," LOGDO "}"));
    ev_sys(AU_K_BOOT, NULL);           // rule 1 waits; rule 2 ran from trigger 0
    CHECK_EQ_INT(g_tt, 0);
    ev_gw("ap", "1", "0");             // queued with trigger 1
    advance(6000);                     // run 1 done -> chain to rule 2 (trigger 1), queued run starts
    const rec_t *r = NULL;
    int k = 0;
    for (const rec_t *x; (x = nth("state", k)); k++) r = x;
    CHECK(r != NULL);
    advance(6000);                     // queued run done: its trace is trigger 1
    char out[512]; au_engine_status_json(out, sizeof out);
    cJSON *a = cJSON_Parse(out);
    CHECK_EQ_INT(jint(cJSON_GetArrayItem(a, 0), "tt"), 1);
    CHECK_EQ_INT(jint(cJSON_GetArrayItem(a, 1), "tt"), 1);   // chained run: the rule trigger index
    CHECK_EQ_INT(count_res(1, "ok"), 2);
    cJSON_Delete(a);
}

TEST(t_check)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"gw\",\"key\":\"temp\",\"gt\":30},"
           "{\"c\":\"any\",\"of\":[{\"c\":\"gw\",\"key\":\"temp2\",\"gt\":30},{\"c\":\"not\",\"of\":{\"c\":\"mqtt_up\"}}]},"
           "{\"c\":\"zb\",\"dev\":\"0x00124b0000000001\",\"key\":\"state\",\"eq\":\"ON\"},{\"c\":\"var\",\"name\":\"x\",\"eq\":1}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"boot\"}]," LOGDO "}"));
    zb_put(D1, "state", "\"ON\"", 5); gw_put("temp2", "21.5");
    char out[512];
    int n = au_engine_check(1, out, sizeof out);
    CHECK(n > 0 && n == (int)strlen(out));
    cJSON *a = cJSON_Parse(out);
    CHECK(cJSON_IsArray(a)); CHECK_EQ_INT(cJSON_GetArraySize(a), 4);
    cJSON *c0 = cJSON_GetArrayItem(a, 0), *c1 = cJSON_GetArrayItem(a, 1), *c2 = cJSON_GetArrayItem(a, 2), *c3 = cJSON_GetArrayItem(a, 3);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItem(c0, "ok")));
    CHECK_STR(cJSON_GetStringValue(cJSON_GetObjectItem(c0, "v")), "40.0");
    CHECK(cJSON_IsFalse(cJSON_GetObjectItem(c1, "ok")));   // 21.5 not > 30, mqtt up -> not false
    cJSON *of = cJSON_GetObjectItem(c1, "of");
    CHECK_EQ_INT(cJSON_GetArraySize(of), 2);
    CHECK_STR(cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetArrayItem(of, 0), "v")), "21.5");
    cJSON *nt = cJSON_GetArrayItem(of, 1);
    CHECK(cJSON_IsFalse(cJSON_GetObjectItem(nt, "ok")));
    cJSON *nof = cJSON_GetObjectItem(nt, "of");
    CHECK_EQ_INT(cJSON_GetArraySize(nof), 1);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetArrayItem(nof, 0), "ok")));
    CHECK(!cJSON_GetObjectItem(cJSON_GetArrayItem(nof, 0), "v"));
    CHECK(cJSON_IsTrue(cJSON_GetObjectItem(c2, "ok")));
    CHECK_STR(cJSON_GetStringValue(cJSON_GetObjectItem(c2, "v")), "\"ON\"");   // escaped literal round-trips
    CHECK(cJSON_IsFalse(cJSON_GetObjectItem(c3, "ok"))); CHECK(!cJSON_GetObjectItem(c3, "v"));
    CHECK_EQ_INT(jint(c3, "i"), 3);
    cJSON_Delete(a);
    CHECK_EQ_INT(count("state"), 0); CHECK_EQ_INT(count("log"), 0);   // nothing ran
    CHECK_EQ_INT(au_engine_check(2, out, sizeof out), 2); CHECK_STR(out, "[]");
    CHECK_EQ_INT(au_engine_check(9, out, sizeof out), -1);
    CHECK_EQ_INT(au_engine_check(1, out, 20), -2); CHECK_STR(out, "");
    CHECK_EQ_INT(au_engine_check(1, NULL, 0), -2);
    // long value is cut to 15 chars
    zb_put(D1, "state", "\"abcdefghijklmnopqrstuvwxyz\"", 5);
    au_engine_check(1, out, sizeof out);
    a = cJSON_Parse(out);
    const char *v = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetArrayItem(a, 2), "v"));
    CHECK(v && strlen(v) == 15);
    cJSON_Delete(a);
}

int main(void)
{
    set_tz("UTC0");
    RUN(t_parse_gw);
    RUN(t_removed_blocks);
    RUN(t_compat_v042);
    RUN(t_gw_num_crossing);
    RUN(t_gw_binary);
    RUN(t_gw_string_literal);
    RUN(t_gw_for);
    RUN(t_gw_condition);
    RUN(t_trace);
    RUN(t_trace_queued_chain);
    RUN(t_check);
    return finish("test_hw");
}
