// one_boss_test.cpp - Boss Rush's One boss: difficulty steps, a fight followed to a win or a loss, its record (bossrush/one_boss_calc.h). Offline.
#include <cstdio>
#include "../bossrush_ident.h"
#include "../one_boss_calc.h"
static int g_n = 0, g_bad = 0;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
using namespace brush;

int main() {
    // difficulty: the four named ones, round; anything else in the ini = Default
    CHECK(OneTierNext(kDiffDefault, 1) == kDiffVeteran && OneTierNext(kDiffNightmare, 1) == kDiffDefault && OneTierNext(kDiffDefault, -1) == kDiffNightmare);
    CHECK(OneTierClamp(kDiffCustom) == kDiffDefault && OneTierClamp(-3) == kDiffDefault && OneTierClamp(kDiffDemon) == kDiffDemon);

    // the key: a valid one, today's rules, apart from a run's and per place, difficulty and Journey
    const std::string k = OneRecKey("R15FF", kDiffNightmare, false, 2);
    CHECK(RecKeyOk(k.c_str()) && RecIsOne(k) && !RecOld(k));
    CHECK(!RecOld(OneRecKey("R15FF", kDiffDefault, true, 0)) && !RecIsOne(RecKey("story-1A2B3C4D", "demon", "R15FF")));
    CHECK(k != OneRecKey("R15FF", kDiffNightmare, true, 2) && k != OneRecKey("R15FF", kDiffDemon, false, 2) && k != OneRecKey("R15FF", kDiffNightmare, false, 3) && k != OneRecKey("R7B35", kDiffNightmare, false, 2));
    CHECK(OneRecName("Yamagata", kDiffDemon, true, "Heir's Journey") == "Yamagata, Demon, from the shrine, Heir's Journey" && OneRecName("Yamagata", kDiffDefault, false, "") == "Yamagata, Default");

    // a win in two phases: the time stops at the last phase's end, not when it is sure
    OneFight f;
    CHECK(OneBegin(f, "R15FF", "Yamagata", kDiffNightmare, false, 2, "Shogun's Journey", 4, 1000));
    CHECK(f.run.phase == kFighting && f.run.diff == "Nightmare" && f.run.Total() == 1);
    CHECK(OneStep(f, true, 4, 7, true, 20000) == kOneNone);
    CHECK(OneStep(f, true, 5, 7, false, 30000) == kOneNone && f.ended);
    CHECK(OneStep(f, true, 5, 8, true, 31000) == kOneNone && !f.ended);  // the next phase
    CHECK(OneStep(f, true, 6, 8, false, 61000) == kOneNone);
    CHECK(OneStep(f, true, 6, 8, false, 63000) == kOneNone);
    CHECK(OneStep(f, true, 6, 8, false, 64100) == kOneWon && f.run.outcome == kCleared);
    const RushResult x = OneResult(f, true, false);
    CHECK(x.runMs == 60000 && x.cleared && x.beaten == 1 && x.total == 1 && x.key == k);
    CHECK(OneStep(f, true, 6, 8, false, 70000) == kOneNone);  // told once
    RecTable t;
    CHECK(RecApply(t, x) == (kRecTime | kRecFirst) && t.r.size() == 1);

    // the way out of the arena right after the win: still a win
    OneBegin(f, "R15FF", "Yamagata", kDiffDefault, false, 0, "", 6, 1000);
    CHECK(OneStep(f, true, 7, 9, false, 5000) == kOneNone && OneStep(f, false, 7, 9, false, 5500) == kOneWon && f.run.Elapsed(f.endAt) == 4000);

    // a death: boss mode closes without a win
    OneBegin(f, "R15FF", "Yamagata", kDiffDefault, false, 0, "", 7, 1000);
    CHECK(OneStep(f, true, 7, 10, false, 9000) == kOneNone && OneStep(f, true, 7, 10, false, 12100) == kOneLost && f.run.outcome == kDiedEnd);
    CHECK(OneResult(f, false, true).runMs == 8000 && !OneResult(f, false, true).cleared && OneResult(f, false, true).assisted);

    // left while he still fights, also when the flag is still up
    OneBegin(f, "R15FF", "Yamagata", kDiffDefault, false, 0, "", 7, 1000);
    CHECK(OneStep(f, false, 7, 11, true, 3000) == kOneLost && !f.run.Active());
    printf("one_boss_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
