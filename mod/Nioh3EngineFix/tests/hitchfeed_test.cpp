// hitchfeed_test.cpp - #292: hitchlog is fed from the FG proxy present AND the bottom present, never twice per frame
// (overlay/hitchfeed_calc.h). Replays present sequences and counts the gaps hitchlog would log (> 100 ms), like the report's
// "freezes this session" line. No game.
#include "../../overlay/hitchfeed_calc.h"
#include <cstdio>
#include <vector>

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

namespace {
constexpr int64_t kFreq = 10000000;  // QPC 10 MHz
constexpr int64_t Ms(double ms) { return (int64_t)(ms * kFreq / 1000.0); }

struct Ev {
    int64_t t;
    hitchfeed::Src src;
};
struct Out {
    long fed = 0, freezes = 0;
    double freezeSec = 0, maxGapMs = 0;
};
// what hitchlog sees: every fed present, gaps over 100 ms are freezes
Out Run(const std::vector<Ev>& evs) {
    hitchfeed::State s;
    Out o;
    int64_t prev = 0;
    for (const Ev& e : evs) {
        if (!hitchfeed::Take(s, e.src, e.t, kFreq)) continue;
        ++o.fed;
        if (prev) {
            const double g = (double)(e.t - prev) * 1000.0 / kFreq;
            if (g > o.maxGapMs) o.maxGapMs = g;
            if (g > 100.0) ++o.freezes, o.freezeSec += g / 1000.0;
        }
        prev = e.t;
    }
    return o;
}
}  // namespace

int main() {
    using namespace hitchfeed;
    {  // no frame generation: bottom presents only, 60 fps -> every one fed (unchanged behaviour), no freeze
        std::vector<Ev> v;
        for (int i = 0; i < 600; ++i) v.push_back({Ms(1000 + i * 16.667), kBottom});
        const Out o = Run(v);
        CHECK(o.fed == 600 && o.freezes == 0);
    }
    {  // no FG, a real 400 ms freeze is still one freeze
        std::vector<Ev> v;
        for (int i = 0; i < 100; ++i) v.push_back({Ms(1000 + i * 16.667), kBottom});
        for (int i = 0; i < 100; ++i) v.push_back({Ms(1000 + 99 * 16.667 + 400 + i * 16.667), kBottom});
        const Out o = Run(v);
        CHECK(o.fed == 200 && o.freezes == 1 && o.maxGapMs > 399 && o.maxGapMs < 401);
    }
    {  // report #292: FSR FG on for 11336 s, the game thread presents only through the proxy (30 fps); the bottom chain sees
       // a game-thread present only around loads. Old feed (bottom only) -> long fake freezes; new feed -> none.
        std::vector<Ev> v, bottomOnly;
        int64_t t = Ms(1000);
        for (int seg = 0; seg < 20; ++seg) {
            for (int i = 0; i < 30 * 500; ++i, t += Ms(33.33)) v.push_back({t, kProxy});  // 500 s of FG gameplay
            for (int i = 0; i < 60; ++i, t += Ms(33.33)) {  // 2 s loading screen: FG off, bottom presents
                v.push_back({t, kBottom});
                bottomOnly.push_back({t, kBottom});
            }
        }
        const Out now = Run(v), old = Run(bottomOnly);
        CHECK(old.freezes == 19 && old.freezeSec > 9000);  // what #292 saw: ~500 s "freezes" between loading screens
        CHECK(now.freezes == 0 && now.maxGapMs < 34 && now.fed == (long)v.size());
    }
    {  // both sources per frame without nesting (proxy, then the bottom 0.3 ms later): counted once per frame
        std::vector<Ev> v;
        for (int i = 0; i < 300; ++i) {
            v.push_back({Ms(1000 + i * 33.33), kProxy});
            v.push_back({Ms(1000 + i * 33.33 + 0.3), kBottom});
        }
        const Out o = Run(v);
        CHECK(o.fed == 300 && o.freezes == 0 && o.maxGapMs < 34);
    }
    {  // ... and bottom first, proxy 0.5 ms later: still once per frame
        std::vector<Ev> v;
        for (int i = 0; i < 300; ++i) {
            v.push_back({Ms(1000 + i * 16.667), kBottom});
            v.push_back({Ms(1000 + i * 16.667 + 0.5), kProxy});
        }
        const Out o = Run(v);
        CHECK(o.fed == 300 && o.maxGapMs < 17);
    }
    {  // FG switches off mid-session: proxy stops, bottom takes over 5 ms later; no fake gap, a real freeze after it counts
        std::vector<Ev> v;
        int64_t t = Ms(1000);
        for (int i = 0; i < 100; ++i, t += Ms(33.33)) v.push_back({t, kProxy});
        t += Ms(5) - Ms(33.33);
        for (int i = 0; i < 100; ++i, t += Ms(16.667)) v.push_back({t, kBottom});
        t += Ms(250);
        v.push_back({t, kBottom});
        const Out o = Run(v);
        CHECK(o.freezes == 1 && o.maxGapMs > 260 && o.maxGapMs < 270);
        CHECK(o.fed >= 199);  // at most the one bottom present inside the half-frame window is skipped
    }
    {  // a real freeze while FG runs (no proxy presents for 3 s) is still reported
        std::vector<Ev> v;
        int64_t t = Ms(1000);
        for (int i = 0; i < 100; ++i, t += Ms(33.33)) v.push_back({t, kProxy});
        t += Ms(3000);
        for (int i = 0; i < 100; ++i, t += Ms(33.33)) v.push_back({t, kProxy});
        const Out o = Run(v);
        CHECK(o.freezes == 1 && o.freezeSec > 3.0 && o.freezeSec < 3.1);
    }
    {  // the window: 4 ms until a cadence is known, half the interval after, never over 50 ms
        State s;
        CHECK(Window(s, kFreq) == Ms(4));
        s.interval = Ms(33.33);
        CHECK(Window(s, kFreq) == Ms(33.33) / 2);
        s.interval = Ms(1000);
        CHECK(Window(s, kFreq) == Ms(50));
    }
    printf("hitchfeed_test: ALL PASSED\n");
    return 0;
}
