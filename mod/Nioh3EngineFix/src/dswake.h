// dswake.h - DS (#169686): when the retry-spin timer sleep may run, and for how long.
// Bug fixed: under DQ (200 us quantum) DsQpc asked for <= 120 us sleeps, but a high-resolution waitable timer wakes
// ~0.5 ms late on Windows (Main PC 12-03: avg sleep 615-649 us, ~98% of sleeps woke past the quantum), so DQ's 200 us
// re-check became ~650 us and the main thread started frames late. Now DsQpc learns its own wake overshoot (EWMA of
// actual - requested) and sleeps only when the time left is longer than that overshoot; the sleep is shortened by the
// overshoot so the wake lands on the old target. Otherwise it returns at once and the game's spin/DQ polls as stock.
// One probe sleep per second keeps the estimate fresh when sleeps are being skipped (the timer may get finer).
// Pure logic, no Win32: tests/dswake_test.cpp.
#pragma once
#include <cstdint>

namespace dswake {

constexpr int64_t kFloorUs = 30;          // never arm a timer for less than this (same floor DQ used before)
constexpr int64_t kMaxOvershootUs = 2000; // clamp: one descheduled wake must not disable DS for long
constexpr int64_t kProbeEveryUs = 1000000; // one probe sleep per second while skipping

struct State {
    int64_t overshootUs = 0;   // EWMA (1/8) of wake overshoot; 0 = unknown, behaves like the old code until learned
    int64_t lastSleepUs = -kProbeEveryUs; // time of the last sleep (any clock in us), so the first call may probe
};

// leftUs: time until the wake target (already minus the margin). nowUs: monotonic now. Returns the sleep to request
// in us, or 0 = do not sleep (return to the spin). isProbe is set when the sleep is only a calibration probe.
inline int64_t Plan(const State& s, int64_t leftUs, int64_t nowUs, bool* isProbe) {
    *isProbe = false;
    if (leftUs <= kFloorUs) return 0;
    const int64_t req = leftUs - s.overshootUs;
    if (req > kFloorUs) return req;
    // the timer is too coarse for this wait: skip, except one short probe per second to re-measure the overshoot
    if (nowUs - s.lastSleepUs >= kProbeEveryUs) { *isProbe = true; return kFloorUs; }
    return 0;
}

// After a sleep: requestedUs as planned, actualUs measured around SetWaitableTimer+Wait.
inline void Learn(State& s, int64_t requestedUs, int64_t actualUs, int64_t nowUs) {
    int64_t o = actualUs - requestedUs;
    if (o < 0) o = 0;
    if (o > kMaxOvershootUs) o = kMaxOvershootUs;
    s.overshootUs = s.overshootUs ? s.overshootUs + (o - s.overshootUs) / 8 : o;
    s.lastSleepUs = nowUs;
}

}  // namespace dswake
