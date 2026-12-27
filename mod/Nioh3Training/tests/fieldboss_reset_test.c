// user 2026-12-23 field boss instant reset (player/fieldboss_plan.h), offline.
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#undef NDEBUG
#include <assert.h>
#include "../../training/player/player_hp.h"
#include "../../training/player/fieldboss_plan.h"
int main(void) {
    const uint64_t M = 4127;  // the user's HP in the 2026-12-22 / 12-23 logs
    uint64_t pre; int lethal;
    // ordinary hits land as they are (also deep into the low band): only the kill is turned into a reset
    assert(FbrPlan(M, M, 1800, &pre, &lethal) == 1800 && !pre && !lethal);
    assert(FbrPlan(1000, M, 900, &pre, &lethal) == 900 && !pre && !lethal);   // ends at 100 HP (2 %): still the game's own hit
    assert(FbrPlan(M, M, 0, &pre, &lethal) == 0 && !lethal);
    assert(FbrPlan(M, M, -50, &pre, &lethal) == -50 && !lethal);               // heal
    // lethal: HP to max first, the hit capped so 35 % is left (no death fall), flagged
    { const int d = FbrPlan(527, M, 4232, &pre, &lethal); assert(lethal && pre == M && d > 0 && M - (uint64_t)d >= (M * 35 + 99) / 100); }
    { const int d = FbrPlan(M, M, 9000, &pre, &lethal); assert(lethal && pre == 0 && M - (uint64_t)d >= (M * 35 + 99) / 100); }
    { const int d = FbrPlan(900, M, 900, &pre, &lethal); assert(lethal && pre == M && d > 0); }  // exactly the HP left = a kill
    assert(FbrPlan(527, 0, 4232, &pre, &lethal) == 4232 && !lethal);           // unreadable max: leave the game alone
    // armed only for a native boss fight, switch on, no session, offline, in game
    assert(FbrArmedCalc(1, 0, 1, 0, 0, 1));
    assert(!FbrArmedCalc(0, 0, 1, 0, 0, 1));   // switch off (default)
    assert(!FbrArmedCalc(1, 1, 1, 0, 0, 1));   // Training / Boss Match / arena / Boss Rush: their own round reset
    assert(!FbrArmedCalc(1, 0, 0, 0, 0, 1));   // no game boss fight
    assert(!FbrArmedCalc(1, 0, 1, 1, 0, 1));   // online / co-op
    assert(!FbrArmedCalc(1, 0, 1, -1, 0, 1));  // online unknown = treated as online
    assert(!FbrArmedCalc(1, 0, 1, 0, 1, 1));   // loading
    assert(!FbrArmedCalc(1, 0, 1, 0, 0, 0));   // no player
    // 2026-12-23 fix: the boss's entrance replay never takes a shared id, and the walked-from start point
    assert(FbrIntroOk(0x4E53));                 // Demon of Pride rising from his shadow (log 03:35:06.475)
    assert(!FbrIntroOk(0x2) && !FbrIntroOk(0x3FB) && !FbrIntroOk(0x0) && !FbrIntroOk(0xFFFF) && !FbrIntroOk(0xFFFFFFFFu));
    { const float boss[4] = {237442, 13460, 141818, 0}, trig[4] = {237343, 13460, 142117, 0}, back[4] = {237100, 13460, 143000, 0}, far[4] = {240000, 13460, 146000, 0};
      const float dt = FbrDist2(trig, boss);
      assert(dt > 300.0f * 300.0f && dt < 330.0f * 330.0f);
      assert(FbrBackOk(FbrDist2(back, boss), dt, FbrDist2(back, trig)));       // farther from him, a short walk: used
      assert(!FbrBackOk(FbrDist2(trig, boss), dt, 0.0f));                     // not farther: keep the trigger point
      assert(!FbrBackOk(FbrDist2(far, boss), dt, FbrDist2(far, trig))); }      // too far (another area): keep the trigger point
    // 2026-12-23 fix 2: the dormant boss wakes at the distance the game started the fight at (log 03:43:21: trigger point 378)
    assert(FbrWakeRadius(0, 378.0f) == 378.0f);
    assert(FbrWakeRadius(0, 0.0f) == 400.0f && FbrWakeRadius(0, 100.0f) == 250.0f && FbrWakeRadius(0, 5000.0f) == 1200.0f);
    assert(FbrWakeRadius(600, 378.0f) == 600.0f);  // ini value wins
    { const float boss[4] = {237442, 13460, 141818, 0}, start[4] = {237204, 13454, 143998, 0}, close[4] = {237442, 13460, 142100, 0};
      assert(!FbrWakeCalc(FbrDist2(start, boss), FbrWakeRadius(0, 378.0f)));  // back where you walked from (2193 away): he waits
      assert(FbrWakeCalc(FbrDist2(close, boss), FbrWakeRadius(0, 378.0f))); }  // 282 away: he wakes
    // 2026-12-23 fix 3 (log 03:56:59: start = trigger point 411 from him, radius 410 -> woke after 109 ms): the radius stays below the start
    { const float boss[4] = {237442, 13460, 141818, 0}, start[4] = {237322, 13460, 142211, 0};
      const float sd = sqrtf(FbrDist2(start, boss)), r = FbrWakeRadiusFrom(0, 410.0f, sd);
      assert(r < sd && !FbrWakeCalc(FbrDist2(start, boss), r));            // standing at the start: he keeps waiting
      assert(fabsf(r - sd * 0.75f) < 1.0f); }
    assert(FbrWakeRadiusFrom(0, 378.0f, 2193.0f) == 378.0f);                  // start far away (walked-from point): learned radius as before
    assert(FbrWakeRadiusFrom(0, 900.0f, 1000.0f) == 750.0f);                  // fog gate arena: start just inside the gate, 1000 away
    assert(FbrWakeRadiusFrom(0, 400.0f, 120.0f) == 90.0f);                    // a very close start still leaves a step to take
    assert(FbrWakeRadiusFrom(1500, 400.0f, 1000.0f) == 750.0f);               // even an ini radius never wakes him at the start
    assert(FbrWakeRadiusFrom(0, 400.0f, 0.0f) == 400.0f);                     // start unknown
    // user 2026-12-24 before the gate: the Boss tab gate point is used when farther than the fight start, within 8000 of him
    assert(FbrGateOk(1500.0f * 1500.0f, 400.0f * 400.0f));
    assert(!FbrGateOk(300.0f * 300.0f, 400.0f * 400.0f));                    // nearer than where the fight started: not a gate point
    assert(!FbrGateOk(9000.0f * 9000.0f, 400.0f * 400.0f));                  // another arena's stale point
    assert(FbrBackMsFor(1, 0) == 3000 && FbrBackMsFor(1, 1500) == 1500 && FbrBackMsFor(0, 0) == 0);
    // hidden while dormant only with an entrance to come back with
    assert(FbrHideWanted(1, 0x4E53) && !FbrHideWanted(1, 0) && !FbrHideWanted(0, 0x4E53));
    puts("fieldboss_reset_test: ok");
    return 0;
}
