// trips_abi.h - the Arena Trip tool ("trips", Nioh3Trips.dll, batch C of the tools plan; spec: tools/README-tools.md).
// One owner for arena trips: the native Fight now request, the in-place arena swap at an arena's poses, Boss Rush's no-session travel,
// the entry transition (fade / loading screen / trip label), return home. Users: Boss Matches (Boss Rematch), Boss Rush, Training.
// A user binds it with N3SvcGet(core, N3_TRIPS_SVC, 1) and falls back when it is NULL ("needs the Trips tool", never "needs Training").
// Rules: append only; a new field bumps N3_TRIPS_VERSION; check N3_SVC_HAS before calling a field newer than v1. Types only from
// <stdint.h>, function pointers only, no code that runs. Every call is safe from any thread unless it says "game thread"; the work
// itself is queued onto the tool's own game-thread tick (Core tick_add).
#ifndef N3_TRIPS_ABI_H
#define N3_TRIPS_ABI_H
#include <stddef.h>
#include <stdint.h>
#include "n3svc.h"

#define N3_TRIPS_SVC "trips"
#define N3_TRIPS_VERSION 10  // 2: native_route / native_result / prewarm_pending (layers audit: Boss Matches asks the tool, never Training)
                            // 3: trip_began (the tool owns the trip state N3CTX_TRIP_KEEPGEAR for every trip)
                            // 4: host_api (Training binds its session pieces through the service, not through DLL exports)
                            // 5: arena_points / setting (Boss Matches read the tool's files itself before)
                            // 6: scroll_cover (was Training's: a Picture Scroll trip has its loading screen without Training)
                            // 7: N3TRIP_F_SHRINE and N3TRIP_KEEPGEAR_GEAR_ONLY (an older tool takes a shrine start for a trip)
                            // 8: gear_refusal (the tool guards the player's items and gear itself; was Boss Rematch's)
                            // 9: set_setting and N3TRIPS_SET_KEEP_GEAR (Boss Matches' settings page shows the tool's own key)
                            // 10: tip_state / tip_skip / tip_count (the load tip page's "press a button" prompt)

// ---- the Core ctx key (n3engine/src/core_api.h ctx_get) that says an arena trip runs. The tool is its only writer; set the moment a trip
// starts and cleared when it ended (Return, another world, its mission over, refused). No Trips tool / no Core v4: never written = 0.
// Two meanings: the tool's gear protection is on for every value but 0; "wait, a mod trip runs" (Extra Weapons,
// [ExtraWeapons] WaitInModTrips) is TRIP or SANDBOX only. A start at the mission's own shrine is the plain mission (0) unless its world
// strips gear (SANDBOX); GEAR_ONLY is that start while the world is not known yet.
#define N3CTX_TRIP_KEEPGEAR "trip.keepgear"
enum {
    N3TRIP_KEEPGEAR_NONE = 0,
    N3TRIP_KEEPGEAR_TRIP = 1,
    N3TRIP_KEEPGEAR_SANDBOX = 2,   // the world has mission scripts that change items / gear
    N3TRIP_KEEPGEAR_GEAR_ONLY = 3
};

// ---- caps: what resolved on this game version (pattern hits) and in this install. A clear bit = "not on this game version".
#define N3TRIPS_CAP_NATIVE  0x01u  // native Fight now: MissionRequestById + arena warp after the load
#define N3TRIPS_CAP_SWAP    0x02u  // in-place arena swap (same world): warp, hold, boss spawn, settle
#define N3TRIPS_CAP_TRAVEL  0x04u  // no-session arena travel (same world)
#define N3TRIPS_CAP_XWORLD  0x08u  // cross-world switch (needs the DarkRealm streaming code)
#define N3TRIPS_CAP_COVER   0x10u  // fade / entry loading screen (EngineFix overlay present)
#define N3TRIPS_CAP_RETURN  0x20u  // return home / leave arena
#define N3TRIPS_CAP_TABLE   0x40u  // arena table loaded (missions -> poses)
#define N3TRIPS_CAP_MATCH_SWAP 0x80u  // fight_now with N3TRIP_F_SWAP_ONLY can swap a Boss Match in place (a host's arena session is attached)

// ---- trip modes (also the loading screen's mode line). Same values as the old trip_label_abi.h.
enum { N3TRIP_UNKNOWN = 0, N3TRIP_BOSS_MATCH = 1, N3TRIP_TRAINING = 2, N3TRIP_BOSS_RUSH = 3, N3TRIP_MODE_COUNT = 4 };

// ---- request flags
#define N3TRIP_F_ARENA_ONLY  0x01u  // no boss: player to the arena only ('Train in this arena')
#define N3TRIP_F_LEVEL_SYNC  0x02u  // apply level_sync live once the trip placed the player (no mission load to apply it)
#define N3TRIP_F_NO_COVER    0x04u  // no fade / loading screen (the caller shows its own)
#define N3TRIP_F_NATIVE_ONLY 0x08u  // never swap in place: the native mission request or nothing
#define N3TRIP_F_SWAP_ONLY   0x10u  // never a native mission request: the in-place swap or nothing
#define N3TRIP_F_SHRINE      0x20u  // trip_began only: the player starts at the mission's own shrine, not in the arena (version 7)

// One trip request. Grow only by appending; the tool reads fields up to req->size (missing fields read as 0).
typedef struct N3TripReq {
    uint32_t size;           // sizeof(N3TripReq) of the caller
    uint32_t flags;          // N3TRIP_F_*
    int32_t mode;            // N3TRIP_* (who asked; names the loading screen and the log)
    uint32_t boss_mission;   // the boss fought (arena-table mission id); 0 = none
    uint32_t arena_mission;  // the arena used; 0 = the boss's own arena
    int32_t level_sync;      // with N3TRIP_F_LEVEL_SYNC: the level to apply; 0 = none
    uint32_t start_point;    // native Fight now: the mission start point next to the boss (catalogue); 0 = the tool's table
    char owner[24];          // the user's name for the log ("BossRush", "BossMatches", "Training")
} N3TripReq;
#define N3TRIPREQ_V1_SIZE ((uint32_t)sizeof(N3TripReq))

// ---- the loading screen label (moved from shared/trip_label_abi.h; same layout, same version 1)
#define N3TRIPLABEL_VERSION 1
#define N3TRIPLABEL_LEASE_MS 120000u  // a cross-world trip can hold its cover ~60 s; the native entry route waits for the mission load too
typedef struct N3TripLabel {
    uint32_t size, version;
    int32_t mode;                        // N3TRIP_*
    uint32_t bossMission, arenaMission;  // the trip this label is for; 0 = none (an arena-only trip has no boss)
    int32_t index, total;                // Boss Rush: the 1-based boss of the run and the run's length; 0 = unknown
    char run[48];                        // Boss Rush: the run's name (preset / "Custom"); "" = unknown
    char boss[48];                       // the boss fought on this trip; "" = none / unknown
    char arena[48];                      // the arena's display name; "" = unknown
} N3TripLabel;
#define N3TRIPLABEL_V1_SIZE ((uint32_t)sizeof(N3TripLabel))  // version 1 ends with arena

// ---- state() bits. 1/2/4/8/16 keep the old Nioh3Training_ReturnInfo meaning.
#define N3TRIPS_ST_HOME       0x01  // a return spot is stored
#define N3TRIPS_ST_BOSS_DEAD  0x02  // the swapped-in boss is defeated
#define N3TRIPS_ST_NO_BOSS    0x04  // the trip's session runs with no boss in the world
#define N3TRIPS_ST_RUNNING    0x08  // a swap / switch / fade is running
#define N3TRIPS_ST_RETURNING  0x10  // a return home is running
#define N3TRIPS_ST_PENDING    0x20  // a request is queued and not started yet
#define N3TRIPS_ST_ARRIVED    0x40  // the last trip placed the player (and its boss) and released control
#define N3TRIPS_ST_REFUSED    0x80  // the last trip was refused (last_refusal() says why)

// ---- counter() ids. Counters only grow; a user watches them change.
#define N3TRIPS_CN_FIGHTS     0  // fights started (native requests admitted + swaps that placed a boss)
#define N3TRIPS_CN_SESSIONS   1  // Boss Rush fights started by a travel-with-boss / rush_fight
#define N3TRIPS_CN_TRAVEL_REF 2  // travel-with-boss arrivals whose boss was refused (the caller retries the boss in place)
#define N3TRIPS_CN_LOSSES     3  // player beaten in a trip fight with no session (Boss Rush: one death of the run)
#define N3TRIPS_CN_REFUSALS   4  // trips refused
#define N3TRIPS_CN_ARRIVALS   5  // trips that placed the player and released control

struct N3TripsHostApi;  // trips_host_abi.h
// One row of the tool's arena list. Never grows (arrays of it cross the DLLs).
typedef struct N3TripArenaPoint {
    uint32_t mission;
    float pos[4];   // where the player stands: x, y, z, yaw
    char kind[8];   // "arena" (inside the trigger), "start" (the Fight now start point), "field", "summon"
} N3TripArenaPoint;
// ---- setting() ids
#define N3TRIPS_SET_LOADSCREEN_END_MS 0  // [ArenaSwap] LoadingScreenEndMs
#define N3TRIPS_SET_COVER_RELEASE_MS  1  // [ArenaSwap] CoverReleaseMs
#define N3TRIPS_SET_KEEP_GEAR         2  // [Rematch] KeepGearInArenas: 0 / 1, used from the next start of the game (version 9)

// ---- tip_state()
#define N3TRIPS_TIP_NONE    (-1)  // not on this game version (the log says why)
#define N3TRIPS_TIP_PENDING 0     // the game's code is not checked yet
#define N3TRIPS_TIP_READY   1

typedef struct N3TripsApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3TripsApi, N3_TRIPS_VERSION)
    uint32_t caps;    // N3TRIPS_CAP_*
    // Can a trip start now? 1 = yes; 0 = no, `why` (n bytes) names it: loading / paused / online / no save / a trip already running /
    // native request pending / in a Picture Scroll / not on this game version. flags = the N3TRIP_F_* of the trip you would start.
    int (*can_start)(uint32_t flags, char* why, int n);
    // Boss Matches' Fight now: the boss's own arena. Native mission request + arena warp after the load, or the in-place swap when the
    // player already stands in that world (see the flags). With N3TRIP_F_ARENA_ONLY: the arena only. 1 = started / pending, 0 = refused.
    int (*fight_now)(const N3TripReq* req);
    // Boss Rush: boss_mission fought in arena_mission's arena by the in-place swap with Fight now's transition (no mission load).
    int (*rush_fight)(const N3TripReq* req);
    // No-session travel to arena_mission (same world or cross-world); with boss_mission the first boss is placed on arrival under the
    // same cover (one load). 1 = started / pending.
    int (*travel)(const N3TripReq* req);
    int (*state)(void);                          // N3TRIPS_ST_*
    int (*counter)(int id);                      // N3TRIPS_CN_*; -1 = unknown id
    int (*last_refusal)(char* out, int n);       // the last refusal's reason; returns N3TRIPS_CN_REFUSALS at that time
    int (*label)(const N3TripLabel* l);          // the next trip's loading screen lines; NULL = forget. 1 = kept
    void (*flow_end)(const char* why);           // Boss Rush: the run ended (no pending travel, the arena's native boss not held)
    int (*return_home)(void);                    // 1 queued, 2 no spot (session ended only), 0 nothing to do, -1 already running
    int (*leave_arena)(void);                    // 1 queued, -1 already queued
    void (*preload)(uint32_t mission);           // warm the next trip's resources; 0 = nearby bosses
    void (*preload_cancel)(void);
    // ---- version 2 (check N3_SVC_HAS(api, N3TripsApi, field))
    // After the caller's own native mission request for a Boss Match: who places the player. 0 = the caller (no host owns it); else the
    // host's native entry route: 1 native pending, 2 native boss alive, 3 fallback pending, 4 fallback alive, 5 failed, 6 arena only.
    int (*native_route)(uint32_t mission);
    void (*native_result)(uint32_t mission, int accepted);  // the caller's native request was admitted (1) or refused (0)
    int (*prewarm_pending)(void);                // a cross-world prewarm request runs and no trip claimed it yet (not a reason to refuse)
    // ---- version 3
    // Game thread. The caller's own native mission request for an arena trip was admitted: the trip state above runs from here, as for the
    // tool's own trips. A start at the mission's own shrine says so (N3TRIP_F_SHRINE): it is told for the gear-stripping worlds and is no
    // trip anywhere else. Not for a mission replay (its scripts are the mission's own). Reads flags and boss_mission / arena_mission.
    void (*trip_began)(const N3TripReq* req);
    // ---- version 4
    // For Training only (it hosts the arena sessions): the table in trips_host_abi.h. Every other user ignores it.
    const struct N3TripsHostApi* (*host_api)(void);
    // ---- version 5. Both read the tool's own file on each call: any thread, not every frame.
    // The arena list in file order (a mission can come twice: take the first). Writes at most cap rows, returns how many there are.
    int (*arena_points)(N3TripArenaPoint* out, int cap);
    int (*setting)(int id);                      // N3TRIPS_SET_*; -1 = not set (keep the game's timing) or unknown id
    // ---- version 6. Game thread. The loading screen of the caller's own Picture Scroll trip: on = 1 with the scroll's name when the trip
    // starts, 0 when the fight is there. It also ends by itself (Return, a hit on the player, 90 s). 1 = up / ended, 0 = no screen.
    int (*scroll_cover)(const char* name, int on);
    // ---- version 8. Any thread. May a native mission load for this arena start? NULL = yes. Else the reason (static text): its mission
    // scripts take the player's items and gear and the tool's guards do not work (yet). fight_now asks it itself; a caller that makes its own
    // native request asks before it. world = the caller's (0 or less = not known). Through common/gear_gate.h, which also answers with no tool.
    const char* (*gear_refusal)(uint32_t mission, int world);
    // ---- version 9. Any thread, does not wait for the disk. The player changed a setting on the caller's page: the tool saves it in its own
    // file, and setting() answers the new value at once. N3TRIPS_SET_KEEP_GEAR only. 1 = taken, 0 = not a setting a player can change.
    int (*set_setting)(int id, int value);
    // ---- version 10. The "press a button" prompt after a load. Any thread, never waits. The tool hooks it once for its own loading covers;
    // the player's switch belongs to the Skip Load Prompt mod, and off means the prompt shows as in the plain game.
    int (*tip_state)(void);                      // N3TRIPS_TIP_*
    int (*tip_skip)(int on);                     // the player's switch; kept while PENDING. 1 = taken, 0 = not on this game version
    int (*tip_count)(void);                      // prompts answered since the game started (by the switch or a cover)
} N3TripsApi;
N3_SVC_ASSERT_HDR(N3TripsApi);

#ifdef __cplusplus
static_assert(offsetof(N3TripsApi, caps) == 8, "trips v1 layout");
static_assert(offsetof(N3TripsApi, can_start) == 16, "trips v1 layout");
static_assert(offsetof(N3TripsApi, preload_cancel) == 16 + 12 * sizeof(void*), "trips v1 layout");
static_assert(offsetof(N3TripReq, owner) == 28 && sizeof(N3TripReq) == 52, "N3TripReq v1 layout");
static_assert(sizeof(N3TripLabel) == 172, "N3TripLabel v1 layout");
#else
_Static_assert(offsetof(N3TripsApi, caps) == 8, "trips v1 layout");
_Static_assert(offsetof(N3TripsApi, can_start) == 16, "trips v1 layout");
_Static_assert(offsetof(N3TripsApi, preload_cancel) == 16 + 12 * sizeof(void*), "trips v1 layout");
_Static_assert(offsetof(N3TripReq, owner) == 28 && sizeof(N3TripReq) == 52, "N3TripReq v1 layout");
_Static_assert(sizeof(N3TripLabel) == 172, "N3TripLabel v1 layout");
#endif

#endif
