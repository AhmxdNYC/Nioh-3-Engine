// probe_calc_test.c - the Probe tool through its published table (probe.c itself, fake Core) and the slot rule. No game.
#include <stdio.h>
#include <string.h>
#include "../probe.c"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static const N3ProbeApi* g_pub;
static int Publish(const char* name, uint32_t ver, const void* t, uint32_t size, const char* owner) {
    (void)owner;
    if (strcmp(name, "probe") || ver != N3_PROBE_VERSION || size != sizeof(N3ProbeApi)) return 0;
    g_pub = (const N3ProbeApi*)t;
    return 1;
}
static void* Any(void) { return NULL; }

int main(void) {
    static Nioh3CoreApi core;
    static N3ProbeFeed f1 = {N3_SVC_HDR(N3ProbeFeed, 1)}, f2 = {N3_SVC_HDR(N3ProbeFeed, 1)}, old = {{8, 1}};
    static N3ProbeSink s1 = {N3_SVC_HDR(N3ProbeSink, 1)};
    static N3ProbeFeed grown = {{sizeof(N3ProbeFeed) + 64, 2}};
    CHECK(Nioh3Mod_Init(NULL) == 0);
    core.version = 4;
    core.size = sizeof core;
    core.svc_publish = Publish;
    core.svc_get = (const void* (*)(const char*, uint32_t, uint32_t*))Any;
    CHECK(Nioh3Mod_Init(&core) == 7);
    CHECK(g_pub && g_pub->hdr.size == sizeof(N3ProbeApi));
    if (!g_pub) return 1;
    CHECK(!g_pub->feed() && !g_pub->sink());          // nobody there: NULL, not an error
    CHECK(!g_pub->feed_set(NULL, "A"));
    CHECK(!g_pub->feed_set(&f1, NULL));
    CHECK(!g_pub->feed_set(&old, "A") && !g_pub->feed());  // a table shorter than version 1 is never handed out
    CHECK(g_pub->feed_set(&f1, "A") && g_pub->feed() == &f1);
    CHECK(g_pub->feed_set(&f1, "A") == 1);            // the same table again
    CHECK(!g_pub->feed_set(&f2, "B") && g_pub->feed() == &f1);  // the first owner keeps the slot
    CHECK(!g_pub->sink());                            // the two slots are independent
    CHECK(g_pub->sink_set(&s1, "D") && g_pub->sink() == &s1);
    CHECK(PbTake(NULL, &grown, (uint32_t)sizeof(N3ProbeFeed)) == 1);  // a newer, longer table is fine
    {  // parts: in the order they came, each once, no more than there is room for
        static N3ProbePart p[N3_PROBE_PARTS + 1], tiny = {{8, 1}};
        for (int i = 0; i <= N3_PROBE_PARTS; ++i) p[i].hdr.size = (uint32_t)sizeof p[i], p[i].hdr.version = 1;
        CHECK(!g_pub->part(0) && !g_pub->part(-1) && !g_pub->part_add(NULL, "A") && !g_pub->part_add(&p[0], NULL) && !g_pub->part_add(&tiny, "A"));
        CHECK(g_pub->part_add(&p[0], "A") && g_pub->part_add(&p[1], "B") && g_pub->part_add(&p[0], "A"));
        CHECK(g_pub->part(0) == &p[0] && g_pub->part(1) == &p[1] && !g_pub->part(2));
        for (int i = 2; i < N3_PROBE_PARTS; ++i) CHECK(g_pub->part_add(&p[i], "C"));
        CHECK(!g_pub->part_add(&p[N3_PROBE_PARTS], "D") && g_pub->part_add(&p[N3_PROBE_PARTS - 1], "C") && !g_pub->part(N3_PROBE_PARTS));
    }
    printf("probe_calc_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
