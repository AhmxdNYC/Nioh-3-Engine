// present_calc_test.c - the Present tool's pure rules: present_calc.h, present_submit_calc.h, present_frame_calc.h. Offline.
#include <stdio.h>
#include <string.h>
#include "../present_calc.h"
#include "../present_submit_calc.h"
#include "../present_frame_calc.h"
static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static void Submits(void) {
    int obj[6];
    void* const a = &obj[0], *const b = &obj[1], *const c = &obj[2], *const x = &obj[3], *const y = &obj[4];
    void* const want[3] = {a, b, c};
    uint32_t pos = 0;
#define TAKE(same, ...) PrSubTake(want, 3, &pos, same, (void* const[]){__VA_ARGS__}, sizeof((void* const[]){__VA_ARGS__}) / sizeof(void*))
    CHECK(TAKE(1, a, b, c) == PR_SUB_TAKE && pos == 3 && PrSubDone(3, pos, 1));
    CHECK(TAKE(1, a, b, c) == PR_SUB_BAD && TAKE(1, x, c) == PR_SUB_BAD && pos == 3);  // twice
    CHECK(TAKE(1, x) == PR_SUB_OWN && TAKE(0, x) == PR_SUB_OWN);
    pos = 0;
    CHECK(TAKE(1, x, a, y, b, x, c) == PR_SUB_TAKE && pos == 3);  // own lists around and between
    pos = 0;
    CHECK(TAKE(1, x) == PR_SUB_OWN && pos == 0);
    CHECK(TAKE(1, b) == PR_SUB_BAD && TAKE(1, a, c) == PR_SUB_BAD && TAKE(1, b, a) == PR_SUB_BAD && pos == 0);  // out of order
    CHECK(TAKE(0, a, b, c) == PR_SUB_BAD && pos == 0);  // another queue
    CHECK(TAKE(1, a) == PR_SUB_TAKE && pos == 1 && !PrSubDone(3, pos, 1) && TAKE(1, a) == PR_SUB_BAD);
    CHECK(TAKE(1, b, x, c) == PR_SUB_TAKE && pos == 3);
    {
        void* const twice[2] = {a, a};  // the call itself has a list twice
        pos = 0;
        CHECK(PrSubTake(twice, 2, &pos, 1, twice, 2) == PR_SUB_TAKE && pos == 2);
        CHECK(PrSubTake(twice, 2, &pos, 1, twice, 1) == PR_SUB_BAD);
        pos = 0;
        CHECK(PrSubTake(twice, 0, &pos, 1, twice, 0) == PR_SUB_TAKE && PrSubDone(0, 0, 1) && !PrSubDone(0, 0, 0));
        CHECK(PrSubTake(twice, 0, &pos, 0, twice, 1) == PR_SUB_OWN && PrSubTake(twice, 2, &pos, 1, twice, 0) == PR_SUB_OWN);
    }
}
static void Plans(void) {
    PrPlanIn in = {0};
    in.depth = 1;
    in.now = 100000000;
    in.freq = 10000000;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_STAGES));  // no frame generation
    in.role = N3PR_FF_FSR;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_STAGES));  // a presenter, no proxy found yet
    in.proxy_tick = in.now - 4000000;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_FG_DRAW));  // the proxy runs the frame, the presenter draws
    in.role = N3PR_FF_FOREIGN;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_FG_DRAW));
    in.role = 0;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_STAGES));  // the game's own Present, not nested
    in.in_proxy = 1;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_STAGES));  // nested, but the proxy call did not run the stages
    in.proxy_ticked = 1;
    CHECK(PrPlan(&in) == PR_PLAN_COUNT);
    in.proxy_undrawn = 1;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_INLINE_DRAW));  // the presenter draws the others, this one would have nothing
    in.proxy_undrawn = 0;
    in.in_proxy = 0;
    in.role = N3PR_FF_FSR;
    in.proxy_tick = in.now - 5000001;
    CHECK(PrPlan(&in) == (PR_PLAN_COUNT | PR_PLAN_STAGES));  // the proxy has been quiet for half a second
    in.test = 1;
    CHECK(PrPlan(&in) == 0);
    in.test = 0;
    in.depth = 2;
    CHECK(PrPlan(&in) == 0);
    CHECK(PrDrawsGame(0, 99, 100, 10) && PrDrawsGame(1, 0, 100, 10) && !PrDrawsGame(1, 100, 100, 10) && PrDrawsGame(1, 99, 100, 10));
    // no swapchain queue: this thread's, else another's, never one from before the swapchain change, never the game's for a presenter
    CHECK(PrPickQueue(1, 5, 1, 5, 5, 0) == 1 && PrPickQueue(1, 4, 1, 5, 5, 0) == 2 && PrPickQueue(1, 4, 1, 4, 5, 0) == 0);
    CHECK(PrPickQueue(0, 0, 1, 5, 5, N3PR_FF_FSR) == 0 && PrPickQueue(0, 0, 1, 5, 5, N3PR_FF_FOREIGN) == 0);
    CHECK(PrPickQueue(1, 5, 1, 5, 5, N3PR_FF_FSR) == 1);
}
static uint32_t InstallAt(int known, uint32_t ticks_at, uint32_t modules_at, int* why) {  // ms after start
    PrInstall s = {0};
    uint32_t ms = 0, wait = 0;
    for (;;) {
        *why = PrInstallStep(&s, known, ms, known && ms >= 1000, 0xFFFFFFF0u + (ms >= ticks_at ? (ms - ticks_at) * 60 / 1000 : 0), ms >= modules_at, &wait);
        if (*why) return ms;
        ms += wait;
    }
}
static void Installs(void) {
    int why;
    CHECK(InstallAt(1, 5000, 0, &why) == 5500 && why == PR_INST_GO);  // 30 frames, over a counter wrap
    CHECK(InstallAt(1, 400000, 0, &why) == 300000 && why == PR_INST_ANYWAY);
    CHECK(InstallAt(0, 0, 0, &why) == 10000 && InstallAt(0, 0, 40000, &why) == 50000);
    CHECK(InstallAt(0, 0, 999999, &why) == 130000 && why == PR_INST_GO);
}
static void Limits(void) {
    CHECK(PrLoopStep(1) == 0 && PrLoopStep(7) == 0 && PrLoopStep(8) == 1 && PrLoopStep(9) == 2);
    CHECK(PrLogNth(1) && !PrLogNth(2) && PrLogNth(10) && !PrLogNth(20) && PrLogNth(100) && !PrLogNth(110) && !PrLogNth(0));
    CHECK(PrIsRemoved((int32_t)0x887A0005) && PrIsRemoved((int32_t)0x887A0006) && !PrIsRemoved((int32_t)0x887A0001) && !PrIsRemoved(0x087A0001));
}
static void Windows(void) {
    PrWindow w = {0};
    PrCounts c = {0};
    N3PrRates r = {0};
    int a, b;
    int64_t t = 1000;
    c.sc[0] = &a;
    c.proxy = 5000;  // from before this window
    CHECK(!PrWindowStep(&w, &c, t, 1000, 1, 0xFFFFFFFFu, 1, &r));
    c.n[0] = 60; c.fsr = 60; c.proxy += 30;
    CHECK(!PrWindowStep(&w, &c, t + 499, 1000, 1, 29, 1, &r));
    CHECK(PrWindowStep(&w, &c, t + 500, 1000, 1, 29, 1, &r));
    CHECK(r.rendered == 60 && r.displayed == 120 && r.ratio == 2 && r.active && r.ticks == 60 && r.chains == 1);
    c.sc[0] = &b;  // the slot went to another swapchain: not counted in this window
    c.n[0] = 1;
    CHECK(PrWindowStep(&w, &c, t + 1000, 1000, 0, 0, 0, &r) && r.chains == 0 && r.rendered == 0 && r.ticks == 0 && !r.active);
}
// #133, #134: a DLSS-G pacer thread (no game code on its stack, the walk reached the thread's start) must not draw on the game's queue
static void Roles(void) {
    const PrRange exe = {0x140000000u, 0x145300000u}, none = {0, 0};
    const PrRange start[2] = {{0x7ff93a000000u, 0x7ff93a200000u}, {0x7ff939000000u, 0x7ff9390c0000u}};  // ntdll, kernel32
    const PrRange no_start[2] = {{0, 0}, {0, 0}};
    const uintptr_t ours = 0x1800926efu, mod = 0x7ff8a016cd73u, game = 0x1403d211au, k32 = 0x7ff93902e957u, nt = 0x7ff93a00427cu;
    const uintptr_t pacer[5] = {ours, mod, mod, k32, nt}, own[6] = {ours, mod, game, game, k32, nt}, deep[4] = {ours, mod, mod, game};
    CHECK(PrRole(pacer, 5, exe, start, 2) == PR_ROLE_FOREIGN);
    CHECK(PrRole(own, 6, exe, start, 2) == PR_ROLE_GAME && PrRole(deep, 4, exe, start, 2) == PR_ROLE_GAME);
    // a walk that stopped early, or nothing to compare with: not known, never foreign
    CHECK(PrRole(pacer, 3, exe, start, 2) == PR_ROLE_UNKNOWN && PrRole(pacer, 0, exe, start, 2) == PR_ROLE_UNKNOWN);
    CHECK(PrRole(0, 3, exe, start, 2) == PR_ROLE_UNKNOWN && PrRole(pacer, 5, none, start, 2) == PR_ROLE_UNKNOWN);
    CHECK(PrRole(pacer, 5, exe, 0, 0) == PR_ROLE_UNKNOWN && PrRole(pacer, 5, exe, no_start, 2) == PR_ROLE_UNKNOWN);
}
// #38, #100, #138: two hooks that call each other; back = DXGI's own function is detoured into the loop as well
static int g_depth, g_deep, g_direct, g_drop, g_back;
static void Looping(void) {
    if (++g_depth > g_deep) g_deep = g_depth;
    switch (PrLoopStep(g_depth)) {
        case N3PR_LOOP_DIRECT: ++g_direct; if (g_back) Looping(); break;
        case N3PR_LOOP_DROP: ++g_drop; break;
        default: Looping();
    }
    --g_depth;
}
static void Loops(void) {
    Looping();
    CHECK(!g_depth && g_deep == 8 && g_direct == 1 && !g_drop);
    g_back = 1;
    g_deep = g_direct = 0;
    Looping();
    CHECK(!g_depth && g_deep == 9 && g_direct == 1 && g_drop == 1);
}
// #292: the freeze log must see every frame of the game once, whichever way it comes
#define QPC 10000000
typedef struct { PrFeed s; int64_t prev; int fed, freezes; double gap; } Feed;  // freezes: gaps over 100 ms
static void Fed(Feed* f, int32_t src, double ms) {
    const int64_t t = (int64_t)(ms * QPC / 1000);
    if (!PrFeedTake(&f->s, src, t, QPC)) return;
    ++f->fed;
    if (f->prev) {
        const double g = (double)(t - f->prev) * 1000 / QPC;
        if (g > f->gap) f->gap = g;
        f->freezes += g > 100;
    }
    f->prev = t;
}
static void Feeds(void) {
    enum { BOTTOM = 1, PROXY = 2 };
    Feed a = {0}, b = {0}, c = {0}, d = {0}, e = {0}, w = {0};
    double t = 1000;
    for (int i = 0; i < 200; ++i) Fed(&a, BOTTOM, 1000 + i * 16.667 + (i >= 100 ? 400 : 0));  // no frame generation, one real freeze
    CHECK(a.fed == 200 && a.freezes == 1 && a.gap > 416 && a.gap < 417);
    for (int s = 0; s < 20; ++s) {  // the report: minutes through the proxy, the DXGI swapchain only on loading screens
        for (int i = 0; i < 1500; ++i, t += 33.33) Fed(&b, PROXY, t);
        for (int i = 0; i < 60; ++i, t += 33.33) Fed(&b, BOTTOM, t);
    }
    CHECK(b.fed == 20 * 1560 && !b.freezes && b.gap < 34);
    for (int i = 0; i < 300; ++i) { Fed(&c, PROXY, 1000 + i * 33.33); Fed(&c, BOTTOM, 1000.3 + i * 33.33); }  // both per frame: once
    for (int i = 0; i < 300; ++i) { Fed(&d, BOTTOM, 1000 + i * 16.667); Fed(&d, PROXY, 1000.5 + i * 16.667); }
    CHECK(c.fed == 300 && c.gap < 34 && d.fed == 300 && d.gap < 17);
    t = 1000;
    for (int i = 0; i < 100; ++i, t += 33.33) Fed(&e, PROXY, t);  // it goes off: the other source takes over 5 ms later
    t += 5 - 33.33;
    for (int i = 0; i < 100; ++i, t += 16.667) Fed(&e, BOTTOM, t);
    CHECK(e.fed >= 199 && !e.freezes);
    Fed(&e, BOTTOM, t + 250);
    CHECK(e.freezes == 1);
    // the window: 4 ms while no frame time is known, then half of it, at most 50 ms
    Fed(&w, PROXY, 1000); Fed(&w, BOTTOM, 1003.9);
    CHECK(w.fed == 1);
    Fed(&w, BOTTOM, 1004);
    CHECK(w.fed == 2);
    memset(&w, 0, sizeof w);
    Fed(&w, PROXY, 1000); Fed(&w, PROXY, 2000); Fed(&w, BOTTOM, 2049);
    CHECK(w.fed == 2);
    Fed(&w, BOTTOM, 2051);
    CHECK(w.fed == 3);
}
// #154769: with frame generation at the 60 cap on a handheld the game's thread presents only to the proxy
static double g_shownRate;  // the proxy's own count, frames/s
static N3PrRates Rate(double game, double fsr, double proxy, double hi, double lo, int32_t chains, double ticks, int32_t recent, int32_t was) {
    N3PrRates r = {0};
    r.game_thread = game;
    r.presenter = fsr;
    r.proxy = proxy;
    r.chains = chains;
    r.ticks = ticks;
    r.presenter_recent = recent;
    PrRatesPick(&r, hi, lo, g_shownRate, was);
    return r;
}
static void Rates(void) {
    N3PrRates r = Rate(0, 62, 31, 62, 62, 1, 60, 1, 0);
    CHECK(r.rendered == 31 && r.displayed == 62 && r.ratio == 2 && r.active);
    r = Rate(0, 62, 0, 62, 62, 1, 60, 1, 0);  // no proxy seen: the tick rate stands in
    CHECK(r.rendered == 60 && !r.active);
    r = Rate(0, 60, 60, 60, 62, 1, 60, 1, 1);  // a menu: the presenter passes frames through
    CHECK(r.rendered == 60 && r.ratio == 1 && !r.active);
    CHECK(!Rate(0, 62, 55, 62, 62, 1, 60, 1, 0).active && Rate(0, 62, 55, 62, 62, 1, 60, 1, 1).active);  // starts at 1.15, stays to 1.08
    CHECK(Rate(0, 62, 31, 62, 62, 1, 60, 0, 0).rendered != 31);  // no presenter: the proxy's count alone decides nothing
    r = Rate(58, 116, 58, 116, 0, 1, 60, 1, 0);  // PC: the game's thread is counted itself
    CHECK(r.rendered == 58 && r.displayed == 116 && r.active);
    r = Rate(50, 0, 0, 50, 0, 1, 54.6, 0, 0);  // no frame generation
    CHECK(r.rendered == 50 && !r.active);
    r = Rate(40, 0, 0, 80, 40, 2, 40, 0, 0);  // two swapchains: the quieter one is the game's
    CHECK(r.rendered == 40 && r.active);
    g_shownRate = 166;  // XeSS-FG: no FidelityFX presenter, the proxy's own count has the generated frames
    r = Rate(0, 0, 83, 0, 0, 0, 60, 0, 0);  // behind Streamline: no hook sees what it presents
    CHECK(r.rendered == 83 && r.displayed == 166 && r.ratio == 2 && r.active);
    r = Rate(166, 0, 83, 166, 166, 1, 60, 0, 0);  // both kinds seen, as the game's
    CHECK(r.rendered == 83 && r.displayed == 166 && r.active);
    r = Rate(83, 83, 83, 166, 166, 1, 60, 1, 0);  // one kind on its presenter: not 83 -> 83
    CHECK(r.rendered == 83 && r.displayed == 166 && r.active);
    g_shownRate = 83;  // a menu: nothing is generated
    CHECK(!Rate(0, 0, 83, 0, 0, 0, 60, 0, 1).active && !Rate(83, 83, 83, 83, 83, 1, 60, 1, 1).active);
    g_shownRate = 0;
}
static void ShownCount(void) {  // the proxy's count over a window
    static int chain, other;
    PrWindow w = {0};
    PrCounts c = {0};
    N3PrRates r = {0};
    c.shown_sc = &chain;
    c.shown = 0xFFFFFFF0u;
    CHECK(!PrWindowStep(&w, &c, 1, 1000, 0, 0, 0, &r));
    c.proxy += 40;
    c.shown += 80;  // past 32 bits
    CHECK(PrWindowStep(&w, &c, 501, 1000, 0, 0, 0, &r) && r.rendered == 80 && r.displayed == 160 && r.active);
    c.proxy += 40;
    c.shown = 3;  // it began again
    CHECK(PrWindowStep(&w, &c, 1001, 1000, 0, 0, 0, &r) && r.rendered == 80 && r.displayed == 80 && !r.active);
    c.proxy += 40;
    c.shown += 80;
    c.shown_sc = &other;  // another swapchain
    CHECK(PrWindowStep(&w, &c, 1501, 1000, 0, 0, 0, &r) && !r.active);
}

static int EclCall(const char* bytes, int n) {  // the return address is right behind them
    uint8_t b[16] = {0};
    memcpy(b + 8 - n, bytes, (size_t)n);
    return PrIsEclCall(b + 8);
}
static void Sites(void) {
    PrChurn c = {0};
    CHECK(EclCall("\xFF\x50\x50", 3) && EclCall("\xFF\x57\x50", 3) && EclCall("\x41\xFF\x52\x50", 4));  // call [reg+50h]
    CHECK(EclCall("\xFF\x54\x24\x50", 4) && EclCall("\xFF\x90\x50\x00\x00\x00", 6));
    CHECK(!EclCall("\xFF\x50\x58", 3) && !EclCall("\xFF\x90\x50\x01\x00\x00", 6) && !EclCall("\xE8\x11\x22\x33\x44", 5));  // another slot, a direct call
    for (int i = 0; i < PR_CHURN_N; ++i) {
        CHECK(!PrChurning(&c, i, 1));
        PrChurnNote(&c, i);
    }
    CHECK(PrChurning(&c, 16, 1) && PrChurning(&c, 29, 1) && !PrChurning(&c, 30, 1));  // the first of the 16 is 30 s old
    for (int i = 0; i < 40; ++i) PrChurnNote(&c, 100 + 2 * i);  // toggled every 2 s: never 16 in 30 s
    CHECK(!PrChurning(&c, 180, 1));
}

static void LateTicks(void) {  // the frame counter is found while a window runs: that window has no ticks, the next one has
    PrWindow w = {0};
    PrCounts c = {0};
    N3PrRates r = {0};
    PrWindowStep(&w, &c, 1000, 1000, 0, 0, 0, &r);
    CHECK(PrWindowStep(&w, &c, 2000, 1000, 1, 36000, 0, &r) && r.ticks == 0.0);
    CHECK(PrWindowStep(&w, &c, 3000, 1000, 1, 36060, 0, &r) && r.ticks == 60.0);
}
static void Searches(void) {
    PrSearch s = {0};
    CHECK(!PrSearchDue(&s, 5, 1, 0) && !PrSearchDue(&s, 6, 1, 4999) && PrSearchDue(&s, 6, 1, 5000));  // still encrypted, or taken for it
    CHECK(PrSearchDue(&s, 7, 0, 5100) && !PrSearchDue(&s, 7, 0, 5200));  // readable: at once, then not again
    CHECK(PrSearchDue(&s, 8, 0, 5300));                                  // the code has changed since
    CHECK(!PrSearchDue(&s, 8, 0, 10299) && PrSearchDue(&s, 8, 0, 10300));
    s = (PrSearch){0};
    CHECK(PrSearchDue(&s, 1, 0, 0) && !PrSearchDue(&s, 1, 0, 100));
}

static void Movable(void) {
    // Present of DXGI, Windows 11: mov [rsp+10h],rbx; mov [rsp+18h],rsi; push rbp / rdi / r14; lea rbp,[rsp-70h]; sub rsp,170h; mov rax,[rip+..]
    static const uint8_t p[40] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56, 0x48, 0x8D, 0x6C, 0x24, 0x90,
                                  0x48, 0x81, 0xEC, 0x70, 1, 0, 0, 0x48, 0x8B, 0x05, 0xEF, 0x98, 0x10, 0, 0x48, 0x33, 0xC4};
    static const uint8_t jump[40] = {0xE9, 1, 2, 3, 4};
    CHECK(PrMovableLen(p, 40, 5) == 5 && PrMovableLen(p, 40, 6) == 10 && PrMovableLen(p, 40, 14) == 14 && PrMovableLen(p, 40, 15) == 19);
    CHECK(PrMovableLen(p, 40, 26) == 26 && PrMovableLen(p, 40, 27) == 0);  // never an address relative to RIP
    CHECK(PrMovableLen(jump, 40, 5) == 0 && PrMovableLen(p, 10, 10) == 0);
}

int main(void) {
    PrTable t = {0};
    int32_t o[PR_SLOTS];
    CHECK(PrRunOrder(&t, o) == 0);
    CHECK(PrAdd(&t, 50) == 1);
    CHECK(PrAdd(&t, 10) == 2);
    CHECK(PrAdd(&t, 50) == 3);
    CHECK(PrAdd(&t, 20) == 4);
    CHECK(PrRunOrder(&t, o) == 4 && o[0] == 2 && o[1] == 4 && o[2] == 1 && o[3] == 3);  // 10, 20, then the two 50s in add order
    for (int i = 4; i < PR_FILTERS; ++i) CHECK(PrAdd(&t, 0) == i + 1);
    CHECK(PrAdd(&t, 0) == 0);  // full
    CHECK(PrRunOrder(&t, o) == PR_FILTERS && o[0] == 5 && o[3] == 8);  // the four 0s first, in add order
    CHECK(PrAdd(0, 1) == 0 && PrRunOrder(0, o) == 0);
    Submits();
    Plans();
    Installs();
    Limits();
    Windows();
    Roles();
    Loops();
    Feeds();
    Rates();
    ShownCount();
    Sites();
    LateTicks();
    Searches();
    Movable();
    printf("present_calc_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
