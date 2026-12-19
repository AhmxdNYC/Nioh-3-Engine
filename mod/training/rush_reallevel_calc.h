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
#ifndef RUSH_REALLEVEL_CALC_H
#define RUSH_REALLEVEL_CALC_H
#include <stdint.h>

enum {
    N3RL_GO = 0,         // plan: re-level; check: keep it
    N3RL_OWN_BAD,        // own mission level 0 / above 999 (not read)
    N3RL_SAME,           // already at its own level: nothing to do
    N3RL_NO_CURVE,       // a curve value or the spawned max HP missing
    N3RL_RAISE,          // its own level gives MORE HP than this arena: not written (the rule: never above the arena's HP)
    N3RL_RANGE,          // the prediction is under 0.1x or over 10x the arena's HP: implausible, not written
    N3RL_READBACK,       // after the recompute the level reads back different
    N3RL_NOT_FULL,       // after the HP fill current HP != max HP
    N3RL_ABOVE_ARENA,    // max HP above the arena's
    N3RL_OFF_CURVE,      // max HP more than 10 % away from the curve prediction
    N3RL_N
};
static inline const char* N3RlWhyName(int w) {
    static const char* const k[N3RL_N] = {"ok", "own mission level not read", "already at its own level", "curve value missing",
                                          "its own level has more HP than this arena (never raised)", "prediction outside 0.1x .. 10x this arena's HP",
                                          "level did not read back", "HP not full after the fill", "max HP above this arena's",
                                          "max HP off the curve prediction by more than 10 %"};
    return w >= 0 && w < N3RL_N ? k[w] : "?";
}
// The base-game max HP the game's level curve predicts: arenaMax x curve(own) / curve(arena), rounded (test14: Yamagata 39165 x 901 /
// 2611 = 13515, the HP learned in his own mission). 0 when a value is missing.
static inline uint64_t N3RlPredict(uint64_t arenaMax, uint64_t curveOwn, uint64_t curveArena) {
    if (!arenaMax || !curveOwn || !curveArena) return 0;
    return (uint64_t)((double)arenaMax * (double)curveOwn / (double)curveArena + 0.5);
}
// Before anything is written. The mod passes allowRaise = N3RL_ALLOW_RAISE = 1 (coordinator 2026-12-19: base-game HP for EVERY boss, also
// above this arena's, e.g. Yoritomo 51712 vs 45692 in REA75; the old 'never raise' rule rested on test13's log bug). Either way the
// prediction must stay within 0.1x .. 10x of the arena's HP (a wilder curve ratio is not trusted).
#define N3RL_ALLOW_RAISE 1
static inline int N3RlPlan(uint32_t arenaL, uint32_t ownL, uint64_t curveArena, uint64_t curveOwn, uint64_t arenaMax, int allowRaise, uint64_t* pred) {
    *pred = 0;
    if (ownL < 1 || ownL > 999) return N3RL_OWN_BAD;
    if (ownL == arenaL) return N3RL_SAME;
    const uint64_t p = N3RlPredict(arenaMax, curveOwn, curveArena);
    if (!p) return N3RL_NO_CURVE;
    *pred = p;
    if (!allowRaise && (curveOwn > curveArena || p > arenaMax)) return N3RL_RAISE;
    if (p * 10 < arenaMax || p > arenaMax * 10) return N3RL_RANGE;
    return N3RL_GO;
}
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
// The learned base-game HP (fought in its own mission) against the real-level HP: within 10 % = the same boss as at home.
static inline int N3RlMatchesHome(uint64_t realMax, uint64_t home) {
    if (!realMax || !home) return 0;
    const uint64_t d = realMax > home ? realMax - home : home - realMax;
    return d * 10 <= home;
}
#endif
