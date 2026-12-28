// The feints of his red attacks and the attacks begun for him (rush_press.h).
#include <stdio.h>
#include <stdlib.h>
#include "../rush_press.h"
static int checks, fails;
#define CHECK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static int Hit(int id) { return id == 0x4E62 ? 19 : id == 0x4E4E ? 49 : id == 0x4E5C ? 82 : id == 0x4E72 ? 66 : id == 0x4E74 ? 122 : id == 0x4E30 ? 0 : 55; }
int main(void) {
    for (int pct = 15; pct <= 35; pct += 20) { N3Press p; memset(&p, 0, sizeof p); p.rnd = 7; int red = 0, feint = 0, last = 0; double lo = 1e9, hi = 0, least = 1e9;
        for (int i = 0; i < 40000; ++i) { const double ms = 500 + rand() % 1200; ++red; int f = N3FeintPlan(&p, (uint64_t)i + 1, ms, pct), did = 0; CHECK(!(f && last)); CHECK(!f || ms >= 620);
            for (double t = 0; t < ms; t += 15) if (N3FeintNow(&p, ms - t, 15, 1)) { did = 1; CHECK(t >= N3PR_SIGN - 16 && ms - t >= N3PR_CLEAR); lo = t < lo ? t : lo; hi = t > hi ? t : hi; least = ms - t < least ? ms - t : least; N3FeintDone(&p); break; }
            feint += did; CHECK(did == f); last = did; }
        printf("feints at %d %%: %.1f %% of the red attacks (some have no room), after %.0f .. %.0f ms, %.0f ms before the hit frame at the least\n", pct, 100. * feint / red, lo, hi, least); CHECK(feint * 100. / red > pct * .7 && feint * 100. / red < pct * 1.1); }
    { N3Press p; memset(&p, 0, sizeof p); CHECK(!N3FeintPlan(&p, 1, 2000, 0)); for (int i = 0; i < 50 && !N3FeintPlan(&p, 2, 1500, 35); ++i); CHECK(p.plan == 1); CHECK(!N3FeintNow(&p, 900, 900, 0) && N3FeintNow(&p, 800, 15, 1)); CHECK(!N3FeintNow(&p, 200, 15, 1) && p.plan == -1); }
    {   // which attack
        N3Press p; memset(&p, 0, sizeof p); uint64_t t = 5000; CHECK(!N3PressPick(&p, 200, 0, 100, 0, t, Hit));
        N3PressWish(&p, 0x4E62, 150, t); N3PressWish(&p, 0x4E4E, 200, t); N3PressWish(&p, 0x4E5C, 300, t); N3PressWish(&p, 0x4E72, 250, t); N3PressRed(&p, 0x4E72); N3PressWish(&p, 0x4E74, 900, t); N3PressWish(&p, 0x4E30, 900, t); t += 4000; int n[5] = {0};
        for (int i = 0; i < 4000; ++i) { const int id = N3PressPick(&p, 220, 0x4E72, 185, 1, t, Hit); CHECK(id == 0x4E4E || id == 0x4E5C); ++n[id == 0x4E4E]; } CHECK(n[1] > n[0]);   // no red one, none that lands at once, the quick one rather
        for (int i = 0; i < 500; ++i) { const int id = N3PressPick(&p, 1500, 0, 185, 0, t, Hit); CHECK(id == 0x4E74); CHECK(N3PressPick(&p, 200, 0x4E4E, 100, 0, t, Hit) != 0x4E4E); }
        CHECK(!N3PressPick(&p, 200, 0, 100, 0, t + 200000, Hit)); for (int i = 0; i < 200; ++i) N3PressWish(&p, 0x5000 + i, 200, t + (uint64_t)i); CHECK(p.n == N3PR_N); }
    for (int press = 40; press <= 100; press += 60) { N3Press p; memset(&p, 0, sizeof p); double sum[3] = {0}; uint64_t t = 10000;   // how long he may stand
        for (int where = 1; where < 3; ++where) for (int i = 0; i < 4000; ++i) { t += 2000; double ms = 0; while (!N3PressNow(&p, press, where, 15, t += 15)) ms += 15; sum[where] += ms / 4000; CHECK(ms <= 400 + (100 - press) * 12); N3PressDid(&p, t); CHECK(!N3PressNow(&p, press, 2, 500, t + 10)); N3PressNow(&p, press, 0, 15, t); }
        CHECK(!N3PressNow(&p, 0, 2, 5000, t + 9000)); printf("press %d: %.0f ms in his recovery, %.0f ms standing or walking, on average\n", press, sum[1], sum[2]); }
    printf("rush_press_test: %d checks, %d failed\n", checks, fails); return fails ? 1 : 0;
}
