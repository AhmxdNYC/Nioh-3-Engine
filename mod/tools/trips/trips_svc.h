// trips_svc.h - the "trips" service table (shared/abi/trips_abi.h), the tool's own tick and Nioh3Mod_Init. Part of trips.c.
#pragma once
static char g_tp_refusal[160];
static int g_tp_state;             // TPS_* (trips_calc.h)
static int g_tp_ticking;           // 1 = the tool runs its own tick (Training not driving it)

static void TpRefuse(const char* why) {
    AcquireSRWLockExclusive(&g_tp_lock); snprintf(g_tp_refusal, sizeof g_tp_refusal, "%s", why ? why : "refused"); ReleaseSRWLockExclusive(&g_tp_lock);
    InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_REFUSALS]);
    Log("TRIP refused: %s", why ? why : "refused");
}
static uint32_t TpCaps(void);

// ---- service functions
static int TpCanStart(uint32_t flags, char* why, int n) {
    const char* w = 0; const uint8_t* gs = GameState();
    (void)flags;
    if (!PlayerChar()) w = "no player (title / no save loaded)";
    else if (!gs || gs[2]) w = "loading";
    else if (gs[3] || gs[4]) w = "paused";
    else if (g_ar.active && !g_ar.released) w = "a trip is already running";
    else if (TpBusy(g_tp_state)) w = "a trip is already running";
    else if (g_tn.active || TpNativeRunning()) w = "a native Fight now is still entering";
    if (w && why && n > 0) snprintf(why, (size_t)n, "%s", w);
    return w == 0;
}
// Sessions / losses are Training's when it is attached (its rush session counts them); the rest are the tool's own.
static int TpSvcCanStart(uint32_t flags, char* why, int n) {  // the service's: also from inside a Picture Scroll arena of the tool
    const char* w = RnHolds(); if (!w) w = SgHolds();
    if (!w) return TpCanStart(flags, why, n);
    if (why && n > 0) snprintf(why, (size_t)n, "%s", w);
    return 0;
}
static int TpHeld(void) { { const char* r = RnHolds(); if (r) { g_tp_state = TPS_REFUSED; TpRefuse(r); return 1; } } if (SvStarting()) { TpRefuse("a trip is already running"); return 1; } const char* w = SgHolds(); if (w) { g_tp_state = TPS_REFUSED; TpRefuse(w); } return w != 0; }
static int TpCounter(int id) {
    if (id < 0 || id >= (int)(sizeof g_tp_cn / sizeof g_tp_cn[0])) return -1;
    if (TH(Counter)) { const int h = g_th.Counter(id); if (h >= 0) return h; }
    if (id == N3TRIPS_CN_TRAVEL_REF) return (int)g_rf.travelRefused;
    return (int)g_tp_cn[id];
}
static int TpLastRefusal(char* out, int n) {
    AcquireSRWLockShared(&g_tp_lock); if (out && n > 0) snprintf(out, (size_t)n, "%s", g_tp_refusal); ReleaseSRWLockShared(&g_tp_lock);
    return (int)g_tp_cn[N3TRIPS_CN_REFUSALS];
}
// The tool's own boss (Training off): dead = a defeated fight (N3TRIPS_ST_BOSS_DEAD, as ReturnInfo bit 2).
static int TpOwnBossDead(void) {
    if (!g_tp_boss) return 0;
    const uint64_t a = ActorByHandle(g_tp_boss);
    int dead = 0; uint64_t c = 0, m = 0;
    return a && ActorDeadNow(a, &dead, &c, &m) && dead;
}
// ReturnInfo-compatible: 1 a spot is stored, 2 the boss is defeated, 4 a session with no boss, 8 a swap / switch / fade is running,
// 16 a return is running (Training's ReturnInfo when attached), plus the tool's own pending / arrived / refused.
// The ARRIVALS counter counts each trip that settled (pending / running -> arrived), from state() or the tool's tick, whichever sees it first.
static int TpRunning(void) { return SvStarting() || g_sa_st == SA_LOADING || g_fd.pend || g_fd.phase == 2 || (g_ar.active && !g_ar.released) || XwActive() || TpNativeRunning(); }
static void TpStateUpdate(int running) {
    const int before = g_tp_state;
    g_tp_state = TpSettleState(g_tp_state, running, g_rf.travel != 0);  // trips_calc.h
    if (TpArrivedEdge(before, g_tp_state)) InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_ARRIVALS]);
}
static int TpState(void) {
    const int running = TpRunning();
    TpStateUpdate(running);
    const int host = TH(ReturnInfo) ? g_th.ReturnInfo() : -1;
    return TpSvcStateBits(g_tp_state, running, host, host < 0 && TpOwnBossDead(), ReturnActive() != 0) | (Session(N3TRIPS_SESSION_PRACTICE) ? N3TRIPS_ST_PRACTICE : 0);
}
// ---- trips (game thread: Boss Rematch's ExecHere / ExecRushTravel run on its game tick)
static int TpReqOk(const N3TripReq* r, const char* what) {
    if (r && r->size >= offsetof(N3TripReq, owner)) return 1;
    TpRefuse(what); return 0;
}
static int TpTripEnd(int ok, const char* fallback) {
    if (ok) { g_tp_state = TPS_PENDING; return ok; }
    g_tp_state = TPS_REFUSED;
    TpRefuse(g_tp_lastlog[0] ? g_tp_lastlog : fallback);
    return 0;
}
static void TpReqLog(const char* what, const N3TripReq* r) {
    char o[25]; snprintf(o, sizeof o, "%.24s", r->size >= sizeof(N3TripReq) ? r->owner : "?");
    Log("TRIP %s from %s: boss 0x%X, arena 0x%X, flags 0x%X, mode %d", what, o, r->boss_mission, r->arena_mission, r->flags, r->mode);
    if (r->flags & N3TRIP_F_LEVEL_SYNC)
        Log("TRIP %s: level sync %d asked: the caller applies it once the trip placed the player (the tool does not change levels)", what, r->level_sync);
}
// Boss Rush: the run's next boss in the run's arena (in-place swap with Fight now's transition)
static int TpSvcRushFight(const N3TripReq* r) {
    if (!TpReqOk(r, "rush_fight: bad request")) return 0;
    TpReqLog("rush_fight", r);
    if (TpHeld()) return 0;
    if (g_fd.pend) { g_tp_state = TPS_REFUSED; TpRefuse("a switch is already waiting for black"); return 0; }
    { const int d = SvDefer(SVC_RUSH, r); if (d) return d > 0; }  // trips_saves.h
    g_tp_lastlog[0] = 0;
    const int ok = TpTripEnd(TpRushFight(r->boss_mission, r->arena_mission ? r->arena_mission : r->boss_mission), "the arena swap was refused");
    if (ok) { SvTripOn(r, r->arena_mission ? r->arena_mission : r->boss_mission); InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_FIGHTS]); }  // a fight started (counter FIGHTS)
    return ok;
}
// Boss Rush: travel to the run's arena (the first boss placed on arrival under the same cover when boss_mission is set)
static int TpSvcTravel(const N3TripReq* r) {
    if (!TpReqOk(r, "travel: bad request")) return 0;
    TpReqLog("travel", r);
    if (TpHeld()) return 0;
    const uint32_t arena = r->arena_mission ? r->arena_mission : r->boss_mission;
    {   const ArenaRow* ra = FindRow(arena);  // C2: the cross-world switch is the tool's own (trips_xworld.h)
        if (TpTravelEntryKind(TH(FightNowEntry), ra != 0, CurWorld(), ra ? ra->world : -1, TpXwOn(), g_xw.active) == TP_ENTRY_NO_XWORLD) {
            g_tp_state = TPS_REFUSED; TpRefuse("cross-world travel: the cross-world switch is off ([ArenaSwap] CrossWorld 0) or not found on this game version"); return 0; }
        const char* gear = TpWorldRefusal(ra);
        if (gear) { g_tp_state = TPS_REFUSED; TpRefuse(gear); return 0; } }
    { const int d = SvDefer(SVC_TRAVEL, r); if (d) return d > 0; }
    g_tp_lastlog[0] = 0;
    const int ok = TpTripEnd(TpRushTravelFight(arena, r->boss_mission), "the travel was refused");
    if (ok) SvTripOn(r, arena);
    if (ok && r->boss_mission) InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_FIGHTS]);  // the first boss is placed on arrival
    return ok;
}
// One boss by his character (trips_boss.h): a Boss Rush trip whose arena is his own place, or the arena the caller names.
static int TpBossTrip(const N3TripReq* r, uint32_t chr) {
    char w[160] = ""; N3TripReq q;
    if (!TpReqOk(r, "boss_trip: bad request")) return 0;
    TpReqLog("boss_trip", r);
    if (TpHeld()) return 0;
    if (!TpCanStart(0, w, sizeof w)) { g_tp_state = TPS_REFUSED; TpRefuse(w); return 0; }
    TpTableEnsure();
    __typeof__(g_tb) was = g_tb;  // the fight that goes on keeps its boss when this start is refused
    const char* no = TbPick(chr, r->arena_mission); const ArenaRow* ra = no ? 0 : FindRow(r->arena_mission ? r->arena_mission : TP_BOSS);
    if (!no && TpTravelEntryKind(TH(FightNowEntry), 1, CurWorld(), ra->world, TpXwOn(), g_xw.active) == TP_ENTRY_NO_XWORLD) no = "he is in another world, and going there is off or not found on this game version";
    if (!no) no = TpWorldRefusal(ra);
    if (!no) { const int b = TrDlcBlockMission(r->arena_mission ? r->arena_mission : TP_BOSS); if (b) no = N3BlockWhy(b); }
    if (!no && N3ChrDlcBlock(chr)) no = N3BlockWhy(N3_BLOCK_NOT_OWNED);  // the arena may be the base game's
    if (no) { g_tb = was; g_tp_state = TPS_REFUSED; TpRefuse(no); return 0; }
    memset(&q, 0, sizeof q); memcpy(&q, r, r->size < sizeof q ? r->size : sizeof q);
    { const int d = SvDefer(SVC_BOSS, &q); if (d) return d > 0; }
    g_tp_lastlog[0] = 0;
    const uint32_t at = ra->mission; q.boss_mission = TP_BOSS;
    Log("TRIP boss_trip: chr %u (%s) at %s, world 0x%02X", chr, g_tb.row.name, r->arena_mission ? ra->name : "his own place", ra->world);
    const int ok = TpTripEnd(TpRushTravelFight(at, TP_BOSS), "the way there was refused");
    if (ok) { SvTripOn(&q, at); InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_FIGHTS]); }
    return ok;
}
// Native Fight now (C2): the boss's own mission load (trips_native.h). Training attached: its Fight now first (an in-place swap needs no
// load), then, when it armed its native entry (NativeEntryRoute), the tool makes the request and Training owns the destination, as with
// Boss Matches' ExecDirect. N3TRIP_F_NATIVE_ONLY skips the in-place swap. Training off, or Training not owning it: the tool's own entry.
static int TpSvcFightNow(const N3TripReq* r) {
    if (!TpReqOk(r, "fight_now: bad request")) return 0;
    TpReqLog("fight_now", r);
    if (TpHeld()) return 0;
    const uint32_t mission = r->boss_mission ? r->boss_mission : r->arena_mission;
    const int arenaOnly = (r->flags & N3TRIP_F_ARENA_ONLY) != 0, nativeOnly = (r->flags & N3TRIP_F_NATIVE_ONLY) != 0;
    char why[160] = {0};
    // N3TRIP_F_SWAP_ONLY (Boss Matches, which makes its own native request): only the host's in-place swap, with the host's own gates,
    // exactly as Boss Matches called Nioh3Training_FightNow before. Refused = the caller goes on with its native request; when the host
    // armed its native entry for this mission, native_route() reports it.
    if (r->flags & N3TRIP_F_SWAP_ONLY) {
        const int sw = TH(FightNowApi) ? SvDefer(SVC_FIGHT, r) : 0; if (sw) return sw > 0;
        if (!TH(FightNowApi)) { g_tp_state = TPS_REFUSED; TpRefuse("fight_now: no in-place swap for a Boss Match without Training's arena session"); return 0; }
        if (TH(PracticeNext)) g_th.PracticeNext(r->mode == N3TRIP_TRAINING && !arenaOnly);  // a Training page pick: Training's Practice session (was Nioh3Training_SetPracticeNext from Boss Matches)
        if (!g_th.FightNowApi(mission, arenaOnly)) { g_tp_state = TPS_REFUSED; TpRefuse("fight_now: Training did not swap in place (native load)"); return 0; }
        Log("FIGHTNOW 0x%X: Training placed it in place (no mission load)", mission);
        SvTripOn(r, mission);
        if (!arenaOnly) InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_FIGHTS]);
        g_tp_state = TPS_PENDING; return 1;
    }
    ArenaRow* row = FindRow(mission);
    if (!row) { g_tp_state = TPS_REFUSED; snprintf(why, sizeof why, "fight_now: no arena row for mission 0x%X", mission); TpRefuse(why); return 0; }
    const int blocked = TrDlcBlockMission(mission);
    if (blocked) { g_tp_state = TPS_REFUSED; TpRefuse(blocked == N3_BLOCK_NOT_IN_GAME ? "fight_now: this boss is not in this game version" : "fight_now: this boss's DLC is not owned"); return 0; }
    if (!TpCanStart(r->flags, why, sizeof why)) { g_tp_state = TPS_REFUSED; TpRefuse(why); return 0; }
    if (g_tn.active || g_xw.active || g_fd.pend) { g_tp_state = TPS_REFUSED; TpRefuse("a trip is already running"); return 0; }
    const uint32_t start = r->size >= offsetof(N3TripReq, owner) && r->start_point ? r->start_point : row->start;
    if (!start) { g_tp_state = TPS_REFUSED; TpRefuse("fight_now: no start point next to this boss"); return 0; }
    if (nativeOnly || !TH(FightNowApi)) {  // only its mission's own load is left: what would refuse that is told before the save
        int g = 0; const char* no = TpGearRefusal(mission, row->world); if (!no) no = TcRefusal(mission, &g);
        if (no) { g_tp_state = TPS_REFUSED; TpRefuse(no); return 0; }
    }
    { const int d = SvDefer(SVC_FIGHT, r); if (d) return d > 0; }  // trips_saves.h
    if (!nativeOnly && TH(FightNowApi)) {
        if (g_th.FightNowApi(mission, arenaOnly)) {  // Training swapped in place / started its world switch: no mission load
            Log("FIGHTNOW 0x%X: Training placed it in place (no mission load)", mission);
            SvTripOn(r, mission);
            if (!arenaOnly) InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_FIGHTS]);
            g_tp_state = TPS_PENDING; return 1;
        }
    }
    const int hostOwns = !nativeOnly && TH(NativeEntryRoute) && g_th.NativeEntryRoute(mission) != 0;
    // a mission load runs the mission's scripts: never into a gear-stripping arena without working guards. Asked here and not earlier: an
    // in-place swap runs no scripts. A native entry the host armed hears "refused", which also ends its trip.
    const char* gear = TpGearRefusal(mission, row->world);
    int guard = 0; const char* const no = gear ? gear : TcRefusal(mission, &guard);  // trips_clear.h
    if (no) snprintf(why, sizeof why, "%s", no);
    const int ok = !no && TpNativeRequest(mission, start, why, sizeof why);
    if (ok && guard) TcArm(mission);  // seconds before its load begins
    if (hostOwns && TH(NativeEntryResult)) g_th.NativeEntryResult(mission, ok);
    if (!ok) { g_tp_state = TPS_REFUSED; TpRefuse(why); return 0; }
    SvTripOn(r, mission);
    KeepGearBeginAt(mission, row->world, 0, 1);
    if (!arenaOnly && r->size >= sizeof *r && r->mode != N3TRIP_BOSS_RUSH) RefillAfterLoad(r->owner);  // a run was filled up at its own start
    if (hostOwns) { g_tn_host = mission; Log("FIGHTNOW %s: destination owner = Training (its native entry: warp, boss wait, fallback)", row->id); }
    else {
        memset(&g_tn, 0, sizeof g_tn); g_tn.row = row; g_tn.arenaOnly = arenaOnly; g_tn.noCover = (r->flags & N3TRIP_F_NO_COVER) != 0; g_tn.t0 = GetTickCount(); g_tn.active = 1;
        Log("FIGHTNOW %s: destination owner = the Trips tool (arena warp once the mission is in%s)", row->id, arenaOnly ? ", arena only" : "");
    }
    if (!arenaOnly) InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_FIGHTS]);
    g_tp_state = TPS_PENDING;
    return 1;
}
static int TpLabel(const N3TripLabel* l) { return TripLabelSet(l); }
static void TpFlowEnd(const char* why) { SvFlowEnd(why ? why : "the run is over"); TpRushFlowEnd(why); }
// Training off: the tool's own travel entry (Training's FightNowEntry when attached): same world = the entry loading screen, fade to
// black, then the travel lands at black (FadeTick -> FightNowImpl -> TpTravelArrival); without the overlay at once. Another world (C2):
// the tool's cross-world switch (XwStart, or claiming a running prewarm); its landing calls FightNowEntry again in the new world, which is
// then the same-world arrival (g_xw_busy: at once, under the switch's cover). Training's FightNowEntry / FightNowImpl, the same steps.
static int TpTravelEntry(uint32_t mission) {
    ArenaRow* r = FindRow(mission);
    const int k = TpTravelEntryKind(0, r != 0, CurWorld(), r ? r->world : -1, TpXwOn() && !g_xw_busy, g_xw.active);  // trips_calc.h
    if (k == TP_ENTRY_NO_ROW) { Log("TRIP travel 0x%X: no arena row", mission); return 0; }
    if (k == TP_ENTRY_NO_XWORLD) { Log("TRIP travel %s: another world and the cross-world switch is off / not found", r->id); return 0; }
    if (g_xr.active && g_xr.watch) { g_xr.active = 0; Log("XWORLD return watch: cancelled by the trip (the late put-back no longer applies)"); }  // training_pipes.h FightNowEntry (#9920)
    if (!g_xw_busy && !g_fd.inside && !g_xw.active && !g_xr.active && !g_rh.active) { float p[4] = {0}; if (PlayerPos(p)) HomeCapture(CurWorld(), p, "travel"); }  // as Training's FightNowEntry (#6779)
    if (g_fd.pend) return 1;
    KeepGearBegin(mission, r->world);
    if (k == TP_ENTRY_XWORLD) {
        EntryLsBegin(r);
        int ok;
        if (g_xw.active && !g_xw.claimed) {  // training_fightnow.h FightNowImpl: claim the running prewarm when the arena is in that world
            if (r->world == g_xw.row->world) { g_xw.row = r; g_xw.claimed = 1; g_xw.cancel = 0; g_xw.tClaim = GetTickCount(); Log("XWORLD %s: the trip claimed the prewarm request (running %lu ms already)", r->id, g_xw.tClaim - g_xw.t0); ok = 1; }
            else { Log("XWORLD %s: arena is in another world than the prewarm, prewarm cancelled", r->id); XwCancel("other world picked"); ok = 0; }
        } else if (g_xw.active) { Log("XWORLD %s: a cross-world switch is already running", r->id); ok = 0; }
        else { ok = XwStart(r, 1); if (!ok) Log("XWORLD %s: request refused (load running / stage not ready)", r->id); }
        if (ok && g_xw.active) { FadeWant(1, "cross-world switch"); g_fd.cross = 1; g_fd.tBase = 0; g_fd.areaSkip = 0; g_fd.phase = 2; g_fd.tSwap = GetTickCount(); g_fd.tStable = 0; }
        if (!ok) { EntryLs(0, "refused"); KeepGearRefused(); } else g_el.tSwap = GetTickCount();
        return ok;
    }
    TpCoverEnsure(1);  // audit #27: bind the cover now if the tick has not yet (never waits for the overlay)
    if (!g_cfg_fade || !g_fd_ok || g_xw_busy || g_fd.inside || !g_cfg_enable) {
        EntryLsBegin(r); const int a = TpTravelArrival(mission); const int ok = a > 0; if (!ok) { EntryLs(0, "refused"); KeepGearRefused(); } else g_el.tSwap = GetTickCount(); return ok;
    }
    EntryLsBegin(r);
    g_fd.pend = 1; g_fd.cross = 0; g_fd.mission = mission; g_fd.rushArena = 0; g_fd.tPend = GetTickCount(); g_fd.phase = 0; FadeWant(1, "same-world switch");
    return 1;
}
// the menu's prewarm (Boss Rush: the run's first arena while its menu is open): the cross-world path's own (CrossWorldPrewarm)
// With Training attached its part runs too (the nearby boss models).
static void TpPreload(uint32_t m) { if (TpXwOn()) XwPrewarm(m, m ? "PreloadFor" : "menu opened"); if (TH(Preload)) g_th.Preload(m); }
static void TpPreloadCancel(void) { XwCancel("menu closed"); }
// ---- version 2
static int TpNativeRoute(uint32_t mission) { return TH(NativeEntryRoute) ? g_th.NativeEntryRoute(mission) : 0; }
static void TpNativeResult(uint32_t mission, int accepted) { if (TH(NativeEntryResult)) g_th.NativeEntryResult(mission, accepted); }
static int TpPrewarmPending(void) { return g_xw.active && !g_xw.claimed; }  // was Nioh3Training_XwPending (DrPending)
// ---- version 3
static void TpTripBegan(const N3TripReq* r) {
    if (!r || r->size < offsetof(N3TripReq, owner)) return;
    RnEnd(0, "another mod started a mission");  // refused before (gear_refusal, scroll_prepare); one that did not ask ends the run
    KeepGearBeginAt(r->arena_mission ? r->arena_mission : r->boss_mission, 0, (r->flags & N3TRIP_F_SHRINE) != 0, 1);
    if (r->size >= sizeof *r) RefillAfterLoad(r->owner);
}
// a Picture Scroll fight of Boss Matches; the empty scroll arena asks TpScrollRequest itself and has no fight
static int TpSvcScrollPrepare(N3ScrollKey* k, char* why, int n) { const char* w = RnHolds(); if (!w) return TpScrollPrepare(k, why, n); if (why && n > 0) snprintf(why, (size_t)n, "%s", w); return 0; }
static const char* TpSvcGearRefusal(uint32_t mission, int world) { const char* w = RnHolds(); return w ? w : TpGearRefusal(mission, world); }  // every mission load of another mod asks this
static int TpSvcScrollRequest(const N3ScrollKey* k) { if (RnHolds()) return 1; const int rc = TpScrollRequest(k); if (!rc) RefillAfterLoad("BossMatches"); return rc; }
static int KgBusy(void) { return g_xw.active || g_fd.pend || g_rh.active; }  // a switch or a return still runs: the trip's world is not judged yet


static N3TripsApi g_tp_api = {
    N3_SVC_HDR(N3TripsApi, N3_TRIPS_VERSION), 0,
    TpSvcCanStart, TpSvcFightNow, TpSvcRushFight, TpSvcTravel, TpState, TpCounter, TpLastRefusal, TpLabel, TpFlowEnd,
    TpReturnHome, TpLeaveArena, TpPreload, TpPreloadCancel,
    TpNativeRoute, TpNativeResult, TpPrewarmPending,
    TpTripBegan,
    TpHostApiGet,
    TpArenaPoints, TpSetting,
    TpScrollCover,
    TpSvcGearRefusal,
    TpSetSetting,
    TtState, TtSkip, TtCount,
    TpSvcAgainOffer, TpSvcAgainAsk, TpSvcAgainTake,
    TpSvcScrollPrepare, TpSvcScrollRequest, TpScrollRestore, TpScrollMap, TpScrollRecord, TpScrollArena, TpScrollArenaState,
    TpSvcRefill, TpSvcRefillNow,
    TgSvcHold, TgSvcDrop, TgSvcUsed,
    TpSvcFightAgain, TpSvcFightFirst,
    TpSvcTryBegin, TpSvcTryAgain, TpSvcTryEnd,
    TpSvcRefillParts,
    SvSvcHold, SvSvcState,
    RnBegin, RnState, RnReady, RnEnd, RnCapture, RnBeginAs,
    TpBossTrip, TpSvcCarnage,
    RmAhead, RmAheadState, RmMove, RmMoveState,
};

#include "trips_session.h"  // the service "session": a mode of ours is on

// every game function the place engine calls, found by its byte pattern on this build (gamerva.h / rvas_gen.h); no build gates.
// Training off, this is the trips' FightResolved (Training's FIGHT_RVAS also covers its own spawn path).
static int TpPlaceResolved(void) {
    static const uint32_t kPlace[] = {0x20A914, 0x1C27010, 0x1C0C5E0, 0x45B9E58, 0x45B9E40, 0x4759910, 0x3F9E58, 0x681E9C, 0xD3B9C};
    static volatile LONG st;  // 0 = not checked yet, 1 = all found, 2 = some missing (Grva results never change)
    if (st) return st == 1;
    int ok = 1; for (size_t i = 0; i < sizeof kPlace / sizeof kPlace[0]; ++i) if (!Grva(kPlace[i])) ok = 0;
    if (InterlockedCompareExchange(&st, ok ? 1 : 2, 0)) return st == 1;  // the worker and Training's attach may both be here: the first one tells
    if (!ok) {
        for (size_t i = 0; i < sizeof kPlace / sizeof kPlace[0]; ++i) if (!Grva(kPlace[i])) Log("TRIPS: game function %X not found on this build: no in-place swap / travel", kPlace[i]);
        PSkip_Off("Trips", "in-place swap / travel (game addresses not found)", NULL);
    }
    return ok;
}
static uint32_t TpCaps(void) {
    uint32_t c = 0;
    const int place = TpPlaceResolved();
    if (place) c |= N3TRIPS_CAP_SWAP;
    if (place && g_nrows) c |= N3TRIPS_CAP_TRAVEL;  // same-world travel (cross-world: XWORLD)
    if (g_nrows) c |= N3TRIPS_CAP_TABLE;
    if (place) c |= N3TRIPS_CAP_RETURN;  // return home / leave arena (C1b): the warp back; another world needs the cross-world path
    if (g_fd_ok) c |= N3TRIPS_CAP_COVER;
    if (TpNativeResolved() && g_nrows) c |= N3TRIPS_CAP_NATIVE;   // C2: the tool's own MissionRequestById + arena warp
    if (place && TpXwOn()) c |= N3TRIPS_CAP_XWORLD;                // C2: the tool's own cross-world switch
    if (TH(FightNowApi)) c |= N3TRIPS_CAP_MATCH_SWAP;              // a Boss Match swaps in place only inside Training's arena session
    if (TgResolved()) c |= N3TRIPS_CAP_GATE;
    if (TcaReady()) c |= N3TRIPS_CAP_CARNAGE;
    return c;
}

static void TpCapsRefresh(void) { g_tp_api.caps = TpCaps(); }

// ---- the tool's own tick (Training off). With Training attached, its pump calls ArenaTick at the old place instead.
// Same order as Training's pump: XsTick, LeaveTick, RhTick, XwTick, PsFarTick, FadeTick, EntryLsTick, ..., ArenaTick, RushFlowTick (the
// arena-boss suppression). The native entry, the ARRIVALS count and the trip state (trips_keepgear.h) run with Training attached too (Training's pump has no slot for them).
static void TpTick(void) {
    SsTick(); PcTick();
    __try { TpNativeTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("NATIVE entry tick exception %08lX", GetExceptionCode()); g_tn.active = 0; EntryLs(0, "native entry exception"); }
    RnTick(); OlTick();
    { const int in = RnState(0, 0) == N3RUN_IN; PwTick(in || OlHoming()); RmTick(in); }
    __try { SgTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SCROLL tick exception %08lX", GetExceptionCode()); }
    SvTick(); ScTick();
    TpStateUpdate(TpRunning());
    __try { KeepGearTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("KEEPGEAR tick exception %08lX", GetExceptionCode()); }
    __try { TcTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("CLEAR guard tick exception %08lX", GetExceptionCode()); }
    TpRushEndedTick(); SrTick();
    __try { AgainTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("FIGHT AGAIN tick exception %08lX", GetExceptionCode()); g_tf.st = TF_NONE; }
    RefillTick();
    __try { TgTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("GATE tick exception %08lX", GetExceptionCode()); g_tg.tried = 3; }
    if (g_th_on) return;
    TpCoverEnsure(0);  // audit #27: the optional overlay, bound without blocking the worker
    if (g_fd_ok && !(g_tp_api.caps & N3TRIPS_CAP_COVER)) TpCapsRefresh();
    if (!g_tx_host_ticks) DrTickXs();
    __try { LeaveTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("LEAVE ARENA exception %08lX", GetExceptionCode()); }
    __try { RhTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RETURN tick exception %08lX", GetExceptionCode()); g_rh.active = 0; RhLoadScreen(0); }
    if (!g_tx_host_ticks) { DrTickXw(); DrTickFar(); }
    __try { FadeTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("FADE tick exception %08lX", GetExceptionCode()); g_fd.pend = 0; g_fd.phase = 0; g_fd.inside = 0; g_fd_want = 0; EntryLs(0, "fade exception"); }
    __try { EntryLsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ENTRY loading screen tick exception %08lX", GetExceptionCode()); EntryLs(0, "tick exception"); }
    __try { ArenaTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("ARENA tick exception %08lX", GetExceptionCode()); g_ar.active = 0; }
    TpRushSuppressTick();
}
static void TpCoreTick(void* ctx) { (void)ctx; TpTick(); }
typedef uint64_t (*TpPumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static TpPumpFn o_tp_pump;
static __attribute__((noinline)) uint64_t h_tp_pump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) { TpTick(); return o_tp_pump(c, d, r8, r9); }
static void TpPumpPublish(void* ctx, uintptr_t prev) { (void)ctx; o_tp_pump = (TpPumpFn)prev; }
static void TpTickInstall(void) {
    if (g_tp_ticking) return;
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->tick_add) {
        if (GrTickAdd(g_core->tick_add, 500, TpCoreTick, 0, 0, "Trips") > 0) { g_tp_ticking = 1; Log("tick: Core v4 tick_add (order 500)"); return; }
        Log("tick: Core v4 tick_add refused, using the 56529C chain");
    }
    if (!Grva(0x56529C)) { Log("tick: per-frame call 56529C not found on this build: trips run only while Training drives them"); PSkip_Off("Trips", "pump 56529C", NULL); return; }
    uintptr_t prev = 0; int siteByte = 0; uint8_t* stub = 0;
    const int r = N3PumpChain((void*)h_tp_pump, TpPumpPublish, 0, &prev, &siteByte, &stub);
    if (r != HC_OK) { Log("tick: 56529C not chained (%d, site byte %02X)", r, siteByte); return; }
    g_tp_ticking = 1;
    Log("tick: 56529C chained (previous target %p, %s)", (void*)prev, prev - B < 0x8000000 ? "game code" : "another module's thunk");
}
static DWORD WINAPI TpWorker(LPVOID p) {
    (void)p;
    for (int i = 0; i < 600 && !B; ++i) Sleep(100);
    // Before the first lookup below (the cross-world hooks, the 56529C chain, the caps): what is missed while the game's code is still
    // packed stays off. This is the tool's own worker: the game's thread, Core's tick and the service's callers never wait here.
    GrWaitCode("TRIPS");
    __try { RnLookBack(); RnTestStart(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: looking for a marker raised an exception"); }
    RefillFind();
    TgFoeFind();
    TcaFind();
    { char ini[MAX_PATH]; TpIniPath(ini);  // the swap's settings: the tool's Nioh3Trips.ini (Training rewrites the cover keys live when attached)
      g_cfg_bossdist = GetPrivateProfileIntA("ArenaSwap", "BossDistance", 900, ini); g_cfg_anchor = GetPrivateProfileIntA("ArenaSwap", "BossAnchor", 1, ini);
      g_cfg_ownwait = GetPrivateProfileIntA("ArenaSwap", "OwnerWaitMs", 0, ini); g_cfg_ownact = GetPrivateProfileIntA("ArenaSwap", "OwnerActivate", 0, ini);
      g_cfg_coverrel = GetPrivateProfileIntA("ArenaSwap", "CoverReleaseMs", -1, ini); g_cfg_lsend = GetPrivateProfileIntA("ArenaSwap", "LoadingScreenEndMs", -1, ini);
      g_cfg_fade_areawait_x = GetPrivateProfileIntA("Fade", "AreaWaitCrossMs", 15000, ini); TbIni(ini);
      // the cover's keys (Training's [Fade] / [ArenaSwap] names, as its WkArenaModeIni reads them); Training rewrites them when attached
      if (!g_th_on) {
          g_cfg_fade = GetPrivateProfileIntA("Fade", "Enable", 1, ini); g_cfg_fade_out = GetPrivateProfileIntA("Fade", "OutMs", 250, ini); g_cfg_fade_in = GetPrivateProfileIntA("Fade", "InMs", 400, ini);
          g_cfg_fade_min = GetPrivateProfileIntA("Fade", "MinHoldMs", 800, ini); g_cfg_fade_stable = GetPrivateProfileIntA("Fade", "StableMs", 500, ini); g_cfg_fade_max = GetPrivateProfileIntA("Fade", "MaxHoldMs", 60000, ini);
          g_cfg_fade_areawait = GetPrivateProfileIntA("Fade", "AreaWaitMs", 500, ini); g_cfg_fade_pwait = GetPrivateProfileIntA("Fade", "PlaceableWaitMs", -1, ini);
          g_cfg_entry_ls = GetPrivateProfileIntA("ArenaSwap", "EntryLoadScreen", 1, ini); g_tp_enable = GetPrivateProfileIntA("ArenaSwap", "Enable", 1, ini);
          g_cfg_rh_ls = GetPrivateProfileIntA("Return", "LoadScreen", 1, ini);
          TgIni(ini);
          TxLoadIni();  // the cross-world keys + hooks (the tool's own ini; Training's xw_load_ini lands here too)
          Log("cover: [Fade] Enable %d, OutMs %d, InMs %d, MinHoldMs %d, StableMs %d, MaxHoldMs %d, AreaWaitMs %d, PlaceableWaitMs %d; [ArenaSwap] EntryLoadScreen %d, Enable %d; [Return] LoadScreen %d",
              g_cfg_fade, g_cfg_fade_out, g_cfg_fade_in, g_cfg_fade_min, g_cfg_fade_stable, g_cfg_fade_max, g_cfg_fade_areawait, g_cfg_fade_pwait, g_cfg_entry_ls, g_tp_enable, g_cfg_rh_ls);
      } }
    TbFind(); TgHooks();
    TpTickInstall();
    // the cover's overlay: Training binds it from its worker when attached (TpCoverInit through the view, once); else the tool binds it
    // now if the overlay service is already there, otherwise later from its tick or the first trip (TpCoverEnsure; no wait here, audit #27)
    g_tp_cover_t0 = GetTickCount() | 1;
    TpCoverEnsure(0);
    if (!g_th_on) TpTableEnsure();  // Training off: the tool loads the arena table itself (Training's worker loads it through the view)
    g_tp_api.caps = TpCaps();
    Log("ready: caps 0x%02X, host %s", g_tp_api.caps, g_th_on ? "Training" : "none (the tool ticks itself)");
    return 0;
}
#include "../../shared/start_line.h"
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Trips", Log);
    g_core = api;
    GrAheadStart("Trips");  // no game code search on a game thread later
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish) {
        g_tp_api.caps = 0;  // filled by the worker once the game code is checked; users read caps on each call
        const int ok = api->svc_publish(N3_TRIPS_SVC, N3_TRIPS_VERSION, &g_tp_api, (uint32_t)sizeof g_tp_api, "Trips");
        Log("service \"%s\" v%u %s", N3_TRIPS_SVC, N3_TRIPS_VERSION, ok ? "published" : "REFUSED (another owner)");
        if (!api->svc_publish(N3_SESSION_SVC, N3_SESSION_VERSION, &g_ss_api, (uint32_t)sizeof g_ss_api, "Trips")) Log("service \"%s\" REFUSED (another owner)", N3_SESSION_SVC);
    } else Log("Core v4 registry absent: no mod can use the tool (update Core.dll)");
    HANDLE t = CreateThread(0, 0, TpWorker, 0, 0, 0); if (t) CloseHandle(t);
    TtStart();
    t = CreateThread(0, 0, GdWorker, 0, 0, 0); if (t) CloseHandle(t);  // its own thread: it waits for the game's code
    t = CreateThread(0, 0, SrWorker, 0, 0, 0); if (t) CloseHandle(t);  // for every arena mode, and for the game itself
    return 7;
}
