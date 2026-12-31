// groupthink120_calc.h - the per-tick value of GroupTimer120 (see groupthink120.h). Pure, no game access:
// tests/groupthink120_test.cpp checks it against the stock values and real-time rates.
#pragma once
#include <cstdint>

namespace groupthink120 {

// Stock Groupthink::GetNumberToBeAddedToTimerByFPS (23D8178): 2 in 30 fps mode, else 1, whatever the real fps is.
inline int StockAdd(bool is30) { return is30 ? 2 : 1; }

// Real-time value: every game tick adds 60 * frames / fps to an accumulator (frames = 2 in 120 mode, where the group
// script runs in the half-rate AI step, so a tick of one parity follows 2 frames after the last one of that parity; else 1).
// The whole part is returned and the rest carries. 120 mode keeps one accumulator per frame parity so the two halves of the
// characters do not take each other's carry. With fps = the fps setting (VRR off: G+614 = 30/60/120) this is exactly the
// stock 2/1/1. Several calls in one tick (one per character / script) all get that tick's value.
struct Acc {
    double acc[2] = {0, 0};
    uint32_t tick[2] = {0, 0};
    int value[2] = {0, 0};
    bool seen[2] = {false, false};
    int mode = -1;  // 0 = 30, 1 = 60, 2 = 120 (reset on change)
};

constexpr int kMaxAdd = 30;  // half a second of 60 Hz frames per tick (a long hitch counts at most this)

inline int Add(Acc& a, int fps, bool is30, bool is120, uint8_t parity, uint32_t tick) {
    if (fps <= 0) return StockAdd(is30);
    const int mode = is120 ? 2 : is30 ? 0 : 1;
    if (mode != a.mode) a = Acc{}, a.mode = mode;
    const int p = is120 ? (parity & 1) : 0;
    if (a.seen[p] && a.tick[p] == tick) return a.value[p];
    a.acc[p] += 60.0 * (is120 ? 2 : 1) / fps;
    int n = (int)a.acc[p];  // acc >= 0: floor
    a.acc[p] -= n;
    if (n > kMaxAdd) n = kMaxAdd;
    a.seen[p] = true;
    a.tick[p] = tick;
    a.value[p] = n;
    return n;
}

}  // namespace groupthink120
