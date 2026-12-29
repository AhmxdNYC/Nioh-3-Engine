// choices_test.c - the choices of the Enemy AI page and the stand-down (ai/choices.h).
#include <stdio.h>
#include "../../ai/choices.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    const AiNums n = {3, 4, 100}, l = AiStrength(n, AI_LIGHT), m = AiStrength(n, AI_NORMAL), h = AiStrength(n, AI_HARD);
    CK(m.cap == 3 && m.bigCap == 4 && m.all == 100 && l.cap == 2 && l.bigCap == 3 && l.all == 75 && h.cap == 4 && h.bigCap == 5 && h.all == 125);
    const AiNums lo = {1, 1, 25}, hi = {8, 8, 500}, a = AiStrength(lo, AI_LIGHT), b = AiStrength(hi, AI_HARD);
    CK(a.cap == 1 && a.bigCap == 1 && a.all == 25 && b.cap == 8 && b.bigCap == 8 && b.all == 500);
    CK(AiTierOf(1, 0, 0) && !AiTierOf(1, 1, 0) && AiTierOf(1, 1, 1) && !AiTierOf(0, 0, 0) && !AiTierOf(0, 1, 1));
    CK(AiMayRun(1, 1, 1, 0, 0) && !AiMayRun(0, 1, 1, 0, 0) && !AiMayRun(1, 0, 1, 0, 0) && !AiMayRun(1, 1, 0, 0, 0) && !AiMayRun(1, 1, 1, 1, 0) && !AiMayRun(1, 1, 1, 0, 1));
    const AiNums r = AiRunNums(n, 3, 4, 117), x = AiRunNums(n, 5, 4, 100), y = AiRunNums(n, 99, 0, 9000);
    CK(r.cap == 3 && r.bigCap == 4 && r.all == 117 && x.cap == 5 && x.bigCap == 5 && y.cap == 8 && y.bigCap == 8 && y.all == 500);
    CK(AiWant(0, 1, 1) && !AiWant(1, 1, 0) && AiWant(1, 0, 0) && !AiWant(0, 0, 1));   // the run decides while it is on
    CK(!AiBossCounts(1, 2, "FieldBoss") && !AiBossCounts(2, 1, "FieldBoss") && AiBossCounts(1, 2, "") && AiBossCounts(1, 1, "BossRush") && AiBossCounts(2, 2, "BossRush") && !AiBossCounts(3, 2, "BossRush") && !AiBossCounts(1, 3, "BossRush") && !AiBossCounts(2, 4, "BossRush") && !AiBossCounts(1, 5, "BossRush"));
    CK(AiOverSliders(1, 1, 1, 0) && AiOverSliders(1, 0, 1, 1) && !AiOverSliders(1, 0, 0, 1) && !AiOverSliders(0, 0, 1, 1) && !AiOverSliders(1, 0, 1, 0));
    // a boss of the game in a slot of the Training tool is no session; a real one, a summoned boss, a boss match, a trip, an old answer are
    CK(AiNativeSaid(1, 0, 1, 2, 0) && !AiNativeSaid(1, 0, 1, 3, 0) && !AiNativeSaid(1, 0, 1, 1, 0) && !AiNativeSaid(1, 1, 1, 2, 0) && !AiNativeSaid(1, 0, 1, 2, 1) && !AiNativeSaid(3, 0, 1, 2, 0) && !AiNativeSaid(1, 0, 0, 2, 0) && !AiNativeSaid(0, 0, 1, 2, 0) && !AiNativeSaid(1, 0, 1, 0, 0));
    printf(fails ? "choices_test: %d FAILED\n" : "choices_test: OK\n", fails); return fails != 0;
}
