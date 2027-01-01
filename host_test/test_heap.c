// test_heap.c - transient heap of au_compile (issue #9): peak, growth with file size, no leaks on any path.
// The engine and cJSON are built with -include track.h (libengine_track.a); this file is not.
#include "harness.h"
#include "cJSON.h"

typedef struct { size_t n, pad; } hd_t;
static size_t s_live, s_peak, s_items, s_peak_items, s_fail_at, s_nalloc;
void *tm_malloc(size_t n)
{
    if (s_fail_at && ++s_nalloc == s_fail_at) return NULL;
    hd_t *h = (malloc)(sizeof *h + n);
    if (!h) return NULL;
    h->n = n;
    s_live += n;
    if (n == sizeof(cJSON)) s_items++;
    if (s_live > s_peak) { s_peak = s_live; s_peak_items = s_items; }
    return h + 1;
}
void *tm_calloc(size_t a, size_t b)
{
    void *p = tm_malloc(a * b);
    if (p) memset(p, 0, a * b);
    return p;
}
void tm_free(void *p)
{
    if (!p) return;
    hd_t *h = (hd_t *)p - 1;
    s_live -= h->n;
    if (h->n == sizeof(cJSON)) s_items--;
    (free)(h);
}
void *tm_realloc(void *p, size_t n)
{
    if (!p) return tm_malloc(n);
    hd_t *h = (hd_t *)p - 1;
    void *q = tm_malloc(n);   // old and new block live together, like a non-growing heap
    if (!q) return NULL;
    memcpy(q, p, h->n < n ? h->n : n);
    tm_free(p);
    return q;
}

static char g_buf[8192];
// nr rules x (2 triggers + 1 condition + 2 actions)
static size_t fixture(int nr)
{
    size_t o = (size_t)snprintf(g_buf, sizeof g_buf, "{\"v\":1,\"rules\":[");
    for (int i = 0; i < nr; i++)
        o += (size_t)snprintf(g_buf + o, sizeof g_buf - o, "%s{\"id\":%d,\"name\":\"Rule %d\",\"when\":[{\"t\":\"boot\"},{\"t\":\"heap\",\"lt\":20000}],"
                             "\"if\":[{\"c\":\"mqtt_up\"}],\"do\":[{\"a\":\"log\",\"text\":\"r%d\"},{\"a\":\"log\",\"text\":\"b\"}]}",
                             i ? "," : "", i + 1, i + 1, i);
    o += (size_t)snprintf(g_buf + o, sizeof g_buf - o, "]}");
    return o;
}

typedef struct { size_t set, peak; int ok; } meas_t;
// peak in ESP32 terms: a cJSON item is 40 B there
static meas_t measure(const char *j, size_t n, au_err_t *e)
{
    au_limits_t l = AU_LIMITS_SMALL;
    meas_t m = {0, 0, 0};
    size_t base = s_live;
    s_peak = s_live;
    s_peak_items = s_items;
    au_set_t *s = au_compile(j, n, &l, 0xFFFFFFFFu, e);
    m.peak = s_peak - base - s_peak_items * (sizeof(cJSON) - 40);
    m.set = s_live - base;
    m.ok = s != NULL;
    au_free(s);
    CHECK_EQ_INT(s_live, base);   // nothing leaked
    return m;
}

TEST(t_peak)
{
    au_err_t e;
    size_t n16 = fixture(16);
    meas_t a = measure(g_buf, n16, &e);
    CHECK(a.ok);
    size_t n8 = fixture(8);
    meas_t b = measure(g_buf, n8, &e);
    CHECK(b.ok);
    printf("  16 rules: json %zu B, set %zu B, peak %zu B; 8 rules: json %zu B, set %zu B, peak %zu B\n", n16, a.set, a.peak,
           n8, b.set, b.peak);
    CHECK(a.peak <= 16 * 1024);
    CHECK(a.peak <= a.set * 5 / 2 + 2048);
    // only one rule's tree is live: the peak grows like working copy + final set (2 x set), not with the JSON tree
    CHECK(a.peak - b.peak <= 2 * (a.set - b.set) + 1024);
}

TEST(t_no_leak_on_errors)
{
    static const char *bad[] = {
        "{\"v\":1,\"rules\":[{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"log\",\"text\":\"x\"}]},{\"id\":2,", // truncated
        "{\"v\":1,\"rules\":[{\"id\":1,\"when\":[{\"t\":\"nope\"}],\"do\":[{\"a\":\"log\",\"text\":\"x\"}]}]}",          // unknown block
        "{\"v\":1,\"rules\":[{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"log\",\"text\":\"x\"}]},{\"id\":1,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"log\",\"text\":\"x\"}]}]}",
        "{\"v\":2,\"rules\":[]}",
        "{\"v\":1,\"rules\":{}}",
        "[1,2]",
        "{\"v\":1,\"rules\":[1,]}",
    };
    au_err_t e;
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        meas_t m = measure(bad[i], strlen(bad[i]), &e);
        CHECK(!m.ok && e.code);
    }
    // bad JSON in the middle of the rules array
    size_t n = fixture(16);
    char *mid = strstr(g_buf, "\"id\":10,");
    mid[5] = '?';
    meas_t m = measure(g_buf, n, &e);
    CHECK(!m.ok);
    CHECK_EQ_INT(e.code, AU_E_JSON);
    // too many rules
    n = fixture(17);
    m = measure(g_buf, n, &e);
    CHECK(!m.ok);
    CHECK_EQ_INT(e.code, AU_E_LIMIT);
    CHECK_STR(e.path, "rules");
    // string pool full: long names
    n = (size_t)snprintf(g_buf, sizeof g_buf, "{\"v\":1,\"rules\":[");
    for (int i = 0; i < 16; i++)
        n += (size_t)snprintf(g_buf + n, sizeof g_buf - n, "%s{\"id\":%d,\"when\":[{\"t\":\"boot\"}],\"do\":[{\"a\":\"log\",\"text\":\"a%080d\"},"
                             "{\"a\":\"log\",\"text\":\"b%080d\"},{\"a\":\"log\",\"text\":\"c%080d\"}]}",
                             i ? "," : "", i + 1, i, i, i);
    n += (size_t)snprintf(g_buf + n, sizeof g_buf - n, "]}");
    m = measure(g_buf, n, &e);
    CHECK(!m.ok);
    CHECK_EQ_INT(e.code, AU_E_LIMIT);
    CHECK_STR(e.msg, "string pool full");
}

TEST(t_no_leak_on_nomem)
{
    size_t n = fixture(16), k;
    au_err_t e;
    for (k = 1; k < 2000; k++) {   // fail the k-th allocation: clean error, nothing left behind
        s_fail_at = k;
        s_nalloc = 0;
        meas_t m = measure(g_buf, n, &e);
        s_fail_at = 0;
        if (m.ok) break;
        CHECK(e.code == AU_E_NOMEM);   // never "bad JSON" for a valid file (first parsing pass included)
    }
    CHECK(k < 2000);
}

int main(void)
{
    RUN(t_peak);
    RUN(t_no_leak_on_errors);
    RUN(t_no_leak_on_nomem);
    return finish("test_heap");
}
