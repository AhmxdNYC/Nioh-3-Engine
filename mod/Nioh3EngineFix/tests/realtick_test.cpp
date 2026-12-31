// realtick_test.cpp - [VRR] RealTick offline proof (perf/realtick_calc.h, private report #310). Not a game test.
// Replays frame times through the game's own rule (parity flipped every frame at the 120 cap, 13D9390 / 4E90C8) and RealTick.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>

#include "../../perf/realtick_calc.h"

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

struct Run {
    double real = 0;            // real 1/60 s units
    long frames = 0, stock = 0, passes = 0, gate = 0, differ = 0, doubles = 0;
    double worst = 0, worstStock = 0;      // largest |units handed out - real units| (projectiles)
    double launch = 0, launchStock = 0;    // mean seconds until a 60-unit launch delay (1.0 s at 60 fps) is over
};
static Run Play(bool half, double sec, double minF, double maxF, const std::function<double(long)>& next) {
    realtick::Track t;
    Run r;
    int parity = 0;
    double left = 60, leftStock = 60, at = 0, atStock = 0;
    long shots = 0, shotsStock = 0;
    for (double now = 0; now < sec; ++r.frames) {
        const double ft = next(r.frames);
        now += ft;
        const double dt = std::min(ft, 1.0 / minF);  // vrr.cpp TickFrame: the longest interval of the tier
        (void)maxF;
        int stock = 0;
        const realtick::Out o = realtick::Frame(t, half, parity, dt, &stock);
        if (half) parity ^= 1;
        r.real += dt * 60;
        r.stock += stock;
        r.passes += o.passes;
        r.gate += o.gate;
        r.doubles += o.passes == 2;
        r.differ += o.passes != stock || o.gate != stock;
        r.worst = std::max(r.worst, std::fabs(r.passes - r.real));
        r.worstStock = std::max(r.worstStock, std::fabs(r.stock - r.real));
        at += dt, atStock += dt;
        if ((left -= o.passes) <= 0) r.launch += at, at = 0, left = 60, ++shots;
        if ((leftStock -= stock) <= 0) r.launchStock += atStock, atStock = 0, leftStock = 60, ++shotsStock;
    }
    if (shots) r.launch /= shots;
    if (shotsStock) r.launchStock /= shotsStock;
    return r;
}

int main() {
    std::mt19937 rng(310);
    auto jit = [&](double a) { return std::uniform_real_distribution<double>(-a, a)(rng); };
    // 1. a PC that holds its cap: the game's own pattern, frame for frame
    struct { const char* n; bool half; double fps, jitter; } same[] = {
        {"120 cap, 120.0", true, 120, 0}, {"120 cap, 119.9", true, 119.9, 0}, {"120 cap, 119.5", true, 119.5, 0},
        {"120 cap, limiter jitter 1.5 ms", true, 120, 0.0015}, {"60 cap, 60.0", false, 60, 0}, {"60 cap, 59.94", false, 59.94, 0},
        {"60 cap, jitter 2 ms", false, 60, 0.002}};
    for (auto& s : same) {
        double prev = 0;
        const Run r = Play(s.half, 600, s.half ? 48 : 24, 120, [&](long) {  // jitter of the frame's end, not a drift
            const double j = s.jitter ? jit(s.jitter) : 0, ft = 1 / s.fps + j - prev;
            prev = j;
            return ft;
        });
        CHECK(r.differ == 0, "%s: %ld of %ld frames differ from the game", s.n, r.differ, r.frames);
        printf("same   %-32s %6ld frames, %ld differ\n", s.n, r.frames, r.differ);
    }
    // 2. below the cap: shots in real time
    struct { const char* n; bool half; double fps, jitter, minF; bool gateToo; } slow[] = {
        {"120 cap, 110", true, 110, 0, 48, true}, {"120 cap, 100", true, 100, 0, 48, true}, {"120 cap, 84 (#310)", true, 84, 0, 48, true},
        {"120 cap, 84 uneven 6 ms", true, 84, 0.006, 48, true}, {"120 cap, 70 uneven 4 ms", true, 70, 0.004, 48, true},
        {"120 cap, 61", true, 61, 0, 48, true}, {"120 cap, 50", true, 50, 0, 48, false}, {"60 cap, 45", false, 45, 0, 24, false},
        {"60 cap, 30", false, 30, 0, 24, false}, {"120 cap, MaxFps 144", true, 144, 0, 48, true}, {"FullRate120, 120", false, 120, 0, 48, true}};
    for (auto& s : slow) {
        const Run r = Play(s.half, 600, s.minF, 120, [&](long) { return 1 / s.fps + (s.jitter ? jit(s.jitter) : 0); });
        const double k = r.passes / r.real, g = r.gate / r.real, k0 = r.stock / r.real;
        CHECK(std::fabs(k - 1) < 0.01, "%s: shots run at %.3fx", s.n, k);
        CHECK(std::fabs(r.launch - 1) < 0.02, "%s: a 1.000 s launch delay lasts %.3f s", s.n, r.launch);
        if (s.gateToo) CHECK(std::fabs(g - 1) < 0.01, "%s: bursts run at %.3fx", s.n, g);
        else CHECK(g >= k0 - 1e-9 && g <= 1.001, "%s: bursts %.3fx, stock %.3fx", s.n, g, k0);
        printf("slow   %-32s shots %.3fx (game alone %.3fx), 1.0 s launch delay %.3f s (%.3f s), bursts / scripts %.3fx\n", s.n, k, k0,
               r.launch, r.launchStock, g);
    }
    // 3. a fast PC with hitches: a few ticks change, nothing else
    {
        const Run r = Play(true, 600, 48, 120, [&](long i) { return i % 600 == 599 ? 1 / 48.0 : 1 / 120.0; });
        CHECK(r.differ > 0 && r.differ <= 2 * (r.frames / 600 + 1), "hitches: %ld frames differ", r.differ);
        printf("hitch  120 fps + a 21 ms frame every 5 s: %ld of %ld frames differ, off by %.1f units at most (game alone %.1f)\n", r.differ, r.frames,
               r.worst, r.worstStock);
    }
    // 4. pause: the parity stands still, no ticks are saved up for later
    {
        realtick::Track t;
        int parity = 0, st = 0, n = 0;
        for (int i = 0; i < 120; ++i) realtick::Frame(t, true, parity, 1 / 120.0, &st), parity ^= 1;
        for (int i = 0; i < 5000; ++i) realtick::Frame(t, true, parity, 1 / 70.0, &st);
        for (int i = 0; i < 12; ++i) n += realtick::Frame(t, true, parity, 1 / 120.0, &st).passes - st, parity ^= 1;
        CHECK(n >= -1 && n <= 1, "after a pause %d extra ticks", n);
        printf("pause  5000 paused frames: %d extra ticks afterwards\n", n);
    }
    printf(g_fail ? "realtick_test: %d FAILED\n" : "realtick_test: all PASS\n", g_fail);
    return g_fail != 0;
}
