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

// A lost rush fight, shown as the player's defeat (2.0.16-test3 23:34:24): the lethal hit was floored to 1 HP (INFHP 24.585), and in the
// same 1 ms RushLost healed the player to full (24.589 'RecoverFull') and deleted the boss (24.589 'DESPAWN #0'), on screen: the boss
// vanished at 39119 / 39165 HP with the player standing at full health - it looked like the boss died by itself. Now: the boss stops
// (AI off) and stays, the player stays at the floor HP for RUSH_DEFEAT_SHOW_MS, the screen fades to black, and only at black the boss
// is removed and the player healed, then the screen fades back in.
enum { RUSH_DEFEAT_SHOW_MS = 1500, RUSH_DEFEAT_FADE_WAIT_MS = 900 };
enum { RD_NONE = 0, RD_SHOW = 1, RD_FADE = 2 };
enum { RDA_NONE = 0, RDA_FADE_OUT = 1, RDA_CLEANUP = 2 };
typedef struct { int phase; uint32_t at, fadeAt; } RushDefeat;
static inline void RushDefeatBegin(RushDefeat* d, uint32_t now) { d->phase = RD_SHOW; d->at = now; d->fadeAt = 0; }
// fadeOk = the fade overlay can draw; alpha = its alpha now (255 = black). RDA_CLEANUP = remove the boss + heal the player now.
static inline int RushDefeatStep(RushDefeat* d, uint32_t now, int fadeOk, long alpha) {
    if (d->phase == RD_SHOW) {
        if (now - d->at < RUSH_DEFEAT_SHOW_MS) return RDA_NONE;
        if (!fadeOk) { d->phase = RD_NONE; return RDA_CLEANUP; }
        d->phase = RD_FADE; d->fadeAt = now; return RDA_FADE_OUT;
    }
    if (d->phase == RD_FADE) {
        if (alpha < 255 && now - d->fadeAt < RUSH_DEFEAT_FADE_WAIT_MS) return RDA_NONE;
        d->phase = RD_NONE; return RDA_CLEANUP;
    }
    return RDA_NONE;
}
// At black (RDA_CLEANUP), 2.0.16-test6: test5 00:36:55.963 healed the player and faded back in where they fell (arena REA75, world 0xB1;
// 'RUSH: ... no retry and no warp' 00:36:54.216): the user saw no death screen and was not sent back. Now, with a stored spot (the
// 'RETURN home stored' of the run's first trip) and no return already running, the player goes back there under the same black (the
// Boss Match 'Return to where I was'), with no Return loading screen, so the Boss Rush 'Defeated' card (drawn over the fade) is what
// shows on black. RDB_STAY = no spot: heal + fade back in, as before.
// 2.0.16-test10 (user 01:46 'for death show death screen but don't send them all way back keep it normal like boss matches so they could
// run it back'): no return home any more. RDB_ARENA = at black, Boss Match's own loss (training_session.h TrainLost: boss removed, player
// healed and put back on the round-1 spot, no respawn), the run is over, and the same Return object as a clear is placed (its page: Mod
// menu / Fight again / Return to where I was), then fade in. RDB_STAY = no stored spot (that page's Return would have nowhere to go) or
// a return already running: the old end (TrainStop + fade in, no object).
enum { RDB_STAY = 0, RDB_ARENA = 1 };
static inline int RushDefeatAfterBlack(int homeValid, int returnBusy) { return homeValid && !returnBusy ? RDB_ARENA : RDB_STAY; }
// A cleared run: Boss Rematch ends it (Nioh3Training_RushFlowEnd "Cleared") on the last boss's death; the kill and the 'Cleared!' card
// show for RUSH_CLEAR_SHOW_MS. 2.0.16-test10 (user 01:41 'After I clear it I should not get sent back ... that object spawns in the
// arenas and I can use it to go in menus'): no return home any more (test7 did one); the player stays in the arena and the Boss Match /
// Training Return object (GateSpawn, the clear gadget) is put there. at = when the run was cleared (0 = none). RCR_WAIT = not yet,
// RCR_GATE = spawn the Return object now, RCR_DROP = no stored spot (its 'Return to where I was' would have nowhere to go) or a return
// already running: nothing (the player stays; the mod menu opens as always).
enum { RUSH_CLEAR_SHOW_MS = 4000 };
enum { RCR_WAIT = 0, RCR_GATE = 1, RCR_DROP = 2 };
static inline int RushClearStep(uint32_t at, uint32_t now, int homeValid, int returnBusy) {
    if (!at || now - at < RUSH_CLEAR_SHOW_MS) return RCR_WAIT;
    return homeValid && !returnBusy ? RCR_GATE : RCR_DROP;
}
// A rush fight started in the same world as a post-clear Return object (arena swap in place: no load removes the gadget): the game's
// MissionRequestReturn from that object must not end the mission (#9324: its native Yes closed the game) while the rush runs. 1 = swallow.
static inline int RushGateSwallow(int rushSession, int gateWorld, int curWorld, float distU) {
    return rushSession && gateWorld && gateWorld == curWorld && distU >= 0.0f && distU < 600.0f;
}
