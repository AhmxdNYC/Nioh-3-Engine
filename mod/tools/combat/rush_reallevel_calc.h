// rush_reallevel_calc.h - Boss Rush real boss level: the pure decisions (no game access; tests/rush_reallevel_test.c).
// Game glue: rush_speed_game.h (RushRealLevel, game thread).
//
// A boss spawned in another boss's arena gets that arena's enemy level (u32 [status+0x34]); every stat (HP via the level curve, Ki,
// attack, defence) derives from it. The rush puts the boss's OWN mission level there and runs the game's own re-level sequence
// (0xA9FFC3: write the level, StatusRecompute, HP fill, Ki fill, Ki regen), so the boss has its base-game stats, not a damage multiplier.
//
// test13 (03:21:58.864) did this and its log said 'max HP 45692 -> 517120'. That was a log format bug, not the game: the line was
// '... -> %llu%s%llu%s' with (newMax, "", home = 0, ""), i.e. 51712 followed by the unknown learned HP '0'. The game had 51712/51712
// (HB 03:21:58.888, KIBREAK 03:22:00.358) and kept it through every hit (29045/51712 at 03:26:54.904, TOKOYAMI lines 51712 max).
// 51712 = 45692 x curve(91) / curve(77) with curve(91) ~ 2955 next to curve(77) 2611: curve-consistent.
//
// 2.0.19 (in game 11:20:56): the mission record's level is NOT always the boss's home level. Ibaraki Doji (chr 894462) in his OWN arena
// REA75 spawned at level 77 (44387 HP, his stock HP), but his record REA75 0xEA75 says j1 85, so the rush raised him to 47753. Why (30002
// dump): the spawn's level is ResolveEnemyLevel 0x587724(mission 0 = 'current', pos). It uses the mission record's journey level
// (MissionRecLevelByJourney 0x5875A4: rec+0x176/178/17A/17C, unless a per-mission override list 0x587310 entry +0x3A or the global
// overrides +0x2C18 / +0x3024 apply) only while the game is in a mission state ([[g]+8]+0x24 == 2, 0x5EDE38 -> 0x1BB00A8, mission id
// [[g]+8]+0x28; 0x1AECC26). Otherwise (the open region, where Ibaraki's fight is and where Training runs) the mission id stays 0, no
// record is found, and the level is the FIELD level of the area at the position (FieldLevelAtPos 0x58803C -> area 0x588488(world, pos) ->
// 0x588204: area+0x8C/8E/90/92 by journey, + the sub-area offsets). So a boss fought in a mission instance (Yamagata, R1CBC: record 1 =
// his learned 13515) has the record level at home, a boss fought in the open region (Ibaraki: 77 at REA75) the area level. MissionLevel
// 0x72CB08 always takes the record path. The area level cannot be read for a world that is not loaded (the rush arena is elsewhere), so:
// at home (same world, at its own arena) nothing is re-levelled; a level that RAISES the HP needs a learned home HP that confirms the
// prediction within 10 % (Yoritomo 77 -> 91 = 51712 is unproven until then); a lowering is applied (Yamagata, verified 04:10:42).
#ifndef RUSH_REALLEVEL_CALC_H
#define RUSH_REALLEVEL_CALC_H
#include <stdint.h>

enum {
    N3RL_GO = 0,         // plan: re-level; check: keep it
    N3RL_OWN_BAD,        // own mission level 0 / above 999 (not read)
    N3RL_SAME,           // already at its own level: nothing to do
    N3RL_NO_CURVE,       // a curve value or the spawned max HP missing
    N3RL_AT_HOME,        // the boss is in its own arena: the game's stats are its home stats, never re-levelled
    N3RL_RAISE_UNPROVEN, // its own record level gives MORE HP and no learned home HP confirms it: the arena's stats stay
    N3RL_HOME_MISMATCH,  // a learned home HP does not confirm the prediction (N3RlHomeConfirms): the record level is not its home level
    N3RL_RANGE,          // the prediction is under 0.1x or over 10x the arena's HP: implausible, not written
    N3RL_READBACK,       // after the recompute the level reads back different
    N3RL_NOT_FULL,       // after the HP fill current HP != max HP
    N3RL_ABOVE_ARENA,    // max HP above the arena's (a raise that was not planned)
    N3RL_OFF_CURVE,      // max HP more than 10 % away from the curve prediction
    N3RL_N
};
static inline const char* N3RlWhyName(int w) {
    static const char* const k[N3RL_N] = {"ok", "own mission level not read", "already at its own level", "curve value missing",
                                          "in its own arena: home stats kept", "a raise no learned home HP confirms: arena stats kept",
                                          "the learned home HP does not confirm the prediction", "prediction outside 0.1x .. 10x this arena's HP",
                                          "level did not read back", "HP not full after the fill", "max HP above this arena's (not a planned raise)",
                                          "max HP off the curve prediction by more than 10 %"};
    return w >= 0 && w < N3RL_N ? k[w] : "?";
}
// The base-game max HP the game's level curve predicts: arenaMax x curve(own) / curve(arena), rounded (test14: Yamagata 39165 x 901 /
// 2611 = 13515, the HP learned in his own mission). 0 when a value is missing.
static inline uint64_t N3RlPredict(uint64_t arenaMax, uint64_t curveOwn, uint64_t curveArena) {
    if (!arenaMax || !curveOwn || !curveArena) return 0;
    return (uint64_t)((double)arenaMax * (double)curveOwn / (double)curveArena + 0.5);
}
// The learned base-game HP (fought in its own arena) against an HP: within 10 % = the same boss as at home.
static inline int N3RlMatchesHome(uint64_t hp, uint64_t home) {
    if (!hp || !home) return 0;
    const uint64_t d = hp > home ? hp - home : home - hp;
    return d * 10 <= home;
}
// A learned home HP confirms a prediction when it is within 10 % of it AND nearer to it than to this arena's HP (Ibaraki: record 85
// predicts 47753, his learned 44387 is within 10 % of that but IS the arena's HP: it refutes the record level, it does not confirm it).
static inline int N3RlHomeConfirms(uint64_t pred, uint64_t arenaMax, uint64_t home) {
    if (!N3RlMatchesHome(pred, home)) return 0;
    const uint64_t dp = home > pred ? home - pred : pred - home, da = home > arenaMax ? home - arenaMax : arenaMax - home;
    return dp < da;
}
// At home: the current world is the boss's own world and the boss stands at its own arena (game units are cm; within 40 m).
#define N3RL_HOME_RADIUS 4000.0f
static inline int N3RlAtHome(int curWorld, int homeWorld, float dx, float dy, float dz) {
    return curWorld >= 0 && homeWorld && curWorld == homeWorld && dx * dx + dy * dy + dz * dz <= N3RL_HOME_RADIUS * N3RL_HOME_RADIUS;
}
// Before anything is written. home = the learned home max HP (0 = not learned). *pred = the curve prediction (also when not GO).
static inline int N3RlPlan(uint32_t arenaL, uint32_t ownL, uint64_t curveArena, uint64_t curveOwn, uint64_t arenaMax, int atHome, uint64_t home, uint64_t* pred) {
    *pred = 0;
    if (atHome) return N3RL_AT_HOME;
    if (ownL < 1 || ownL > 999) return N3RL_OWN_BAD;
    if (ownL == arenaL) return N3RL_SAME;
    const uint64_t p = N3RlPredict(arenaMax, curveOwn, curveArena);
    if (!p) return N3RL_NO_CURVE;
    *pred = p;
    if (p * 10 < arenaMax || p > arenaMax * 10) return N3RL_RANGE;
    if (home && !N3RlHomeConfirms(p, arenaMax, home)) return N3RL_HOME_MISMATCH;
    if ((curveOwn > curveArena || p > arenaMax) && !home) return N3RL_RAISE_UNPROVEN;
    return N3RL_GO;
}
// A GO plan raises the HP when its prediction is above the arena's: the check then allows a max above the arena's.
static inline int N3RlPlanRaises(uint64_t pred, uint64_t arenaMax) { return pred > arenaMax; }
// After the re-level sequence: keep it only when everything reads back and the HP is the curve's (within 10 %).
static inline int N3RlCheck(uint32_t wantL, uint32_t gotL, uint64_t pred, uint64_t arenaMax, uint64_t newMax, uint64_t newCur, int allowRaise) {
    if (gotL != wantL) return N3RL_READBACK;
    if (!newMax || newCur != newMax) return N3RL_NOT_FULL;
    if (!allowRaise && newMax > arenaMax) return N3RL_ABOVE_ARENA;
    if (!pred) return N3RL_OFF_CURVE;
    const uint64_t d = newMax > pred ? newMax - pred : pred - newMax;
    return d * 10 <= pred ? N3RL_GO : N3RL_OFF_CURVE;
}
// The hold watch after a kept re-level: 1 = the game still has the real max HP (any later recompute, e.g. at a hit, rebuilds it from
// the level, so it stays; test12's plain max-HP write was undone at the first hit, a level is not).
static inline int N3RlHolds(uint64_t realMax, uint64_t nowMax) { return realMax && nowMax == realMax; }
#endif
