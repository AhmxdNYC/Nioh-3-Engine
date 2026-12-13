// FgSpinTrim (#189943, src/fgpace.h). Part 1: the margin controller rules (pure logic). Part 2 (Windows, `live` arg): the same
// wait shape as dllmain fgWait on a real high-resolution waitable timer, fixed 1000 us margin vs trimmed, at 120 paced frames/s:
// spun ms per wait (the CPU cut) and how late the pacing point is (must stay ~0 for same look).
#include "../src/fgpace.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static void Logic() {
    using fgpace::Trim;
    Trim t;
    t.Init(10000, 2000, 1500);  // ticks: base 1000 us, floor 200 us, guard 150 us at 10 MHz
    CHECK(t.margin == 10000);
    // steady small lateness (50 us): after one window the margin drops to lateness + guard, clamped at the floor
    for (int i = 0; i < Trim::kWin; ++i) t.Note(500, false);
    CHECK(t.margin == 2000 && t.lowers == 1);
    // lateness 300 us: 300 + 150 > 200 -> raise at once (x2 or late + 2 guard = 6000), never above base
    t.Note(3000, false);
    CHECK(t.margin == 6000 && t.raises == 1);
    // the window then settles at max lateness + guard = 4500
    for (int i = 1; i < Trim::kWin; ++i) t.Note(1000, false);
    CHECK(t.margin == 4500);
    // overshoot: back to base at once, window restarted
    t.Note(20000, true);
    CHECK(t.margin == 10000 && t.overshoots == 1 && t.n == 0);
    // a raise never exceeds base
    Trim u;
    u.Init(10000, 2000, 1500);
    for (int i = 0; i < Trim::kWin; ++i) u.Note(0, false);
    CHECK(u.margin == 2000);
    u.Note(9500, false);
    CHECK(u.margin == 10000);
    // floor above base is clamped to base (no trimming possible)
    Trim v;
    v.Init(1000, 5000, 100);
    for (int i = 0; i < Trim::kWin; ++i) v.Note(0, false);
    CHECK(v.margin == 1000);
    // negative lateness (early wake) never lowers below floor
    Trim w;
    w.Init(10000, 2000, 1500);
    for (int i = 0; i < Trim::kWin; ++i) w.Note(-5000, false);
    CHECK(w.margin == 2000);
}

#ifdef _WIN32
struct Res { double spunMsPerWait, lateMaxUs, lateAvgUs; long lateCount; unsigned long long overshoots; double marginUs; };
static Res Run(bool trim, int frames, int periodUs) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    const int64_t freq = f.QuadPart, margin0 = 1000 * freq / 1000000, minT = 500 * freq / 1000000;
    HANDLE tm = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    fgpace::Trim tr;
    tr.Init(margin0, 200 * freq / 1000000, 150 * freq / 1000000);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    int64_t spun = 0, lateSum = 0, lateMax = 0;
    long lateN = 0;
    for (int i = 0; i < frames; ++i) {
        // each pacing point is one period after the previous wait ended (no cumulative drift: a stall on a busy PC is one late
        // point, not every later one)
        QueryPerformanceCounter(&now);
        const int64_t target = now.QuadPart + (int64_t)periodUs * freq / 1000000;
        const int64_t margin = trim ? tr.margin : margin0, thresh = margin + minT;
        int64_t spinFrom = now.QuadPart;
        if (target - now.QuadPart > thresh) {
            const int64_t sleepTicks = target - now.QuadPart - margin;
            LARGE_INTEGER due;
            due.QuadPart = -(sleepTicks * 10000000 / freq);
            SetWaitableTimer(tm, &due, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(tm, 100);
            LARGE_INTEGER w;
            QueryPerformanceCounter(&w);
            spinFrom = w.QuadPart;
            if (trim) tr.Note(w.QuadPart - (now.QuadPart + sleepTicks), w.QuadPart >= target);
        }
        do QueryPerformanceCounter(&now);
        while (now.QuadPart < target);
        spun += now.QuadPart > spinFrom ? now.QuadPart - spinFrom : 0;
        const int64_t late = now.QuadPart - target;  // pacing point error (the stock loop also exits a few ticks past t)
        if (late > (int64_t)(50 * freq / 1000000)) { ++lateN; lateSum += late; }
        if (late > lateMax) lateMax = late;
    }
    CloseHandle(tm);
    return Res{(double)spun * 1e3 / (double)freq / frames, (double)lateMax * 1e6 / (double)freq,
               lateN ? (double)lateSum * 1e6 / (double)freq / lateN : 0.0, lateN, tr.overshoots, (double)tr.margin * 1e6 / (double)freq};
}
static void Live(int frames) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    for (int period : {8333, 4166}) {  // 120 and 240 paced points/s
        const Res a = Run(false, frames, period), b = Run(true, frames, period);
        std::printf("period %d us, %d waits: fixed margin spun %.3f ms/wait (%.3f core), late>50us %ld max %.0f us | "
                    "trim spun %.3f ms/wait (%.3f core), late>50us %ld max %.0f us, overshoots %llu, margin now %.0f us\n",
                    period, frames, a.spunMsPerWait, a.spunMsPerWait * 1e3 / period, a.lateCount, a.lateMaxUs, b.spunMsPerWait,
                    b.spunMsPerWait * 1e3 / period, b.lateCount, b.lateMaxUs, b.overshoots, b.marginUs);
        // report only: on a busy PC the timer itself wakes late (both arms), so this is evidence, not a pass mark
    }
}
#endif

int main(int argc, char** argv) {
    Logic();
#ifdef _WIN32
    if (argc > 1 && !std::strcmp(argv[1], "live")) Live(argc > 2 ? std::atoi(argv[2]) : 2400);
#else
    (void)argc; (void)argv;
#endif
    std::printf(fails ? "fgpace_test: %d FAILED\n" : "fgpace_test: ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
