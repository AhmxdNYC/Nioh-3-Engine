#pragma once
// fgpace.h - FgSpinTrim (#189943, [Perf] FgSpinTrim, default 0 since #190466): adaptive spin margin for F1 (fgWait, dllmain.cpp), the FSR
// frame-generation presenter's waitUntil(t). F1 sleeps on a high-resolution waitable timer until (t - margin) and QPC-spins the
// rest, so the pacing point is exact. The margin was fixed at L1_MarginUs (1000 us): every paced generated frame spun ~1 ms
// of one core (plus every wait shorter than margin + L1_MinSleepUs was spun whole). This keeps the margin just above the
// timer's measured lateness on this PC instead: margin = (largest lateness of the last kWin wakes) + guard, never below the
// floor and never above the configured margin. The target time and the final spin to it are unchanged, so as long as the
// timer wakes before t the generated frame is presented at the same QPC tick as before (same look, same pacing).
// Safety: a wake that comes within `guard` of the margin raises the margin at once (x2, capped at the configured margin);
// a wake past t (overshoot: the timer was later than the margin) resets it to the configured margin and restarts the window.
// Header-only, no Windows dependencies (tests/fgpace_test.cpp builds it alone).
#include <cstdint>

namespace fgpace {

struct Trim {
    static constexpr int kWin = 256;  // wakes per lowering window (~2 s at 120 generated fps)
    int64_t base = 0;    // configured margin (ticks): the ceiling and the reset value
    int64_t floor = 0;   // lowest margin (ticks)
    int64_t guard = 0;   // headroom above the observed lateness (ticks)
    int64_t margin = 0;  // current margin (ticks)
    int64_t winMax = 0;  // largest lateness in the current window
    int n = 0;           // wakes in the current window
    uint64_t overshoots = 0, raises = 0, lowers = 0;

    void Init(int64_t baseTicks, int64_t floorTicks, int64_t guardTicks) {
        base = baseTicks > 0 ? baseTicks : 0;
        floor = floorTicks < 0 ? 0 : (floorTicks > base ? base : floorTicks);
        guard = guardTicks < 0 ? 0 : guardTicks;
        margin = base;
        winMax = 0;
        n = 0;
    }
    // One timer wake. late = wake time - requested wake time (ticks, may be <= 0); overshoot = the wake came at or after t.
    void Note(int64_t late, bool overshoot) {
        if (overshoot) {
            ++overshoots;
            margin = base;
            winMax = 0;
            n = 0;
            return;
        }
        if (late > winMax) winMax = late;
        if (late + guard > margin) {  // close to the edge: widen now, don't wait for the window
            int64_t m = margin * 2;
            if (m < late + 2 * guard) m = late + 2 * guard;
            if (m > base) m = base;
            if (m != margin) {
                margin = m;
                ++raises;
            }
        }
        if (++n >= kWin) {
            int64_t m = winMax + guard;
            if (m < floor) m = floor;
            if (m > base) m = base;
            if (m < margin) ++lowers;
            else if (m > margin) ++raises;
            margin = m;
            winMax = 0;
            n = 0;
        }
    }
};

}  // namespace fgpace
