// rush_kicolor_calc.h - Boss Rush: the boss Ki bar's colour shows the active speed event ([BossAI] RushKiBarColors). Pure: no game
// access (tests/rush_kicolor_test.c). Game glue: rush_speed_game.h (RushKiTick, game thread) decides the colour; the paint itself is the
// gold Ki bar's vertex tint (training_gold_ki.h: KiFillTint on the boss Ki fill quads in UiQuadBuild), so the bar is the stock bar again
// on the very next frame once nothing asks for a colour.
//   normal speed (no event) : stock colour (nothing painted)
//   faster                  : orange (test11: was amber 255,140,20, too close to the gold / yellow)
//   slower                  : cool blue
//   overdrive               : crimson, steady
//   tempo shift             : violet, steady for the whole shift (its dip and burst)
// 2.0.16-test11 (user 02:01 'The ki bar is flickering', test10 log 01:55-02:01): a tempo shift switched blue -> amber 0.43-0.44 s in
// (23 times, median 0.44 s) and back to stock 0.81 s later, and overdrive pulsed 65..100 % every 900 ms for 6-9 s (11 times). Now one
// steady colour per event, no pulse; the render side keeps the decision for N3RK_STALE_MS (a pump hitch no longer drops a frame to stock).
// Restore rules (stock = nothing painted): RushKiBarColors 0, the rush modifiers not live (run over, between bosses, no live rush boss,
// loading), no player readable (left the fight / loading), the player at 0 HP (dead), no event, or the decision older than
// N3RK_STALE_MS (the game-thread tick stopped). The Ki-break "no finisher" gold (KiBreakNoFinisher) always wins over a rush colour.
// 2.0.16-test11 (user 02:03 'red and blue and one yellow we not suppose to have a yellow'): the yellow was GoldKiBar's passive learner
// (training_gold_ki.h GqLearn), not a rush colour: it locked onto two non-Ki-bar HUD elements and painted them gold (255,200,50) for the
// rest of the session ('GOLDKI: element ... follows the boss Ki ratio (width 85.0 of 547.0, ... box y -42.5-42.5) ... tinted gold'
// 01:56:00.085 and '(width 440.0 of 699.0, ... box y -10.0-10.0)' 01:56:35.889; four more such picks in earlier sessions, all 4.5:1 to
// 35:1, the boss Ki bar is 881 x 12 = 73:1). KiBreakNoFinisher was 0 ('KiBreakNoFinisher 0 -> 0' 01:55:10.569): its gold never ran.
// Now: the learner only takes bar-shaped elements (N3GoldBarShape), and while a rush owns the bar it neither learns nor paints.
// Ki-break gold (KiBreakNoFinisher 1 only, a rule the player turns on): kept first for its 1-3 s break, it marks 'broken, no finisher'.
#define N3GOLD_MIN_ASPECT 40   // max width / height of a learned Ki bar element (the boss Ki bar: 73:1)
static inline int N3GoldBarShape(float maxW, float h) { return h > 0.0f && maxW >= (float)N3GOLD_MIN_ASPECT * h; }
static inline int N3GoldLearnOn(int rushOwns) { return !rushOwns; }
#ifndef N3_RUSH_KICOLOR_CALC_H
#define N3_RUSH_KICOLOR_CALC_H
#include <stdint.h>
#include "../shared/rush_abi.h"
#include "../shared/rush_ki_rgb.h"  // test12: the colours (N3RK_*, N3RkColor, N3RkName), shared with Boss Rematch's menu

enum { N3RK_WHY_EVENT = 0, N3RK_WHY_OFF, N3RK_WHY_NOT_LIVE, N3RK_WHY_NO_PLAYER, N3RK_WHY_DEAD, N3RK_WHY_NORMAL };
#define N3RK_STALE_MS 1500u     // the game thread refreshes the decision at 20 Hz; older than this = stock (was 500: a hitch flashed stock)


// The colour group of a rush event (N3R_*); tempoFast = the tempo shift is in its fast part.
static inline int N3RkVisual(int kind, int tempoFast) {
    switch (kind) {
    case N3R_FAST: return N3RK_FAST;
    case N3R_SLOW: return N3RK_SLOW;
    case N3R_OD: return N3RK_OD;
    case N3R_TEMPO: (void)tempoFast; return N3RK_TEMPO;  // one colour for the whole shift (test11)
    default: return N3RK_STOCK;
    }
}
// What the bar shows now (N3RK_*), *why = N3RK_WHY_*. playerOk = the player's HP was readable, playerHp = its current HP.
static inline int N3RkWant(int cfgOn, int rushLive, int playerOk, uint64_t playerHp, int kind, int tempoFast, int* why) {
    int w = N3RK_WHY_EVENT, v = N3RK_STOCK;
    if (!cfgOn) w = N3RK_WHY_OFF;
    else if (!rushLive) w = N3RK_WHY_NOT_LIVE;
    else if (!playerOk) w = N3RK_WHY_NO_PLAYER;
    else if (!playerHp) w = N3RK_WHY_DEAD;
    else if ((v = N3RkVisual(kind, tempoFast)) == N3RK_STOCK) w = N3RK_WHY_NORMAL;
    if (why) *why = w;
    return v;
}
// 2.0.16-test12 flicker (user 'still flickers sometimes while a colour shows', test12 log 02:54-03:08): the game thread stores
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
    if (nofinGold || vis <= N3RK_STOCK || vis > N3RK_LAST) return N3RK_STOCK;
    return N3RkFresh(at, now) ? vis : N3RK_STOCK;
}
// test12 paint log: why one UI walk (one rendered frame) left the bar stock while the rush wants a colour (training_gold_ki.h GoldWalk).
// Checked in this order: the decision stale, the Ki-break gold owns the bar, the boss Ki row not drawn (no bar on screen), no Ki fill
// quad matched (NfIsKiFill), else painted.
enum { N3RK_WALK_PAINTED = 0, N3RK_WALK_STALE, N3RK_WALK_GOLD, N3RK_WALK_NO_ROW, N3RK_WALK_NO_FILL, N3RK_WALK_N };
static inline int N3RkWalkWhy(int fresh, int nofinGold, int kiRowSeen, int paintedQuads) {
    return !fresh ? N3RK_WALK_STALE : nofinGold ? N3RK_WALK_GOLD : !kiRowSeen ? N3RK_WALK_NO_ROW : paintedQuads <= 0 ? N3RK_WALK_NO_FILL : N3RK_WALK_PAINTED;
}
static inline const char* N3RkWhyName(int why) {
    return why == N3RK_WHY_OFF ? "RushKiBarColors 0" : why == N3RK_WHY_NOT_LIVE ? "rush not live (run over / between bosses / loading)"
         : why == N3RK_WHY_NO_PLAYER ? "no player (left / loading)" : why == N3RK_WHY_DEAD ? "player dead" : why == N3RK_WHY_NORMAL ? "normal speed" : "event";
}
#endif
