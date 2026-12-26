// trips_host_abi.h - the Arena Trip tool's binding with Training (batch C). Not a user API: Boss Rush / Boss Matches use trips_abi.h.
// The trip engine moved out of Training into Nioh3Trips.dll (the DarkRealm split pattern, training/dr_api.h):
//   - N3TripsView: what Trips owns and Training still reads and calls (the arena place state g_ar, the place engine, Warp, ...).
//     Training gets it from the service (N3TripsApi.host_api -> N3TripsHostApi.view) and points its old names at it (training/trips_access.h).
//   - N3TripsHost: Training's session pieces the moved code calls when Training is loaded (Practice attach, its spawn bookkeeping,
//     fallback dedupe, its arena table). Training hands it over with N3TripsHostApi.attach. With no host every entry has a default in the
//     tool, so Boss Rush and Boss Matches trips work with Training off (rule 13).
// Both structs begin with size + version; append only (N3_TRIPS_HOST_VERSION). Each side reads only fields its peer's size covers.
#ifndef N3_TRIPS_HOST_ABI_H
#define N3_TRIPS_HOST_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "arena_row_abi.h"
#include "darkrealm_abi.h"  // the cross-world path's tables (DarkRealmApi, DrStateView, DrHost)

#define N3_TRIPS_HOST_VERSION 10 // 2: the cover core, the trip label and the Boss Rush trips moved into Trips (C1 slice 2); 3: return home / leave arena (C1b);
                                 // 4: the cross-world path and the native Fight now request (C2); 5: host Preload / PracticeNext (layers audit);
                                 // 6: view KeepGear* (the trip state N3CTX_TRIP_KEEPGEAR is the tool's);
                                 // 7: N3TripsHostApi (was the Nioh3Trips_View / _Attach / _Xw* DLL exports);
                                 // 8: host ScrollCover;
                                 // 9: the Return object: view gate_cfg, host MissionExit / EndReady / GateSpot, session RUSH;
                                 // 10: host AgainClose / AgainStart (Fight again is the tool's)

// The arena place state (was Training's g_ar in training_arena.h; field order unchanged).
typedef struct N3TripArena {
    int active, spawned, released, cross, xHeld, lsend, noBoss;
    uint32_t chr, placement;
    int world;
    float p[4], yaw, b[4], byaw;
    uint32_t t0, tReady, tSpawn, lastLog, tOwn, lastAct;
    int lastState, lastCell, nact, actIdx;
} N3TripArena;

// The trip cover's fade state (was Training's g_fd in training_entry_cover.h; field order unchanged, DWORD -> uint32_t).
// phase 2 = waiting for the world / swap, then the settle check; rushArena: Boss Rush swap into this arena (RushSwapImpl).
typedef struct N3TripFade {
    int pend, phase, inside, areaSkip, cross;
    uint32_t mission, rushArena;
    uint32_t tPend, tSwap, tStable, tWant, tBase;
} N3TripFade;
// The entry loading screen's state (was Training's g_el; title / stage: load_screen's two lines).
typedef struct N3TripEntryLs {
    int on, left;
    uint32_t t0, tSwap, tStable;
    char title[64], stage[96];
} N3TripEntryLs;
struct N3TripLabel;
// Return home (was Training's g_home / g_homeKeep / g_rh in training_crossworld.h; field order unchanged, DWORD -> uint32_t, LONG -> long).
typedef struct N3TripHome { int valid; uint8_t world, journey; uint32_t mission, mode, start; float pos[4]; } N3TripHome;
typedef struct N3TripHomeKeep { int valid; uint8_t world, journey; uint32_t mission, mode; } N3TripHomeKeep;
typedef struct N3TripReturn { volatile long want; int active, phase, arena; uint32_t t0, tPh, tStable; } N3TripReturn;  // DarkRealm reads .active (2nd field)

// The Return object's settings, [Return] ReturnGate* (names: tools/trips/trips_gate.h TgIni). Training's ini has them and Training writes them here;
// without it the tool reads the same names from its own ini. tap_ms: not used any more (12-25, one press opens it), it only keeps its place.
typedef struct N3TripGateCfg {
    int on, fake, dist, touch, radius, ground, always, open_a, zone, open_btn, tap_ms, mask_r, mask_btn, mask_hold, block, dialog, script, pad_fast;
    char ids[64];
} N3TripGateCfg;
#define N3_TRIP_GATE_CFG {1, 1, 220, 1500, 110, 1, 1, 1, 1, 0x1000, 350, 400, 0xF000, 2000, 1, 1, 1, 1, "10,11,13,12"}

typedef struct N3TripsView {
    uint32_t size, version;
    N3TripArena* ar;
    // [ArenaSwap] / [Fade] values the place engine reads (Training's ini loader writes them; defaults when it is off)
    int *cfg_fade_areawait_x, *cfg_coverrel, *cfg_lsend, *cfg_ownwait, *cfg_ownact, *cfg_bossdist, *cfg_anchor;
    uint32_t* arena_placement;  // the arena's native placement: never a dynamic-spawn owner
    uint32_t* ar_bgm;           // the swap's boss music hash
    int (*StartArenaEx)(uint32_t chr, const float* p, const float* b, float byaw, uint32_t placement, int noBoss);
    void (*ArenaTick)(void);
    int (*ArenaNativeDuplicateOf)(uint32_t placement, uint32_t chr, int world, const char* tag);
    int (*XArenaClear)(int* blocking, int* pending);
    int (*Warp)(float x, float y, float z, float yaw, int full);
    void (*StageLog)(const char* tag);
    int (*AreaObjPending)(int* blocking, int* pending);
    // the in-place swap's placement (pose pick + StartArena + Practice attach), Training FightNowPlace / FightNowArenaAt
    int (*FightNowPlace)(ArenaRow* r);
    int (*FightNowArenaAt)(ArenaRow* r, const float* pp, const float* b);
    // the arena table (Training reads its rows; LoadTable runs from Training's worker so its summon roster is fed)
    ArenaRow* rows;
    int* nrows;
    int* cfg_autoarena;
    void (*LoadTable)(void);
    ArenaRow* (*FindRowChr)(uint32_t chr);
    // ---- version 2: the cover core (fade + entry loading screen + trip label) and the Boss Rush trips
    N3TripFade* fd;
    N3TripEntryLs* el;
    int* fd_ok;                   // the cover can draw (the overlay service's fade or the GDI fallback window)
    volatile long* fd_want;       // the fade's target (1 = black)
    // [Fade] / [ArenaSwap] EntryLoadScreen (Training's ini loader writes them)
    int *cfg_fade, *cfg_fade_out, *cfg_fade_in, *cfg_fade_min, *cfg_fade_stable, *cfg_fade_max, *cfg_fade_areawait, *cfg_fade_pwait, *cfg_entry_ls;
    void (*CoverInit)(void);      // bind the overlay service's fade (or start the GDI fallback window); once
    void (*FadeWant)(int on, const char* why);
    void (*EntryLs)(int on, const char* why);
    void (*EntryLsBegin)(ArenaRow* r);
    int (*FadeSettled)(void);
    long (*FdAlpha)(void);
    void (*FadeTick)(void);
    void (*EntryLsTick)(void);
    void (*TripOwnSet)(int mode, uint32_t bossMission, uint32_t arenaMission, const char* why);
    void (*TripLabelForget)(int mode);
    int (*TripLabel)(const struct N3TripLabel* l);  // Nioh3Training_TripLabel's body (the service's label())
    // Boss Rush trips
    const char* (*SwapGate)(const ArenaRow* r);     // the in-place swap's game-state gate (0 = ok)
    int (*TravelArrival)(uint32_t mission);         // a pending Boss Rush travel lands: placed (1/0); -1 = not a travel arrival
    uint32_t* travel;                               // the pending Boss Rush travel's arena mission (NativeFirst: never a native load)
    void (*RushSuppressTick)(void);                 // the run's arena keeps its native boss deleted (RushFlowTick)
    int (*RushFight)(uint32_t bossMission, uint32_t arenaMission);
    int (*RushTravel)(uint32_t arenaMission, uint32_t bossMission);
    void (*RushFlowEnd)(const char* why);
    int (*Counter)(int id);                         // the service's counter() (N3TRIPS_CN_*)
    // ---- version 3 (C1b): return home / leave arena ('Return to where I was', 'Leave arena')
    N3TripHome* home;
    N3TripHomeKeep* homeKeep;
    N3TripReturn* rh;
    int *rh_ls_on, *rh_quiet, *cfg_rh_ls;         // the Return loading screen is up / skipped this once / [Return] LoadScreen
    void (*HomeCapture)(int world, const float* pos, const char* why);
    void (*RhLoadScreen)(int on);
    void (*RhTick)(void);                           // Training's pump calls both at their old places
    void (*LeaveTick)(void);
    int (*ReturnHome)(void);                        // Nioh3Training_ReturnHome's body (the service's return_home())
    int (*LeaveArena)(void);                        // Nioh3Training_LeaveArena's body (the service's leave_arena())
    // ---- version 6: the trip state (N3CTX_TRIP_KEEPGEAR, trips_abi.h). Training's Fight now entry says when its trip starts / was refused
    void (*KeepGearBegin)(uint32_t mission, int world);  // world <= 0: the arena table's
    void (*KeepGearRefused)(void);                  // the trip begun last did not start
    int (*KeepGear)(void);                          // N3TRIP_KEEPGEAR_*
    // ---- version 9
    N3TripGateCfg* gate_cfg;
} N3TripsView;

typedef struct N3TripsHost {
    uint32_t size, version;
    ArenaRow* (*FindRow)(uint32_t mission);
    int (*FallbackDedupe)(void);
    int (*SessionArena)(void);                    // Training's arena session is running (g_tr.active && g_tr.arena)
    uint32_t (*PickOwner)(void);
    void (*OwnerMissing)(uint32_t owner);         // DumpOwnerState + the next-frame dump
    void (*Spawn)(float* b, uint32_t owner, uint32_t now, uint32_t dt);  // Training's ArenaSpawn (gauge, boss mode, BGM, AI hold, watch)
    void (*DespawnAll)(const char* why);          // BgmStop + every swapped-in boss Training spawned
    void (*OnWarp)(uint32_t now);                 // retry pose: no floor proof from the settle window after a warp
    void (*PoolAdd)(uint32_t chr);
    void (*Trace)(int phase, const char* text);   // RUSHTRACE
    void (*FadeWant)(int on, const char* why);
    void (*EntryLs)(int on, const char* why);
    void (*AreaObjDetail)(const char* why);     // not used since v4 (the tool's own)
    int (*FellPose)(float* pp);                   // the fallback fell: 1 + the last safe pose (g_en.safe) when a fall-safe placement applies
    void (*AttachArena)(const ArenaRow* r, const float* pp, const float* bp, float face);  // TrainAttachArena when [ArenaSwap] FightNowArena
    int (*InSp)(uint64_t actor);                  // one of Training's spawned actors (never the arena's native duplicate)
    int (*XwBusy)(void);                          // not used since v4 (the cross-world path is the tool's own)
    int (*XaoSkip)(void);                         // not used since v4
    int *cfg_teamfix, *cfg_fn_arena;
    // the summon-only roster (Training's g_sum) the arena table load feeds
    void (*AddSummonRow)(uint32_t mission, uint32_t chr, const char* id, const char* name);
    const char* (*SummonName)(uint32_t chr);
    void (*RosterAdd)(uint32_t chr, const char* id, const char* name);
    int (*SumCount)(int roster);              // [ArenaSwap] TeamFix / FightNowArena (Training statics, stable for the session)
    // ---- version 2 (C1 slice 2). FadeWant / EntryLs above are not used any more (the cover is the tool's own): leave them 0.
    int (*ReturnActive)(void);                // not used since v3 (the return home is the tool's own; Training leaves it 0)
    int (*EntryCoverHeld)(void);              // the native entry cover holds the screen (g_entryCover.active && covered)
    int (*EntryCoverTick)(void);              // 1 = the native entry cover is active (it was ticked), 0 = none
    int (*ScrollTitle)(char* title, int tn, char* stage, int sn);  // a Picture Scroll trip: 1 + its lines (stage "" = none)
    int (*NativeEntryRow)(const ArenaRow* r); // Training's native entry (Boss Match) is confirmed for row r
    int (*SpawnBusy)(void);                   // Training's spawn / respawn is still running (g_sp.active || g_vf.respawnAt)
    int (*XwActive)(void);                    // not used since v4 (the cross-world path is the tool's own)
    int (*XwClaimed)(void);                   // not used since v4
    int (*XEarly)(void);                      // not used since v4
    int (*TraceOn)(void);                     // RUSHTRACE is on (g_rf.traceOn)
    void (*TraceBegin)(const char* what);     // RushTraceBegin
    int (*CoverStep)(int on);                 // RushCoverStep on g_rf.traceCovers; returns the covers so far
    void* (*SmWnd)(void);                     // the style meter's overlay window (the GDI fade's game-window search skips it)
    void** fd_wnd;                            // Training's g_fd_wnd: the tool writes its GDI fade window here (meters skip it)
    int (*FightNowImpl)(uint32_t mission);    // Training's FightNowImpl (the fade's at-black step of a Fight now / travel)
    void (*EntryAbort)(void);                 // g_en.active = 0 (a refused swap / a new pick supersedes a pending native entry)
    void (*RushSessionNext)(int on);          // g_rf.sessionNext: the next session Training starts is a rush fight
    int (*Summon)(uint32_t mission);          // Nioh3Training_Summon (a multi-boss roster / no row: the boss summoned here)
    int (*RosterMulti)(const ArenaRow* r);    // a multi-boss fallback roster exists for row r (FallbackRosterFind)
    void (*TripReset)(void);                  // memset g_fb / g_np (no fallback / native attempt pending)
    void (*WavesFightReset)(void);
    void (*StopSession)(const char* why);     // TrainStop when a Training session runs
    int (*FightResolved)(void);               // Training's FIGHT_RVAS check (it also covers Training's spawn path)
    int (*DlcBlock)(uint32_t mission);        // TrDlcBlockMission
    void (*ClearPicks)(void);                 // g_practice_next = g_arena_only_next = g_practice_arena_mission = 0
    void (*SetPick)(ArenaRow* r);             // g_pick = r
    int (*FightNowEntry)(uint32_t mission);   // Training's Fight now entry (KeepGear, return spot, same-world fade / cross-world switch)
    int (*FightNowApi)(uint32_t mission, int arenaOnly);  // Nioh3Training_FightNow (with SetArenaOnlyNext when arenaOnly)
    void (*FlowEnd)(const char* why);         // the Boss Rush session part of RushFlowEnd (trace end, sessionNext, clearAt)
    int (*Counter)(int id);                   // Training's N3TRIPS_CN_SESSIONS / _LOSSES; -1 = not Training's
    int (*ReturnInfo)(void);                  // Nioh3Training_ReturnInfo (the state() bits 1/2/4/8/16)
    int* cfg_enable;                          // [ArenaSwap] Enable
    // ---- version 3 (C1b): Training's session pieces inside the moved return home / leave arena
    int (*Session)(int what);                 // N3TRIPS_SESSION_*: Training's g_tr (active, arena, round, beaten boss, hasStart)
    void (*Record)(const char* why);          // RecStart: [Record] the screen recorder starts with a stored spot
    void (*FreezeRelease)(void);              // the F9 debug / menu / Practice freezes never hold a return (#9920, #13274, #22589)
    void (*ReturnStop)(const char* why);      // TrainStop + g_sp / g_vf / g_en ended (the return / leave ends Training's session)
    void (*BossModeEnd)(const char* why);     // Training's BossModeEnd (its idle hold first, then the native BossBattleModeEnd steps)
    void (*ArenaEnd)(const char* why);        // leave arena: BgmEnd, BossModeEnd, g_bm.active = 0, FakeGaugeHide
    void (*ReturnDone)(void);                 // not used since v6 (the trip state is the tool's own)
    int (*DrReady)(void);                     // not used since v4 (the cross-world path is the tool's own; Training leaves it 0)
    // ---- version 4 (C2): Training's native entry around the tool's native Fight now request (Boss Matches' admission callbacks)
    int (*NativeEntryRoute)(uint32_t mission);           // Nioh3Training_NativeEntryRoute: Training owns this mission's destination (warp, boss wait, fallback)
    void (*NativeEntryResult)(uint32_t mission, int ok); // Nioh3Training_NativeEntryResult: the request was admitted (1) or refused (0)
    // ---- version 5 (layers audit): the service's preload() asks Training's part (the nearby boss models, [ArenaSwap] Preload)
    void (*Preload)(uint32_t mission);
    void (*PracticeNext)(int on);  // Nioh3Training_SetPracticeNext: the swap request's mode N3TRIP_TRAINING (a Training page pick = a Practice session)
    // ---- version 8
    int (*ScrollCover)(const char* name, int on);  // the service's scroll_cover(): Training's entry cover for a Picture Scroll trip
    // ---- version 9: the Return object (trips_gate.h). The game thread, but MissionExit: whoever calls the game's own mission return
    int (*MissionExit)(void);                      // 1 = Training's native fight ends with this mission: it cleaned up, the game's own exit goes on
    int (*EndReady)(void);                         // a Boss Rush is over: 1 = its end was shown, the player stands in the arena's session; 0 = not yet, or no session
    int (*GateSpot)(float* at, float* from);       // 1 = the session's round-1 spots of player and boss (3 floats each)
    // ---- version 10: Fight again (trips_again.h), game thread. The tool fills the player up between the two
    void (*AgainClose)(const char* why);           // the round that ran is over: boss, loot and its bookkeeping are gone
    void (*AgainStart)(const char* why);           // the next round of the same session: player to his spot, boss again
} N3TripsHost;
enum { N3TRIPS_SESSION_ACTIVE = 0, N3TRIPS_SESSION_ARENA = 1, N3TRIPS_SESSION_ROUND = 2, N3TRIPS_SESSION_WON = 3, N3TRIPS_SESSION_HAS_START = 4,
       N3TRIPS_SESSION_RUSH = 5, N3TRIPS_SESSION_PRACTICE = 6 };

// What Training calls to attach, from the trips service (N3TripsApi.host_api). NULL service / an older tool = Training runs without it:
// no in-place swap, no cross-world switch, the native Fight now stays.
typedef struct N3TripsHostApi {
    uint32_t size, version;  // N3_TRIPS_HOST_VERSION
    const N3TripsView* (*view)(void);
    void (*attach)(const N3TripsHost* h);
    // the cross-world path (darkrealm_abi.h)
    DrStateView* (*xw_state)(void);
    void (*xw_attach)(const DrHost* h);
    void (*xw_load_ini)(void);     // the tool's own Nioh3Trips.ini, once
    int (*xw_cellcap_set)(int n);
    int (*xw_cell_stats)(uint64_t* n, uint64_t* ready, uint64_t* loading, uint64_t* relq, uint64_t* m);
} N3TripsHostApi;
#endif
