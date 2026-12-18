// FgSpinTrim (#189943, src/fgpace.h). Part 1: the margin controller rules (pure logic). Part 2 (Windows, `live` arg): the same
// wait shape as dllmain fgWait on a real high-resolution waitable timer, fixed 1000 us margin vs trimmed, at 120 paced frames/s:
// spun ms per wait (the CPU cut) and how late the pacing point is (must stay ~0 for same look).
#include "../../perf/fgpace.h"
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

// #190466: replay of the Main PC FG-on run captures/owstream-189318/20261213-022921-sfFA (EF e4ec59a1). Its three "stats F1:" lines
// read overshoots 8 -> 124 -> 197 and margin 972 -> 1000 -> 1000 us. Those counters were totals since boot (8, 116, 73 per 30 s over
// 1604, 2273, 1373 waits). The replay shows it is not a runaway: the margin never goes above the ceiling (= the fixed margin, so the
// wait is the stock one), and it is pinned there because an overshoot every ~20 wakes restarts the 256-wake window before it can
// lower. Overshoot = the timer woke more than 1000 us late; the fixed margin has the same late wakes (they are just not counted).
static void ReplaySfFA() {
    using fgpace::Trim;
    Trim t;
    t.Init(10000, 2000, 1500);  // 10 MHz ticks: ceiling 1000 us, floor 200 us, guard 150 us (the sfFA log line)
    struct Win { int waits, overs; uint64_t cumOvers; int64_t marginEnd; };
    const Win wins[3] = {{1604, 8, 8, 9720}, {2273, 116, 124, 10000}, {1373, 73, 197, 10000}};
    uint64_t prevO = 0, prevL = 0;
    int64_t maxMargin = 0;
    for (int w = 0; w < 3; ++w) {
        const Win& W = wins[w];
        // window 1: the 8 overshoots come first (one per 100 wakes), then clean wakes at most 822 us late (lowers once to 972 us)
        // windows 2-3: overshoots spread evenly through the window
        const int spacing = w == 0 ? 100 : W.waits / W.overs;
        int overs = 0, cleanRun = 0, maxCleanRun = 0;
        for (int i = 0; i < W.waits; ++i) {
            const bool over = overs < W.overs && (i + 1) % spacing == 0;
            if (over) { ++overs; cleanRun = 0; t.Note(10000 + 500, true); }
            else { ++cleanRun; if (cleanRun > maxCleanRun) maxCleanRun = cleanRun; t.Note(w == 0 ? 8220 : 4000 + (i * 37) % 4000, false); }
            if (t.margin > maxMargin) maxMargin = t.margin;
        }
        CHECK(overs == W.overs);
        CHECK(t.overshoots == W.cumOvers);            // the log's totals
        CHECK(t.overshoots - prevO == (uint64_t)W.overs);  // per 30 s (what the fixed log line prints now)
        CHECK(t.margin == W.marginEnd);
        if (w > 0) {
            CHECK(maxCleanRun < Trim::kWin);  // no full window without an overshoot -> no lowering possible
            CHECK(t.lowers == prevL);
        }
        prevO = t.overshoots;
        prevL = t.lowers;
    }
    CHECK(t.lowers == 1);           // the sfFA log: lowers 1 in all three lines
    CHECK(maxMargin <= t.base);     // never above the ceiling: no runaway; at the ceiling the wait equals FgSpinTrim = 0
    std::printf("replay sfFA: overshoots %llu total (8, 116, 73 per 30 s), margin pinned at ceiling, lowers %llu\n",
                (unsigned long long)t.overshoots, (unsigned long long)t.lowers);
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
    ReplaySfFA();
#ifdef _WIN32
    if (argc > 1 && !std::strcmp(argv[1], "live")) Live(argc > 2 ? std::atoi(argv[2]) : 2400);
#else
    (void)argc; (void)argv;
#endif
    std::printf(fails ? "fgpace_test: %d FAILED\n" : "fgpace_test: ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
