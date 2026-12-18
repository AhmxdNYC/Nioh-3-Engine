// #169686 DS adaptive sleep: model test of dswake.h with the Main PC numbers (12-03 4:39 pm log: DQ 200 us, DQ margin 80,
// sleeps woke ~500 us late) plus a real-timer check on this machine (high-resolution waitable timer, measured overshoot).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../../perf/dswake.h"
#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// simulate the DQ retry loop: quantum 200 us, margin 80 -> left = 120 - elapsed; timer wakes req + overshoot
static void SimDq(int64_t timerOvershootUs, int frames, int* sleeps, int* late, int* probes) {
    dswake::State s; int64_t t = 0; *sleeps = *late = *probes = 0;
    for (int f = 0; f < frames; ++f) {
        for (int r = 0; r < 12; ++r) {           // ~12 quantum retries per waiting frame (2.4 ms wait at 200 us)
            const int64_t start = t;
            bool probe = false;
            const int64_t req = dswake::Plan(s, 120, t, &probe);
            if (req > 0) {
                const int64_t actual = req + timerOvershootUs;
                t += actual; dswake::Learn(s, req, actual, t); ++*sleeps; if (probe) ++*probes;
                if (t - start > 200) ++*late;
            } else t += 200;                    // the game's own spin to the end of the quantum
        }
        t += 7800;                               // the frame's work
    }
}

int main() {
    // floor: nothing to sleep
    { dswake::State s; bool p; CHECK(dswake::Plan(s, 30, 0, &p) == 0); CHECK(dswake::Plan(s, 10, 0, &p) == 0); }
    // unknown overshoot = the old behaviour: sleep the whole left time
    { dswake::State s; bool p; CHECK(dswake::Plan(s, 850, 0, &p) == 850 && !p); }
    // learned 500 us overshoot: a 1 ms-quantum wait (left 850) sleeps 350 and wakes on the old target
    { dswake::State s; dswake::Learn(s, 120, 620, 0); CHECK(s.overshootUs == 500);
      bool p; CHECK(dswake::Plan(s, 850, 10, &p) == 350 && !p);
      // DQ wait (left 120) is shorter than the overshoot: skip; probe only once per second
      CHECK(dswake::Plan(s, 120, 10, &p) == 0);
      CHECK(dswake::Plan(s, 120, 1000000, &p) == dswake::kFloorUs && p); }
    // EWMA converges both ways and clamps
    { dswake::State s; dswake::Learn(s, 100, 600, 0); for (int i = 0; i < 60; ++i) dswake::Learn(s, 100, 150, i);
      CHECK(s.overshootUs < 60); dswake::Learn(s, 100, 100000, 0); CHECK(s.overshootUs <= dswake::kMaxOvershootUs); }
    // Main PC numbers: 500 us overshoot, 98 fps for 30 s. Old code: every sleep late. New: only the probes (<= 1/s).
    { int sl, la, pr; SimDq(500, 98 * 30, &sl, &la, &pr);
      printf("sim DQ 200us, timer +500us, 30 s: sleeps %d, late %d, probes %d\n", sl, la, pr);
      CHECK(la <= 35); CHECK(pr <= 32); }
    // a fine timer (+20 us) keeps sleeping inside the DQ quantum, never late
    { int sl, la, pr; SimDq(20, 98 * 30, &sl, &la, &pr);
      printf("sim DQ 200us, timer +20us, 30 s: sleeps %d, late %d\n", sl, la);
      CHECK(sl > 98 * 30 * 10); CHECK(la == 0); }
    // real timer on this machine: measure the overshoot of a 120 us high-resolution sleep, then check Plan skips DQ waits
    {
        HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f);
        dswake::State s; int64_t worst = 0;
        for (int i = 0; i < 50 && h; ++i) {
            LARGE_INTEGER due; due.QuadPart = -1200;  // 120 us
            QueryPerformanceCounter(&a); SetWaitableTimer(h, &due, 0, nullptr, nullptr, FALSE); WaitForSingleObject(h, 2);
            QueryPerformanceCounter(&b);
            const int64_t us = (b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart;
            if (us > worst) worst = us;
            dswake::Learn(s, 120, us, us);
        }
        bool p; const int64_t r = dswake::Plan(s, 120, 1, &p);
        printf("real timer: 120 us sleep -> EWMA overshoot %lld us (worst %lld us); DQ wait plan %lld us\n",
               (long long)s.overshootUs, (long long)worst, (long long)r);
        // whatever the machine's timer: the planned sleep plus the learned overshoot stays within the 120 us left
        CHECK(r == 0 || r + s.overshootUs <= 120);
        if (h) CloseHandle(h);
    }
    printf(g_fail ? "dswake_test: %d FAIL\n" : "dswake_test: PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
