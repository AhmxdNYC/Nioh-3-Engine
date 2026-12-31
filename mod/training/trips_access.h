// trips_access.h - Training side of the Arena Trip tool split (batch C; the DarkRealm pattern, dr_access.h). Included once from training.c,
// before the training headers. The place engine, the arena table and their settings live in Nioh3Trips.dll (mod/tools/trips); these names
// keep Training's call sites reading the tool's one object. Until TpPublish attached they hit zeroed dummies: no swap starts
// (StartArenaEx refuses), Warp refuses, the table is empty, and Fight now keeps the native load.
#ifndef N3_TRIPS_ACCESS_H
#define N3_TRIPS_ACCESS_H
#include "../shared/abi/trips_host_abi.h"
#include "../shared/abi/trips_abi.h"  // N3TRIP_* modes, N3TripLabel, N3TRIPS_CN_* (the trip label moved into the tool)
#include "trips_bind.h"

static const N3TripsView* g_tv;  // NULL until TpPublish (training_pump.h)
static N3TripArena g_tp_ar_dummy;
static N3TripArena* g_tp_ar = &g_tp_ar_dummy;
static ArenaRow g_tp_rows_dummy[1];
static ArenaRow* g_tp_rows = g_tp_rows_dummy;
static int g_tp_nrows_dummy;
static int* g_tp_nrows = &g_tp_nrows_dummy;
// settings: Training's ini loader writes through these; TpPublish carries values written before it into the tool
static int g_tpd_areawait_x = 15000, g_tpd_coverrel = -1, g_tpd_lsend = -1, g_tpd_ownwait = 0, g_tpd_ownact = 0, g_tpd_bossdist = 900, g_tpd_anchor = 1, g_tpd_autoarena = 1;
static uint32_t g_tpd_arena_placement, g_tpd_ar_bgm;
static int *g_tp_areawait_x = &g_tpd_areawait_x, *g_tp_coverrel = &g_tpd_coverrel, *g_tp_lsend = &g_tpd_lsend, *g_tp_ownwait = &g_tpd_ownwait,
           *g_tp_ownact = &g_tpd_ownact, *g_tp_bossdist = &g_tpd_bossdist, *g_tp_anchor = &g_tpd_anchor, *g_tp_autoarena = &g_tpd_autoarena;
static uint32_t *g_tp_arena_placement = &g_tpd_arena_placement, *g_tp_ar_bgm = &g_tpd_ar_bgm;

#define g_ar (*g_tp_ar)
#define g_rows (g_tp_rows)
#define g_nrows (*g_tp_nrows)
#define g_cfg_fade_areawait_x (*g_tp_areawait_x)
#define g_cfg_coverrel (*g_tp_coverrel)
#define g_cfg_lsend (*g_tp_lsend)
#define g_cfg_ownwait (*g_tp_ownwait)
#define g_cfg_ownact (*g_tp_ownact)
#define g_cfg_bossdist (*g_tp_bossdist)
#define g_cfg_anchor (*g_tp_anchor)
#define g_cfg_autoarena (*g_tp_autoarena)
#define g_arena_placement (*g_tp_arena_placement)
#define g_ar_bgm (*g_tp_ar_bgm)

static int TpPublish(void);
static int StartArenaEx(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement, int noBoss) {
    if (!g_tv && !TpPublish()) return 0;
    return g_tv->StartArenaEx(chr, p, b, byaw, placement, noBoss);
}
static int StartArena(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement) { return StartArenaEx(chr, p, b, byaw, placement, 0); }
static void ArenaTick(void) { if (g_tv) g_tv->ArenaTick(); }
static int ArenaNativeDuplicateOf(uint32_t placement, uint32_t chr, int world, const char* tag) { return g_tv ? g_tv->ArenaNativeDuplicateOf(placement, chr, world, tag) : 0; }
static int ArenaNativeDuplicate(void) { return ArenaNativeDuplicateOf(g_ar.placement, g_ar.chr, g_ar.world, "ARENA dedupe"); }
static int XArenaClear(int* b, int* p) { if (g_tv) return g_tv->XArenaClear(b, p); *b = *p = 0; return 1; }
static int Warp(float x, float y, float z, float yaw, int full) { if (!g_tv && !TpPublish()) return 0; return g_tv->Warp(x, y, z, yaw, full); }
static void StageLog(const char* tag) { if (g_tv) g_tv->StageLog(tag); }
static int AreaObjPending(int* blocking, int* pending) { if (g_tv) return g_tv->AreaObjPending(blocking, pending); *blocking = *pending = 0; return 0; }
static int FightNowPlace(ArenaRow* r) { if (!g_tv && !TpPublish()) return 0; return g_tv->FightNowPlace(r); }
static int FightNowArenaAt(ArenaRow* r, const float* pp, const float* b) { if (!g_tv && !TpPublish()) return 0; return g_tv->FightNowArenaAt(r, pp, b); }
static void LoadTable(void) { if (g_tv || TpPublish()) g_tv->LoadTable(); }
static ArenaRow* FindRowChr(uint32_t chr) { return g_tv ? g_tv->FindRowChr(chr) : 0; }

// ---- C1 slice 2: the cover core (fade, entry loading screen, trip label) and Boss Rush's trips live in the tool (tools/trips/trips_cover.h,
// trips_rush.h). Training's pump still calls FadeTick / EntryLsTick / the suppression at their old places (same tick order); its ini
// loader writes the [Fade] keys through these names. Until the view is resolved: dummies (the fade is off, no trip starts).
static N3TripFade g_tpd_fd; static N3TripFade* g_tp_fd = &g_tpd_fd;
static N3TripEntryLs g_tpd_el; static N3TripEntryLs* g_tp_el = &g_tpd_el;
static int g_tpd_fd_ok; static int* g_tp_fd_ok = &g_tpd_fd_ok;
static volatile long g_tpd_fd_want; static volatile long* g_tp_fd_want = &g_tpd_fd_want;
static int g_tpd_fade = 1, g_tpd_fade_out = 250, g_tpd_fade_in = 400, g_tpd_fade_min = 800, g_tpd_fade_stable = 500, g_tpd_fade_max = 60000,
           g_tpd_fade_areawait = 500, g_tpd_fade_pwait = -1, g_tpd_entry_ls = 1;
static int *g_tp_fade = &g_tpd_fade, *g_tp_fade_out = &g_tpd_fade_out, *g_tp_fade_in = &g_tpd_fade_in, *g_tp_fade_min = &g_tpd_fade_min,
           *g_tp_fade_stable = &g_tpd_fade_stable, *g_tp_fade_max = &g_tpd_fade_max, *g_tp_fade_areawait = &g_tpd_fade_areawait,
           *g_tp_fade_pwait = &g_tpd_fade_pwait, *g_tp_entry_ls = &g_tpd_entry_ls;
#define g_fd (*g_tp_fd)
#define g_el (*g_tp_el)
#define g_fd_ok (*g_tp_fd_ok)
#define g_fd_want (*g_tp_fd_want)
#define g_cfg_fade (*g_tp_fade)
#define g_cfg_fade_out (*g_tp_fade_out)
#define g_cfg_fade_in (*g_tp_fade_in)
#define g_cfg_fade_min (*g_tp_fade_min)
#define g_cfg_fade_stable (*g_tp_fade_stable)
#define g_cfg_fade_max (*g_tp_fade_max)
#define g_cfg_fade_areawait (*g_tp_fade_areawait)
#define g_cfg_fade_pwait (*g_tp_fade_pwait)
#define g_cfg_entry_ls (*g_tp_entry_ls)
static int g_tp_cover_want;  // Training's worker asked for the cover binding before the tool was found
static void TpCoverInit(void) { if (g_tv || TpPublish()) g_tv->CoverInit(); else g_tp_cover_want = 1; }
static void FadeWant(int on, const char* why) { if (g_tv) g_tv->FadeWant(on, why); }
static void EntryLs(int on, const char* why) { if (g_tv) g_tv->EntryLs(on, why); }
static void EntryLsBegin(ArenaRow* r) { if (g_tv) g_tv->EntryLsBegin(r); }
static int FadeSettled(void) { return g_tv ? g_tv->FadeSettled() : 1; }
static long FdAlpha(void) { return g_tv ? g_tv->FdAlpha() : 0; }
static void FadeTick(void) { if (g_tv) g_tv->FadeTick(); }
static void EntryLsTick(void) { if (g_tv) g_tv->EntryLsTick(); }
static void TripOwnSet(int mode, uint32_t bossMission, uint32_t arenaMission, const char* why) { if (g_tv) g_tv->TripOwnSet(mode, bossMission, arenaMission, why); }
static const char* SwapGate(const ArenaRow* r) { if (!g_tv && !TpPublish()) return "the Trips tool is not loaded"; return g_tv->SwapGate(r); }
static int TpTravelArrival(uint32_t mission) { return g_tv ? g_tv->TravelArrival(mission) : -1; }
static uint32_t TpTravel(void) { return g_tv ? *g_tv->travel : 0; }  // the pending Boss Rush travel's arena mission (NativeFirst)
static void TpRushSuppressTick(void) { if (g_tv) g_tv->RushSuppressTick(); }

// ---- C1b: return home / leave arena live in the tool (tools/trips/trips_return.h). Training's gate, dialogs, rush flow and ReturnInfo read
// these names; its ini loader writes [Return] LoadScreen through them. Until the view is resolved: dummies (nothing stored, no return).
static N3TripHome g_tpd_home; static N3TripHome* g_tp_home = &g_tpd_home;
static N3TripHomeKeep g_tpd_homeKeep; static N3TripHomeKeep* g_tp_homeKeep = &g_tpd_homeKeep;
static N3TripReturn g_tpd_rh; static N3TripReturn* g_tp_rh = &g_tpd_rh;
static int g_tpd_rh_ls_on, g_tpd_rh_quiet, g_tpd_cfg_rh_ls = 1;
static int *g_tp_rh_ls_on = &g_tpd_rh_ls_on, *g_tp_rh_quiet = &g_tpd_rh_quiet, *g_tp_cfg_rh_ls = &g_tpd_cfg_rh_ls;
#define g_home (*g_tp_home)
#define g_homeKeep (*g_tp_homeKeep)
#define g_rh (*g_tp_rh)
#define g_rh_ls_on (*g_tp_rh_ls_on)
#define g_rh_quiet (*g_tp_rh_quiet)
#define g_cfg_rh_ls (*g_tp_cfg_rh_ls)
static void KeepGearBegin(uint32_t mission, int world) { if (g_tv) g_tv->KeepGearBegin(mission, world); }
static void KeepGearRefused(void) { if (g_tv) g_tv->KeepGearRefused(); }
static void RhLoadScreen(int on) { if (g_tv) g_tv->RhLoadScreen(on); }

// ---- the Return object (tools/trips/trips_gate.h): Training's [Return] ReturnGate* go into the tool; GateTick (training_gate.h) holds it
static N3TripGateCfg g_tpd_gate = N3_TRIP_GATE_CFG; static N3TripGateCfg* g_tp_gate = &g_tpd_gate;
#define g_cfg_gate (g_tp_gate->on)
#endif
