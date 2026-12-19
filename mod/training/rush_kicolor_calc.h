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

enum { N3RK_STOCK = 0, N3RK_FAST = 1, N3RK_SLOW = 2, N3RK_OD = 3, N3RK_TEMPO = 4, N3RK_LAST = N3RK_TEMPO };
enum { N3RK_WHY_EVENT = 0, N3RK_WHY_OFF, N3RK_WHY_NOT_LIVE, N3RK_WHY_NO_PLAYER, N3RK_WHY_DEAD, N3RK_WHY_NORMAL };
#define N3RK_STALE_MS 1500u     // the game thread refreshes the decision at 20 Hz; older than this = stock (was 500: a hitch flashed stock)

typedef struct N3RkRgb { uint8_t r, g, b; } N3RkRgb;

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
// The render side: the decision (vis, made at time 'at', ms) if it is fresh, else stock. nofinGold = the Ki-break gold is on or fading.
static inline int N3RkPaint(int vis, uint32_t at, uint32_t now, int nofinGold) {
    if (nofinGold || vis <= N3RK_STOCK || vis > N3RK_LAST || !at) return N3RK_STOCK;
    return (uint32_t)(now - at) <= N3RK_STALE_MS ? vis : N3RK_STOCK;
}
// The tint colour (multiplied by the quad's own brightness by KiTintPaint). Steady: the same colour at every time ms (test11: no pulse).
static inline N3RkRgb N3RkColor(int vis, uint32_t ms) {
    N3RkRgb c = {255, 255, 255};
    (void)ms;
    if (vis == N3RK_FAST) { c.r = 255; c.g = 90; c.b = 0; }          // orange (test11)
    else if (vis == N3RK_SLOW) { c.r = 60; c.g = 170; c.b = 255; }   // cool blue
    else if (vis == N3RK_OD) { c.r = 230; c.g = 20; c.b = 40; }      // crimson
    else if (vis == N3RK_TEMPO) { c.r = 190; c.g = 90; c.b = 255; }  // violet
    return c;
}
static inline const char* N3RkName(int vis) {
    return vis == N3RK_FAST ? "orange (faster)" : vis == N3RK_SLOW ? "blue (slower)" : vis == N3RK_OD ? "crimson (overdrive)" : vis == N3RK_TEMPO ? "violet (tempo shift)" : "stock";
}
static inline const char* N3RkWhyName(int why) {
    return why == N3RK_WHY_OFF ? "RushKiBarColors 0" : why == N3RK_WHY_NOT_LIVE ? "rush not live (run over / between bosses / loading)"
         : why == N3RK_WHY_NO_PLAYER ? "no player (left / loading)" : why == N3RK_WHY_DEAD ? "player dead" : why == N3RK_WHY_NORMAL ? "normal speed" : "event";
}
#endif
