// trips_native.h - the native Fight now (C2): the boss's own mission load (MissionRequestById, the request Boss Matches' ExecDirect makes,
// bossrush/one/rematch.cpp CallRequestById / FightSlotOk) and the arena warp once it landed. With Training attached its native entry owns the destination exactly as for a Boss Matches Fight now
// (training_native_entry.h EnterTick: arena warp, boss wait, near-boss move, fallback summon, rosters; the tool only makes the request and
// reports the admission, as Boss Matches does). With Training off the tool's own entry warps the player into the arena (the table's
// player start, where the mission script's trigger starts the native fight); the boss is the mission script's, no fallback summon.
#pragma once
// every game address the cross-world switch calls (WarpOtherWorld request, its params, the mission state), found on this build
static int TpXwResolved(void) { return Grva(0x22399B8) && Grva(0x1BF7D68) && Grva(0x3B28FC) && Grva(0x47514D0) && Grva(0x45BC42C); }
// the tool's cross-world switch can run: [ArenaSwap] CrossWorld on and its game code found
static int TpXwOn(void) { return g_cfg_xworld && TpXwResolved(); }

// ---- the native request
static int TpNativeResolved(void) { return Grva(0x2239600) && Grva(0x45BC420) && Grva(0x47514D0); }
// MissionRequestById(mission, slot byte, start point, params) with Boss Matches' params {101 1000000 10100 0 0 0}; 1 = the queue holds it.
static __attribute__((noinline)) int TpNativeRequest(uint32_t mission, uint32_t start, char* why, int n) {
    if (!TpNativeResolved()) { snprintf(why, (size_t)n, "the native mission request is not found on this game version"); return 0; }
    uint64_t mm = 0, ms = 0; uint8_t slot = 0;
    if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) { snprintf(why, (size_t)n, "mission state not readable"); return 0; }
    const size_t qSz = TrIsDlc2() ? 0x68u : 0x58u;
    uint8_t before[3 * 0x68], after[3 * 0x68];
    const uint8_t* qp = (const uint8_t*)(B + Grva(0x45BC420));
    __try { slot = *(volatile uint8_t*)(ms + 0x10); memcpy(before, qp, 3 * qSz); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(why, (size_t)n, "mission queue not readable"); return 0; }
    const int fs = TpQueueFree(before, qSz);  // trips_calc.h
    if (fs < 0) { snprintf(why, (size_t)n, "mission queue full"); return 0; }
    __attribute__((aligned(16))) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};  // movaps [r9] (2239660): 16-byte aligned
    Log("NATIVE 0x%X: MissionRequestById(0x%04X, slot byte %u, start point %u, {101 1000000 10100 0 0 0}), queue slot %d free", mission, mission, slot, start, fs);
    HsAsked(start);
    __try { ((void (*)(uint32_t, uint8_t, uint32_t, const uint32_t*))GrFn(0x2239600))(mission, slot, start, p); }
    __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(why, (size_t)n, "the native request faulted (%08lX)", GetExceptionCode()); return 0; }
    __try { memcpy(after, qp, 3 * qSz); } __except (EXCEPTION_EXECUTE_HANDLER) { snprintf(why, (size_t)n, "mission queue not readable after the request"); return 0; }
    if (!TpQueueSlotOk(after + (size_t)fs * qSz, mission, start)) { snprintf(why, (size_t)n, "the native request was not queued (queue slot %d)", fs); return 0; }
    Log("NATIVE 0x%X: queued in slot %d", mission, fs);
    return 1;
}

// ---- the tool's own native entry (Training off)
static struct { int active, arenaOnly, sawLoad, noCover; ArenaRow* row; uint32_t t0, tReady; } g_tn;
static uint32_t g_tn_host;  // Training owns this mission's destination (its native entry route; running while the route is pending)
static void TpNativeTick(void) {
    if (!g_tn.active) return;
    const uint8_t* st = GameState(); if (!st) return;
    ArenaRow* r = g_tn.row; const DWORD now = GetTickCount();
    uint32_t mis = 0, mode = 0; uint8_t jr = 0;
    const int ready = !st[2] && MsRead(&mis, &jr, &mode) && mis == r->mission && PlayerChar() && StageState() == 5 && CurWorld() == r->world;
    switch (TpNativeStep(now, g_tn.t0, st[2] != 0, &g_tn.sawLoad, ready, &g_tn.tReady, 3000, 300000)) {  // trips_calc.h
    case TN_TIMEOUT: Log("ENTER %s: timeout, giving up", r->id); g_tn.active = 0; EntryLs(0, "native entry timeout"); return;
    case TN_READY: Log("ENTER %s: native mission ready (+%lu ms), settling", r->id, now - g_tn.t0); return;
    case TN_WARP: {
        g_tn.active = 0;
        if (!g_tn.noCover) EntryLsBegin(r);  // the entry loading screen hides the warp (EntryLsTick drops it once the player can move)
        const int w = PcWarp(r->p[0], r->p[1], r->p[2], r->p[3]);
        if (!w) { Log("ENTER %s: arena warp failed; entry cancelled", r->id); EntryLs(0, "warp failed"); return; }
        Log("ENTER %s: %s at %.0f %.0f %.0f (+%lu ms); the mission's own script brings the boss (the tool's entry: Training is off)", r->id,
            g_tn.arenaOnly ? "in the arena, no boss wait (arena only)" : "native arena warp", r->p[0], r->p[1], r->p[2], now - g_tn.t0);
        return; }
    default: return;
    }
}
// Training's route: 1 native pending, 3 fallback pending (still running); 0 / 2 / 4 / 5 / 6 = the entry ended (the boss is live, failed, arena only)
static int TpNativeRunning(void) {
    if (g_tn.active) return 1;
    if (!g_tn_host) return 0;
    const int route = TH(NativeEntryRoute) ? g_th.NativeEntryRoute(g_tn_host) : 0;
    if (route == 1 || route == 3) return 1;
    g_tn_host = 0;
    return 0;
}
