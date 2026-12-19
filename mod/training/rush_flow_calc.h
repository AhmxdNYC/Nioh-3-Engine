// rush_flow_calc.h - Boss Rush flow decisions in Training, pure (no game access). Tested offline by tests/rush_flow_test.c.
// Live test 2.0.16-test2 (23:06): the run's arena travel released control and faded in at 23:06:39.972 / 40.481 while the
// cross-world hold had just started (GAMESTATE[2] 1 until 23:06:47.484, the player 1 m in the air until 47.66), then the first boss
// came 18 s later behind a second loading screen + fade. RushArenaRelease keeps the hold; RushTravelArrive places the first boss
// under the travel's own cover (one load, as Boss Matches' cross-world Fight now).
#pragma once
#include <stdint.h>

// ArenaTick's control release (training_arena.h, label owner_wait). holding = the cross-world hold jumped there this tick (arena cells
// or the game's load cover not in yet): never release then, with or without a boss. noBoss (the run's arena travel without a boss):
// released once no duplicate native boss is pending. A boss: released 200 ms after its spawn.
static inline int RushArenaRelease(int noBoss, int duplicate, int holding, int spawned, uint32_t sinceSpawnMs) {
    if (holding) return 0;
    if (noBoss) return !duplicate;
    return spawned && sinceSpawnMs >= 200;
}

// What FightNowImpl places for a pending Boss Rush travel (g_rf.travel / g_rf.travelBoss) once the player is in the arena's world.
enum { RUSH_ARRIVE_NONE = 0, RUSH_ARRIVE_ARENA_ONLY = 1, RUSH_ARRIVE_WITH_BOSS = 2 };
static inline int RushTravelArrive(uint32_t travel, uint32_t travelBoss, uint32_t mission, int curWorld, int rowWorld) {
    if (!travel || travel != mission || curWorld != rowWorld) return RUSH_ARRIVE_NONE;
    return travelBoss ? RUSH_ARRIVE_WITH_BOSS : RUSH_ARRIVE_ARENA_ONLY;
}

// Trace phases of one Boss Rush trip / fight (RUSHTRACE lines; tests check the order of a single-load fight).
enum { RT_IDLE = 0, RT_TRAVEL_POSTED, RT_COVER_ON, RT_WORLD_SWITCH, RT_ARRIVED, RT_HOLD, RT_PLACED, RT_SPAWNED, RT_RELEASED, RT_COVER_OFF,
       RT_FIGHT, RT_LOST, RT_WON, RT_ENDED, RT_COUNT };
static inline const char* RushTracePhaseName(int p) {
    static const char* const n[RT_COUNT] = {"idle", "entry posted", "cover on", "world switch", "arrived", "hold", "placed", "boss spawned",
                                            "control released", "cover off", "fight", "lost", "won", "ended"};
    return p >= 0 && p < RT_COUNT ? n[p] : "?";
}
// The number of loading covers one rush fight showed: each cover on after an off counts once (a re-armed cover while it is on does not).
typedef struct { int on, covers; } RushCoverCount;
static inline void RushCoverStep(RushCoverCount* c, int on) {
    if (on && !c->on) ++c->covers;
    c->on = on != 0;
}
