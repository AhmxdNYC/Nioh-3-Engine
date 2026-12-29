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
    int rest = 0; float fr = 0, start = -1, t = 0; const float dt = 1.0f / (float)fps; for (; t < 3; t += dt) { const int r = SpStabNow(rest, fr, fh, k); if (start < 0) { if (r < 0) return 0; if (r) start = t; }
        if (start >= 0 && t >= start + (float)fh / 60.0f / speed) return rest ? fr + 48 : fr; if (!rest) { fr += 72 * dt; if (fr >= 48) { rest = 1; fr = 0; } } else fr += 61 * dt; } return 0; }
int main(void) {
    CK(SpIs(5513, 0xAC06) && SpIs(5513, 0x0001AC06) && !SpIs(5513, 0x67D2) && !SpIs(5512, 0xAC06));
    CK(abs(SpEta(0, 0, 48) - 666) < 3 && abs(SpEta(0, 0, 98) - 1486) < 5 && abs(SpEta(1, 0, 98) - 819) < 3 && abs(SpEta(0, 48, 98) - SpEta(1, 0, 98)) < 2 && SpEta(1, 50, 98) == 0);
    int n = 0; for (int fh = 8; fh <= 45; ++fh) for (int k = 0; k < 4; ++k) for (int q = 0; q < 2; ++q) for (int f = 0; f < 2; ++f) { static const float sp[2] = {1.0f, 1.15f}; const float at = Lands(fh, k, sp[q], f ? 60 : 120); if (!at) continue; ++n;
        const int m = k > 2 ? 2 : k; if (!q) CK(at >= 81 + 4 * m && at <= 85 + 4 * m && at < 98); else if (fh <= 30) CK(at >= 76 && at < 98); }   // every stab lands after the armour and before the blow (81 to 97), one after the other; his attacks a little faster: hardly too early
    CK(n > 500);
    // the big one: it lands at 82 as well, and who stands within the harmless swing (frame 28 to 38) begins it afterwards
    CK(SpBigRoom(0, 0, 700) >= 70 && SpBigRoom(0, 0, 300) >= SP_BIG && SpBigRoom(0, 0, 300) <= 41 && SpBigRoom(1, 0, 700) == SpBigRoom(1, 0, 300) && SpBigRoom(1, 10, 300) < SP_BIG);
    for (int fh = SP_BIG; fh <= SpBigRoom(0, 0, 700); ++fh) { const float at = Lands(fh, 0, 1.0f, 60); CK(at >= 81 && at <= 85); }
    CK(SpAt(0, 80) == 100 && SpAt(50, 80) == 130 && SpAt(50, 130) == SP_AT_CM && SpAt(-1, 170) == 100);
    // he cuts it short: a seal or a crouch whenever, anything else before he could be free; the end of the spin is none
    CK(SpCutShort(0x28B4, 150) && SpCutShort(0x28FD, 30) && SpCutShort(0x6D5, 141) && SpCutShort(0x7D4, 60) && !SpCutShort(0x7D4, 141) && !SpCutShort(0, 150));
    CK(!SpSpare(0, 100) && SpSpare(1, 100) && !SpSpare(1, 80) && !SpSpare(3, 130));
    CK(SpStabRoom(0, 0) > 80 && SpStabRoom(1, 5) >= 40 && SpStabRoom(1, 30) >= 15 && SpStabRoom(1, 30) <= 17 && SpStabRoom(1, 60) <= 0);
    CK(SpStabs(1, 0) == 2 && SpStabs(6, 0) == 3 && SpStabs(1, 1) == 1 && SpStabs(2, 1) == 2 && SpStabs(4, 1) == 3 && SpStabs(9, 3) == 4 && SpShots(1) == 0 && SpShots(2) == 0 && SpShots(3) == 1 && SpShots(4) == 2 && SpShots(9) == 3 && SpCarries(550, 15, 190) && !SpCarries(900, 20, 190) && SpCarries(280, 3, 190) && !SpCarries(550, 13, 130));
    // after the last blow: nobody is nearer than the blade reaches (4.9 m) while it is out, and he hits you before you are free again (frame 140) or soon after
    for (int d = 200; d <= 560; d += 60) for (int fh = 12; fh <= 30; fh += 6) { float fr = 40; while (!SpLateNow(1, 1, fr, fh, d)) fr += 1; const float hit = fr + 48 + (float)fh * 61.0f / 60; CK(hit >= 123 && hit <= 123 + 3 + (float)(d - 190) / 26 * 61 / 60 + 1); } CK(SpLateNow(0, 1, 200, 30, 500));
    CK(SpHold(0, 0) && SpHold(0, 40) && SpHold(1, 0) && SpHold(1, 12) && !SpHold(1, 20)); CK(SpEta(1, 20, SP_OPEN) <= 260);
    CK(SpStabNow(1, 32, 20, 0) == -1 && SpStabNow(0, 0, 20, 0) == 0 && SpStabNow(1, 8, 20, 0) == 0 && SpStabNow(1, 15, 20, 0) == 1 && SpMax(3) == 2 && SpMax(4) == 3);   // too late, too early, now
    CK(!SpDodgeNow(0, 40) && !SpDodgeNow(1, 10) && SpDodgeNow(1, 32) && !SpDodgeNow(1, 46));
    CK(SpDuckNow(0, 8) && !SpDuckNow(0, 0) && !SpDuckNow(0, 27) && !SpDuckNow(1, 0));   // out of the contact hit at frame 28
    // the leap: before the contact hit, or before the blow; the carry is over in time and never tears him along
    CK(SpLeapNow(0, 0) && SpLeapNow(0, 20) && !SpLeapNow(0, 26) && !SpLeapNow(1, 0) && !SpLeapBlow(0, 40) && !SpLeapBlow(1, 10) && SpLeapBlow(1, 30) && !SpLeapBlow(1, 48)); CK(!SpBack(1, 69) && SpBack(1, 72) && !SpBack(0, 47) && SpBack(1, 200));
    CK(SpLeapPct(50, 100, 0) == 50 && SpLeapPct(50, 100, 1) == 100 && SpMost(1) == 2 && SpMost(3) == 3 && SpMost(6) == 4);
    for (int fps = 30; fps <= 120; fps *= 2) for (int all = 150; all <= 420; all += 90) { float left = 360; int ms = 0; const int dt = 1000 / fps; while (ms < all) { const float s = SpCarry(left, ms, all, dt); CK(s >= 0 && s <= 28.0f * (float)dt / 16.7f + .01f); left -= s; ms += dt; } CK(all < 230 || left < 5); } CK(SpCarry(100, 400, 400, 16) == 0 && SpCarry(0, 0, 400, 16) == 0);
    CK(SP_OUT_CM > 490 + 50 && SP_IN_CM > 490);   // the furthest hit of the logs
    CK(SpChance(55, 20, 0) == 55 && SpChance(55, 20, 1) == 75 && SpChance(55, 20, 5) == 95 && SpChance(0, 20, 5) == 0);
    printf(fails ? "spin_punish_test: %d FAILED\n" : "spin_punish_test: OK\n", fails); return fails != 0;
}
