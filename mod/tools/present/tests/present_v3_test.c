// present_v3_test.c - the Present tool's v3 clients with the real present.c: exactly-once submits, faulting, slow and busy clients,
// late clients, state. The order of a whole session is present_sites_test.c. Offline; ends with the cost per call on this PC.
#define PR_DRAW_WAIT_MS 400  // a busy PC must not fail the "waits a little" checks
#include "../present.c"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char g_seq[512], g_logged[4096];
static void Add(const char* s) { strcat_s(g_seq, sizeof g_seq, s); }
static int Seq(const char* want) {
    const int ok = !strcmp(g_seq, want);
    if (!ok) printf("  got \"%s\"\n  not \"%s\"\n", g_seq, want);
    g_seq[0] = 0;
    return ok;
}
static void CoreLog(const char* tag, int lvl, const char* fmt, ...) {
    char b[400];
    va_list a;
    (void)tag; (void)lvl;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    if (strlen(g_logged) + strlen(b) + 2 < sizeof g_logged) { strcat_s(g_logged, sizeof g_logged, b); strcat_s(g_logged, sizeof g_logged, "\n"); }
}

// queues and lists: a list is a pointer to its letter
static char g_l[] = "abcdefgh", g_own[] = "xyz";
static void Hook(void* q, uint32_t n, void* const* l);
typedef struct { void** vt; const char* name; } Queue;
static void* g_vt[40];
static Queue Q = {g_vt, ""}, Q2 = {g_vt, "2"};
static int g_driverFault;
static void D3d(void* q, uint32_t n, void* const* l) {  // "[ab]" on Q, "2[ab]" on Q2
    char t[40] = {0};
    int k = 0;
    if (g_driverFault) *(volatile int*)0 = 1;
    for (uint32_t i = 0; i < n && k < 30; ++i) t[k++] = *(const char*)l[i];
    Add(((Queue*)q)->name); Add("["); Add(t); Add("]");
}
static uint32_t g_hookFlags = N3PR_SF_GAME;
static void Hook(void* q, uint32_t n, void* const* l) { g_api.queue_submit(q, n, l, 0, g_hookFlags, D3d); }
static void Game(int n) {
    void* l[8];
    for (int i = 0; i < n; ++i) l[i] = &g_l[i];
    ((N3PrEclFn)g_vt[10])(&Q, (uint32_t)n, l);
}

// a client that does what its script says: letters a-h = the call's lists, xyz = own; ',' = a new submit(); '!' = fault;
// '2' = the next submit on another queue; 'v' = the next one through the queue's vtable instead of submit()
typedef struct { const char* id; const char* script; int32_t handle, offs; } Client;
static void Play(const char* s) {
    void* l[16];
    uint32_t n = 0;
    void* q = &Q;
    int v = 0;
    for (;; ++s) {
        if (*s >= 'a' && *s <= 'h') l[n++] = &g_l[*s - 'a'];
        else if (*s >= 'x' && *s <= 'z') l[n++] = &g_own[*s - 'x'];
        else if (*s == '2') q = &Q2;
        else if (*s == 'v') v = 1;
        else {
            if (n) (v ? (N3PrEclFn)g_vt[10] : g_api.submit)(q, n, l);
            n = 0;
            q = &Q;
            v = 0;
            if (*s == '!') *(volatile int*)0 = 1;
            if (!*s) return;
        }
    }
}
static void ClientSubmit(void* x, const N3PrSubmit* s) {
    Client* c = (Client*)x;
    Add(c->id); Add("(");
    if (s->flags & N3PR_SF_NESTED) Add("n");
    else Play(c->script);
    Add(")");
}
static void ClientOff(void* x, int32_t why) { if (why == N3PR_OFF_FAULT) ++((Client*)x)->offs; }
static int32_t AddSubmit(Client* c, int32_t order, uint32_t flags, volatile long* gate) {
    N3PrSubmitClient in = {sizeof in, order, ClientSubmit, ClientOff, c, gate, flags, 0};
    return c->handle = g_api.submit_add(&in, c->id);
}
static void Submits(void) {
    static Client A = {"A", ""}, B = {"B", ""};
    static volatile long gateB = 1;
    N3PrState st;
    N3PrSubmitClient bad = {8, 0, ClientSubmit, 0, 0, 0, 0, 0};
    g_vt[10] = (void*)Hook;
    Game(2);
    CHECK(Seq("[ab]"));  // no client
    CHECK(!g_api.submit_add(0, "x") && !g_api.submit_add(&bad, "x"));
    CHECK(!g_api.hook_wanted());
    CHECK(AddSubmit(&A, 10, N3PR_CF_HOOK, 0) == 1 && g_api.hook_wanted());
    Game(3);
    CHECK(Seq("A()[abc]"));  // looks only
    A.script = "xabcy"; Game(3); CHECK(Seq("A([xabcy])"));
    A.script = "x,abc,y"; Game(3); CHECK(Seq("A([x][abc][y])"));
    A.script = "a,x,bc"; Game(3); CHECK(Seq("A([a][x][bc])"));
    A.script = "ab"; Game(3); CHECK(Seq("A([ab])[c]"));  // the rest is submitted for it
    A.script = "2x,2y,abc"; Game(3); CHECK(Seq("A(2[x]2[y][abc])"));
    A.script = "abc,abc,xa"; Game(3); CHECK(Seq("A([abc])"));  // twice: dropped
    A.script = "b,ac,2abc"; Game(3); CHECK(Seq("A()[abc]"));   // out of order, another queue: dropped, then submitted
    g_api.state(&st, sizeof st);
    CHECK(st.bad_submits == 5);
    A.script = "vabc"; Game(3); CHECK(Seq("A([abc])"));  // the queue itself with the call's lists: still once
    A.script = "v2x,abc"; Game(3); CHECK(Seq("A(2[x][abc])"));  // a nested call; A did not ask for them
    A.script = "x"; Game(0); CHECK(Seq("A([x])"));
    A.script = ""; Game(0); CHECK(Seq("A()[]"));
    // two clients: lower order outside, whatever the add order
    CHECK(AddSubmit(&B, 5, N3PR_CF_NESTED | N3PR_CF_GAME_ONLY, &gateB) == 2);
    B.script = "xab"; A.script = "yxab"; Game(2); CHECK(Seq("B(A([yxab]))"));
    B.script = "a,b"; A.script = ""; Game(2); CHECK(Seq("B(A()[a]A()[b])"));
    B.script = "a"; Game(2); CHECK(Seq("B(A()[a])A()[b]"));
    B.script = ""; A.script = "v2x,ab"; Game(2); CHECK(Seq("B()A(B(n)2[x][ab])"));
    A.script = ""; g_hookFlags = 0; Game(2); CHECK(Seq("A()[ab]")); g_hookFlags = N3PR_SF_GAME;  // B wants the game's only
    gateB = 0; Game(1); CHECK(Seq("A()[a]")); gateB = 1;
    // a driver fault is not the client's: it goes on to the game's handler, and the next call works
    A.script = "ab"; B.script = "ab"; g_driverFault = 1;
    { int caught = 0; __try { Game(2); } __except (EXCEPTION_EXECUTE_HANDLER) { caught = 1; } CHECK(caught && !t_sub.level && !t_sub.in_d3d); }
    g_driverFault = 0; g_seq[0] = 0;
    Game(2); CHECK(Seq("B(A([ab]))") && !A.offs && !B.offs);
    // a faulting client: before, in the middle of and after its submit. Nothing is lost or doubled, the other one stays
    A.script = "";
    B.script = "a,!"; Game(3); CHECK(Seq("B(A()[a]A()[bc]") && B.offs == 1);
    Game(2); CHECK(Seq("A()[ab]"));
    { static Client C = {"C", "!"}, D = {"D", "abx,!"};
      CHECK(AddSubmit(&C, 1, 0, 0) == 3); Game(2); CHECK(Seq("C(A()[ab]") && C.offs == 1);
      CHECK(AddSubmit(&D, 1, 0, 0) == 4); Game(2); CHECK(Seq("D(A()[abx]") && D.offs == 1);
      Game(1); CHECK(Seq("A()[a]")); }
    CHECK(strstr(g_logged, "PRESENT: C's submit client faulted (C0000005 at present_v3_test.exe+") != 0);
    A.script = "x"; { void* l[1] = {&g_own[0]}; g_api.submit(&Q, 1, l); }  // outside a callback: an ordinary call
    CHECK(Seq("A([x])"));
    A.script = "";
}

// every client does random things at random moments on several threads: each list once and in order
static __declspec(thread) struct { uint32_t seed; int n; void* got[64]; } t_rnd;
static uint32_t Rnd(uint32_t n) { t_rnd.seed = t_rnd.seed * 1103515245u + 12345u; return (t_rnd.seed >> 16) % n; }
static volatile LONG g_wrong;
static void RndD3d(void* q, uint32_t n, void* const* l) {
    (void)q;
    for (uint32_t i = 0; i < n && t_rnd.n < 64; ++i)
        if ((char*)l[i] >= g_l && (char*)l[i] < g_l + 8) t_rnd.got[t_rnd.n++] = l[i];
}
static void RndClient(void* x, const N3PrSubmit* s) {
    void* l[80];
    (void)x;
    for (uint32_t k = Rnd(4); k; --k) {
        uint32_t n = 0;
        for (uint32_t i = Rnd(s->count + 1), e = i + Rnd(s->count + 1 - i); i <= e && i < s->count && n < 70; ++i) {
            if (!Rnd(3)) l[n++] = &g_own[Rnd(3)];
            l[n++] = s->lists[i];
        }
        if (n) (Rnd(5) ? g_api.submit : (N3PrEclFn)g_vt[10])(Rnd(6) ? s->queue : &Q2, n, l);
    }
}
static void RndHook(void* q, uint32_t n, void* const* l) { g_api.queue_submit(q, n, l, 0, N3PR_SF_GAME, RndD3d); }
static DWORD WINAPI RndThread(void* x) {
    t_rnd.seed = (uint32_t)(uintptr_t)x;
    for (int k = 0; k < 40000; ++k) {
        void* l[8];
        const uint32_t n = 1 + Rnd(8);
        for (uint32_t i = 0; i < n; ++i) l[i] = &g_l[i];
        t_rnd.n = 0;
        RndHook(&Q, n, l);
        if (t_rnd.n != (int)n || memcmp(t_rnd.got, l, n * sizeof l[0])) InterlockedIncrement(&g_wrong);
    }
    return 0;
}
static void Random(void) {
    HANDLE t[4];
    N3PrSubmitClient in = {sizeof in, 0, RndClient, 0, 0, 0, N3PR_CF_NESTED, 0};
    g_vt[10] = (void*)RndHook;
    CHECK(g_api.submit_add(&in, "r1") && g_api.submit_add(&in, "r2") && g_api.submit_add(&in, "r3"));
    g_seq[0] = 0;
    g_s[0].c.off = 1;  // the script client writes to g_seq
    for (int i = 0; i < 4; ++i) t[i] = CreateThread(0, 0, RndThread, (void*)(intptr_t)(i + 1), 0, 0);
    WaitForMultipleObjects(4, t, TRUE, INFINITE);
    CHECK(g_wrong == 0);
    for (int i = 0; i < PR_SUBMITS; ++i) g_s[i].c.off = 1;
    CHECK(g_api.submit_add(&in, "last") == 8 && !g_api.submit_add(&in, "full"));
    g_s[7].c.off = 1;
}

// ---- frames ----
static volatile LONG g_ms;       // what a stage does with its time
static HANDLE g_in, g_out;       // a client that stays in its stage until told
static int32_t g_late;
static int32_t Fr(void* x, const N3PrFrame* f) {
    char t[24];
    const char* id = (const char*)x;
    snprintf(t, sizeof t, "%s%u%s ", id, f->stage, f->stage == N3PR_ST_INSTALLED ? f->result ? "+" : "-" : "");
    Add(t);
    if (f->size != sizeof *f || !f->rates) Add("?");
    if (*id == 'F') *(volatile int*)0 = 1;
    if (*id == 'S' && g_ms) Sleep((DWORD)g_ms);
    if (*id == 'R' && !g_late) {  // adds a client from inside a stage: no lock is held
        N3PrFrameClient in = {sizeof in, 0, Fr, 0, "L", 0, N3PR_ST_INSTALLED | N3PR_ST_TICK, 0};
        g_late = g_api.frame_add(&in, "late");
    }
    if (*id == 'W' && f->ticks == 7) { SetEvent(g_in); WaitForSingleObject(g_out, 5000); }
    return *id == 'D';
}
static int32_t AddFr(const char* id, int32_t order, uint32_t stages, uint32_t flags, volatile long* gate) {
    N3PrFrameClient in = {sizeof in, order, Fr, 0, (void*)id, gate, stages, flags};
    return g_api.frame_add(&in, id);
}
static int32_t Stage(uint32_t stage, uint32_t flags, uint32_t ticks) {
    N3PrFrame f = {0};
    f.context = 1;
    f.flags = flags;
    f.ticks = ticks;
    f.qpc = 1;
    return g_api.stage(&f, stage);
}
static void Obs(void* x, int32_t ev, int64_t a, int64_t b) { char t[40]; (void)x; snprintf(t, sizeof t, "o%d:%d,%d ", ev, (int)a, (int)b); Add(t); }
static DWORD WINAPI Holds(void* x) { (void)x; Stage(N3PR_ST_TICK, 0, 7); return 0; }
static DWORD WINAPI Frees(void* x) { Sleep((DWORD)(uintptr_t)x); SetEvent(g_out); return 0; }
static void Hold(DWORD ms) {  // W is in TICK on another thread for this long (0 = until g_out)
    CloseHandle(CreateThread(0, 0, Holds, 0, 0, 0));
    WaitForSingleObject(g_in, 5000);
    if (ms) CloseHandle(CreateThread(0, 0, Frees, (void*)(uintptr_t)ms, 0, 0));
    g_seq[0] = 0;
}
static void Idle(void) { for (int i = 0; i < g_frTab.n; ++i) while (g_fr[i].busy) Sleep(1); }
static void Frames(void) {
    static volatile long gate = 0;
    N3PrRates r;
    N3PrState st;
    CHECK(!Stage(N3PR_ST_DRAW, 0, 0) && !g_api.frame_add(0, "x") && !g_api.delivered());
    CHECK(AddFr("B", 20, N3PR_ST_FRAME | N3PR_ST_INSTALLED, 0, 0) && AddFr("A", 10, N3PR_ST_FRAME | N3PR_ST_DRAW, 0, 0));
    CHECK(g_api.observer_add(15, Obs, 0, 0, 0, "o") && AddFr("G", 0, N3PR_ST_FRAME, N3PR_CF_HOOK, &gate));
    CHECK(!g_api.hook_wanted());
    gate = 1; CHECK(g_api.hook_wanted()); gate = 0;
    Stage(N3PR_ST_FRAME, 0, 0);
    CHECK(Seq("A8 o3:0,0 B8 "));  // v2 observers and clients in one order
    g_api.event(N3PR_EV_FRAME, 0, 0);
    CHECK(Seq("o3:0,0 "));  // a v2 site: its observers as before, no v3 client
    CHECK(!Stage(N3PR_ST_DRAW, 0, 0) && Seq("A128 "));
    CHECK(AddFr("D", 30, N3PR_ST_DRAW, 0, 0));
    { N3PrFrame f = {0}; f.width = 64; f.height = 32; CHECK(g_api.stage(&f, N3PR_ST_DRAW) == 1 && Seq("o4:64,32 A128 D128 ")); }
    g_api.installed(1);
    CHECK(Seq("B1+ "));
    CHECK(AddFr("N", 0, N3PR_ST_INSTALLED, 0, 0) && Seq("N1+ "));  // added after the install: told at once
    CHECK(AddFr("R", 0, N3PR_ST_TICK, 0, 0));
    Stage(N3PR_ST_TICK, 0, 0);
    CHECK(Seq("R32 L1+ ") && g_late);
    Stage(N3PR_ST_TICK, 0, 0);
    CHECK(Seq("R32 L32 "));
    CHECK(AddFr("F", -1, N3PR_ST_TICK, 0, 0));
    Stage(N3PR_ST_TICK, 0, 0);
    Stage(N3PR_ST_TICK, 0, 0);
    CHECK(Seq("F32 R32 L32 R32 L32 ") && strstr(g_logged, "F's frame client faulted"));
    // a slow client is named, stays on, and is not logged every time
    CHECK(AddFr("Slow", 5, N3PR_ST_PRESENTED, 0, 0));
    g_slow = 0;
    g_ms = 0; Stage(N3PR_ST_PRESENTED, 0, 0);
    g_ms = 30; for (int i = 0; i < 3; ++i) Stage(N3PR_ST_PRESENTED, 0, 0);
    g_api.state(&st, sizeof st);
    CHECK(st.slow_calls >= 3 && st.slow_calls <= 4 && Seq("Slow256 Slow256 Slow256 Slow256 "));
    { char* p = strstr(g_logged, "Slow's frame client took "); CHECK(p && !strstr(p + 1, "Slow's frame client took ")); }
    // busy on another thread: left out, the presenter's DRAW waits a little, CONTEXT_LOST longer
    g_in = CreateEventW(0, FALSE, FALSE, 0);
    g_out = CreateEventW(0, FALSE, FALSE, 0);
    CHECK(AddFr("W", 40, N3PR_ST_TICK | N3PR_ST_BEFORE_DRAW | N3PR_ST_DRAW | N3PR_ST_CONTEXT_LOST, 0, 0));
    Hold(0);
    Stage(N3PR_ST_BEFORE_DRAW, 0, 0);
    CHECK(Seq(""));
    { const ULONGLONG t0 = GetTickCount64(); Stage(N3PR_ST_DRAW, N3PR_FF_FG_CONTEXT, 0); CHECK(GetTickCount64() - t0 < 3000 && Seq("A128 D128 ")); }  // gives up
    SetEvent(g_out);
    Idle();
    Hold(3);
    Stage(N3PR_ST_DRAW, N3PR_FF_FG_CONTEXT, 0);
    CHECK(Seq("A128 D128 W128 "));
    Idle();
    Hold(200);
    Stage(N3PR_ST_CONTEXT_LOST, 0, 0);
    CHECK(Seq("W4 "));
    g_api.state(&st, 8);  // an older, shorter struct
    g_api.state(&st, sizeof st);
    CHECK(st.busy_skips == 2 && st.faults == 4 && st.hook == 1 && !g_api.rates(&r, sizeof r) && r.window == 0);
}

static int32_t Reason(void* d) { (void)d; return (int32_t)0x887A0006; }
static void State(void) {
    static void* vt[40];
    void* dev = vt;
    int gone = 0;
    N3PrState st;
    vt[37] = (void*)Reason;
    CHECK(g_api.removed() == 0 && !g_api.device());
    g_api.note_result(0); g_api.note_result((int32_t)0x887A0001);
    CHECK(g_api.removed() == 0);
    g_api.note_device((void*)&gone);  // freed memory
    CHECK(g_api.removed() == 0);
    g_api.forget_device(&dev);
    CHECK(g_api.device() == (void*)&gone);
    g_api.note_device(&dev);
    CHECK(g_api.removed() == (int32_t)0x887A0006);
    g_api.forget_device(&dev);
    g_api.note_result((int32_t)0x887A0005);
    g_api.state(&st, sizeof st);
    CHECK(!g_api.device() && st.removed_hr == (int32_t)0x887A0006 && st.removed_qpc);  // the first reason stays
    for (int i = 1; i <= 9; ++i) CHECK(g_api.loop_enter(N3PR_LOOP_COLORSPACE) == (i < 8 ? N3PR_LOOP_GO : i == 8 ? N3PR_LOOP_DIRECT : N3PR_LOOP_DROP));
    CHECK(g_api.loop_enter(N3PR_LOOP_PRESENT) == N3PR_LOOP_GO);  // counted on its own
    g_api.loop_leave(N3PR_LOOP_PRESENT);
    for (int i = 0; i < 9; ++i) g_api.loop_leave(N3PR_LOOP_COLORSPACE);
    CHECK(g_api.loop_enter(N3PR_LOOP_COLORSPACE) == N3PR_LOOP_GO);
    g_api.loop_leave(N3PR_LOOP_COLORSPACE);
    // counting: this thread is the game (its code is on the stack)
    g_seq[0] = 0;
    CHECK(g_api.note_call(&st, 1000, N3PR_SRC_BOTTOM) == 0 && Seq("o2:1000,0 o1:1000,0 "));
    CHECK(g_api.frames() == 1 && g_api.present_tid() == GetCurrentThreadId() && g_api.last_present() == 1000);
    CHECK(g_api.note_call(&st, 1001, N3PR_SRC_BOTTOM_NESTED) == 0 && Seq("") && g_api.frames() == 2);
    g_api.site_delivers(N3PR_ST_FRAME);
    CHECK(g_api.delivered() == N3PR_ST_FRAME);
}

// ---- cost ----
static void NoD3d(void* q, uint32_t n, void* const* l) { (void)q; (void)n; (void)l; }
static void Pass(void* x, const N3PrSubmit* s) { (void)x; g_api.submit(s->queue, s->count, s->lists); }
static void Look(void* x, const N3PrSubmit* s) { (void)x; (void)s; }
static int32_t Nothing(void* x, const N3PrFrame* f) { (void)x; (void)f; return 0; }
static double Ns(int kind) {
    enum { N = 200000 };
    void* l[4] = {&g_l[0], &g_l[1], &g_l[2], &g_l[3]};
    N3PrFrame f = {0};
    double best = 1e9;
    f.context = 1;
    for (int k = 0; k < 7; ++k) {
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        if (kind == 0) for (int i = 0; i < N; ++i) g_api.queue_submit(&Q, 4, l, 0, N3PR_SF_GAME, NoD3d);
        else for (int i = 0; i < N; ++i) {  // all a frame needs of the tool
            f.qpc = i;
            g_api.loop_enter(0);
            g_api.note_call(&Q, i, N3PR_SRC_BOTTOM);
            g_api.stage(&f, N3PR_ST_FRAME);
            g_api.stage(&f, N3PR_ST_TICK);
            g_api.stage(&f, N3PR_ST_BEFORE_DRAW);
            g_api.stage(&f, N3PR_ST_DRAW);
            g_api.stage(&f, N3PR_ST_PRESENTED);
            g_api.note_result(0);
            g_api.loop_leave(0);
        }
        QueryPerformanceCounter(&b);
        { const double ns = (double)(b.QuadPart - a.QuadPart) * 1e9 / (double)g_freq / N; if (ns < best) best = ns; }
    }
    return best;
}
static void SubSlots(int32_t n, N3PrSubmitFn a, N3PrSubmitFn b) {  // the first n clients only
    static PrRun run;
    g_s[0].fn = a; g_s[1].fn = b;
    for (int i = 0; i < 2; ++i) { g_s[i].c.off = 0; g_s[i].c.gate = 0; g_s[i].c.flags = 0; run.h[i] = i + 1; }
    run.n = n;
    g_subRun.now = n ? &run : 0;
}
static void Cost(void) {
    double none, look, pass, two, frame;
    SubSlots(0, 0, 0); none = Ns(0);
    SubSlots(1, Look, 0); look = Ns(0);
    SubSlots(1, Pass, 0); pass = Ns(0);
    SubSlots(2, Pass, Pass); two = Ns(0);
    for (int i = 0; i < g_frTab.n; ++i) g_fr[i].c.off = i >= 4;
    for (int i = 0; i < 4; ++i) { g_fr[i].fn = Nothing; g_fr[i].obs = 0; g_fr[i].c.gate = 0; g_fr[i].stages = 0xFFFF; }
    frame = Ns(1);
    printf("cost: submit with no client %.1f ns, one that looks %.1f, one that submits %.1f, two that submit %.1f; frame with 4 clients in all stages %.0f ns\n",
           none, look, pass, two, frame);
    CHECK(two < 5000 && frame < 50000);  // far above any real value: only a broken path reaches it
}

int main(void) {
    static Nioh3CoreApi core;
    core.log = CoreLog;
    g_core = &core;
    ClockInit();
    CHECK(g_api.hdr.version == N3_PRESENT_VERSION && g_api.hdr.size == sizeof g_api);
    Submits();
    Random();
    g_seq[0] = 0;
    Frames();
    State();
    Cost();
    printf("present_v3_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
