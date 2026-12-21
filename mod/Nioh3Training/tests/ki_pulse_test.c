// human 2026-12-15: Ki Pulse timing trainer (ki_pulse.h), offline.
//   py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/ki_pulse_test.c -o build/ki_pulse_test.exe && build/ki_pulse_test.exe
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../training/ki_pulse.h"
static int g_n, g_bad;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static double T;
// a window counting down from 31 at 60 units/s (0.06 / ms), 10 ms samples; press at timer `at` (-1 = none). Returns the last event.
static int Window(KptTrain* k, float at, float* kiIo) {
    int last = KPT_EV_NONE, ev;
    ev = KptStep(k, T, 0.f, *kiIo, 0.f); T += 10;  // closed before
    for (float t = 31.f; t > 0.05f; t -= 0.6f, T += 10) {
        ev = KptStep(k, T, t, *kiIo, 0.f); if (ev) last = ev;
        if (at >= 0.f && t <= at) { *kiIo += 40.f; ev = KptStep(k, T + 10, -1.f, *kiIo, 0.f); T += 10; if (ev) last = ev; break; }
    }
    ev = KptStep(k, T, 0.f, *kiIo, 0.f); if (ev) last = ev; T += 10;
    ev = KptStep(k, T, 0.f, *kiIo, 0.f); if (ev) last = ev; T += 10;
    return last;
}
int main(void) {
    KptTrain k; KptReset(&k); float ki = 500.f; T = 1000;
    CHECK(Window(&k, 3.f, &ki) == KPT_EV_PERFECT && k.perfects == 1 && k.pulses == 1 && k.windows == 1 && k.last.grade == KPT_G_PERFECT && k.streak == 1);
    CHECK(k.rate > 0.05f && k.rate < 0.07f);  // measured 0.06 units / ms
    CHECK(Window(&k, 15.f, &ki) == KPT_EV_EARLY && k.early == 1 && k.streak == 0 && k.bestStreak == 1);
    CHECK(k.last.earlyMs > 140.f && k.last.earlyMs < 180.f);  // (15 - 5) / 0.06 = ~167 ms
    CHECK(Window(&k, -1.f, &ki) == KPT_EV_EXPIRED && k.missed == 1 && k.last.grade == KPT_G_MISSED && k.windows == 3);
    CHECK(k.nh == 3 && k.hist[0].grade == KPT_G_MISSED && k.hist[2].grade == KPT_G_PERFECT);
    CHECK(Window(&k, 5.f, &ki) == KPT_EV_PERFECT && k.perfects == 2);  // within the 1-sample slop
    { char l[KPT_LINES][64]; KptLines(&k, l); CHECK(strstr(l[0], "perfect 2/3 (67%)") && strstr(l[2], "PERFECT") && strstr(l[4], "missed 1")); }
    // a Ki rise with the window closed (idle refill) is not a pulse
    { KptTrain q; KptReset(&q); float k2 = 100.f; KptStep(&q, 0, 0.f, k2, 0.f); CHECK(KptStep(&q, 10, -1.f, k2 + 50.f, 0.f) == KPT_EV_NONE && q.pulses == 0); }
    // Ki going down at the -1 sample (a new attack) is not a pulse
    { KptTrain q; KptReset(&q); KptStep(&q, 0, 10.f, 500.f, 0.f); CHECK(KptStep(&q, 10, -1.f, 400.f, 0.f) == KPT_EV_NONE && q.pulses == 0); }
    CHECK(KptPos(31.f) == 0.f && KptPos(0.f) == 1.f && KptPos(4.f) > 0.85f);
    printf(g_bad ? "ki_pulse_test: %d of %d checks FAILED\n" : "ki_pulse_test: all %d checks passed\n", g_bad ? g_bad : g_n, g_n);
    return g_bad != 0;
}
