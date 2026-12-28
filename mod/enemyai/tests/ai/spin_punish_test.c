// spin_punish_test.c - when an enemy has to start so that he hits you between the deflect and the blow of a Severing Spin (ai/spin_punish.h).
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#define RX_PURE_ONLY 1
#include "../../ai/spin_punish.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
// one spin as the game counts it (the counter starts at 0 again in the second act), 60 looks a second: the frame of the animation in which the hit of a poke with fh frames comes, his moves run at speed. 0 = he never started
static float Lands(int fh, int k, float speed, int fps) {
    int rest = 0; float fr = 0, start = -1, t = 0; const float dt = 1.0f / (float)fps; for (; t < 3; t += dt) { const int r = SpNow(rest, fr, fh, k); if (start < 0) { if (r < 0) return 0; if (r) start = t; }
        if (start >= 0 && t >= start + (float)fh / 60.0f / speed) return rest ? fr + 48 : fr; if (!rest) { fr += 72 * dt; if (fr >= 48) { rest = 1; fr = 0; } } else fr += 61 * dt; } return 0; }
int main(void) {
    CK(SpIs(5513, 0xAC06) && SpIs(5513, 0x0001AC06) && !SpIs(5513, 0x67D2) && !SpIs(5512, 0xAC06));
    CK(abs(SpEta(0, 0, 48) - 666) < 3 && abs(SpEta(0, 0, 98) - 1486) < 5 && abs(SpEta(1, 0, 98) - 819) < 3 && abs(SpEta(0, 48, 98) - SpEta(1, 0, 98)) < 2 && SpEta(1, 50, 98) == 0);
    int n = 0; for (int fh = 8; fh <= 70; ++fh) for (int k = 0; k < 2; ++k) for (int q = 0; q < 3; ++q) for (int f = 0; f < 2; ++f) { static const float sp[3] = {1.0f, 1.25f, 1.5f}; const float at = Lands(fh, k, sp[q], f ? 60 : 30); if (fh <= 60) CK(at > 0); if (!at) continue; ++n;
        if (sp[q] == 1.0f) CK(at >= 76 && at <= 90); else if (fh <= 26) CK(at >= 67 && at <= 90); }   // the usual poke (15-26 frames) lands in the gap also when his attacks run faster
    CK(n > 300);
    CK(SpHold(0, 0) && SpHold(0, 40) && !SpHold(1, 0) && !SpHold(1, 12)); CK(SpEta(0, 48, SP_OPEN) < 420);
    CK(SpNow(1, 32, 20, 0) == -1 && SpNow(0, 0, 20, 0) == 0 && SpNow(1, 12, 20, 0) == 1 && SpMax(3) == 2 && SpMax(4) == 3);   // too late, too early, now
    CK(!SpDodgeNow(0, 40) && !SpDodgeNow(1, 10) && SpDodgeNow(1, 32) && !SpDodgeNow(1, 46));
    CK(SpDuckNow(0, 8) && !SpDuckNow(0, 0) && !SpDuckNow(0, 27) && !SpDuckNow(1, 0));   // out of the contact hit at frame 28
    CK(!SpAfterNow(0, 40, 20) && !SpAfterNow(1, 45, 20) && SpAfterNow(1, 60, 20) && SpAfterNow(1, 200, 8));   // his hit comes after the last blow (frame 123)
    { int bad = 0; for (int fh = 8; fh <= 45; ++fh) { float fr = 0; while (!SpAfterNow(1, fr, fh)) fr += 1; const float at = fr + 48 + fh * 61.0f / 60; bad += at < 124 || at > 128; } CK(!bad); }
    CK(SpReach(377, 8, 396) && !SpReach(377, 8, 486) && !SpReach(297, 8, 356) && SpReach(0, 0, 240) && !SpReach(0, 0, 300));   // what fell short on 2026-12-25
    CK(SpFits(555, 8, 600) && !SpFits(555, 2, 600) && !SpFits(555, 8, 380) && !SpFits(300, 8, 400));
    // the leap: before the contact hit, or before the blow; the carry is over in time and never tears him along
    CK(SpLeapNow(0, 0) && SpLeapNow(0, 20) && !SpLeapNow(0, 26) && !SpLeapNow(1, 0) && !SpLeapBlow(0, 40) && !SpLeapBlow(1, 10) && SpLeapBlow(1, 30) && !SpLeapBlow(1, 48)); CK(!SpBack(1, 69) && SpBack(1, 72) && !SpBack(0, 47) && SpBack(1, 200));
    CK(SpLeapPct(50, 100, 0) == 50 && SpLeapPct(50, 100, 1) == 100 && SpMost(1) == 2 && SpMost(3) == 3 && SpMost(6) == 4);
    for (int fps = 30; fps <= 120; fps *= 2) for (int all = 150; all <= 420; all += 90) { float left = 360; int ms = 0; const int dt = 1000 / fps; while (ms < all) { const float s = SpCarry(left, ms, all, dt); CK(s >= 0 && s <= 28.0f * (float)dt / 16.7f + .01f); left -= s; ms += dt; } CK(all < 230 || left < 5); } CK(SpCarry(100, 400, 400, 16) == 0 && SpCarry(0, 0, 400, 16) == 0);
    CK(SP_OUT_CM > 490 + 50 && SP_IN_CM > 490);   // the furthest hit of the logs
    CK(SpChance(55, 20, 0) == 55 && SpChance(55, 20, 1) == 75 && SpChance(55, 20, 5) == 95 && SpChance(0, 20, 5) == 0);
    printf(fails ? "spin_punish_test: %d FAILED\n" : "spin_punish_test: OK\n", fails); return fails != 0;
}
