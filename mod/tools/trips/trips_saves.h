// trips_saves.h - a mode of ours takes the player away: the game saves first, no save is written until he is home, then it saves once more. ONE service for
// every mode (Boss Rush, Training's arenas, Combo Trials, what comes next); Boss Matches and the empty scroll arenas keep their own hold and this one waits
// while theirs runs. When it ends: trips_saves_calc.h. The hooks on the game's save writers and the save itself: trips_writers.h.
//   Trips: fight_now, rush_fight and travel ask SvDefer(): 0 = go on now (held already), 1 = the start waits for the save and comes by itself.
//   A mode that stays where it is: saves_hold(owner, 1) again and again while it runs (trips_abi.h).
// Where the writers cannot be found nothing starts, and the reason is told. A crash inside leaves the save from before the start.
#pragma once
#include "trips_saves_calc.h"
enum { SVC_NONE = 0, SVC_FIGHT, SVC_RUSH, SVC_TRAVEL, SVC_BOSS };
static volatile LONG g_sv, g_sv_skip, g_sv_held;   // SV_*; saves that waited; the hold itself (the save thread reads it)
static volatile LONG g_sv_go;                      // the thread that makes the start the save was for
static volatile uint32_t g_sv_beat;                // our last tick
static SRWLOCK g_sv_mx = SRWLOCK_INIT;             // the rest; never held while a trip starts or the tool speaks
static struct { SvHold h; SwState sw; N3TripReq req; int call, asked, faults; uint32_t t0, tLast, paused, wait; float at[4]; char owner[25], no[25]; } g_svs;
static StState g_sv_title;
static int TpSvcFightNow(const N3TripReq* r); static int TpSvcRushFight(const N3TripReq* r); static int TpSvcTravel(const N3TripReq* r); static int TpBossTrip(const N3TripReq* r, uint32_t chr);  // trips_svc.h
static int g_tp_state;  // trips_svc.h
static int TpRunning(void); static int KgBusy(void); static int TpLastRefusal(char* out, int n);
static int SvHeld(void) { return g_sv == SV_HELD; }
static int SvStarting(void) { return g_sv == SV_SAVING && g_svs.call != SVC_NONE; }  // a trip waits for its save
static void SvSet(int st) { InterlockedExchange(&g_sv_held, st == SV_HELD); InterlockedExchange(&g_sv, st); }
static const char* SvName(const char* owner) { return !strcmp(owner, "BossRush") ? "Boss Rush" : !strcmp(owner, "ComboTrials") ? "Combo Trials" : !strcmp(owner, "BossMatches") ? "One boss" : owner; }

// ---- the game's save thread
static int SvBlocks(void) {
    if (!g_sv_held) return 0;
    if (SvDead(GetTickCount(), g_sv_beat, PlayerChar() != 0, KgLoading())) {  // our tick stopped: the saves are the player's again
        if (InterlockedExchange(&g_sv_held, 0)) Log("SAVES: the tool's tick has stopped: saves run again");
        return 0;
    }
    InterlockedIncrement(&g_sv_skip);
    return 1;
}
static int WrBlocks(void) { const int a = SvBlocks(), b = ShBlocks(); return a || b; }

// ---- the start
static void SvBeginSave(int call, const N3TripReq* r, const char* owner) {  // under g_sv_mx
    const uint32_t now = GetTickCount();
    g_svs.call = call; if (r) { const size_t n = r->size < sizeof g_svs.req ? r->size : sizeof g_svs.req; memset(&g_svs.req, 0, sizeof g_svs.req); memcpy(&g_svs.req, r, n); g_svs.req.size = (uint32_t)n; }
    snprintf(g_svs.owner, sizeof g_svs.owner, "%.24s", owner && *owner ? owner : "?");
    if (g_sv == SV_SAVING) return;  // a trial's save is on its way: the trip takes it over
    SwBegin(&g_svs.sw); g_svs.t0 = g_svs.tLast = now; g_svs.paused = 0; g_svs.asked = 0; memset(&g_sv_title, 0, sizeof g_sv_title);
    g_sv_beat = now;
    SvSet(SV_SAVING);
}
// Asked by every start once its own checks are through. 0 = go on, 1 = it waits for the save, -1 = refused
static int SvDefer(int call, const N3TripReq* r) {
    char why[160] = "";
    if ((DWORD)g_sv_go == GetCurrentThreadId() || SvHeld()) return 0;
    if (!WrGuards(why, sizeof why)) { g_tp_state = TPS_REFUSED; TpRefuse(why); return -1; }
    AcquireSRWLockExclusive(&g_sv_mx);
    SvBeginSave(call, r, r->size >= sizeof *r ? r->owner : "?");
    ReleaseSRWLockExclusive(&g_sv_mx);
    SgWatchStart();
    g_tp_state = TPS_PENDING;
    Log("SAVES: %s: the game saves first, then the trip starts", g_svs.owner);
    return 1;
}
static void SvTripOn(const N3TripReq* r, uint32_t mission) {  // a start was accepted: where this trip goes
    AcquireSRWLockExclusive(&g_sv_mx);
    if (g_sv == SV_HELD) { SvNext(&g_svs.h, mission, KgRowWorld(mission)); g_svs.h.run = r->mode == N3TRIP_BOSS_RUSH || mission == TP_BOSS || r->boss_mission == TP_BOSS; snprintf(g_svs.owner, sizeof g_svs.owner, "%.24s", r->size >= sizeof *r ? r->owner : "?"); }
    ReleaseSRWLockExclusive(&g_sv_mx);
}
static int SvCancel(const char* why) {  // the start that waits is not wanted any more
    AcquireSRWLockExclusive(&g_sv_mx);
    const int was = SvStarting(); if (was) { g_svs.call = SVC_NONE; SvSet(SV_OFF); }
    ReleaseSRWLockExclusive(&g_sv_mx);
    if (was) { g_tp_state = TPS_IDLE; ClearPicks(); Log("SAVES: the trip is called off (%s)", why); }
    return was;
}
static void SvFlowEnd(const char* why) {
    if (g_svs.req.mode == N3TRIP_BOSS_RUSH || g_svs.call == SVC_BOSS) SvCancel(why);
    AcquireSRWLockExclusive(&g_sv_mx); g_svs.h.run = 0; ReleaseSRWLockExclusive(&g_sv_mx);
}
static void SvReturned(int moved) { AcquireSRWLockExclusive(&g_sv_mx); if (moved) g_svs.h.returned = 1; ReleaseSRWLockExclusive(&g_sv_mx); }
static void SvOver(int home, const char* why) {  // every way out. home: the game saves once more as soon as the player can
    AcquireSRWLockExclusive(&g_sv_mx);
    const int was = g_sv; const LONG n = g_sv_skip;
    if (was != SV_OFF) { g_svs.asked = 0; g_svs.wait = 0; g_svs.tLast = GetTickCount(); SvSet(home ? SV_HOME : SV_OFF); }
    ReleaseSRWLockExclusive(&g_sv_mx);
    if (was != SV_OFF) Log("SAVES: saves run again, %s (%ld had waited)%s", why, n, home ? "; the game saves now" : "");
}
static void SvArm(int kind, uint32_t mission) {  // under g_sv_mx, on the game's thread, the save before is written
    uint32_t from = 0, mode = 0; uint8_t jr = 0;
    MsRead(&from, &jr, &mode);
    SvBegin(&g_svs.h, kind, from, CurWorld(), mission, mission ? KgRowWorld(mission) : CurWorld(), GetTickCount());
    if (kind == SV_PLACE) PlayerPos(g_svs.at);
    g_sv_beat = GetTickCount(); InterlockedExchange(&g_sv_skip, 0); g_svs.faults = 0;
    SvSet(SV_HELD);
}
static void SvLaunch(void) {
    AcquireSRWLockExclusive(&g_sv_mx);
    const int call = g_svs.call; const N3TripReq r = g_svs.req;
    if (g_sv != SV_SAVING || !call) { ReleaseSRWLockExclusive(&g_sv_mx); return; }
    SvArm(SV_TRIP, call == SVC_FIGHT ? (r.boss_mission ? r.boss_mission : r.arena_mission) : r.arena_mission ? r.arena_mission : r.boss_mission);
    g_svs.h.run = r.mode == N3TRIP_BOSS_RUSH || call == SVC_BOSS; g_svs.call = SVC_NONE;
    ReleaseSRWLockExclusive(&g_sv_mx);
    Log("SAVES: saved; no save is written until the player is home (mission 0x%X, world 0x%02X)", g_svs.h.from, g_svs.h.fromWorld & 0xFF);
    g_tp_state = TPS_IDLE;
    int ok = 0;
    InterlockedExchange(&g_sv_go, (LONG)GetCurrentThreadId());
    __try { ok = call == SVC_FIGHT ? TpSvcFightNow(&r) : call == SVC_RUSH ? TpSvcRushFight(&r) : call == SVC_BOSS ? TpBossTrip(&r, g_tb.chr) : TpSvcTravel(&r); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("SAVES: the start raised an exception %08lX", GetExceptionCode()); g_tp_state = TPS_REFUSED; TpRefuse("the trip could not start"); }
    InterlockedExchange(&g_sv_go, 0);
    if (ok) return;
    char w[160] = ""; TpLastRefusal(w, sizeof w);
    ClearPicks();
    SvOver(0, "the trip did not start");
    if (r.mode != N3TRIP_BOSS_RUSH) SgNote("%s: not now: %s.", SvName(g_svs.owner), w);  // Boss Rush tells it itself
}
static void SvNo(const char* why) {  // nothing starts
    AcquireSRWLockExclusive(&g_sv_mx);
    const int trip = g_svs.call != SVC_NONE, rush = trip && g_svs.req.mode == N3TRIP_BOSS_RUSH; g_svs.call = SVC_NONE;
    if (!trip) memcpy(g_svs.no, g_svs.owner, sizeof g_svs.no);
    SvSet(SV_OFF);
    ReleaseSRWLockExclusive(&g_sv_mx);
    if (trip) { ClearPicks(); g_tp_state = TPS_REFUSED; }
    TpRefuse(why);
    if (trip && !rush) SgNote("%s: %s.", SvName(g_svs.owner), why);
}
static void SvSavingTick(int loading, int paused, int player, uint32_t dt) {
    if (loading || !player) { SvNo("a load came before the save, try again"); return; }
    if (paused) { if ((g_svs.paused += dt) > 60000u) SvNo("the game stayed paused"); return; }
    if (SgHolds() || SgMatchHeld()) { SvNo("another trip is running"); return; }
    const int r = !g_svs.asked && SwFresh(&g_sw_w, GetTickCount()) && WrJob() != 1 ? SW_DONE : SwRun(&g_svs.sw);
    if (r != SW_DONE && !g_svs.asked) { g_svs.asked = 1; if (g_svs.call != SVC_NONE && (!ScreenCan() || g_svs.req.flags & N3TRIP_F_NO_COVER)) SgNote("%s: saving first...", SvName(g_svs.owner)); }
    if (r == SW_FAILED) { Log("SAVES: no save after %d tries", g_svs.sw.tries); SvNo("the game could not save your progress first, so nothing was started"); }
    if (r != SW_DONE) return;
    if (g_svs.call != SVC_NONE) { SvLaunch(); return; }
    AcquireSRWLockExclusive(&g_sv_mx); if (g_sv == SV_SAVING) SvArm(SV_PLACE, 0); ReleaseSRWLockExclusive(&g_sv_mx);
    Log("SAVES: %s: saved; no save is written until it is over", g_svs.owner);
}
static int SvFar(void) {
    float p[4] = {0};
    if (N3OnlineRead() > 0) return 1;
    if (!PlayerPos(p)) return 0;
    const float x = p[0] - g_svs.at[0], y = p[1] - g_svs.at[1], z = p[2] - g_svs.at[2];
    return x * x + y * y + z * z > SV_FAR * SV_FAR;
}
static void SvHeldTick(int loading, int paused, int player) {
    uint32_t m = 0, mode = 0; uint8_t jr = 0; SvIn i; memset(&i, 0, sizeof i);
    i.now = GetTickCount(); i.loading = loading; i.paused = paused; i.player = player;
    i.other = SgHolds() != 0 || SgMatchHeld(); i.busy = TpRunning() || KgBusy() || ReturnActive() || g_rf.travel;
    i.missionOk = MsRead(&m, &jr, &mode); i.mission = m; i.world = CurWorld();
    i.fight = Session(N3TRIPS_SESSION_ACTIVE) != 0; i.home = g_home.valid != 0;
    i.away = g_svs.h.kind == SV_PLACE && SvFar();
    AcquireSRWLockExclusive(&g_sv_mx);
    const int e = g_sv == SV_HELD ? SvStep(&g_svs.h, &i) : SVE_NONE;
    ReleaseSRWLockExclusive(&g_sv_mx);
    if (e) SvOver(1, SvWhy(e));
}
static void SvHomeTick(int loading, int paused, int player, uint32_t dt) {
    if (SgHolds() || SgMatchHeld()) { SvSet(SV_OFF); Log("SAVES: another trip began: the save at home is its own"); return; }
    if (loading || paused || !player || TpRunning() || KgBusy()) return;
    if (!g_svs.asked) {  // what the refill and the gear protection still owe him belongs into this save
        if ((RefillBusy() || g_gd_net.due) && (g_svs.wait += dt) < 65000u) return;
        HsPutBack(0, "before the save at home"); HsForget();
        g_svs.asked = 1; SwBegin(&g_svs.sw);
    }
    const int r = SwRun(&g_svs.sw);
    if (r != SW_DONE && r != SW_FAILED) return;
    AcquireSRWLockExclusive(&g_sv_mx); if (g_sv == SV_HOME) SvSet(SV_OFF); ReleaseSRWLockExclusive(&g_sv_mx);
    if (r == SW_DONE) Log("SAVES: the save at home is written (try %d)", g_svs.sw.tries);
    else { Log("SAVES: the save at home FAILED after %d tries", g_svs.sw.tries); SgNote("The game did not save after %s. Pray at a shrine to save.", SvName(g_svs.owner)); }
}
// The title screen ends everything and nothing is saved: what is loaded next is the player's. The game's tick and the watch thread look (it may not tick there).
static void SvTitle(void) {
    if (g_sv == SV_OFF || !TryAcquireSRWLockExclusive(&g_sv_mx)) return;
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st);
    const int in = g_sv == SV_HELD && !KgBusy() && !g_tn.active && !g_tn_host;  // a switch or a start can stand without a player for a moment
    const int over = g_sv != SV_OFF && StStep(&g_sv_title, GetTickCount(), PlayerChar() != 0, gm && st[2], gm, in), trip = over && SvStarting();
    if (over) { g_svs.call = SVC_NONE; memset(&g_sv_title, 0, sizeof g_sv_title); }
    ReleaseSRWLockExclusive(&g_sv_mx);
    if (trip) g_tp_state = TPS_IDLE;
    if (over) { HsForget(); SvOver(0, "the title screen"); }
}
static void SvTickIn(void) {
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st);
    const uint32_t now = GetTickCount(); uint32_t dt = now - g_svs.tLast; if (dt > SV_STALL_MS) dt = SV_STALL_MS;
    g_svs.tLast = now;
    SvTitle();
    const int loading = !gm || st[2], paused = st[3] || st[4], player = PlayerChar() != 0;
    if (g_sv == SV_HELD && !g_sv_held) { SvOver(1, "the tool's tick is back"); return; }  // SvBlocks let go meanwhile
    switch (g_sv) {
    case SV_SAVING: SvSavingTick(loading, paused, player, dt); break;
    case SV_HELD: SvHeldTick(loading, paused, player); break;
    case SV_HOME: SvHomeTick(loading, paused, player, dt); break;
    default: break;
    }
}
static void SvTick(void) {
    g_sv_beat = GetTickCount();
    if (g_sv == SV_OFF) return;
    __try { SvTickIn(); } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("SAVES: tick exception %08lX", GetExceptionCode());
        if (++g_svs.faults >= 3) { SvSet(SV_OFF); g_tp_state = TPS_IDLE; Log("SAVES: given up: saves run again"); }
    }
}
// ---- the service's two calls
static int SvSvcHold(const char* owner, int on) {
    char o[25], why[160] = "";
    if (!owner || !*owner) return N3SAVES_NO;
    snprintf(o, sizeof o, "%.24s", owner);
    const int online = on && N3OnlineRead() > 0;
    if (on && !online && !WrGuards(why, sizeof why)) { if (strcmp(g_svs.no, o)) { memcpy(g_svs.no, o, sizeof o); TpRefuse(why); } return N3SAVES_NO; }
    AcquireSRWLockExclusive(&g_sv_mx);
    int r = N3SAVES_COMING;
    const int st = g_sv, place = g_svs.call == SVC_NONE && !strcmp(g_svs.owner, o);
    if (!on) {
        if (!strcmp(g_svs.no, o)) g_svs.no[0] = 0;
        if (st == SV_SAVING && place) SvSet(SV_OFF);
        if (st == SV_HELD && g_svs.h.kind == SV_PLACE && place) g_svs.h.tLease = SV_LEASE_MS;  // the next tick ends it
        r = N3SAVES_NO;
    } else if (online) r = N3SAVES_NOT_NEEDED;
    else if (st == SV_HELD) { g_svs.h.tLease = 0; r = N3SAVES_HELD; }
    else if (st == SV_OFF && RnOn()) r = RnHeld() ? N3SAVES_HELD : N3SAVES_COMING;  // a run
    else if (st == SV_OFF && SgHolds()) r = N3SAVES_HELD;      // the empty scroll arena holds them
    else if (st == SV_OFF && SgMatchHeld()) r = N3SAVES_HELD;  // a Boss Match does
    else if (st == SV_OFF && !strcmp(g_svs.no, o)) r = N3SAVES_NO;
    else if (st == SV_OFF && PlayerChar() && !KgLoading() && !TpRunning()) SvBeginSave(SVC_NONE, 0, o);
    ReleaseSRWLockExclusive(&g_sv_mx);
    if (on && !online) SgWatchStart();
    return r;
}
static int SvSvcState(void) { return (int)g_sv; }  // SV_* = N3SAVES_ST_*
