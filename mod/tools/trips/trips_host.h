// trips_host.h - inside Nioh3Trips.dll: the names the moved Training code calls, resolved to the host Training attached
// (shared/abi/trips_host_abi.h N3TripsHost) or to the tool's own default when Training is off (rule 13: Boss Rush / Boss Matches trips
// never need Training). Included once, after the common infra and before the moved headers.
#pragma once
#include "../../shared/abi/trips_host_abi.h"

static N3TripsHost g_th;           // zero = no host (Training off or not attached yet)
static volatile LONG g_th_on;
#define TH(f) (g_th_on && g_th.size >= (uint32_t)(offsetof(N3TripsHost, f) + sizeof(g_th.f)) && g_th.f)

// ---- the boss the tool spawned itself (Training off); Training's spawns are Training's (host InSp / DespawnAll)
static uint32_t g_tp_boss;
static int g_tp_teamfix = 1;  // [Summon] TeamFix default
static int g_tp_fn_arena;

static uint32_t TpOwnerSkip_arena;
static int TpOwnerSkip(uint32_t id, void* ctx) { (void)ctx; return id == TpOwnerSkip_arena; }

static int FallbackDedupe(void) { return TH(FallbackDedupe) ? g_th.FallbackDedupe() : 0; }
static int SessionArena(void) { return TH(SessionArena) ? g_th.SessionArena() : 0; }
static void OwnerMissing(uint32_t owner) { if (TH(OwnerMissing)) g_th.OwnerMissing(owner); }
static void OnWarp(uint32_t now) { if (TH(OnWarp)) g_th.OnWarp(now); }
#define RpNoteWarp OnWarp
static void PoolAdd(uint32_t chr) { if (TH(PoolAdd)) g_th.PoolAdd(chr); }
static void AreaObjDetail(const char* why);  // trips_xstream.h (C2: the cross-world path is the tool's own)
static int FellPose(float* pp) { return TH(FellPose) ? g_th.FellPose(pp) : 0; }
// g_xw_busy / g_cfg_xaoskip / g_cfg_xearly / g_xw: the tool's own since C2 (trips_xobjs.h; host XwBusy / XaoSkip / XEarly / XwActive / XwClaimed unused)
#define g_cfg_teamfix (g_th_on && g_th.cfg_teamfix ? *g_th.cfg_teamfix : g_tp_teamfix)
#define g_cfg_fn_arena (g_th_on && g_th.cfg_fn_arena ? *g_th.cfg_fn_arena : g_tp_fn_arena)

// Training's summon roster (the arena table load feeds it); none with Training off
static void AddSummonRow(uint32_t mission, uint32_t chr, const char* id, const char* name) { if (TH(AddSummonRow)) g_th.AddSummonRow(mission, chr, id, name); }
static const char* SummonName(uint32_t chr) { return TH(SummonName) ? g_th.SummonName(chr) : 0; }
static void RosterAdd(uint32_t chr, const char* id, const char* name) { if (TH(RosterAdd)) g_th.RosterAdd(chr, id, name); }
static int SumCount(int roster) { return TH(SumCount) ? g_th.SumCount(roster) : 0; }

// RUSHTRACE: Training's trace when attached (it prints while its g_rf.traceOn), else the tool's own plain lines while a Boss Rush trip runs
static struct { int on; RushCoverCount covers; } g_tp_trace;
static void RushTrace(int phase, const char* fmt, ...) {
    if (!g_th_on && !g_tp_trace.on) return;
    char b[400]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    if (TH(Trace)) g_th.Trace(phase, b); else Log("TRIPTRACE %s: %s", RushTracePhaseName(phase), b);
}
static int TraceOn(void) { return TH(TraceOn) ? g_th.TraceOn() : g_tp_trace.on; }
static void RushTraceBegin(const char* what) {
    if (TH(TraceBegin)) { g_th.TraceBegin(what); return; }
    g_tp_trace.on = 1; g_tp_trace.covers.on = 0; g_tp_trace.covers.covers = 0;
    RushTrace(RT_TRAVEL_POSTED, "%s", what);
}
static int CoverStep(int on) {
    if (TH(CoverStep)) return g_th.CoverStep(on);
    RushCoverStep(&g_tp_trace.covers, on); return g_tp_trace.covers.covers;
}

// Spawned-actor identity: Training's slots when attached, else the tool's own boss.
static int InSp(uint64_t a) {
    if (TH(InSp)) return g_th.InSp(a);
    return a && g_tp_boss && ActorByHandle(g_tp_boss) == a;
}

// The cover (fade + entry loading screen) is the tool's own (trips_cover.h, moved from Training in C1 slice 2); Training forwards to it.
// N3TripsHost.FadeWant / .EntryLs are not called any more (they would forward straight back here).
static void FadeWant(int on, const char* why);
static void EntryLs(int on, const char* why);

// ---- C1 slice 2: the Training reads inside the moved cover / Boss Rush code (host version 2), each with its Training-off default
static volatile LONG g_tp_cn[6];   // N3TRIPS_CN_* (the service's counters; trips_svc.h)
static int g_tp_rush_next;         // Training off: the next swap the tool places is a Boss Rush fight (counts N3TRIPS_CN_SESSIONS at its spawn)
static int g_tp_enable = 1;        // [ArenaSwap] Enable (Training's key; read by the tool when Training is off)
#define g_cfg_enable (g_th_on && g_th.size >= offsetof(N3TripsHost, cfg_enable) + sizeof(void*) && g_th.cfg_enable ? *g_th.cfg_enable : g_tp_enable)
static int ReturnActive(void);  // trips_return.h: the return home is the tool's own since C1b (1 = running, 2 = its loading screen is up)
// the tool's own Picture Scroll screen (trips_scroll.h) first, then Training's covers; no native entry cover without Training
static int TsHeld(void); static int TsTick(void); static int TsTitle(char* t, int tn, char* st, int sn);
static int EntryCoverHeld(void) { return TsHeld() || (TH(EntryCoverHeld) && g_th.EntryCoverHeld()); }
static int EntryCoverTick(void) { return TsTick() || (TH(EntryCoverTick) && g_th.EntryCoverTick()); }
static int ScrollTitle(char* t, int tn, char* st, int sn) { return TsTitle(t, tn, st, sn) || (TH(ScrollTitle) && g_th.ScrollTitle(t, tn, st, sn)); }
static int NativeEntryRow(const ArenaRow* r) { return TH(NativeEntryRow) ? g_th.NativeEntryRow(r) : 0; }
static int SpawnBusy(void) { return TH(SpawnBusy) ? g_th.SpawnBusy() : 0; }                 // the tool's own spawn is synchronous
static int XwActive(void) { return g_xw.active; }    // C2: the cross-world switch is the tool's own (trips_xworld.h)
static int XwClaimed(void) { return g_xw.claimed; }
static void* SmWnd(void) { return TH(SmWnd) ? g_th.SmWnd() : 0; }
static void EntryAbort(void) { if (TH(EntryAbort)) g_th.EntryAbort(); }
static void RushSessionNext(int on) { if (TH(RushSessionNext)) g_th.RushSessionNext(on); else if (on) g_tp_rush_next = 1; }
static int Nioh3Training_Summon(uint32_t mission) {  // a multi-boss roster / no arena row: Training's summon here; refused without it
    if (TH(Summon)) return g_th.Summon(mission);
    Log("RUSH boss 0x%X: needs Training's summon here (a multi-boss roster or no arena row); refused (the Summon tool takes this in A2)", mission);
    return 0;
}
static int RosterMulti(const ArenaRow* r) { return TH(RosterMulti) ? g_th.RosterMulti(r) : 0; }  // the multi-boss rosters are Training's data
static void TripReset(void) { if (TH(TripReset)) g_th.TripReset(); }
static void WavesFightReset(void) { if (TH(WavesFightReset)) g_th.WavesFightReset(); }
static void StopSession(const char* why) { if (TH(StopSession)) g_th.StopSession(why); }
static int TpPlaceResolved(void);  // trips_svc.h: every game function the place engine calls was found on this build
static int FightResolved(void) { return TH(FightResolved) ? g_th.FightResolved() : TpPlaceResolved(); }
#define TP_BOSS 0x4E335431u  // trips_boss.h: a boss by his character
static uint32_t TbMission(uint32_t mission);
static int TrDlcBlockMission(uint32_t mission) {
    const int chr = mission == TP_BOSS;
    if (chr && !(mission = TbMission(mission))) return 0;
    if (TH(DlcBlock)) return g_th.DlcBlock(mission);
    const uint32_t at = chr ? Grva(0x45B9E30) : 0;
    return at ? N3DlcBlockMission(B + at, mission) : 0;
}
static void ClearPicks(void) { if (TH(ClearPicks)) g_th.ClearPicks(); }
static void SetPick(ArenaRow* r) { if (TH(SetPick)) g_th.SetPick(r); }
static int TpTravelArrival(uint32_t mission);  // trips_rush.h
static int TpTravelEntry(uint32_t mission);    // trips_svc.h: the tool's own travel entry (Training off)
static int FightNowEntry(uint32_t mission) { return TH(FightNowEntry) ? g_th.FightNowEntry(mission) : TpTravelEntry(mission); }
// the fade's at-black step of a Fight now / travel: Training's FightNowImpl (it asks TpTravelArrival at its old place); with Training off
// only a Boss Rush travel lands here (the tool's native Fight now is a mission load plus its own arena warp, trips_native.h: never at black)
static int FightNowImpl(uint32_t mission) {
    if (TH(FightNowImpl)) return g_th.FightNowImpl(mission);
    const int a = TpTravelArrival(mission);
    if (a < 0) Log("FIGHTNOW mission 0x%X: not a Boss Rush travel arrival; the tool's native Fight now never lands at black", mission);
    return a > 0;
}
static void FlowEnd(const char* why) {
    if (TH(FlowEnd)) { g_th.FlowEnd(why); return; }
    RushTrace(RT_ENDED, "flow over: %s", why);
    g_tp_trace.on = 0; g_tp_rush_next = 0;
}

// PickOwner: Training's (it also skips its reserved owners), else the shared owner pick minus the arena's native placement.
static uint32_t g_arena_placement;
static uint32_t PickOwner(void) {
    if (TH(PickOwner)) return g_th.PickOwner();
    TpOwnerSkip_arena = g_arena_placement;
    return PickOwnerWith(TpOwnerSkip, 0);
}
