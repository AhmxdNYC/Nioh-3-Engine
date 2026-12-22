// present_script.h - the session both Present harnesses play (see present_world.h). A change here needs a new recording:
// py -I tools/present_golden/run.py --update
#ifndef N3_PRESENT_SCRIPT_H
#define N3_PRESENT_SCRIPT_H
#include "present_world.h"

static void S_Ecl(Step* s) { (s->k ? MwEcl : GameEcl)(s->o, s->n, s->lists); }
static void S_Present(Step* s) { s->hr = ((PresentFnW)s->o->vt[8])(s->o, s->sync, s->flags); }
static void S_Present1(Step* s) { s->hr = ((Present1FnW)s->o->vt[22])(s->o, s->sync, s->flags, 0); }
static void S_Wait(Step* s) { ((WaitFnW)s->o->vt[15])(s->o, &O_fence, 1); }
static void S_Foreign(Step* s) { (void)s; g_h.be_foreign(); }

static void Submit(int thr, Obj* q, int first, int n) {  // the game's lists first .. first + n
    Obj* l[80];
    Step s = {S_Ecl, q};
    for (int i = 0; i < n; ++i) l[i] = &g_lists[first + i];
    s.lists = l;
    s.n = (UINT)n;
    On(thr, s);
}
static void Middleware(int thr, Obj* q) {
    Obj* l[1] = {&O_mw};
    Step s = {S_Ecl, q};
    s.lists = l;
    s.n = 1;
    s.k = 1;
    On(thr, s);
}
static void Present(int thr, Obj* sc, UINT sync, UINT flags) {
    Step s = {S_Present, sc};
    s.sync = sync;
    s.flags = flags;
    Say("-> %08X", (unsigned)On(thr, s));
}
static void Present1(int thr, Obj* sc, UINT sync) {
    Step s = {S_Present1, sc};
    s.sync = sync;
    On(thr, s);
}
static void QueueWait(int thr, Obj* q) { Step s = {S_Wait, q}; On(thr, s); }
static void Time(int us) { g_now += (int64_t)us * 10; }
static void Ticks(int n) { g_ticks += (uint32_t)n; g_h.ticks(g_ticks); }

static void Installs(void) {
    static const struct { const char* name; int known, modules, ticks, ok; } k[] = {
        {"known build, the engine renders after 5 s", 1, 0, 5000, 1}, {"known build, the counter never moves", 1, 0, -1, 1},
        {"unknown build, d3d12 + dxgi after 40 s", 0, 40000, -1, 1},  {"unknown build, they never load", 0, 1000000, -1, 1},
        {"known build, the hooks do not go in", 1, 0, 1000, 0},
    };
    for (int i = 4; i >= 0; --i) {  // the good one last: its hooks stay for the rest
        char t[120];
        snprintf(t, sizeof t, "install: %s", k[i].name);
        Title(t);
        g_known = k[i].known;
        g_modulesAt = k[i].modules;
        g_ticksAt = k[i].ticks;
        g_sleptFrom = g_now;
        g_ticks0 = g_ticks;
        g_onSleep = SleptTicks;
        g_loadFails = !k[i].ok;
        g_h.install(k[i].known);
        g_onSleep = 0;
    }
    g_known = 1;
}
static int g_frameUs = 16600;
static void FrameOff(void) {  // one frame without frame generation: submits on one thread, Present on another
    Submit(T_WORK, &O_gq, 0, 2);
    Submit(T_WORK, &O_cq, 2, 1);
    Present(T_GAME, &O_scA, 1, 0);
    Ticks(1);
    Time(g_frameUs);
}
static void FrameFsr(void) {  // one real frame, two displayed
    Submit(T_GAME, &O_gq, 0, 2);
    Present(T_GAME, &O_scP, 1, 0);
    for (int i = 0; i < 2; ++i) {
        Middleware(T_WORK, &O_fq);
        QueueWait(T_FSR, &O_fq);
        Present(T_FSR, &O_scB, 0, 0x200);
        Time(g_frameUs / 2);
    }
    Ticks(1);
}
static void FrameDlss(void) {
    Submit(T_WORK, &O_gq, 0, 2);
    Middleware(T_PACER, &O_dq);
    Present(T_PACER, &O_scC, 0, 0);
    Ticks(1);
    Time(8300);
}
static void Script(void) {
    Installs();
    Title("frame generation off");
    FrameOff();
    FrameOff();
    Title("every kind of submit");
    Middleware(T_WORK, &O_gq);
    for (int m = 0; m < 6; ++m) {
        memset(&g_ef, 0, sizeof g_ef);
        g_ef.cbv = m == 0 ? 1 : m == 1 ? 2 : 0;
        g_ef.mirror = m == 2;
        g_ef.sbm = m == 3;
        g_ef.stamp = m == 4;
        g_ef.heads = m >= 4;
        if (m == 5) g_ef.cbv = 1, g_ef.stamp = 1;
        Submit(T_WORK, &O_gq, 0, 3);
        Middleware(T_WORK, &O_gq);
    }
    memset(&g_ef, 0, sizeof g_ef);
    g_ef.cbv = 1;
    Submit(T_WORK, &O_gq, 0, 70);
    Submit(T_WORK, &O_gq, 0, 0);
    memset(&g_ef, 0, sizeof g_ef);
    Title("half a second: rates");
    g_frameUs = 50000;
    for (int i = 0; i < 12; ++i) FrameOff();
    g_frameUs = 16600;
    Title("filters: rewritten, refused, a test Present, Present1");
    g_rewrite = 1;
    FrameOff();
    g_refuse = 1;
    FrameOff();
    g_rewrite = 0;
    Present(T_GAME, &O_scA, 0, 1);
    Present1(T_GAME, &O_scA, 1);
    Title("another overlay loops through the hook");
    for (g_loopPresent = 6; g_loopPresent < 9;) {  // under the limit, cut with a direct call, and DXGI's own function loops too
        const int n = g_loopPresent;
        Present(T_GAME, &O_scA, 1, 0);
        g_loopPresent = n + 1;
    }
    g_loopPresent = 0;
    Title("FrameWarp");
    g_ef.warp = 1;
    FrameOff();
    Title("FSR frame generation starts: the presenter first, then the proxy is found");
    for (int i = 0; i < 16; ++i) {  // the old swapchain is quiet for over a second
        Submit(T_GAME, &O_gq, 0, 1);
        if (i == 7) g_h.game_chain(&O_scP);
        QueueWait(T_FSR, &O_fq);
        Present(T_FSR, &O_scB, 0, 0x200);
        Ticks(6);
        Time(100000);
    }
    FrameFsr();
    FrameFsr();
    g_ef.warp = 0;
    g_ef.stamp = g_ef.cbv = 1;
    FrameFsr();
    memset(&g_ef, 0, sizeof g_ef);
    Title("FSR: rates");
    g_frameUs = 50000;
    for (int i = 0; i < 24; ++i) FrameFsr();
    g_frameUs = 16600;
    Title("FSR paused in a menu: the proxy passes frames through on the game's thread");
    g_proxyNested = 1;
    for (int i = 0; i < 3; ++i) {
        Submit(T_GAME, &O_gq, 0, 1);
        Present(T_GAME, &O_scP, 1, 0);
        Ticks(1);
        Time(16600);
    }
    g_proxyNested = 0;
    Title("frame generation off again: a new swapchain, queues from before it are not used");
    Time(1200000);
    FrameOff();
    FrameOff();
    Title("FSR frame generation again: rates of the first half second");
    g_frameUs = 50000;
    for (int i = 0; i < 14; ++i) FrameFsr();
    g_frameUs = 16600;
    Title("DLSS: a pacer presents a swapchain that names no queue");
    { Step s = {S_Foreign, 0}; On(T_PACER, s); }
    Time(1200000);
    FrameDlss();
    FrameDlss();
    FrameDlss();
    Title("the device is removed");
    g_presentHr = (HRESULT)0x887A0005;
    FrameDlss();
    g_presentHr = S_OK;
}
#endif
