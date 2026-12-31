// rush_flow_calc.h - Boss Rush flow decisions in Training, pure (no game access). Tested offline by tests/rush_flow_test.c.
// Live test 2.0.16-test2 (23:06): the run's arena travel released control and faded in at 23:06:39.972 / 40.481 while the
// cross-world hold had just started (GAMESTATE[2] 1 until 23:06:47.484, the player 1 m in the air until 47.66), then the first boss
// came 18 s later behind a second loading screen + fade. RushArenaRelease keeps the hold; RushTravelArrive places the first boss
// under the travel's own cover (one load, as Boss Matches' cross-world Fight now).
#pragma once
#include <stdint.h>
#include "../shared/abi/trip_trace.h"  // trace phases, RushTracePhaseName, RushCoverStep (the Trips tool's too)

// ArenaTick's release and the travel arrival rules are the Arena Trip tool's (tools/trips/trips_calc.h TpArenaRelease / TpTravelArrive);
// C2: their one-release names here are gone (Training never called them; their replay test moved to tools/trips/tests/trips_calc_test.c).
// The trace phases, RushTracePhaseName and RushCoverStep: shared/abi/trip_trace.h (C2; were in tools/trips/trips_calc.h since batch C).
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
// A run that ended any other way (End run, a boss that could not start, a death the game itself played): nobody was beaten here, so the session,
// its boss, boss bar and music were left standing. at = the run's end (0 = none). defeat = the defeat above is on its way and does it all.
// busy = a trip, a load or the game's own death still runs: the boss of a trip can still arrive. REN_FADE = take the boss away behind a short
// fade, as after a defeat; REN_STOP = the player is elsewhere (never warped back); REN_DROP = nothing (left) to clear.
enum { RUSH_END_IDLE_MS = 3000, RUSH_END_MAX_MS = 180000 };
enum { REN_WAIT = 0, REN_FADE = 1, REN_STOP = 2, REN_DROP = 3 };
static inline int RushEndStep(uint32_t at, uint32_t now, int session, int defeat, int returning, int busy, int nearArena) {
    if (!at) return REN_WAIT;
    if (defeat || returning || now - at >= RUSH_END_MAX_MS) return REN_DROP;
    if (busy) return REN_WAIT;
    if (session) return nearArena ? REN_FADE : REN_STOP;
    return now - at >= RUSH_END_IDLE_MS ? REN_DROP : REN_WAIT;
}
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
