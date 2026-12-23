// user #22589 / #22592: Practice FREEZE + FRAME-ADVANCE, game side. Included by training.c after frame_meter_game.h. Decisions: practice_freeze.h
// (tests/practice_freeze_test.c has the engine simulation). Menu: Boss Rematch practice_stats_menu.h (Practice hub rows 'Freeze fight' / 'Step 1 frame').
//   Hold   : the existing F9 freeze mechanism (#9595 / #9658): +1 on the engine stop request counter #3 (G+0x59C), own flag g_fz_hold (CAS, like the
//            menu pause), so it never releases the F9 debug freeze, the menu pause or the game's own requests.
//   Step   : the call to the stop latch at 5AD64A (FrameDtSetup) is chained (E8 rel32 -> near stub -> h_fzlatch, installed on the game thread the
//            first time the freeze is used). During an open step G+0x58B is cleared right after the latch, so the whole frame runs at the normal
//            game time scale; afterwards the flag is put back to the counter's truth (never 1 with the counter at 0).
//   Clock  : the game-time sum here (g_fz_own; the Frame Meter is its own mod and steps its own clock by the same game time: training.step).
//   Pump   : FzTick (h_pump, after TrMeterLinkTick): requests, safety release, step accounting, log lines.
//   Keys   : the Input tool (FzKeys, every pump tick; Practice live): [Debug] FreezeKey (F9, the one freeze key: while Practice is live it
//            drives this freeze, else the debug freeze in training_debug.h), [Practice] StepKey (F6; hold = repeat after 350 ms, every 80 ms).
//            The pump ticks while the game is frozen: the stop request sets the time scale to 0 and logic and render go on (FzTick itself,
//            which carries out the unfreeze and the steps, always ran there). A pump that stands could not act on a key either.
//   Watch  : own thread FzWatchThread: the hold is dropped if the pump has not ticked for 2 s.
static FzState g_fz;
static volatile LONG g_fz_hold, g_fz_over, g_fz_frames, g_fz_steps, g_fz_rq_op, g_fz_rq_steps, g_fz_off, g_fz_lines;
static N3Key g_fz_kFreeze, g_fz_kStep;  // game thread
static int g_fz_latch_hooked;  // 0 not tried, 1 on, 2 failed
typedef void (*FzLatchFn)(uint64_t);
static FzLatchFn o_fzlatch;
static uint64_t g_fz_boss[N3T_SLOTS], g_fz_player; static DWORD g_fz_t0; static double g_fz_own; static uint32_t g_fz_610; static int g_fz_610ok, g_fz_src = -1;
static void FzLog(const char* fmt, ...) { if (InterlockedIncrement(&g_fz_lines) > 4000) return; char m[600]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
static void FzLoadIni(const char* ini) {
    const N3InputApi* t = N3InputGet();
    if (t) { t->bind("Training", "Debug", "FreezeKey"); t->bind("Training", "Practice", "StepKey"); }  // here on the worker: it reads the manifest and the ini
    char old[32], now[32];  // [Practice] FreezeKey was a second setting for the same key
    GetPrivateProfileStringA("Practice", "FreezeKey", "", old, sizeof old, ini); GetPrivateProfileStringA("Debug", "FreezeKey", "120", now, sizeof now, ini);
    if (old[0] && _stricmp(old, now)) Log("PRACTICE FREEZE: [Practice] FreezeKey = %s is not used any more. The freeze key is [Debug] FreezeKey = %s everywhere; change it on the Hotkeys page", old, now);
}
// Every pump tick, frozen or not. A press outside Practice is not kept for later.
static void FzKeys(void) {
    static DWORD down, last; static int held;
    const DWORD now = GetTickCount();
    const uint32_t f = N3KeyPressed(&g_fz_kFreeze, "Training", "Debug", "FreezeKey"), s = N3KeyPressed(&g_fz_kStep, "Training", "Practice", "StepKey");
    { const char* w = N3InputWhy(); if (w) Log("KEYS: %s", w); }
    if (!g_pst_live || g_fz_off) { held = 0; return; }
    if (f) { InterlockedExchange(&g_fz_rq_op, 3); FzLog("PRACTICE FREEZE key: toggle (now %s)", g_fz_hold ? "frozen -> run" : "running -> freeze"); }
    if (s) { InterlockedExchangeAdd(&g_fz_rq_steps, (LONG)s); held = 1; down = last = now; }
    else if (held && !(N3KeyState(&g_fz_kStep) & N3IN_KEY_DOWN)) held = 0;
    else if (held && now - down >= 350 && now - last >= 80) { if (!g_fz.queued && !g_fz.open && !g_fz_rq_steps) InterlockedIncrement(&g_fz_rq_steps); last = now; }  // hold = repeat
}
// Our stop request, thread-safe and idempotent (CAS on g_fz_hold): only the holder's own +1 is ever taken back.
static __attribute__((noinline)) int FzHoldSet(int on, const char* why) {
    volatile LONG* c = DbgStopCounter(); if (!c) { if (on) FzLog("PRACTICE FREEZE: no frame manager, not frozen"); return 0; }
    __try {
        if (on) { if (InterlockedCompareExchange(&g_fz_hold, 1, 0) != 0) return 1; g_fz_t0 = GetTickCount(); InterlockedIncrement(c); }
        else { if (InterlockedCompareExchange(&g_fz_hold, 0, 1) != 1) return 1; LONG v; do { v = *c; if (v <= 0) break; } while (InterlockedCompareExchange(c, v - 1, v) != v); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PRACTICE FREEZE: stop counter write faulted"); InterlockedExchange(&g_fz_hold, 0); return 0; }
    FzLog("PRACTICE FREEZE %s (%s; stop counter #3 now %ld, time scale %.3f)", on ? "ON" : "OFF", why, *c, DbgTimeScale());
    return 1;
}
// Chained latch 89B6EC(G+0x588) at its FrameDtSetup call (game thread, frame start, before the time scale is computed).
static void h_fzlatch(uint64_t flags) {
    o_fzlatch(flags);
    if (!g_fz_hold && !g_fz_over) return;
    __try {
        volatile uint8_t* f = (volatile uint8_t*)flags; volatile LONG* c = (volatile LONG*)(flags + 8 + 4 * 3);
        const int run = g_fz_hold && !g_fz_off ? FzLatch(&g_fz, f[4] != 0) : 0;
        if (run || g_fz_over) f[3] = (uint8_t)FzFlag(*c != 0, run);
        InterlockedExchange(&g_fz_over, run);
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_fz_off, 1); InterlockedExchange(&g_fz_over, 0); }
}
static int FzLatchInstall(void) {
    if (g_fz_latch_hooked) return g_fz_latch_hooked == 1;
    g_fz_latch_hooked = 2;
    uint8_t* site = (uint8_t*)(B + Grva(0x5AD64A));
    static const uint8_t pre[7] = {0x48, 0x8D, 0x8F, 0x88, 0x05, 0x00, 0x00};       // lea rcx,[rdi+588h] (v2.02)
    static const uint8_t pre_dlc2[7] = {0x48, 0x8D, 0x8F, 0x90, 0x05, 0x00, 0x00};  // lea rcx,[rdi+590h] (DLC2)
    static const uint8_t lat[10] = {0x48, 0x8D, 0x51, 0x08, 0x41, 0xB8, 0x06, 0x00, 0x00, 0x00};  // 89B6EC: lea rdx,[rcx+8] / mov r8d,6
    if (!Grva(0x5AD64A) || (memcmp(site - 7, pre, 7) && memcmp(site - 7, pre_dlc2, 7)) || site[0] != 0xE8) { Log("PRACTICE FREEZE: latch call 5AD64A bytes differ, frame step OFF (freeze still works)"); PSkip_Off("Training", "PRACTICE FREEZE frame step", NULL);  /* #163749 */ return 0; }
    const uintptr_t prev = (uintptr_t)(site + 5) + *(int32_t*)(site + 1);
    if (prev == B + Grva(0x89B6EC) && memcmp((void*)prev, lat, 10)) { Log("PRACTICE FREEZE: latch 89B6EC bytes differ, frame step OFF"); PSkip_Off("Training", "PRACTICE FREEZE frame step", NULL);  /* #163749 */ return 0; }
    uint8_t* stub = NearPage(site);  // training.c
    if (!stub) { Log("PRACTICE FREEZE: no near stub, frame step OFF"); return 0; }
    stub[0] = 0x48; stub[1] = 0xB8; *(uint64_t*)(stub + 2) = (uint64_t)h_fzlatch; stub[10] = 0xFF; stub[11] = 0xE0;
    o_fzlatch = (FzLatchFn)prev;
    const int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5));
    N3Page pg;
    if (!N3PageOpen(&pg, site, 5, PAGE_EXECUTE_READWRITE)) { Log("PRACTICE FREEZE: latch call page not writable, frame step OFF"); return 0; }
    InterlockedExchange((volatile LONG*)(site + 1), rel);
    N3PageClose(&pg); FlushInstructionCache(GetCurrentProcess(), site, 5);
    g_fz_latch_hooked = 1;
    Log("PRACTICE FREEZE: latch call 5AD64A chained (previous target rva %llX), frame step ready", (unsigned long long)(prev - B));
    return 1;
}
// Game time this tick (ms), the frame meter's formula (FpGameStep).
static __attribute__((noinline)) double FzGameDt(float* tsOut, int* fpsOut) {
    uint64_t g = 0; double d = 0; *tsOut = -1; *fpsOut = 0;
    if (!GrRd64(Grva(0x4759910), &g) || !g) return 0;
    __try {
        const uint32_t gd = TrIsDlc2() ? 8u : 0u;
        const uint32_t n = *(volatile uint32_t*)(g + 0x610 + gd); const int fps = *(volatile int32_t*)(g + 0x614 + gd); const float ts = *(volatile float*)(g + 0x624 + gd);
        uint32_t k = g_fz_610ok ? n - g_fz_610 : 1; g_fz_610 = n; g_fz_610ok = 1; if (k > 8) k = 8;
        *tsOut = ts; *fpsOut = fps;
        if (fps > 0 && fps <= 1000 && ts >= 0.0f && ts < 16.0f) d = (double)k * 1000.0 * (double)ts / (double)fps;
    } __except (EXCEPTION_EXECUTE_HANDLER) { d = 0; }
    return d;
}
static __attribute__((noinline)) int FzBossDead(uint64_t a) { uint64_t st = 0; int dead = 0; if (!Rd64(a + 0x3A0, &st) || !st) return 0; uint32_t v = 0; if (GameRead32(st + 0x48, &v)) dead = (int32_t)v == 1; return dead; }
static void FzTick(void) {
    FzKeys();
    float ts; int fps; const double d = FzGameDt(&ts, &fps);
    g_fz_own += d;
    if (g_fz_hold && !g_fz.held) FzHoldSet(0, "state mismatch");  // never keep a hold the state machine does not know
    if (g_fz.held && !g_fz_hold) { g_fz.held = 0; g_fz.want = 0; g_fz.open = 0; g_fz.queued = 0; }  // released elsewhere (watchdog / Return)
    const LONG op = InterlockedExchange(&g_fz_rq_op, 0), nst = InterlockedExchange(&g_fz_rq_steps, 0);
    if (op) FzRequest(&g_fz, op == 3 ? -1 : op == 1 ? 1 : 0);
    for (LONG i = 0; i < nst; ++i) FzRequestStep(&g_fz);
    if (!g_fz.want && !g_fz.held && !g_fz_over) { InterlockedExchange(&g_fz_frames, 0); return; }
    if (g_fz.want && !g_fz.held) FzLatchInstall();  // frame step; the freeze alone works without it
    // safety
    int live = g_tr.active != 0, bossSame = 1, bossDead = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) { const uint64_t a = BvActor(s); if (a) live = 1; if (g_fz.held && g_fz_boss[s]) { if (a != g_fz_boss[s]) bossSame = 0; else if (FzBossDead(a)) bossDead = 1; } }
    const uint64_t me = PlayerChar();
    const int reason = g_fz_off ? FZR_BUSY : FzSafeReason(live, MenuPauseBusy(), bossSame, bossDead, !g_fz.held || me == g_fz_player, g_fz.held ? GetTickCount() - g_fz_t0 : 0);
    const int src = 0;  // tools batch B: always Training's own clock (the Frame Meter's clock is not Training's to read)
    const double clk = g_fz_own;
    if (g_fz.held && src != g_fz_src) { const int64_t c = FzCell(clk); g_fz.cell0 += c - g_fz.cell; g_fz.target += c - g_fz.cell; g_fz.cell = c; }
    g_fz_src = src;
    const int wasOpen = g_fz.open, q = g_fz.queued; int done = 0;
    const int act = FzPump(&g_fz, reason, clk, d, &done);
    if (act == FZ_HOLD) {
        for (int s = 0; s < N3T_SLOTS; ++s) g_fz_boss[s] = BvActor(s);
        g_fz_player = me;
        if (!FzHoldSet(1, "Practice freeze")) { g_fz.held = 0; g_fz.want = 0; }
        else FzLog("PRACTICE FREEZE: frame meter cell %lld (%s clock %.1f ms), bosses A %p B %p, frame step %s", (long long)g_fz.cell0, src ? "meter" : "own", clk, (void*)g_fz_boss[0], N3T_SLOTS > 1 ? (void*)g_fz_boss[1] : 0, g_fz_latch_hooked == 1 ? "ready" : "OFF");
    } else if (act == FZ_RELEASE) {
        FzHoldSet(0, reason != FZR_OK ? FzReasonText(reason) : "Practice unfreeze");
        if (reason != FZR_OK) FzLog("PRACTICE FREEZE auto-released: %s (fail closed)", FzReasonText(reason));
        InterlockedExchange(&g_fz_steps, 0);
    }
    if (done) FzLog("PRACTICE STEP #%d: +%d frame(s), now +%d since the freeze (meter cell %lld, %d engine tick(s), clock %.2f ms, time scale %.3f, fps-for-dt %d)",
        g_fz.steps, g_fz.lastAdv, FzFrames(&g_fz), (long long)g_fz.cell, g_fz.ticks, clk, ts, fps);
    if (wasOpen && !g_fz.open && !done && g_fz.held) FzLog("PRACTICE STEP aborted: no game time for %d ticks (another pause holds time; queued %d)", FZ_STALL_TICKS, q);
    InterlockedExchange(&g_fz_frames, FzFrames(&g_fz)); InterlockedExchange(&g_fz_steps, g_fz.steps);
}
static void FzFail(void) { InterlockedExchange(&g_fz_off, 1); FzHoldSet(0, "exception"); g_fz.held = g_fz.want = g_fz.open = g_fz.queued = 0; Log("PRACTICE FREEZE tick exception: released, freeze OFF until restart"); }
// Fail closed, off the game thread: no game frame for 2 s while frozen = our stop request is taken back.
static DWORD WINAPI FzWatchThread(LPVOID p) {
    (void)p; LONG lastTicks = -1; DWORD tickSeen = GetTickCount();
    for (;;) {
        Sleep(250);
        const DWORD now = GetTickCount();
        if (g_ticks != lastTicks) { lastTicks = g_ticks; tickSeen = now; }
        else if (g_fz_hold && now - tickSeen > 2000) { FzHoldSet(0, "watchdog: the game-thread pump stopped for 2 s"); FzLog("PRACTICE FREEZE auto-released: pump stopped (fail closed)"); }
    }
    return 0;
}
// C API for Boss Rematch's Practice hub. op: 0 off, 1 on, -1 toggle, 2 step 1 frame, 3 query. Returns -2 (no Practice session / Training boss,
// nothing done) or the state: bit 0 frozen (held), bit 1 requested, bit 2 frame step available, bits 8.. frames advanced since the freeze.
N3T_API int Nioh3Training_PracticeFreeze(int op) {
    if (op != 3 && !g_pst_live) return -2;
    if (op == 0 || op == 1 || op == -1) InterlockedExchange(&g_fz_rq_op, op == 1 ? 1 : op == 0 ? 2 : 3);
    else if (op == 2) InterlockedIncrement(&g_fz_rq_steps);
    if (op != 3) Log("PRACTICE FREEZE menu op %d", op);
    const int want = op == 1 || (op == -1 ? !g_fz.want : op == 2 ? 1 : g_fz.want);
    return (g_fz_hold ? 1 : 0) | ((op == 0 ? 0 : want) ? 2 : 0) | (g_fz_latch_hooked != 2 ? 4 : 0) | ((int)g_fz_frames << 8);
}
// The two keys as they are set now (0 = none), for the labels in the menu.
N3T_API int Nioh3Training_PracticeFreezeKeys(void) { return (int)((N3KeyState(&g_fz_kFreeze) >> 8 & 0xFF) | (N3KeyState(&g_fz_kStep) >> 8 & 0xFF) << 8); }
