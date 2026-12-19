// hitchfeed_calc.h - #292: which game presents feed hitchlog::OnGamePresent (the HITCH lines, the report's freeze totals and
// the CLOCK 30s frame stats). Pure, per presenting thread; tests/hitchfeed_test.cpp runs it without the game.
//
// With FSR frame generation the game thread hands its real frames to the FG proxy (HkProxyPresent) and presents 0/s to the
// bottom swapchain; only the FSR presenter thread presents there. hitchlog was fed from the bottom hook alone, so the game
// thread's "previous present" went stale for whole stretches and every later bottom present logged the stretch as one freeze:
// report #292 had 103 "freezes" totalling 9480 s in an 11336 s session. Now both sources feed it:
//   * the proxy's outer present on a non-presenter thread (one real frame), and
//   * the bottom hook's outermost present, except when nested inside that proxy call (the proxy already counted it).
// Both can still fire for one frame without nesting (a thread that presents through the proxy AND straight to the bottom
// chain). Rule: a present whose source differs from the previous fed present OF THIS THREAD and comes less than half a frame
// after it is the same frame - not fed again. Same-source presents always feed, so a game without frame generation (bottom
// only) is fed exactly as before. The window is half the thread's last same-source interval (capped at 50 ms; 4 ms until one
// is known), so a skipped duplicate can never open a gap longer than half a frame.
#pragma once
#include <cstdint>

namespace hitchfeed {

enum Src : uint8_t { kNone = 0, kBottom = 1, kProxy = 2 };

struct State {         // one per presenting thread (thread_local in osd/latency.h)
    uint8_t src = kNone;   // source of the last fed present
    int64_t last = 0;      // its QPC
    int64_t interval = 0;  // last same-source interval (QPC ticks), 0 = not known yet
};

inline int64_t Window(const State& s, int64_t freq) {
    const int64_t cap = freq / 20;  // 50 ms
    if (s.interval <= 0) return freq / 250;  // 4 ms
    const int64_t h = s.interval / 2;
    return h < cap ? h : cap;
}

// true = feed hitchlog with this present. The caller has already excluded the FSR presenter thread and nested presents.
inline bool Take(State& s, Src src, int64_t now, int64_t freq) {
    if (s.src != kNone && s.src != src) {
        const int64_t dt = now - s.last;
        if (dt >= 0 && dt < Window(s, freq)) return false;  // the other source already counted this frame
    } else if (s.src == src && now > s.last) {
        s.interval = now - s.last;
    }
    if (s.src != src) s.interval = 0;  // a new source learns its own cadence
    s.src = src;
    s.last = now;
    return true;
}

}  // namespace hitchfeed
