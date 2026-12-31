// rush_kicolor_calc.h - Boss Rush: may the boss Ki bar show the heat now ([BossAI] RushKiBarColors, Boss Rush's own switch), and is the decision fresh?
// Pure: no game access (tests/rush_kicolor_test.c). The look and the movement: ki_creep_calc.h. The game thread decides (RushKiTick,
// combat_rush.h), the pressure comes from CbRushPressure, the render thread draws (combat_kibar.h).
// Until 24 Dec the bar had a colour per attack speed (orange, ice blue, red, violet) that shifted and waited before each change; the user picked
// one heat that follows the pressure instead.
// No heat: the switch is off, the rush modifiers are not live (run over, between bosses, loading), no player readable, the player is dead, or the
// decision is older than N3RK_STALE_MS (the game thread stopped). Then the heat goes back out of the bar. The Ki-break "no finisher" gold
// (KiBreakNoFinisher) has the bar to itself. GoldKiColors (Training) stands down while a rush owns the bar.
#ifndef N3_RUSH_KICOLOR_CALC_H
#define N3_RUSH_KICOLOR_CALC_H
#include <stdint.h>
#include "../../shared/rush_abi.h"
#include "ki_creep_calc.h"

enum { N3RK_STOCK = 0, N3RK_HEAT = 1 };  // what the bar may show
enum { N3RK_WHY_EVENT = 0, N3RK_WHY_OFF, N3RK_WHY_NOT_LIVE, N3RK_WHY_NO_PLAYER, N3RK_WHY_DEAD, N3RK_WHY_NORMAL /* not used any more */ };
#define N3RK_STALE_MS 1500u     // the game thread refreshes the decision at 20 Hz; older than this = stock (was 500: a hitch flashed stock)

// The attack speeds have no colour of their own any more: an announced one changes nothing.
static inline int N3RkVisual(int kind, int tempoFast) { (void)kind; (void)tempoFast; return N3RK_STOCK; }
static inline const char* N3RkName(int vis) { return vis == N3RK_HEAT ? "heat with the pressure" : "stock"; }
// What the bar may show now (N3RK_*), *why = N3RK_WHY_*. playerOk = the player's HP was readable, playerHp = its current HP.
static inline int N3RkWant(int cfgOn, int rushLive, int playerOk, uint64_t playerHp, int kind, int tempoFast, int* why) {
    int w = N3RK_WHY_EVENT; (void)kind; (void)tempoFast;
    if (!cfgOn) w = N3RK_WHY_OFF;
    else if (!rushLive) w = N3RK_WHY_NOT_LIVE;
    else if (!playerOk) w = N3RK_WHY_NO_PLAYER;
    else if (!playerHp) w = N3RK_WHY_DEAD;
    if (why) *why = w;
    return w == N3RK_WHY_EVENT ? N3RK_HEAT : N3RK_STOCK;
}
// 2.0.16-test12 flicker (a shown colour still flickered at times): the game thread stores
// at = GetTickCount() | 1 (rush_speed_game.h RushKiTick, 20 Hz); the render thread compared (uint32_t)(now - at) <= N3RK_STALE_MS.
// GetTickCount moves in 15.6 ms steps, so on an even tick T the stored 'at' is T + 1 and every frame drawn in the rest of that tick
// reads now = T: now - at = 0xFFFFFFFF = 'stale' = a stock frame (the same when the game thread stores a tick the render thread has
// not read yet). Expected ~20 x 1/2 x 7.8 ms = 7.8 % of frames; measured 9.3 % (20874 colour walks vs 23016 frames rendered in 49
// full 5 s paint windows, EngineFix AILOG 'rendered'), and those frames never reached the 'RUSHKI paint' count (the walk's own
// verdict was stock), which is why the test11 paint log looked clean. Now the age is signed: a decision stamped up to N3RK_AHEAD_MS
// in the reader's future is fresh.
#define N3RK_AHEAD_MS 1000      // 'at' newer than the reader's now by up to this much = fresh (a tick step + the |1 mark)
// GetTickCount 'then' is within 'ms' of 'now' (then may be up to N3RK_AHEAD_MS ahead of now: written by another thread after now was read).
static inline int N3TickWithin(uint32_t now, uint32_t then, uint32_t ms) {
    const int32_t age = (int32_t)(now - then);
    return age >= -(int32_t)N3RK_AHEAD_MS && age <= (int32_t)ms;
}
// The decision stamp 'at' (0 = never) is fresh at 'now'.
static inline int N3RkFresh(uint32_t at, uint32_t now) { return at && N3TickWithin(now, at, N3RK_STALE_MS); }
// The render side: the decision (vis, made at time 'at', ms) if it is fresh, else stock. nofinGold = the Ki-break gold is on or fading.
static inline int N3RkPaint(int vis, uint32_t at, uint32_t now, int nofinGold) {
    if (nofinGold || vis != N3RK_HEAT) return N3RK_STOCK;
    return N3RkFresh(at, now) ? vis : N3RK_STOCK;
}
// Paint log: why one UI walk (one rendered frame) drew no heat although there is some (combat_kibar.h GoldWalk).
// Checked in this order: the decision stale, the Ki-break gold owns the bar, the boss Ki row not drawn (no bar on screen), no Ki fill
// quad matched, else painted.
enum { N3RK_WALK_PAINTED = 0, N3RK_WALK_STALE, N3RK_WALK_GOLD, N3RK_WALK_NO_ROW, N3RK_WALK_NO_FILL, N3RK_WALK_N };
static inline int N3RkWalkWhy(int fresh, int nofinGold, int kiRowSeen, int paintedQuads) {
    return !fresh ? N3RK_WALK_STALE : nofinGold ? N3RK_WALK_GOLD : !kiRowSeen ? N3RK_WALK_NO_ROW : paintedQuads <= 0 ? N3RK_WALK_NO_FILL : N3RK_WALK_PAINTED;
}
static inline const char* N3RkWhyName(int why) {
    return why == N3RK_WHY_OFF ? "RushKiBarColors 0" : why == N3RK_WHY_NOT_LIVE ? "rush not live (run over / between bosses / loading)"
         : why == N3RK_WHY_NO_PLAYER ? "no player (left / loading)" : why == N3RK_WHY_DEAD ? "player dead" : "live";
}
#endif
