// steer_tick.h - [Flank], the game side of steer.h: every 100 ms look at the fight, give out jobs and spots, publish a point per enemy; the two hooks walk him there.
// Never touched: mages and alchemists, companions, never-touch yokai, yokai bosses in their own fight, shooters and support, whoever attacks or is being hit, whoever stands
// on another level than you (archers on towers and roofs). A point that is not on walkable ground is not used; an enemy that gets nowhere is left alone for a while.
#pragma once
#include "scatter.h"   // the line test
static int g_ln_on = 1; static volatile LONG g_ln_n; static double g_ln_t;   // lane.h
static int g_st_on, g_st_log = 1, g_st_range = 2200, g_st_step = 45, g_st_dy = 250, g_st_nlog;
static volatile LONG g_st_n_tree, g_st_n_own, g_st_n_fault, g_st_n_stuck, g_st_n_nowalk, g_st_n_cut, g_st_n_other; static int g_st_hooked;
// the published points: written by the tick, read by the game's AI. brain = 0 while an entry changes
static struct { volatile LONG64 brain; volatile LONG seq; float p[4]; int run; volatile LONG moved; } g_st_l[ST_N];   // seq: +1 before and after every change
typedef struct { uint64_t c, who, seenT, restT, legT, pauseT, chkT; float ja, jr, cx, cz; int8_t spot; uint8_t job, in, row, nar, blk; float hx, hz; } StMem;   // what is remembered per enemy
static int g_st_running; static float g_st_rundir;   // you run away, and where to: whoever only runs after you gets no attack slot (slots_tick.h)
static StMem g_st_m[ST_N]; static uint32_t g_st_rng;
static StMem* StMemOf(uint64_t c, uint64_t now) {
    int k = -1, old = 0; const uint64_t who = ActorWho(c);
    for (int i = 0; i < ST_N; ++i) { if (g_st_m[i].c == c && g_st_m[i].who == who) return &g_st_m[i]; if (k < 0 && (!g_st_m[i].c || g_st_m[i].c == c)) k = i; if (g_st_m[i].seenT < g_st_m[old].seenT) old = i; }
    StMem* m = &g_st_m[k < 0 ? old : k]; memset(m, 0, sizeof *m); m->c = c; m->who = who; m->spot = -1; m->seenT = now; return m;
}
static int StInPlace(uint64_t c) {   // does he stand on your flank (or in your way), ready to strike? The attack slots call him first
    const uint64_t now = GetTickCount64(); if (!g_st_on) return 0;
    for (int i = 0; i < ST_N; ++i) if (g_st_m[i].c == c) return g_st_m[i].in && now - g_st_m[i].seenT < 400; return 0;
}
static int StBlocked(uint64_t c) {   // others stand between him and you in a narrow place (lane.h)
    const uint64_t now = GetTickCount64(); if (!g_st_on) return 0; for (int i = 0; i < ST_N; ++i) if (g_st_m[i].c == c) return g_st_m[i].blk && now - g_st_m[i].seenT < 400; return 0;
}
// AI files that are never steered (DLC audit 2026-12-23): they fly, roll or have no normal four-way walk, a point on the ground would look broken
static const uint32_t kStNever[] = {
    0x88643664u /* Takurobi */, 0xBB272FEBu, 0x3B06B2DEu /* Flying Bolt */, 0xAB3659F2u /* Karasu Tengu */, 0x06E8311Du /* Itsumade */, 0xACB6C201u, 0x93B56B2Du /* Crucible Wasp */,
    0xB46C2B99u /* Oni-bi */, 0x9C95D3DCu /* Kasha wheel */, 0x28900D68u /* Doronyudo */, 0xE1C93C75u /* Akaname */, 0x7DED4F2Au, 0x50F32F26u, 0xD90DF1E5u /* mermaids */};
static int StNever(uint32_t file) { for (size_t i = 0; i < sizeof kStNever / sizeof kStNever[0]; ++i) if (kStNever[i] && kStNever[i] == file) return 1; return 0; }
static int StClassOf(int role) { return role == RO_SKIRM || role == RO_SWARM ? ST_C_QUICK : role == RO_NONE || role == RO_PRESSER || role == RO_BREAKER || role == RO_ANCHOR ? ST_C_FRONT : ST_C_NATIVE; }
static int StRoleOf(uint64_t c, int f, uint32_t key) { for (int i = 0; i < SQ_SLOTS; ++i) if (g_sq_e[i].chr == c && g_sq_e[i].alive && g_sq_e[i].role) return g_sq_e[i].role; return RoData(f, key) & 15; }

// ---- the game's functions: found by pattern once, all or nothing ----
static int GaStateOf(uint64_t c, int f, uint64_t row); static int GaAtYou(uint64_t c, uint64_t me);   // slots_tick.h
#include "steer_sites.h"   // kStPat[], ST_KIND (the brain's unused position), the stock bytes of the two hooked functions
static uint64_t (*o_st_move)(uint64_t brain, int kind, int speed, int a4, const float* off, uint8_t a6);
static uint64_t (*o_st_upd)(uint64_t brain, float dt);
static void (*g_st_setpos)(uint64_t brain, const float* p, int kind);
static uint64_t (*g_st_ground)(uint64_t unused, const float* p, uint64_t chr);
static uint8_t (*g_st_stop)(uint64_t brain);                       // the game's own "he must not act now"
static uint8_t (*g_st_flag)(uint64_t brain, int who, int flag);
static uint32_t g_st_o[ST_O_N];
__attribute__((aligned(16))) static const float kStNoOff[4] = {0, 0, 0, 0};   // no offset from the point
static int StLiveOf(uint64_t brain) { for (int i = 0; i < ST_N; ++i) { const uint64_t b = (uint64_t)g_st_l[i].brain; if (b == brain) return i; } return -1; }
static int StPoint(int k, uint64_t brain, float* p, int* run) { const LONG s = g_st_l[k].seq; MemoryBarrier(); memcpy(p, g_st_l[k].p, 16); *run = g_st_l[k].run; MemoryBarrier(); return !(s & 1) && g_st_l[k].seq == s && (uint64_t)g_st_l[k].brain == brain; }   // 0 = the entry changed meanwhile
static void StFault(const char* what) { const LONG n = InterlockedIncrement(&g_st_n_fault); if (n <= 5) Log("FLANK fault %ld in %s%s", n, what, n == 5 ? ": off for this session" : " (a level change?)"); if (n >= 5) g_st_on = 0; }
static int StGo(uint64_t brain, const float* p) { __try { g_st_setpos(brain, p, ST_KIND); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { StFault("the position setter"); return 0; } }
static int StAtYou(uint64_t brain) { const uint64_t c = GaChrOf(brain), me = PlayerChar(); return c && me && GaAtYou(c, me); }   // not when he fights your companion
// MoveToTarget: the tree sends him to you (kind 0 or 2) - he goes to his spot instead. Everything else passes through untouched, and he is not walked a second time in this frame
static int LdMove(uint64_t brain, int kind, int a4, uint8_t a6, uint64_t* ret); static void LdAfter(uint64_t brain); static void LdInstall(void);   // ledge_tick.h: straight over a step
static int UsMove(uint64_t brain, int kind, int speed, int a4, uint8_t a6, uint64_t* ret); static void UsKind(uint64_t brain, int kind); static void UsAfter(uint64_t brain); static void UsInstall(void);   // unstick_tick.h: round what he is stuck on
static const uint8_t* g_st_movefn;
static uint64_t h_st_move(uint64_t brain, int kind, int speed, int a4, const float* off, uint8_t a6) {
    { uint64_t r; if (LdMove(brain, kind, a4, a6, &r) || UsMove(brain, kind, speed, a4, a6, &r)) return r; }
    const int k = g_st_on && g_ga_enable ? StLiveOf(brain) : -1; if (k >= 0) { InterlockedExchange(&g_st_l[k].moved, 1); if (kind != 0 && kind != 2) InterlockedIncrement(&g_st_n_other); }
    if (k >= 0 && (kind == 0 || kind == 2) && StAtYou(brain)) {
        __attribute__((aligned(16))) float p[4]; int run = 0;
        if (StPoint(k, brain, p, &run) && StGo(brain, p)) {
            InterlockedIncrement(&g_st_n_tree); UsKind(brain, ST_KIND);
            return o_st_move(brain, ST_KIND, run && (speed == 4 || speed == 7) ? 5 : speed, a4, kStNoOff, a6);
        }
    }
    return o_st_move(brain, kind, speed, a4, off, a6);
}
// one AI frame of one enemy: if his tree did not move him and he has nothing else to do, he walks to his spot. Everything the walk function relies on is looked at first
// (mapped 2026-12-23: a missing input object crashes it, a paused enemy keeps the stick, two walks in one frame count his "stuck" clock twice)
enum { ST_W_WANT = 1, ST_W_PART, ST_W_BUTTON, ST_W_MODE, ST_W_CODE, ST_W_STOP, ST_W_BUSY, ST_W_FAULT, ST_W_N };   // why not
static volatile LONG g_st_why[ST_W_N];
static __attribute__((noinline)) int StIdle(uint64_t brain) {
    __try {
        uint64_t comp = 0, c = 0, inp = 0, q = 0; uint32_t v = 0;
        if (*(volatile uint8_t*)(brain + OFF_WANT) || !Rd64(brain + 8, &comp) || !comp || !Rd64(comp, &c) || !c || RxBrain(c) != brain || !StAtYou(brain)) return ST_W_WANT;
        if (!Rd64(brain + 0x10, &q) || !q || !Rd64(brain + 0x28, &q) || !q || !Rd64(c + g_st_o[ST_O_NAV], &q) || !q || !Rd64(c + 0xE8, &q) || !q) return ST_W_PART;
        if ((!Rd64(comp + 0x28, &inp) || !inp) && (!Rd64(comp + 0x18, &inp) || !inp)) return ST_W_PART;
        for (int i = 0; i < 4; ++i) if (!Rd64(inp + g_st_o[ST_O_PRESSED] + 8 * (uint64_t)i, &q) || q) return ST_W_BUTTON;   // the tree pressed a button: an attack, a dodge, a jump begins
        if (*(volatile uint32_t*)(brain + g_st_o[ST_O_MODE]) != 1 || *(volatile uint8_t*)(brain + g_st_o[ST_O_ALLY]) || *(volatile uint8_t*)(brain + g_st_o[ST_O_ALLY] + 2) || *(volatile uint32_t*)(c + g_st_o[ST_O_PAUSE])) return ST_W_MODE;
        v = *(volatile uint32_t*)(brain + g_st_o[ST_O_CODE]); if (v == 0x11 || v == 0x12 || v == 0x13 || v == 0x84 || v == 0x85 || v == 0x147) return ST_W_CODE;   // he returns to his post, patrols, ..
        if (g_st_stop(brain) || g_st_flag(brain, 1, 1)) return ST_W_STOP;
        const uint64_t row = RxRow(RxCtrl(c)); uint16_t mo = 0, id = 0; int last = 0; if (!row || !RxRd16(row + 0x20, &mo) || !RxRd16(row + 0x0C, &id) || RxIsReact(mo) || RxEngineMotion(mo)) return ST_W_BUSY;
        const int info = GaLookup(g_ga_tb, brain); return info >= 0 && !GaLeftAlone(info) && !RxBusyLast(GaInfoFile(info), id, &last) ? 0 : ST_W_BUSY;
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedIncrement(&g_st_n_fault); return ST_W_FAULT; }
}
static __attribute__((noinline)) void StWalkOwn(uint64_t brain, int run) {
    __try { uint64_t r; if (UsMove(brain, ST_KIND, run ? 5 : 4, 4, 0, &r)) return; o_st_move(brain, ST_KIND, run ? 5 : 4, 4, kStNoOff, 0); InterlockedIncrement(&g_st_n_own); }
    __except (EXCEPTION_EXECUTE_HANDLER) { StFault("the game's walk"); }
}
// he may attack now: the point is his no longer, he goes for you (group_ai.h, from the game's AI, in the same frame)
static void StDrop(uint64_t brain) { for (int i = 0; i < ST_N; ++i) InterlockedCompareExchange64(&g_st_l[i].brain, 0, (LONG64)brain); }
static volatile LONG g_st_tid_ai, g_st_tid_tick;
static uint64_t h_st_upd(uint64_t brain, float dt) {
    if (!g_st_tid_ai) g_st_tid_ai = (LONG)GetCurrentThreadId();
    int k = g_st_on && g_ga_enable ? StLiveOf(brain) : -1; if (k >= 0) InterlockedExchange(&g_st_l[k].moved, 0);
    const uint64_t r = o_st_upd(brain, dt);
    if (k >= 0 && g_st_on && !g_st_l[k].moved) { __attribute__((aligned(16))) float p[4]; int run = 0;
        if (StPoint(k, brain, p, &run)) { const int why = StIdle(brain); if (why) InterlockedIncrement(&g_st_why[why]); else if (StGo(brain, p)) StWalkOwn(brain, run); } }
    LdAfter(brain); UsAfter(brain); return r;
}
static void StInstall(void) {
    if (g_st_hooked || !g_st_on) return; g_st_hooked = -1;
    AiPat P[ST_P_N]; for (int i = 0; i < ST_P_N; ++i) P[i].p = kStPat[i]; AiFind(P, ST_P_N);
    for (int i = 0; i < ST_P_N; ++i) if (P[i].hits != 1) { g_st_on = 0; Log("FLANK off: the game's %s was not found on this game version (%d matches)", kStName[i], P[i].hits); return; }
    if (!AI_NEED("[Flank]", AO_WANT, AO_ENEMYFLAG)) { g_st_on = 0; return; }
    for (int i = 0; i < ST_O_N; ++i) { const uint8_t* a = P[kStOff[i].fn].at + kStOff[i].at; int ok = 1; for (int k = 0; k < kStOff[i].n; ++k) ok &= a[k] == kStOff[i].op[k];
        if (ok && !kStOff[i].call) { memcpy(&g_st_o[i], a + kStOff[i].n, 4); ok = g_st_o[i] >= 0x10 && g_st_o[i] < 0x10000; }
        if (!ok) { g_st_on = 0; Log("FLANK off: \"%s\" is not where it should be on this game version", kStOff[i].what); return; } }
    g_st_stop = (void*)AiRel(P[ST_P_UPD].at + kStOff[ST_O_STOP].at); g_st_flag = (void*)AiRel(P[ST_P_MOVE].at + kStOff[ST_O_FLAG].at);
    g_st_setpos = (void*)P[ST_P_SETPOS].at; g_st_ground = (void*)P[ST_P_GROUND].at;
    if (!AI_HOOK(o_st_move, P[ST_P_MOVE].at, kStMoveHead, ST_MOVE_NHEAD, h_st_move, "FLANK the game's walk (MoveToTarget)")) { g_st_on = 0; return; }
    if (!AI_HOOK(o_st_upd, P[ST_P_UPD].at, kStUpdHead, ST_UPD_NHEAD, h_st_upd, "FLANK one AI frame")) Log("FLANK: idle enemies stay idle, only the ones that walk are steered");
    g_ga_on_slot = StDrop; g_st_hooked = 1; g_st_movefn = P[ST_P_MOVE].at; LdInstall(); UsInstall();
}
static void StLoadIni(const char* ini) {
    g_st_on = GetPrivateProfileIntA("Flank", "Enable", 0, ini) != 0; g_st_log = GetPrivateProfileIntA("Flank", "Log", 0, ini) != 0;
    g_st_range = EcClamp((int)GetPrivateProfileIntA("Flank", "RangeCm", 2200, ini), 500, 5000); g_st_step = EcClamp((int)GetPrivateProfileIntA("Flank", "StepDeg", 45, ini), 15, 90); g_ln_on = GetPrivateProfileIntA("Flank", "Narrow", 1, ini) != 0;
    Log("FLANK ini: Enable %d, within %d cm of you, %d deg per leg, Log %d, narrow places %d", g_st_on, g_st_range, g_st_step, g_st_log, g_ln_on);
}
static void StPublish(const uint64_t* br, const float (*p)[4], const int* run, int n) {   // same enemy = same entry, so the hooks see him without a gap
    for (int i = 0; i < ST_N; ++i) { const uint64_t b = (uint64_t)g_st_l[i].brain; int in = 0; for (int j = 0; b && j < n; ++j) in |= br[j] == b; if (b && !in) InterlockedExchange64(&g_st_l[i].brain, 0); }
    for (int j = 0; j < n; ++j) { int k = StLiveOf(br[j]); if (k < 0) for (int i = 0; i < ST_N && k < 0; ++i) if (!g_st_l[i].brain) k = i; if (k < 0) return;
        InterlockedIncrement(&g_st_l[k].seq); InterlockedExchange64(&g_st_l[k].brain, 0); memcpy(g_st_l[k].p, p[j], 16); g_st_l[k].run = run[j]; InterlockedIncrement(&g_st_l[k].seq); InterlockedExchange64(&g_st_l[k].brain, (LONG64)br[j]); }
}
static int StWalkable(const float* p, uint64_t c) { __try { return (uint8_t)(g_st_ground(0, p, c) != 0); } __except (EXCEPTION_EXECUTE_HANDLER) { StFault("the ground check"); return 0; } }

static struct { double job[4], in[4]; ULONGLONG from; LONG n0[6], w0[ST_W_N]; } g_st_s;
static void StLog(ULONGLONG now) {
    volatile LONG* const c[6] = {&g_st_n_tree, &g_st_n_own, &g_st_n_stuck, &g_st_n_nowalk, &g_st_n_cut, &g_st_n_other};
    LONG ww[ST_W_N]; for (int i = 0; i < ST_W_N; ++i) ww[i] = g_st_why[i] - g_st_s.w0[i];
    const double s = g_st_s.job[1] + g_st_s.job[2] + g_st_s.job[3];
    if (s >= 5.0) Log("FLANK %.0f s: enemy time pressing %.0f s, flanking %.0f s (in place %.0f%%), cutting you off %.0f s | walked to his spot by the tree %ld, by us %ld frames, somewhere else by the tree %ld | got nowhere %ld times, spot not walkable %ld, sent in front of you %ld, in a narrow place %.0f s | not walked by us because: wants to attack %ld, part missing %ld, pressed a button %ld, paused or an ally %ld, own errand %ld, must not act %ld, in a move %ld | faults %ld",
        (double)(now - g_st_s.from) / 1000.0, g_st_s.job[1], g_st_s.job[2], g_st_s.job[2] > 0 ? 100.0 * g_st_s.in[2] / g_st_s.job[2] : 0.0, g_st_s.job[3], *c[0] - g_st_s.n0[0], *c[1] - g_st_s.n0[1], *c[5] - g_st_s.n0[5], *c[2] - g_st_s.n0[2], *c[3] - g_st_s.n0[3], *c[4] - g_st_s.n0[4], g_ln_t,
        ww[1], ww[2], ww[3], ww[4], ww[5], ww[6], ww[7], g_st_n_fault);
    g_ln_t = 0; memset(&g_st_s, 0, sizeof g_st_s); g_st_s.from = now; for (int i = 0; i < 6; ++i) g_st_s.n0[i] = *c[i];
    for (int i = 0; i < ST_W_N; ++i) g_st_s.w0[i] = g_st_why[i];
}
// the ways out from where you stand: three of LN_DIRS each time, all of them in 0.8 s; begun anew when you have gone a metre. The last whole picture counts
static struct { uint8_t len[LN_DIRS], next[LN_DIRS]; float x, y, z; int at, ready, narrow, nl; LnLane l[LN_LANES]; ULONGLONG since; } g_ln;
static int LnWay(const float* p, int k) {   // how far it is free: 0, 1 (4.5 m), 2, 3
    const float a = (float)k * (6.2831853f / LN_DIRS), s = sinf(a), c = cosf(a); float px = p[0], py = p[1], pz = p[2];
    for (int q = 1; q <= 6; ++q) { const float r = (float)(LN_NEAR * q / 2), x = p[0] + s * r, z = p[2] + c * r; float g; if (!ScGround(ScGameRay, x, py, z, &g) || fabsf(g - py) > 160.0f || !ScClear(ScGameRay, px, py + 110.0f, pz, x, g + 110.0f, z)) return (q - 1) / 2; px = x; py = g; pz = z; } return 3; }
static void LnLook(const float* pp, int fighters, ULONGLONG now) {
    if (!g_ln_on || fighters < LN_MIN) { g_ln.ready = g_ln.narrow = g_ln.at = 0; return; } ScInstall(); if (!g_sc_fn) { g_ln.narrow = 0; return; }
    const float dx = pp[0] - g_ln.x, dz = pp[2] - g_ln.z; if (!g_ln.at || dx * dx + dz * dz > 100.0f * 100.0f) { float g; if (!ScGround(ScGameRay, pp[0], pp[1], pp[2], &g)) return; g_ln.x = pp[0]; g_ln.y = g; g_ln.z = pp[2]; g_ln.at = 0; }
    const float o[3] = {g_ln.x, g_ln.y, g_ln.z}; for (int k = 0; k < 3 && g_ln.at < LN_DIRS; ++k, ++g_ln.at) g_ln.next[g_ln.at] = (uint8_t)LnWay(o, g_ln.at);
    if (g_ln.at < LN_DIRS) return; g_ln.at = 0; memcpy(g_ln.len, g_ln.next, sizeof g_ln.len); g_ln.ready = 1; const int was = g_ln.narrow; g_ln.narrow = LnNarrow(g_ln.len, was); g_ln.nl = g_ln.narrow ? LnLanes(g_ln.len, g_ln.l) : 0; if (!g_ln.nl) g_ln.narrow = 0;
    if (g_ln.narrow != was) { if (g_ln.narrow) { InterlockedIncrement(&g_ln_n); g_ln.since = now; } static int nl; if (nl++ < 300) { if (g_ln.narrow) Log("NARROW a tight place: %d of %d ways open, %d lane(s), the first at %.0f deg, %d wide, %d cm | %d of them: one or two press in each lane, the others stand in rows behind", LnOpen(g_ln.len), LN_DIRS, g_ln.nl, g_ln.l[0].a, g_ln.l[0].w, g_ln.l[0].len, fighters); else Log("NARROW over after %.1f s: %d ways open", (double)(now - g_ln.since) / 1000.0, LnOpen(g_ln.len)); } } }
static __attribute__((noinline)) void StTick(void) {
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 100) return; if (g_st_tid_ai && !g_st_tid_tick) { g_st_tid_tick = (LONG)GetCurrentThreadId(); Log("FLANK threads: the game's AI %lu, this tick %lu%s", (DWORD)g_st_tid_ai, (DWORD)g_st_tid_tick, g_st_tid_ai == g_st_tid_tick ? " (the same)" : ""); } const int dms = last && now - last < 1000 ? (int)(now - last) : 100; last = now;
    static uint64_t br[ST_N]; static __attribute__((aligned(16))) float pt[ST_N][4]; static int rn[ST_N]; int np = 0;
    if (!g_st_on || !g_ga_enable || g_st_hooked != 1) { g_st_running = 0; if (g_st_hooked == 1) StPublish(br, pt, rn, 0); return; }
    const uint64_t me = PlayerChar(); float pp[4], fx = 0, fz = 0; const DWORD now32 = (DWORD)now;
    if (!me || !PlayerPos(pp) || !RxRdF(me + 0x140, &fx) || !RxRdF(me + 0x148, &fz)) { g_st_running = 0; StPublish(br, pt, rn, 0); return; }
    if (!g_st_rng) g_st_rng = now32 ^ 0x57EE4u;
    // where you look and where you run
    static float front; static int offMs; const float look = fx * fx + fz * fz > 0.25f ? FkAngle(0, 0, fx, fz) : front; front = StFront(front, look, dms, &offMs);
    static float hx[6], hz[6]; static int hn; if (hn && (fabsf(hx[(hn - 1) % 6] - pp[0]) > 1500.0f || fabsf(hz[(hn - 1) % 6] - pp[2]) > 1500.0f)) hn = 0;   // a warp
    hx[hn % 6] = pp[0]; hz[hn % 6] = pp[2]; ++hn; if (hn > 600000) hn = 6 + hn % 6; float vx = 0, vz = 0; if (hn >= 6) { vx = (pp[0] - hx[hn % 6]) / 0.5f; vz = (pp[2] - hz[hn % 6]) / 0.5f; }
    static int runMs; static float runDir; const float sp = sqrtf(vx * vx + vz * vz);
    static StE e[ST_N]; static struct { float x, y, z; uint64_t brain; int f; } w[ST_N]; int n = 0; float ax = 0, az = 0;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxNear(list, RX_LIST_GUARD, me, g_st_range);
    for (int i = 0; i < cnt && n < ST_N; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d3 = RxDist(c, me); if (d3 < 0 || d3 > g_st_range || !RxAware(c, now32) || RxSkip(c, now32)) continue;
        { uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) continue; }
        float x = 0, y = 0, z = 0; if (!RxRdF(c + 0x110, &x) || !RxRdF(c + 0x114, &y) || !RxRdF(c + 0x118, &z)) continue;
        const uint64_t row = RxRow(RxCtrl(c)), brain = RxBrain(c); const int f = row ? RxFileOf(c, row, now32) : -1; uint32_t key = 0; GameRead32(c, &key);
        const float dx = x - pp[0], dz = z - pp[2]; StE* q = &e[n]; memset(q, 0, sizeof *q); q->c = c; q->a = FkAngle(pp[0], pp[2], x, z); q->d = (int)sqrtf(dx * dx + dz * dz);
        q->cls = (uint8_t)(f < 0 || RxHandsOffFile(f) || StNever(kRxFileKey[f]) ? ST_C_NATIVE : StClassOf(StRoleOf(c, f, key >> 4)));
        const int st = GaStateOf(c, f, row), busy = RxStateOf(c, now32); StMem* m = StMemOf(c, now); m->seenT = now; q->spot = m->spot; q->row = m->row;
        int slot = GaIsCalled(c); if (!slot && GaLock()) { const SlE* s = SlFind(&g_ga_tab, c); slot = s && SlHolds(s, &g_ga_sl, now); GaUnlock(); }
        q->slot = (uint8_t)slot; q->able = (uint8_t)(brain && st == SL_ST_FREE && busy == RX_ST_FREE && fabsf(y - pp[1]) <= (float)g_st_dy && GaAtYou(c, me) && !RxHandsOff(c) && !GaHeld(brain, now));
        w[n].x = x; w[n].y = y; w[n].z = z; w[n].brain = brain; w[n].f = f; ax += dx; az += dz; ++n;
    }
    // you run when you are fast for half a second, not towards them, and have not swung lately
    const int away = n && sp > 300.0f && vx * ax + vz * az < 0.35f * sp * sqrtf(ax * ax + az * az) && (!g_tp_on || now - g_tp_active > 800);
    runMs = away ? runMs + dms : 0; if (away) runDir = FkAngle(0, 0, vx, vz); const int run = runMs >= 400;
    g_st_running = run; g_st_rundir = runDir; StPlan(e, n, front, run, runDir);
    { int fi = 0; for (int i = 0; i < n; ++i) fi += e[i].cls != ST_C_NATIVE; LnLook(pp, fi, now); if (g_ln.narrow) { LnPlan(e, n, g_ln.l, g_ln.nl); g_ln_t += dms / 1000.0; } }
    static float oa[ST_N]; static int od[ST_N]; for (int i = 0; i < n; ++i) { oa[i] = e[i].a; od[i] = e[i].d; }
    for (int i = 0; i < n; ++i) {
        StMem* m = StMemOf(e[i].c, now); if (e[i].job == ST_J_CUT && m->job != ST_J_CUT) InterlockedIncrement(&g_st_n_cut);
        const int sp = e[i].spot >= ST_SPOTS ? -1 : e[i].spot;   // in front of you: no fixed spot to remember
        const int row = e[i].nar ? e[i].row : 0; m->blk = e[i].blk;
        if (m->spot != sp || m->job != e[i].job || m->row != row || m->nar != e[i].nar) { m->row = (uint8_t)row; m->nar = e[i].nar; m->hx = w[i].x; m->hz = w[i].z; m->restT = m->legT = 0; m->ja = m->jr = 0; m->chkT = 0; if (e[i].job != ST_J_CUT) m->in = 0; }
        m->spot = (int8_t)sp; m->job = e[i].job;
        if (!e[i].job) { if (!e[i].slot) m->in = 0; continue; }
        if (e[i].nar == 2) {   // the lane bends or ends before his row: he stays about where he is, a step back and forth
            if (now < m->pauseT) continue; const float bx = m->hx - pp[0], bz = m->hz - pp[2], bl = hypotf(bx, bz), st = ((now / 1700 + (uint64_t)i) & 1) && bl > 1 ? 80.0f / bl : 0.0f; float* p = pt[np]; p[0] = m->hx + bx * st; p[1] = w[i].y; p[2] = m->hz + bz * st; p[3] = 1.0f;
            if (!StWalkable(p, e[i].c)) { p[0] = m->hx; p[2] = m->hz; if (!StWalkable(p, e[i].c)) { m->pauseT = now + 1500; continue; } } g_st_s.job[ST_J_PRESS] += dms / 1000.0; rn[np] = 0; br[np] = w[i].brain; ++np; continue; }
        float ga, gr, sa, sr; StGoal(&e[i], front, runDir, m->ja, m->jr, &ga, &gr); const int in = StArrived(e[i].a, e[i].d, ga, gr);
        m->in = (uint8_t)(in && e[i].job != ST_J_PRESS); const double dt = dms / 1000.0; g_st_s.job[e[i].job] += dt; if (in) g_st_s.in[e[i].job] += dt;
        if (in && e[i].job != ST_J_CUT) {   // there: a moment of his own (guard, side step, stare), then the next step in or out, so he never just stands
            if (m->legT && (now > m->legT || StLegDone(e[i].a, e[i].d, ga, gr))) { m->legT = 0; m->restT = 0; }
            if (!m->legT) { if (!m->restT) m->restT = now + 60 + RxRand(&g_st_rng) % 240; if (now < m->restT) { m->chkT = 0; continue; }
                m->restT = 0; m->legT = now + 1300; StLeg(&m->ja, &m->jr, RxRand(&g_st_rng)); StGoal(&e[i], front, runDir, m->ja, m->jr, &ga, &gr); } }
        if (now < m->pauseT) continue;
        // gets nowhere (a wall, a crowd, a move we do not know): leave him alone for a while
        if (!m->chkT) { m->chkT = now; m->cx = w[i].x; m->cz = w[i].z; } else if (now - m->chkT >= 900) { const float mx = w[i].x - m->cx, mz = w[i].z - m->cz;
            if (mx * mx + mz * mz < 45.0f * 45.0f) { InterlockedIncrement(&g_st_n_stuck); m->pauseT = now + 2500; m->spot = -1; m->chkT = 0; continue; } m->chkT = now; m->cx = w[i].x; m->cz = w[i].z; }
        if (e[i].nar) { sa = ga; sr = gr; } else FkArcStep(e[i].a, ga, e[i].d, (int)gr, g_st_step, oa, od, n, i, &sa, &sr); if (StDiff(e[i].a, ga) < 25.0f && sr > gr) sr = gr;
        { const __attribute__((aligned(16))) float feet[4] = {w[i].x, w[i].y, w[i].z, 1.0f}; if (!StWalkable(feet, e[i].c)) { InterlockedIncrement(&g_st_n_nowalk); m->pauseT = now + 1500; continue; } }   // on a roof, a ledge, in the air
        int ok = 0; for (int t = 0; t < 3 && !ok; ++t) { const float r = sr + (t == 1 ? -130.0f : t == 2 ? 160.0f : 0.0f); float gx, gz; FkPoint(pp[0], pp[2], sa, r, &gx, &gz); pt[np][0] = gx; pt[np][1] = pp[1]; pt[np][2] = gz; pt[np][3] = 1.0f; ok = StWalkable(pt[np], e[i].c); if (ok) { const __attribute__((aligned(16))) float mid[4] = {(gx + w[i].x) * 0.5f, (pp[1] + w[i].y) * 0.5f, (gz + w[i].z) * 0.5f, 1.0f}; ok = StWalkable(mid, e[i].c); } }
        if (!ok) { InterlockedIncrement(&g_st_n_nowalk); m->pauseT = now + 700; m->spot = -1; continue; }
        const float ex = pt[np][0] - w[i].x, ez = pt[np][2] - w[i].z; rn[np] = e[i].job == ST_J_CUT || ex * ex + ez * ez > 260.0f * 260.0f; br[np] = w[i].brain; ++np;
        if (g_st_log && g_st_nlog < 1500 && e[i].job != ST_J_PRESS && m->chkT == now) { ++g_st_nlog; Log("FLANK %s: enemy %p (%s) at %.0f deg, %d cm -> spot %.0f deg, %.0f cm (front %.0f)", e[i].job == ST_J_CUT ? "cuts you off" : "goes round", (void*)e[i].c, kRoName[StRoleOf(e[i].c, w[i].f, 0)], e[i].a, e[i].d, ga, gr, front); }
    }
    StPublish(br, pt, rn, np);
    if (!g_st_s.from) g_st_s.from = now; if (now - g_st_s.from >= 10000) StLog(now);
}
