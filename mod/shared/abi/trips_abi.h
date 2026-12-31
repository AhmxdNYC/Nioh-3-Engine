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
#define N3_TRIPS_VERSION 21  // 2: native_route / native_result / prewarm_pending (layers audit: Boss Matches asks the tool, never Training)
                            // 3: trip_began (the tool owns the trip state N3CTX_TRIP_KEEPGEAR for every trip)
                            // 4: host_api (Training binds its session pieces through the service, not through DLL exports)
                            // 5: arena_points / setting (Boss Matches read the tool's files itself before)
                            // 6: scroll_cover (was Training's: a Picture Scroll trip has its loading screen without Training)
                            // 7: N3TRIP_F_SHRINE and N3TRIP_KEEPGEAR_GEAR_ONLY (an older tool takes a shrine start for a trip)
                            // 8: gear_refusal (the tool guards the player's items and gear itself; was Boss Rematch's)
                            // 9: set_setting and N3TRIPS_SET_KEEP_GEAR (Boss Matches' settings page shows the tool's own key)
                            // 10: tip_state / tip_skip / tip_count (the load tip page's "press a button" prompt)
                            // 12: scroll_* (starting a Picture Scroll was Boss Rematch's own; the empty scroll arenas of Training)
                            // 13: refill / refill_now (what the player used up comes back when a fight starts again: one copy, was half done in each mod)
                            // 14: gate_* (the Return object; was Training's, and Boss Matches had its own answer to the game's box), fight_again / fight_first
                            // (one Fight again for every mod: the tool closes the old fight, fills the player up, starts the new one; elixirs and ammo too)
                            // 15: try_* (Combo Trials' own half refill moved here)
                            // 16: refill_parts (the one refill, only the parts a mode wants)
                            // 17: saves_hold / saves_state (saved before, nothing in between, saved at home: every mode, not only Boss Matches)
                            // 18: run_* (a run with another character in the player's place: Roguelike)
                            // 19: run_begin_as (such a run, but he keeps what he wears and carries)
                            // 20: boss_trip (a boss no mission belongs to) / carnage_start (was Carnage Select's own)
                            // 21: arena_ahead / run_move (a run goes on in another arena, loaded ahead; also on another map)

// ---- the Core ctx key (n3engine/src/core_api.h ctx_get) that says an arena trip runs. The tool is its only writer; set the moment a trip
// starts and cleared when it ended (Return, another world, its mission over, refused). No Trips tool / no Core v4: never written = 0.
// The tool's gear protection is on for 1 to 3 (N3TripKeepGearOn). A start at the mission's own shrine is the plain mission (0) unless its
// world strips gear (SANDBOX); GEAR_ONLY is that start while the world is not known yet.
// 4 and 5 go before the others and are no trip; Combat Flow's third weapon reads them (in 1 to 3 the player has his own weapons, so it works):
#define N3CTX_TRIP_KEEPGEAR "trip.keepgear"
enum {
    N3TRIP_KEEPGEAR_NONE = 0,
    N3TRIP_KEEPGEAR_TRIP = 1,
    N3TRIP_KEEPGEAR_SANDBOX = 2,   // the world has mission scripts that change items / gear
    N3TRIP_KEEPGEAR_GEAR_ONLY = 3,
    N3TRIP_KEEPGEAR_HANDS_OFF = 4, // what he wears must not be changed: the game has put his own things away (a lesson, a run with another
                                   // character), or a run begins or ends and his character is compared with his save
    N3TRIP_KEEPGEAR_OWN_RUN = 5    // a run with his own things: change what you like, at its end the save from before it is loaded
};
static inline int N3TripKeepGearOn(int64_t v) { return v >= N3TRIP_KEEPGEAR_TRIP && v <= N3TRIP_KEEPGEAR_GEAR_ONLY; }

// ---- caps: what resolved on this game version (pattern hits) and in this install. A clear bit = "not on this game version".
#define N3TRIPS_CAP_NATIVE  0x01u  // native Fight now: MissionRequestById + arena warp after the load
#define N3TRIPS_CAP_SWAP    0x02u  // in-place arena swap (same world): warp, hold, boss spawn, settle
#define N3TRIPS_CAP_TRAVEL  0x04u  // no-session arena travel (same world)
#define N3TRIPS_CAP_XWORLD  0x08u  // cross-world switch (needs the DarkRealm streaming code)
#define N3TRIPS_CAP_COVER   0x10u  // fade / entry loading screen (overlay service present)
#define N3TRIPS_CAP_RETURN  0x20u  // return home / leave arena
#define N3TRIPS_CAP_TABLE   0x40u  // arena table loaded (missions -> poses)
#define N3TRIPS_CAP_GATE    0x100u // the Return object can be placed (version 14)
#define N3TRIPS_CAP_CARNAGE 0x200u // carnage_start works on this game version (version 20; ownership of the DLCs is asked at the start)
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

// ---- the loading screen label (moved from shared/trip_label_abi.h; same layout; version 2 adds what)
#define N3TRIPLABEL_VERSION 2
#define N3TRIPLABEL_LEASE_MS 120000u  // a cross-world trip can hold its cover ~60 s; the native entry route waits for the mission load too
typedef struct N3TripLabel {
    uint32_t size, version;
    int32_t mode;                        // N3TRIP_*
    uint32_t bossMission, arenaMission;  // the trip this label is for; 0 = none (an arena-only trip has no boss)
    int32_t index, total;                // Boss Rush: the 1-based boss of the run and the run's length; 0 = unknown
    char run[48];                        // Boss Rush: the run's name (preset / "Custom"); "" = unknown
    char boss[48];                       // the boss fought on this trip; "" = none / unknown
    char arena[48];                      // the arena's display name; "" = unknown
    char what[16];                       // version 2, mode BOSS_RUSH: what the run is called ("Boss run"); "" = "Boss Rush"
} N3TripLabel;
#define N3TRIPLABEL_V1_SIZE ((uint32_t)offsetof(N3TripLabel, what))  // version 1 ends with arena

// ---- state() bits. 1/2/4/8/16 keep the old Nioh3Training_ReturnInfo meaning.
#define N3TRIPS_ST_HOME       0x01  // a return spot is stored
#define N3TRIPS_ST_BOSS_DEAD  0x02  // the swapped-in boss is defeated
#define N3TRIPS_ST_NO_BOSS    0x04  // the trip's session runs with no boss in the world
#define N3TRIPS_ST_RUNNING    0x08  // a swap / switch / fade is running
#define N3TRIPS_ST_RETURNING  0x10  // a return home is running
#define N3TRIPS_ST_PENDING    0x20  // a request is queued and not started yet
#define N3TRIPS_ST_ARRIVED    0x40  // the last trip placed the player (and its boss) and released control
#define N3TRIPS_ST_REFUSED    0x80  // the last trip was refused (last_refusal() says why)
#define N3TRIPS_ST_PRACTICE  0x100  // a practice boss stands here (Training's Practice session): no real fight, a run may replace it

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

// ---- version 12: Picture Scrolls
#define N3SCROLL_F_REDIRECT 0x01u  // point the game's whole scroll map at the record instead of drawing a seed for it (developer switch)
enum { N3SCROLL_MAP_OWN = 0, N3SCROLL_MAP_REDIRECTED = 1, N3SCROLL_MAP_CONFLICT = 2 };       // scroll_map()
enum { N3SCROLL_ARENA_NONE = 0, N3SCROLL_ARENA_COMING = 1, N3SCROLL_ARENA_IN = 2 };          // scroll_arena_state()
typedef struct N3ScrollKey {  // one start: what the game's own request gets
    uint32_t size;
    uint32_t flags;           // N3SCROLL_F_*
    int32_t record;           // the wanted scroll record; below 0 = the one the key draws
    uint32_t start;           // out: the start point to ask for (0 = the record's own)
    uint64_t ref;             // the inventory item; ~0 = none
    uint8_t key[12];          // in: seed, level, table (6), kind (7), use mode (8); out: with the seed of the record
    uint32_t pad;
} N3ScrollKey;
typedef struct N3ScrollRecord { uint32_t size; int32_t record; uint32_t start, gadget, box; float place[4]; } N3ScrollRecord;
typedef struct N3ScrollArenaReq {  // an empty scroll arena: no waves, no boss
    uint32_t size, mission;   // the scroll mission (catalogue story_mission)
    int32_t record;
    float offset[3];          // from the record's place to the spot inside the arena
    const char* name;         // for the loading screen; copied
    char owner[24];
} N3ScrollArenaReq;

// ---- version 14: the Return object: what the player walks up to when a fight is over. The tool owns the object in the arena, the button at it and the
// game's own "This will end the mission. Proceed?" box; the mod whose fight it was owns the page (its rows, its texts, what they do).
// The page is one of the mod's own tab: gate_used() tells it to show that page. Several mods may hold it: the first one has it, the next one
// takes the standing object over when the first lets go. Nobody holds it: the game's own way out works; at an object of ours that still
// stands, the player is taken back to where the trip began (the game's own end is not made for that place).
#define N3GATE_F_OBJECT      0x001u  // the object in an arena of a trip in place. Not without a stored way home (N3TRIPS_ST_HOME)
#define N3GATE_F_MISSION     0x002u  // the end of the mission that runs (`mission`) is yours: the game's box opens your page instead. No object is placed
#define N3GATE_F_PLACE       0x004u  // it may appear now: the tool still waits until the player stands on the ground
#define N3GATE_F_AT          0x008u  // at / from are filled: beside the player's start, away from the boss
#define N3GATE_F_LAST_ARENA  0x010u  // instead: where the last arena trip put the player, once the end of its fight was shown
#define N3GATE_F_CLOSE       0x020u  // the button only right at it, nothing by standing on it (the same button closes a result card)
#define N3GATE_F_FIGHT       0x040u  // a boss of yours is alive (or hidden, or between two forms): no object until it is gone. Other enemies the tool sees itself
#define N3GATE_F_CALM        0x080u  // no effect any more (was: that boss stands still)
#define N3GATE_F_PUT_BACK    0x100u  // the player was put back next to it a moment ago
#define N3GATE_F_OWN_MENU    0x200u  // you open your menu yourself when gate_used() says so; only while you can. Else `page` is opened
#define N3GATE_F_KEEP_SCRIPT 0x400u  // with MISSION: leave the box of the mission's own end object alone
// gate_hold()
#define N3GATE_HELD 1  // yours
#define N3GATE_UP   2  // the object stands
typedef struct N3GateReq {
    uint32_t size, flags;    // N3GATE_F_*
    uint32_t mission;        // with MISSION; 0 = whichever runs
    float at[4], from[4];    // x, y, z
    char owner[24];
    char page[40];           // your page service ("page.X"). No menu that can show it: the player goes straight home, or the game's box opens
} N3GateReq;

// ---- tip_state()
#define N3TRIPS_TIP_NONE    (-1)  // not on this game version (the log says why)
#define N3TRIPS_TIP_PENDING 0     // the game's code is not checked yet
#define N3TRIPS_TIP_READY   1

enum { N3REFILL_BODY = 1, N3REFILL_NINJUTSU = 2, N3REFILL_CORES = 4, N3REFILL_GAUGES = 8, N3REFILL_ITEMS = 16, N3REFILL_ALL = 31 };  // BODY: health, Ki, ailments, buffs; GAUGES: the Amrita gauge. Never Arts Proficiency
// ---- version 17: the player's save during a mode of ours
enum { N3SAVES_NO = 0, N3SAVES_HELD = 1, N3SAVES_COMING = 2, N3SAVES_NOT_NEEDED = 3 };                        // saves_hold()
// ---- version 19: run_begin_as()
enum { N3RUN_OTHER = 0, N3RUN_OWN_GEAR = 1 };
// ---- version 18: run_state()
enum { N3RUN_NONE = 0,
       N3RUN_SAVING = 1,    // the game saves, the saves are copied
       N3RUN_COMING = 2,    // on the way into the arena
       N3RUN_IN = 3,        // the player's own items are put away: the run is yours
       N3RUN_LEAVING = 4,   // through the title; over once the player's own character is loaded, compared and saved
       N3RUN_BROKEN = 5 };  // what was loaded is not his: nothing is saved until the game is started again
enum { N3SAVES_ST_NONE = 0, N3SAVES_ST_SAVING = 1, N3SAVES_ST_HELD = 2, N3SAVES_ST_HOME = 3 };                // saves_state()

// ---- version 20: one start into the Battlefield of Carnage
typedef struct N3CarnageReq {
    uint32_t size;
    int32_t floor;    // 1-100
    int32_t layout;   // floors 21+: the floor 1-20 whose Commanders and Floor Boss are used; 0 = whichever the seed gives
    int32_t target;   // 0 the start of the floor, 1-5 a Commander, 6 the Floor Boss
    char owner[24];
    uint32_t seed;    // out
    int32_t shown;    // out: the floor 1-20 whose bosses it has
} N3CarnageReq;

// ---- version 21: the next arena
typedef struct N3ArenaPlace {
    uint32_t size; int32_t world;  // the map (catalogue region_byte)
    float pos[4];                  // where the player stands: x, y, z, yaw in degrees
    char name[48], title[48];      // the loading screen's two lines; title "" = its own words
} N3ArenaPlace;
enum { N3AHEAD_NONE = 0, N3AHEAD_LOADING = 1, N3AHEAD_IN = 2 };                      // arena_ahead_state()
enum { N3MOVE_NONE = 0, N3MOVE_GOING = 1, N3MOVE_THERE = 2, N3MOVE_STAYED = 3,       // run_move_state(). STAYED: it did not come, he stands where he was: go on there
       N3MOVE_LOST = 4 };                                                            // not there and not back: end the run
typedef struct N3TripsApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3TripsApi, N3_TRIPS_VERSION)
    uint32_t caps;    // N3TRIPS_CAP_*
    // Can a trip start now? 1 = yes; 0 = no, `why` (n bytes) names it: loading / paused / no save / a trip already running /
    // native request pending / in a Picture Scroll / not on this game version. Online play is not refused. flags = the N3TRIP_F_* of the trip you would start.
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
    // ---- version 11. "Fight again" at the Return object. Any thread, never waits. again_ask() is fight_again(NULL) for older callers. The mod whose fight just ended there can take it over
    // (Boss Rush: its run starts over). The offer ends 3 s after the last again_offer(owner, 1): the owner repeats it while it stands.
    int (*again_offer)(const char* owner, int on);  // 1 = offered / withdrawn, 0 = another mod has it
    int (*again_ask)(void);                      // the player chose it: 1 = the offering mod does it, 0 = nobody offers
    int (*again_take)(const char* owner);        // the owner asks: 1 = the player chose it (told once)
    // ---- version 12. Picture Scrolls. Game thread, but for scroll_arena and scroll_arena_state.
    // A caller that runs its own scroll trip (Boss Matches): prepare fills the key (1; 0 = why not), request makes the game's own call
    // (0 = it came back). A redirected map is put back with scroll_restore (1 = the game's own map stands); the tool does it itself when nobody
    // does. scroll_record: the record a key byte stands for (1 = filled).
    int (*scroll_prepare)(N3ScrollKey* k, char* why, int n);
    int (*scroll_request)(const N3ScrollKey* k);
    int (*scroll_restore)(const char* why);
    int (*scroll_map)(void);                     // N3SCROLL_MAP_*
    int (*scroll_record)(int keyByte, N3ScrollRecord* out);
    // The whole trip into an empty scroll arena, any thread: 1 = on its way (a later refusal is shown on screen), 0 = refused (last_refusal). The
    // game saves first (no save = no trip), and until the player is home again no save is written: the save never names the scroll as the place to
    // go on from and keeps its own clears. The character is the same one: items, XP and Amrita gained or lost inside are in the first save at home.
    // return_home() leaves it; no other trip starts from inside or before that save is written.
    int (*scroll_arena)(const N3ScrollArenaReq* r);
    int (*scroll_arena_state)(void);             // N3SCROLL_ARENA_*
    // ---- version 13. A fight starts again in place (no mission load): the player gets back what he used up. Health, Ki, ailments, ninjutsu uses, soul
    // core uses; the Amrita gauge up to what it was when the last fight began. Never Arts Proficiency. Elixirs and ammo from version 14 on. Never online.
    // The tool does it itself for its own in-place Fight now; between the bosses of a Boss Rush nobody asks.
    int (*refill)(const char* owner, int on);    // any thread: once, at the next moment he can take it (60 s at most); on = 0 takes it back. 1 = taken
    int (*refill_now)(const char* owner);        // game thread: 1 = given, 0 = not now (dead, a load, online) or not on this game version
    // ---- version 14. The Return object (N3GATE_F_*). Any thread, never waits. A hold ends 3 s after the last call: repeat it while it stands
    // (every tick is fine). A mod that is switched off just stops calling. gate_drop ends it at once.
    int (*gate_hold)(const N3GateReq* r);        // N3GATE_HELD | N3GATE_UP; 0 = another mod has it, switched off, or not on this game version
    void (*gate_drop)(const char* owner);
    int (*gate_used)(const char* owner);         // 1 = the player used it: show your page (told once, within 3 s)
    // Fight again: the only way a fight starts again, whoever asks (page, menu, hotkey, after a death or a win). Any thread, never waits. The tool waits for a
    // running load, lets go of the Return object, fills the player up (refill) and starts the fight. owner "Training": its session, through the host table.
    // Every other owner starts its own fight when again_take() says so (within 10 s), and tells it as always: refill() for a run, trip_began() for a
    // mission. owner NULL: the mod that offers it (again_offer), else Training's session. Pressed twice = once.
    // Elixirs and ammo come back too: to the number at the first try of this fight, or to the game's own free number, never over the carry limit.
    int (*fight_again)(const char* owner, const char* why);  // 1 = it comes (or was coming already), 0 = nobody can start it
    void (*fight_first)(const char* owner);      // the first try of a new fight in place: remember elixirs and ammo. refill() and trip_began() say it themselves
    // ---- version 15. A trial the player tries over and over in place, without a new fight. Game thread, instant.
    // try_begin: he starts from here. Say it again as long as his first try has not begun. try_again: health, Ki, ailments, ninjutsu, soul cores, elixirs and ammo
    // as at Fight again; the Amrita gauge exactly as at try_begin, up or down. Never Arts Proficiency.
    // 1 = done, 0 = not on this game version, or not begun (try_again also: no moment for it), -1 = not here: inside a Boss Rush, or (try_begin) no player, online
    int (*try_begin)(const char* owner);
    int (*try_again)(const char* owner);
    void (*try_end)(const char* owner);
    // ---- version 16. The one refill, only the parts a mode wants (N3REFILL_*). Game thread, instant. It does not start a fight and remembers no new start:
    // gauges and items go to what the running fight began with. N3REFILL_BODY also helps a player who stands at health 0 in a session where he cannot die.
    int (*refill_parts)(const char* owner, uint32_t parts);  // 1 = given, 0 = not now (a load, online) or not on this game version
    // ---- version 17. Any thread, never waits. The game saves, then writes no save until the mode is over, then saves once more. fight_now, rush_fight and
    // travel do it by themselves: such a start answers 1 at once and begins a moment later, when the save is on the disk (state() says PENDING until then); it is
    // refused where the saves cannot be held or the game does not save. Their hold ends when the player is home, however he gets there, and at the title.
    // For a mode that leaves him where he is (a trial): ask every second or so while it runs, on = 0 when it is over. It also ends 5 s after the last
    // call, on a load, online and 100 m away; the next call begins anew. HELD: do as you like. COMING: the game saves right now. NO: last_refusal()
    // says why, and the mode must not start. NOT_NEEDED: online, where nothing of ours touches the character.
    int (*saves_hold)(const char* owner, int on);
    int (*saves_state)(void);                    // N3SAVES_ST_*. HELD: what a mod of ours asks the game to save now is not written and need not be
    // ---- version 18. A run with another character in the player's place. The game saves, the save folder is copied, then nothing is written any more: no
    // save, no backup, no achievement, no Steam statistic, for as long as it takes. The player goes into the empty scroll arena and his items and gear into
    // the game's own stash. What the caller changes after that (level, skills, items) is changed in memory only. The one way out is the title screen: the
    // run_end() of the owner, Return, going online, leaving the arena or a broken guard ask for it, and what the player loads there is compared with his
    // file before the game may save again. No other trip or match starts meanwhile: this tool refuses it. A save switched
    // by another mod meanwhile is not overwritten: the run then ends in BROKEN.
    int (*run_begin)(const char* owner, const N3ScrollArenaReq* arena);  // any thread. 1 = on its way, 0 = refused, nothing changed: last_refusal()
    int (*run_state)(char* why, int n);          // any thread. N3RUN_*; why = the reason the last run was refused or ended
    int (*run_ready)(const char* owner);         // any thread. 1 = this owner's run, everything is held and put away. Ask directly before EVERY change to the character: 0 = change nothing
    int (*run_end)(const char* owner, const char* why);  // any thread. 1 = it ends: to the title, or simply off when it had not begun
    int (*run_capture)(const char* name);        // tests: what the game would save now goes readable into %LOCALAPPDATA%\Nioh3RunHold\captures\<name>.dec
    // ---- version 19. how: N3RUN_OTHER = run_begin; N3RUN_OWN_GEAR = the same hold and the same way out, but nothing is put away: he plays with his own
    // character. run_ready() then says 2, never 1: whoever gives or takes items must ask for 1 and leaves his alone. An unknown how is refused.
    int (*run_begin_as)(const char* owner, const N3ScrollArenaReq* arena, int how);
    // ---- version 20. Game thread.
    // A fight with one boss by his character id, for the bosses no mission of the boss list belongs to. r->arena_mission 0 = at his own place in the world, else in
    // that arena (for one with no place). Everything after that is a Boss Rush trip of one boss: the same saves, counters (FIGHTS, SESSIONS, TRAVEL_REF, LOSSES) and state,
    // no retry of its own, and the caller says flow_end("Cleared" / anything else) when it is over. Reads owner, mode and arena_mission. 1 = started / pending.
    int (*boss_trip)(const N3TripReq* r, uint32_t chr);
    // The game's own Battlefield of Carnage from any place: its fight, its rewards and its way home; no save is held and state() says nothing about it.
    // Refused without the DLCs it needs, or when they cannot be read. 1 = the game has queued it.
    int (*carnage_start)(N3CarnageReq* r);
    // ---- version 21. The next arena is loaded while the player still is in this one. Any thread; the first call searches the game's code, so not the game's
    // own. Only on the map he is on: one map fits into memory. Say it again at least every 2 s, it ends 5 s after the last call; NULL lets go. 1 = it
    // loads, 0 = another map, or not on this game version (the change then takes a little longer, nothing else).
    int (*arena_ahead)(const char* owner, const N3ArenaPlace* p);
    int (*arena_ahead_state)(void);              // N3AHEAD_*
    // A run (run_begin) goes on in another arena. Any thread, only its owner. The hold stays as it is. Loaded ahead: at once. Not yet: under a short fade.
    // Another map: the loading screen. Take your enemies away before you ask. 1 = it comes, ask run_move_state(); 0 = refused, nothing happened.
    int (*run_move)(const char* owner, const N3ArenaPlace* p);
    int (*run_move_state)(char* why, int n);     // N3MOVE_*, of the last change asked for
} N3TripsApi;
N3_SVC_ASSERT_HDR(N3TripsApi);

#ifdef __cplusplus
static_assert(offsetof(N3TripsApi, caps) == 8, "trips v1 layout");
static_assert(offsetof(N3TripsApi, can_start) == 16, "trips v1 layout");
static_assert(offsetof(N3TripsApi, preload_cancel) == 16 + 12 * sizeof(void*), "trips v1 layout");
static_assert(offsetof(N3TripReq, owner) == 28 && sizeof(N3TripReq) == 52, "N3TripReq v1 layout");
static_assert(offsetof(N3TripLabel, what) == 172, "N3TripLabel v1 layout");
static_assert(sizeof(N3GateReq) == 108, "N3GateReq v14 layout");
static_assert(sizeof(N3CarnageReq) == 48, "N3CarnageReq v20 layout");
#else
_Static_assert(offsetof(N3TripsApi, caps) == 8, "trips v1 layout");
_Static_assert(offsetof(N3TripsApi, can_start) == 16, "trips v1 layout");
_Static_assert(offsetof(N3TripsApi, preload_cancel) == 16 + 12 * sizeof(void*), "trips v1 layout");
_Static_assert(offsetof(N3TripReq, owner) == 28 && sizeof(N3TripReq) == 52, "N3TripReq v1 layout");
_Static_assert(offsetof(N3TripLabel, what) == 172, "N3TripLabel v1 layout");
_Static_assert(sizeof(N3GateReq) == 108, "N3GateReq v14 layout");
_Static_assert(sizeof(N3CarnageReq) == 48, "N3CarnageReq v20 layout");
#endif

#endif
