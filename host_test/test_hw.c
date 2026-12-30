// test_hw.c - 0.5.0 blocks: button / temp / link triggers, temp condition, led / night / mqtt_reconnect actions,
// trace (tt / tc), au_engine_check, AU_BLK_HW, compatibility with v0.4.2 rule files.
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

static void ev_temp(uint8_t src, const char *v)
{
    au_event_t e; mkev(&e, AU_SRC_SYS, AU_K_TEMP); e.ep = src;
    snprintf(e.val, sizeof e.val, "%s", v);
    au_engine_event(&e);
}

TEST(t_parse_new_blocks)
{
    OKC(R("{\"id\":1,\"when\":[{\"t\":\"button\"},{\"t\":\"button\",\"press\":\"double\"},{\"t\":\"button\",\"press\":\"long\"},"
          "{\"t\":\"link\",\"to\":\"wifi\"}]," LOGDO "}"));
    OKC(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":60},{\"t\":\"temp\",\"src\":\"1w\",\"lt\":-5.5,\"hyst\":0.1,\"for\":30},"
          "{\"t\":\"temp\",\"lt\":10,\"hyst\":10}],\"if\":[{\"c\":\"temp\",\"src\":\"1w\",\"le\":30},{\"c\":\"temp\",\"gt\":0}],"
          "\"do\":[{\"a\":\"led\",\"on\":true},{\"a\":\"led\",\"led\":\"pwr\",\"on\":\"toggle\"},{\"a\":\"led\",\"led\":\"mode\",\"on\":false},"
          "{\"a\":\"night\",\"on\":true},{\"a\":\"mqtt_reconnect\"}]}"));
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"button\",\"press\":\"triple\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].press");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"button\",\"press\":1}]," LOGDO "}"), AU_E_TYPE, "rules[0].when[0].press");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"link\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].to");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"link\",\"to\":\"ppp\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].to");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"ge\":5}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":5,\"lt\":1}]," LOGDO "}"), AU_E_FIELD, NULL);
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":\"5\"}]," LOGDO "}"), AU_E_TYPE, "rules[0].when[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":500}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"src\":\"cpu\",\"gt\":5}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].src");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":5,\"hyst\":0}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].hyst");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":5,\"hyst\":11}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].hyst");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":5,\"hyst\":true}]," LOGDO "}"), AU_E_TYPE, "rules[0].when[0].hyst");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"button\",\"for\":5}]," LOGDO "}"), AU_E_FIELD, "rules[0].when[0].for");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"temp\",\"eq\":5}]," LOGDO "}"), AU_E_FIELD, "rules[0].if[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"temp\"}]," LOGDO "}"), AU_E_FIELD, "rules[0].if[0].gt");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\"}]}"), AU_E_FIELD, "rules[0].do[0].on");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\",\"led\":\"red\",\"on\":true}]}"), AU_E_FIELD, "rules[0].do[0].led");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\",\"on\":\"blink\"}]}"), AU_E_FIELD, "rules[0].do[0].on");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\",\"on\":1}]}"), AU_E_TYPE, "rules[0].do[0].on");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"night\"}]}"), AU_E_FIELD, "rules[0].do[0].on");
    ERR(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"night\",\"on\":\"toggle\"}]}"), AU_E_TYPE, "rules[0].do[0].on");
}

TEST(t_blk_hw)
{
    const uint32_t nohw = AU_BLK_ALL & ~AU_BLK_HW;
    CHECK(perr(R("{\"id\":1,\"when\":[{\"t\":\"button\"}]," LOGDO "}"), nohw, AU_E_UNSUPPORTED, "rules[0].when[0]"));
    CHECK(perr(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":1}]," LOGDO "}"), nohw, AU_E_UNSUPPORTED, "rules[0].when[0]"));
    CHECK(perr(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"temp\",\"gt\":1}]," LOGDO "}"), nohw, AU_E_UNSUPPORTED, "rules[0].if[0]"));
    CHECK(perr(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\",\"on\":true}]}"), nohw, AU_E_UNSUPPORTED, "rules[0].do[0]"));
    CHECK(perr(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"night\",\"on\":true}]}"), nohw, AU_E_UNSUPPORTED, "rules[0].do[0]"));
    CHECK(perr(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"mqtt_reconnect\"}]}"), AU_BLK_ALL & ~AU_BLK_MQTT,
               AU_E_UNSUPPORTED, "rules[0].do[0]"));
    au_err_t e;   // link is an engine block (no mask bit), mqtt_reconnect needs only MQTT
    au_set_t *s = compile_s(R("{\"id\":1,\"when\":[{\"t\":\"link\",\"to\":\"eth\"}],\"do\":[{\"a\":\"mqtt_reconnect\"}]}"), AU_BLK_MQTT, &e);
    CHECK(s); au_free(s);
}

TEST(t_compat_v042)
{
    size_t n; char *js = read_file(FIXTURE_V042, &n);
    au_err_t e;
    au_set_t *s = au_compile(js, n, &L_SMALL, AU_BLK_ALL, &e);
    CHECK(s); CHECK_EQ_INT(au_rule_count(s), 5);
    CHECK_EQ_INT(au_button_presses(s), 0);
    uint32_t m = au_subs(s);
    CHECK(!(m & (1u << AU_K_BUTTON | 1u << AU_K_TEMP | 1u << AU_K_LINK)));
    au_free(s);
    // a v0.4.2 file compiles with the v0.4.2 mask too (no HW bit)
    s = au_compile(js, n, &L_SMALL, 0x3F, &e);
    CHECK(s); CHECK_EQ_INT(au_rule_count(s), 5); au_free(s);
    free(js);
    js = read_file(EXAMPLE_JSON, &n);
    s = au_compile(js, n, &L_SMALL, AU_BLK_ALL, &e);
    CHECK(s); CHECK_EQ_INT(au_rule_count(s), 6);
    m = au_subs(s);
    CHECK(m & (1u << AU_K_BUTTON)); CHECK(m & (1u << AU_K_TEMP)); CHECK(m & (1u << AU_K_LINK));
    CHECK_EQ_INT(au_button_presses(s), AU_PRESS_DOUBLE);
    au_free(s);
    CHECK(!au_compile(js, n, &L_SMALL, AU_BLK_ALL & ~AU_BLK_HW, &e));
    CHECK_EQ_INT(e.code, AU_E_UNSUPPORTED); CHECK(path_ok(e.path, "rules[5].when[0]"));
    free(js);
}

TEST(t_button_filter)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"button\"}]," LOGDO "},{\"id\":2,\"when\":[{\"t\":\"button\",\"press\":\"long\"}]," LOGDO "},"
           "{\"id\":3,\"when\":[{\"t\":\"button\",\"press\":\"double\"}]," LOGDO "}"));
    ev_sys(AU_K_BUTTON, "click");
    CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK_EQ_INT(count_res(2, "ok"), 0); CHECK_EQ_INT(count_res(3, "ok"), 0);
    ev_sys(AU_K_BUTTON, "\"long\"");   // JSON-quoted text works too
    CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK_EQ_INT(count_res(2, "ok"), 1);
    ev_sys(AU_K_BUTTON, "double");
    CHECK_EQ_INT(count_res(3, "ok"), 1); CHECK_EQ_INT(count_res(1, "ok"), 1);
    ev_sys(AU_K_BUTTON, "clic"); ev_sys(AU_K_BUTTON, "");
    CHECK_EQ_INT(count("state"), 3);
    CHECK(has_log(1, "fired click"));
    CHECK_EQ_INT(au_button_presses(NULL), 0);
}

TEST(t_link_trigger)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"link\",\"to\":\"wifi\"}]," LOGDO "},{\"id\":2,\"when\":[{\"t\":\"link\",\"to\":\"eth\"}]," LOGDO "}"));
    ev_sys(AU_K_LINK, "wifi"); CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK_EQ_INT(count_res(2, "ok"), 0);
    ev_sys(AU_K_LINK, "eth"); CHECK_EQ_INT(count_res(1, "ok"), 1); CHECK_EQ_INT(count_res(2, "ok"), 1);
    ev_sys(AU_K_NET_UP, "eth"); CHECK_EQ_INT(count("state"), 2);
}

TEST(t_temp_hysteresis)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":60,\"hyst\":2}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"temp\",\"src\":\"1w\",\"lt\":5}]," LOGDO "}"));
    ev_temp(0, "55.0"); CHECK_EQ_INT(count_res(1, "ok"), 0);
    ev_temp(0, "60.0"); CHECK_EQ_INT(count_res(1, "ok"), 0);   // gt: equal is not over
    ev_temp(0, "60.5"); CHECK_EQ_INT(count_res(1, "ok"), 1);
    CHECK(has_log(1, "fired 60.5"));
    ev_temp(0, "65.0"); ev_temp(0, "61.0"); CHECK_EQ_INT(count_res(1, "ok"), 1);   // no re-fire while above
    ev_temp(0, "59.0"); ev_temp(0, "62.0"); CHECK_EQ_INT(count_res(1, "ok"), 1);   // 59 > 60-2: not re-armed
    ev_temp(0, "58.0"); ev_temp(0, "60.1"); CHECK_EQ_INT(count_res(1, "ok"), 2);   // 58 <= thr-hyst: re-armed
    ev_temp(1, "70.0"); CHECK_EQ_INT(count_res(1, "ok"), 2);                       // other source
    CHECK_EQ_INT(count_res(2, "ok"), 0);
    ev_temp(1, "4.9"); CHECK_EQ_INT(count_res(2, "ok"), 1);   // lt, default hyst 1.0
    ev_temp(1, "5.5"); ev_temp(1, "4.0"); CHECK_EQ_INT(count_res(2, "ok"), 1);
    ev_temp(1, "6.0"); ev_temp(1, "4.0"); CHECK_EQ_INT(count_res(2, "ok"), 2);
    ev_temp(1, "bad"); ev_temp(1, ""); CHECK_EQ_INT(count_res(2, "ok"), 2);
}

TEST(t_temp_for)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"temp\",\"gt\":60,\"for\":30}]," LOGDO "}"));
    g_temp[0] = 61;
    ev_temp(0, "61.0"); advance(20000);
    ev_temp(0, "59.5");          // back under: `for` cancelled
    advance(20000); CHECK_EQ_INT(count_res(1, "ok"), 0);
    ev_temp(0, "61.0"); advance(15000); ev_temp(0, "62.0"); advance(16000);
    CHECK_EQ_INT(count_res(1, "ok"), 1);   // 30 s since the first sample over the threshold
    CHECK(has_log(1, "fired 61.0"));       // the value re-read at expiry
    CHECK_EQ_INT(g_tt, 0);
    ev_temp(0, "63.0"); advance(40000); CHECK_EQ_INT(count_res(1, "ok"), 1);   // held: no re-fire
    ev_temp(0, "58.0"); ev_temp(0, "61.0");
    g_t_ok[0] = false; advance(31000);     // sensor gone at expiry: no fire
    CHECK_EQ_INT(count_res(1, "ok"), 1);
}

TEST(t_temp_condition)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"temp\",\"src\":\"1w\",\"lt\":25},{\"c\":\"temp\",\"ge\":40}]," LOGDO "}"));
    ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(count_res(1, "ok"), 1);
    g_temp[0] = 39.9f; ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(count_res(1, "cond"), 1);
    g_temp[0] = 45; g_t_ok[1] = false;     // 1-Wire missing -> false
    ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(count_res(1, "cond"), 2);
    g_t_ok[1] = true; g_port.temp_get = NULL;   // no port function -> false
    ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(count_res(1, "cond"), 3);
}

TEST(t_hw_actions)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"led\",\"on\":true},{\"a\":\"led\",\"led\":\"pwr\",\"on\":\"toggle\"},"
           "{\"a\":\"led\",\"led\":\"mode\",\"on\":false},{\"a\":\"night\",\"on\":true},{\"a\":\"mqtt_reconnect\"}]}"));
    ev_sys(AU_K_BOOT, NULL);
    const rec_t *r;
    r = nth("led", 0); CHECK(r && r->ep == 0 && !strcmp(r->a, "on"));
    r = nth("led", 1); CHECK(r && r->ep == 1 && !strcmp(r->a, "toggle"));
    r = nth("led", 2); CHECK(r && r->ep == 2 && !strcmp(r->a, "off"));
    r = nth("night", 0); CHECK(r && r->ep == 1);
    CHECK_EQ_INT(count("mqtt_rc"), 1);
    CHECK_EQ_INT(count_res(1, "ok"), 1);
    g_hw_rc = -1; ev_sys(AU_K_BOOT, NULL);   // board without the LED: refused
    CHECK_EQ_INT(count_res(1, "err:refused"), 1);
    g_hw_rc = 0; g_port.led = NULL; ev_sys(AU_K_BOOT, NULL);
    CHECK_EQ_INT(count_res(1, "err:unsupported"), 1);
}

static int jint(cJSON *o, const char *k) { cJSON *i = cJSON_GetObjectItem(o, k); return cJSON_IsNumber(i) ? i->valueint : -1; }

TEST(t_trace)
{
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"},{\"t\":\"net\",\"state\":\"up\"},{\"t\":\"button\"}],"
           "\"if\":[{\"c\":\"temp\",\"gt\":0},{\"c\":\"temp\",\"src\":\"1w\",\"gt\":30},{\"c\":\"mqtt_up\"}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"every\",\"s\":10}]," LOGDO "}"));
    char out[512];
    au_engine_status_json(out, sizeof out);
    CHECK(!strstr(out, "\"tt\"") && !strstr(out, "\"tc\""));   // never ran: no trace
    ev_sys(AU_K_BUTTON, "click");   // trigger 2, condition 1 false
    CHECK_EQ_INT(count_res(1, "cond"), 1); CHECK_EQ_INT(g_tt, 2); CHECK_EQ_INT(g_tc, 1);
    au_engine_status_json(out, sizeof out);
    cJSON *a = cJSON_Parse(out), *r1 = cJSON_GetArrayItem(a, 0);
    CHECK_EQ_INT(jint(r1, "tt"), 2); CHECK_EQ_INT(jint(r1, "tc"), 1);
    cJSON_Delete(a);
    g_temp[1] = 35; ev_sys(AU_K_NET_UP, NULL);   // all held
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
    // trace survives a reload of the same rule id
    g_temp[1] = 10; ev_sys(AU_K_BOOT, NULL); CHECK_EQ_INT(g_tc, 1);
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}]," LOGDO "}"));
    au_engine_status_json(out, sizeof out);
    a = cJSON_Parse(out); r1 = cJSON_GetArrayItem(a, 0);
    CHECK_EQ_INT(jint(r1, "tt"), 0); CHECK_EQ_INT(jint(r1, "tc"), 1);
    cJSON_Delete(a);
}

TEST(t_trace_queued_chain)
{
    LOAD(R("{\"id\":1,\"mode\":\"queued\",\"when\":[{\"t\":\"boot\"},{\"t\":\"button\"}],\"do\":[{\"a\":\"wait\",\"s\":5}]},"
           "{\"id\":2,\"when\":[{\"t\":\"boot\"},{\"t\":\"rule\",\"id\":1}]," LOGDO "}"));
    ev_sys(AU_K_BOOT, NULL);           // rule 1 waits; rule 2 ran from trigger 0
    CHECK_EQ_INT(g_tt, 0);
    ev_sys(AU_K_BUTTON, "click");      // queued with trigger 1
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
    LOAD(R("{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"if\":[{\"c\":\"temp\",\"gt\":30},"
           "{\"c\":\"any\",\"of\":[{\"c\":\"temp\",\"src\":\"1w\",\"gt\":30},{\"c\":\"not\",\"of\":{\"c\":\"mqtt_up\"}}]},"
           "{\"c\":\"zb\",\"dev\":\"0x00124b0000000001\",\"key\":\"state\",\"eq\":\"ON\"},{\"c\":\"var\",\"name\":\"x\",\"eq\":1}]," LOGDO "},"
           "{\"id\":2,\"when\":[{\"t\":\"boot\"}]," LOGDO "}"));
    zb_put(D1, "state", "\"ON\"", 5);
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
    RUN(t_parse_new_blocks);
    RUN(t_blk_hw);
    RUN(t_compat_v042);
    RUN(t_button_filter);
    RUN(t_link_trigger);
    RUN(t_temp_hysteresis);
    RUN(t_temp_for);
    RUN(t_temp_condition);
    RUN(t_hw_actions);
    RUN(t_trace);
    RUN(t_trace_queued_chain);
    RUN(t_check);
    return finish("test_hw");
}
