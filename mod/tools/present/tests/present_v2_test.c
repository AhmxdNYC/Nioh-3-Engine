// present_v2_test.c - the Present tool's v2 part (call trace, frame observers), the real present.c compiled in. Offline.
#include "../present.c"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_seq[256];
static void Add(const char* s) { strcat_s(g_seq, sizeof g_seq, s); }
static void TBegin(void* x, N3PrCallBuf* c, void* sc, uint32_t m, uint32_t s, uint32_t f, uint32_t d, const void* t, const void* r, const void* p) {
    (void)x; (void)sc; (void)s; (void)f; (void)d; (void)t; (void)r; (void)p;
    c->q[0] = 42; Add(m == N3PR_M_PRESENT ? "b" : "b1");
}
static void TMark(void* x, N3PrCallBuf* c, uint32_t st, uint32_t s, uint32_t f) { (void)x; (void)s; (void)f; CHECK(c->q[0] == 42); Add(st == N3PR_S_OVERLAY ? "o" : "m"); }
static void TResult(void* x, N3PrCallBuf* c, int32_t hr, void* sc) { (void)x; (void)c; (void)sc; Add(hr < 0 ? "R" : "r"); }
static void TEnd(void* x, N3PrCallBuf* c) { (void)x; (void)c; Add("e"); }
static void TNote(void* x, uint32_t m, uint32_t s, const void* o, const void* t, int32_t hr, int32_t h, uint64_t e) {
    (void)x; (void)m; (void)o; (void)t; (void)hr; (void)h; (void)e;
    if (s == N3PR_S_FAULT) *(volatile int*)0 = 1;  // the fault guard
    Add("n");
}
static void Obs(void* x, int32_t ev, int64_t a, int64_t b) {
    char t[32];
    (void)b;
    snprintf(t, sizeof t, "[%s%d:%d]", (const char*)x, (int)ev, (int)a);
    Add(t);
}
static void ObsFault(void* x, int32_t ev, int64_t a, int64_t b) { (void)x; (void)ev; (void)a; (void)b; *(volatile int*)0 = 1; }

static void Call(void) {
    N3PrCallBuf c = {{0}};
    g_api.trace_begin(&c, 0, N3PR_M_PRESENT, 1, 0, 1, 0, 0, 0);
    g_api.trace_mark(&c, N3PR_S_OVERLAY, 1, 0);
    g_api.trace_result(&c, 0, 0);
    g_api.trace_end(&c);
}

static char g_key[48]; static void CtxSet(const char* k, int64_t v) { if (v == 1) strcpy_s(g_key, sizeof g_key, k); }
static void Paced(void) {  // v4: who paces the frames says so; without a v4 Core nothing happens
    static Nioh3CoreApi c;
    g_api.paced("x"); CHECK(!g_key[0]);
    c.version = 4; c.size = sizeof c; c.ctx_set = CtxSet; g_core = &c;
    g_api.paced("x"); CHECK(!strcmp(g_key, N3CTX_PRESENT_PACED)); g_core = 0;
}
int main(void) {
    volatile long gate = 1, og = 0;
    N3PrTrace t = {0, &gate, 0, 0, TBegin, TMark, TResult, TEnd, TNote};
    CHECK(g_api.hdr.version == N3_PRESENT_VERSION && g_api.hdr.size == sizeof g_api);
    Call();
    g_api.trace_note(N3PR_M_HOOK, N3PR_S_SETUP, 0, 0, 0, 0, 0);
    g_api.event(N3PR_EV_FRAME, 1, 0);
    CHECK(!g_seq[0] && !g_api.trace_on() && !g_api.hook_wanted());  // nobody there: nothing runs, no hook asked for
    CHECK(g_api.trace_set(0, "x") == 0);
    CHECK(g_api.trace_set(&t, "Diagnostics") == 1 && g_api.trace_set(&t, "Other") == 0);
    CHECK(g_api.trace_on() && g_api.hook_wanted() && !g_api.trace_passthrough());
    Call();
    CHECK(!strcmp(g_seq, "bore"));
    g_seq[0] = 0; gate = 0;  // the mod is switched off: nothing is traced and the hook is not needed for it
    Call();
    CHECK(!g_seq[0] && !g_api.trace_on() && !g_api.hook_wanted());
    gate = 1;
    {   // switched off in the middle of a call: that call is still closed
        N3PrCallBuf c = {{0}};
        g_api.trace_begin(&c, 0, N3PR_M_PRESENT1, 0, 0, 1, 0, 0, 0);
        gate = 0;
        g_api.trace_end(&c);
        g_api.trace_end(&c);  // twice: ignored
        CHECK(!strcmp(g_seq, "b1e"));
        gate = 1;
    }
    g_seq[0] = 0;
    CHECK(g_api.observer_add(50, Obs, "B", 0, 0, "b") == 1 && g_api.observer_add(10, Obs, "A", 0, 0, "a") == 2);
    CHECK(g_api.observer_add(20, Obs, "G", &og, 1, "g") == 3 && g_api.observer_add(1, 0, 0, 0, 0, "z") == 0);
    g_api.event(N3PR_EV_GAME_FRAME, 7, 0);
    CHECK(!strcmp(g_seq, "[A2:7][B2:7]"));  // order; the gated one is skipped
    gate = 0;
    CHECK(!g_api.hook_wanted());
    og = 1;
    CHECK(g_api.hook_wanted());
    gate = 1;
    g_seq[0] = 0;
    CHECK(g_api.observer_add(0, ObsFault, 0, 0, 0, "bad") == 4);
    g_api.event(N3PR_EV_FRAME, 0, 0);
    g_api.event(N3PR_EV_FRAME, 1, 0);
    CHECK(!strcmp(g_seq, "[A3:0][G3:0][B3:0][A3:1][G3:1][B3:1]") && g_fr[3].c.off);  // a faulting observer never stops the others
    g_api.trace_note(N3PR_M_PRESENT, N3PR_S_FAULT, 0, 0, 0, 0, 0);
    CHECK(!g_api.trace_on() && !g_api.trace_passthrough());  // a faulting trace is off for the session
    g_api.note_present(123);
    CHECK(g_api.last_present() == 123);
    Paced();
    printf("present_v2_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
