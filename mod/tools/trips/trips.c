// Nioh3Trips.dll - the Arena Trip tool (tools plan batch C; spec tools/README-tools.md; ABI shared/abi/trips_abi.h).
// One owner for arena trips. The engine is Training's, MOVED here (see each header's first lines); Training, Boss Rematch (Boss Matches)
// and Boss Rush are its users. Hidden (Tool=1): no [Mods] row, no settings tab; its users own their settings.
// Ticks: with Training attached, Training's pump calls the moved ticks at their old places (same order as before the move); with Training
// off the tool ticks itself (Core v4 tick_add, else the shared 56529C chain, common/site_hooks.h). It patches no game code of its own.
#define N3_TRIPS_DLL
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "../../common/gamerva.h"
#include "../../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Trips"
#include "../../common/mod_base.h"
#include "../../common/site_hooks.h"
#include "../../common/game_read.h"
#include "../../common/game_readers.h"
#include "../../common/boss_spawn.h"
#include "../../common/boss_hud_read.h"
#include "../../shared/n3modules.h"
#include "../../shared/pattern_skip.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/trips_abi.h"
#include "../../common/ef_svc.h"  // EngineFix overlay / menustate services (batch D), export fallback
#include "trips_calc.h"
#include "trips_xobjs.h"  // the cross-world path's state (C2, moved from darkrealm/dr_objs.h)
#include "trips_host.h"

// Data and settings are the tool's own (rule 13: a tool never reads a mod's folder): Mods\Tools\Trips\Nioh3Trips_arenas.tsv and
// Nioh3Trips_bgm.tsv (staged from the same sources as Training's copies, release/stage_layout2.py) and Nioh3Trips.ini; a file missing
// there is looked for in the game root (dev runs).
static void TpPathTry(char out[MAX_PATH], const char* name) {
    snprintf(out, MAX_PATH, "%s\\%s", g_dir, name);
    if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return;
    char alt[MAX_PATH];
    if (g_game_dir[0]) { snprintf(alt, sizeof alt, "%s\\%s", g_game_dir, name); if (GetFileAttributesA(alt) != INVALID_FILE_ATTRIBUTES) snprintf(out, MAX_PATH, "%s", alt); }
}
static void TpFilePath(char out[MAX_PATH], const char* name) { TpPathTry(out, name); }
// The keys the tool reads ([ArenaSwap] swap / cover / cross-world, [Fade], [Return]). Until 2.0.28 they were read from Training's
// Nioh3Training.ini; the first run copies the ones set there into Nioh3Trips.ini once ([Trips] CopiedFromTraining = 1), so a player's
// settings carry over. After that the tool never reads Training's file. (Training, when loaded, still pushes its live [Fade] /
// [ArenaSwap] cover values into the tool through the view, as before.)
static const char* const kTpIniKeys[][2] = {
    {"ArenaSwap", "Enable"}, {"ArenaSwap", "AutoArena"}, {"ArenaSwap", "BossAnchor"}, {"ArenaSwap", "BossDistance"}, {"ArenaSwap", "CoverReleaseMs"},
    {"ArenaSwap", "EntryLoadScreen"}, {"ArenaSwap", "LoadingScreenEndMs"}, {"ArenaSwap", "OwnerActivate"}, {"ArenaSwap", "OwnerWaitMs"},
    {"ArenaSwap", "CrossWorld"}, {"ArenaSwap", "CrossWorldAbortEndBossMode"}, {"ArenaSwap", "CrossWorldAreaObjSkipMs"}, {"ArenaSwap", "CrossWorldBlockCells"},
    {"ArenaSwap", "CrossWorldCellLoads"}, {"ArenaSwap", "CrossWorldCellSkip"}, {"ArenaSwap", "CrossWorldEarlySwap"}, {"ArenaSwap", "CrossWorldForceCells"},
    {"ArenaSwap", "CrossWorldLoaderGateSkip"}, {"ArenaSwap", "CrossWorldOldAreaObjSkipMs"}, {"ArenaSwap", "CrossWorldPlaceableSkip"},
    {"ArenaSwap", "CrossWorldPlaceableSkipMaxMs"}, {"ArenaSwap", "CrossWorldPreload"}, {"ArenaSwap", "CrossWorldPreloadAfterSwitch"},
    {"ArenaSwap", "CrossWorldPrewarm"}, {"ArenaSwap", "CrossWorldPrewarmHoldMs"}, {"ArenaSwap", "CrossWorldPrewarmMission"}, {"ArenaSwap", "CrossWorldSettleMs"},
    {"ArenaSwap", "NearArenaMaxMs"}, {"ArenaSwap", "NearArenaOnly"}, {"ArenaSwap", "NearArenaRadius"},
    {"Fade", "Enable"}, {"Fade", "OutMs"}, {"Fade", "InMs"}, {"Fade", "MinHoldMs"}, {"Fade", "StableMs"}, {"Fade", "MaxHoldMs"},
    {"Fade", "AreaWaitMs"}, {"Fade", "AreaWaitCrossMs"}, {"Fade", "PlaceableWaitMs"}, {"Return", "LoadScreen"},
};
static volatile LONG g_tp_ini_once;
static void TpIniMigrate(const char* ini) {
    if (InterlockedExchange(&g_tp_ini_once, 1)) return;
    if (GetPrivateProfileIntA("Trips", "CopiedFromTraining", 0, ini)) return;
    char tr[MAX_PATH]; snprintf(tr, sizeof tr, "%s\\..\\..\\Training\\Nioh3Training.ini", g_dir);
    int n = 0;
    if (GetFileAttributesA(tr) != INVALID_FILE_ATTRIBUTES) {
        for (size_t i = 0; i < sizeof kTpIniKeys / sizeof kTpIniKeys[0]; ++i) {
            char v[128], have[8];
            GetPrivateProfileStringA(kTpIniKeys[i][0], kTpIniKeys[i][1], "\x01", v, sizeof v, tr);
            if (v[0] == 1) continue;  // not set in Training's ini: the tool's default
            GetPrivateProfileStringA(kTpIniKeys[i][0], kTpIniKeys[i][1], "\x01", have, sizeof have, ini);
            if (have[0] != 1) continue;  // already set in the tool's own ini
            if (WritePrivateProfileStringA(kTpIniKeys[i][0], kTpIniKeys[i][1], v, ini)) ++n;
        }
    }
    WritePrivateProfileStringA("Trips", "CopiedFromTraining", "1", ini);
    Log("settings: %s; %d key(s) copied once from %s", ini, n, GetFileAttributesA(tr) != INVALID_FILE_ATTRIBUTES ? "Training's Nioh3Training.ini" : "nowhere (no Training ini)");
}
static void TpIniPath(char ini[MAX_PATH]) { snprintf(ini, MAX_PATH, "%s\\Nioh3Trips.ini", g_dir); TpIniMigrate(ini); }
#define TrFilePath TpFilePath
#define TrIniPath TpIniPath

static ArenaRow* FindRow(uint32_t mission);
static void ArenaSpawn(float* b, const uint32_t owner, const DWORD now, const DWORD dt);
static void DespawnAll(const char* why);
static void TrainAttachArena(const ArenaRow* r, const float* pp, const float* bp, float face);
#define RushArenaRelease TpArenaRelease
#include "trips_place.h"
#define AS_LOG(...) Log(__VA_ARGS__)
#include "../../common/arena/arena_scan.h"
#include "../../common/arena_tsv.h"
#include "trips_table.h"

// ---- defaults for Training's pieces (used when no host is attached)
static volatile LONG g_tp_table_once;
static SRWLOCK g_tp_table_lock = SRWLOCK_INIT;  // the tool's own load (Training off) and Training's load through the view never overlap
static void TpTableEnsure(void) {
    if (g_nrows || g_tp_table_once) return;
    AcquireSRWLockExclusive(&g_tp_table_lock);
    if (!g_nrows && !g_tp_table_once) { InterlockedExchange(&g_tp_table_once, 1); LoadTable(); }
    ReleaseSRWLockExclusive(&g_tp_table_lock);
}
static ArenaRow* TpFindRowOwn(uint32_t mission) {
    TpTableEnsure();
    for (int i = 0; i < g_nrows; ++i) if (g_rows[i].mission == mission && g_rows[i].id[0] != 'S') return &g_rows[i];
    return 0;
}
static ArenaRow* FindRow(uint32_t mission) { return TH(FindRow) ? g_th.FindRow(mission) : TpFindRowOwn(mission); }
static void ArenaSpawn(float* b, const uint32_t owner, const DWORD now, const DWORD dt) {
    if (TH(Spawn)) { g_th.Spawn(b, owner, now, dt); return; }
    const uint32_t r = CreateBossTeam(g_ar.chr, b, g_ar.byaw, owner, "ARENA", g_cfg_teamfix, -1);
    g_ar.spawned = 1; g_ar.tSpawn = now; g_tp_boss = r;
    if (r && g_tp_rush_next) { g_tp_rush_next = 0; InterlockedIncrement(&g_tp_cn[N3TRIPS_CN_SESSIONS]); }  // a Boss Rush fight started (counter())
    Log("ARENA +%lu ms CreateDynamic(%u owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X (the tool's own spawn: Training is off)", dt, g_ar.chr, owner, b[0], b[1], b[2], g_ar.byaw, r);
    RushTrace(RT_SPAWNED, "boss chr %u -> 0x%X at %.0f %.0f %.0f", g_ar.chr, r, b[0], b[1], b[2]);
}
static void DespawnAll(const char* why) {
    if (TH(DespawnAll)) { g_th.DespawnAll(why); return; }
    if (!g_tp_boss) return;
    const uint64_t a = ActorByHandle(g_tp_boss);
    if (a) { ActorDelete(a); Log("DESPAWN (%s): the tool's boss 0x%X actor %p deleted", why, g_tp_boss, (void*)a); }
    g_tp_boss = 0;
}
static void TrainAttachArena(const ArenaRow* r, const float* pp, const float* bp, float face) { if (TH(AttachArena)) g_th.AttachArena(r, pp, bp, face); }

// ---- the cover core and Boss Rush's trips (C1 slice 2, moved from Training)
#include "trips_cover.h"
// The moved Boss Rush code logs its refusal reason and returns 0; the service's last_refusal() is that line (TpRushLast).
static char g_tp_lastlog[160];
static void TpLogCap(const char* fmt, ...) {
    char b[400]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    snprintf(g_tp_lastlog, sizeof g_tp_lastlog, "%s", b);
    Log("%s", b);
}
#define Log TpLogCap
#include "trips_rush.h"
#undef Log
// ---- return home / leave arena (C1b, moved from Training)
#include "trips_return.h"
static int ReturnActive(void) { return (g_rh.active ? 1 : 0) | (g_rh_ls_on ? 2 : 0); }

// ---- the cross-world trip path (C2, moved from Nioh3DarkRealm.dll: darkrealm/darkrealm.c's include order)
#define N3_DR_AREA
#include "trips_xstream.h"
#undef N3_DR_AREA
#include "trips_xworld.h"
#define N3_DR_TICKREG
#include "trips_xstream.h"
#undef N3_DR_TICKREG
#define N3_DR_INI
#include "trips_xstream.h"
#undef N3_DR_INI
#define N3_DR_AOR
#include "trips_xstream.h"
#undef N3_DR_AOR
static volatile LONG g_tx_ini_once;
// the [ArenaSwap] cross-world keys and their hooks, once, from the tool's own Nioh3Trips.ini (layers audit: Training's
// Nioh3Trips_XwLoadIni call passes its own ini path; it is not read any more)
static void TxLoadIni(const char* given) {
    (void)given;
    if (InterlockedExchange(&g_tx_ini_once, 1)) return;
    char ini[MAX_PATH]; TpIniPath(ini);
    WkCrossWorldIni(ini);
    WkAreaObjHook();
}
// The DarkRealm ABI (shared/abi/darkrealm_abi.h), the exports Training's dr_access.h binds (were Nioh3DarkRealm_* in Nioh3DarkRealm.dll)
__declspec(dllexport) DarkRealmApi* Nioh3Trips_XwApi(void) { return &g_dr_api; }
__declspec(dllexport) DrStateView* Nioh3Trips_XwState(void) {
    static DrStateView v;
    v.xw = &g_xw; v.xr = &g_xr; v.xs = &g_xs; v.ps = &g_ps;
    v.ps_row = &g_ps_row; v.ps_far = &g_ps_far; v.xw_busy = &g_xw_busy;
    v.cfg_xearly = &g_cfg_xearly; v.cfg_xcells = &g_cfg_xcells;
    v.cfg_xaoskip = &g_cfg_xaoskip; v.cfg_xforce = &g_cfg_xforce;
    v.api = &g_dr_api;
    return &v;
}
__declspec(dllexport) int Nioh3Trips_XwCellCapSet(int n) { return CellCapSet(n); }
__declspec(dllexport) int Nioh3Trips_XwCellStats(uint64_t* n, uint64_t* ready, uint64_t* loading, uint64_t* relq, uint64_t* m) {
    return CellStats(n, ready, loading, relq, m);
}
__declspec(dllexport) void Nioh3Trips_XwAreaObjDetail(const char* why) { AreaObjDetail(why); }
// Training's pieces (DrHost): its pump runs the stream / switch ticks at their old places (TickRegister); the rest have defaults above.
__declspec(dllexport) void Nioh3Trips_XwAttach(const DrHost* h) {
    if (!h) return;
    g_host = *h;
    if (g_host.TickRegister) {
        g_host.TickRegister(N3_TICK_XS, DrTickXs);
        g_host.TickRegister(N3_TICK_XW, DrTickXw);
        g_host.TickRegister(N3_TICK_XW, DrTickFar);
        InterlockedExchange(&g_tx_host_ticks, 1);
    }
    Log("cross-world path: Training attached (its pump runs the stream / switch ticks)");
}
__declspec(dllexport) void Nioh3Trips_XwLoadIni(const char* ini) { TxLoadIni(ini); }
// ---- the native Fight now (C2)
#include "trips_native.h"

// ---- the view Training binds (training/trips_access.h)
// Training's worker loads the table through the view (the load feeds its summon roster). When the tool already loaded it (Training off
// until now), it is read again from the start so the roster is fed and no row is listed twice.
static void TpLoadTableHost(void) {
    AcquireSRWLockExclusive(&g_tp_table_lock);
    if (g_nrows) { Log("arena table: read again for Training (%d rows loaded by the tool; the load feeds Training's summon roster)", g_nrows); g_nrows = 0; }
    InterlockedExchange(&g_tp_table_once, 1);
    LoadTable();
    ReleaseSRWLockExclusive(&g_tp_table_lock);
}
static int TpCounter(int id);  // trips_svc.h
static void TpCapsRefresh(void);
static int g_tp_cfg_dummy;
static const N3TripsView* TpView(void) {
    static N3TripsView v;
    if (!v.size) {
        v.ar = &g_ar;
        v.cfg_fade_areawait_x = &g_cfg_fade_areawait_x; v.cfg_coverrel = &g_cfg_coverrel; v.cfg_lsend = &g_cfg_lsend;
        v.cfg_ownwait = &g_cfg_ownwait; v.cfg_ownact = &g_cfg_ownact; v.cfg_bossdist = &g_cfg_bossdist; v.cfg_anchor = &g_cfg_anchor;
        v.arena_placement = &g_arena_placement; v.ar_bgm = &g_ar_bgm;
        v.StartArenaEx = StartArenaEx; v.ArenaTick = ArenaTick; v.ArenaNativeDuplicateOf = ArenaNativeDuplicateOf; v.XArenaClear = XArenaClear;
        v.Warp = Warp; v.StageLog = StageLog; v.AreaObjPending = AreaObjPending;
        v.FightNowPlace = FightNowPlace; v.FightNowArenaAt = FightNowArenaAt;
        v.rows = g_rows; v.nrows = &g_nrows; v.cfg_autoarena = &g_cfg_autoarena; v.LoadTable = TpLoadTableHost; v.FindRowChr = FindRowChr;
        // version 2: the cover core + Boss Rush's trips
        v.fd = &g_fd; v.el = &g_el; v.fd_ok = &g_fd_ok; v.fd_want = &g_fd_want;
        v.cfg_fade = &g_cfg_fade; v.cfg_fade_out = &g_cfg_fade_out; v.cfg_fade_in = &g_cfg_fade_in; v.cfg_fade_min = &g_cfg_fade_min;
        v.cfg_fade_stable = &g_cfg_fade_stable; v.cfg_fade_max = &g_cfg_fade_max; v.cfg_fade_areawait = &g_cfg_fade_areawait;
        v.cfg_fade_pwait = &g_cfg_fade_pwait; v.cfg_entry_ls = &g_cfg_entry_ls;
        v.CoverInit = TpCoverInit; v.FadeWant = FadeWant; v.EntryLs = EntryLs; v.EntryLsBegin = EntryLsBegin; v.FadeSettled = FadeSettled;
        v.FdAlpha = FdAlpha; v.FadeTick = FadeTick; v.EntryLsTick = EntryLsTick; v.TripOwnSet = TripOwnSet; v.TripLabelForget = TripLabelForget;
        v.TripLabel = TripLabelSet; v.SwapGate = SwapGate; v.TravelArrival = TpTravelArrival; v.travel = &g_rf.travel;
        v.RushSuppressTick = TpRushSuppressTick; v.RushFight = TpRushFight; v.RushTravel = TpRushTravelFight; v.RushFlowEnd = TpRushFlowEnd;
        v.Counter = TpCounter;
        // version 3: return home / leave arena
        v.home = &g_home; v.homeKeep = &g_homeKeep; v.rh = &g_rh; v.rh_ls_on = &g_rh_ls_on; v.rh_quiet = &g_rh_quiet; v.cfg_rh_ls = &g_cfg_rh_ls;
        v.HomeCapture = HomeCapture; v.RhLoadScreen = RhLoadScreen; v.RhTick = RhTick; v.LeaveTick = LeaveTick;
        v.ReturnHome = TpReturnHome; v.LeaveArena = TpLeaveArena;
        v.version = N3_TRIPS_HOST_VERSION; v.size = sizeof v;
    }
    (void)g_tp_cfg_dummy;
    return &v;
}
__declspec(dllexport) const N3TripsView* Nioh3Trips_View(void) { return TpView(); }
__declspec(dllexport) void Nioh3Trips_Attach(const N3TripsHost* h) {
    if (!h || h->size < 8) { InterlockedExchange(&g_th_on, 0); Log("host detached"); return; }
    memset(&g_th, 0, sizeof g_th);
    memcpy(&g_th, h, h->size < sizeof g_th ? h->size : sizeof g_th);
    InterlockedExchange(&g_th_on, 1);
    if (g_fd_wnd && TH(fd_wnd)) *g_th.fd_wnd = g_fd_wnd;
    TpCapsRefresh();  // Training's meters skip the GDI fade window (it may exist before the attach)
    Log("Training attached as host (size %u, version %u): its pump drives the trip ticks, its session / spawn / cover are used", h->size, h->version);
}

#include "trips_svc.h"

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        { DWORD n = GetModuleFileNameA(0, g_game_dir, sizeof g_game_dir); char* s = n && n < sizeof g_game_dir ? strrchr(g_game_dir, '\\') : 0; if (s) *s = 0; else g_game_dir[0] = 0; }
        LogStart();
        GrInit(B, Log);
        Log("Nioh3Trips loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
