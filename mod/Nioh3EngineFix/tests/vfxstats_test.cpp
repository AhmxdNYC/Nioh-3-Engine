// vfxstats_test.cpp - offline unit test for VFX telemetry window correlation and math.
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../../overlay/vfxstats.h"

int main() {
    using namespace vfxstats;

    // 1. Empty / null input stays invalid
    {
        WindowSummary w = SummarizeWindow(nullptr, 0, 10.0);
        assert(!w.valid && w.samples == 0);
    }

    // 2. Raiju-style burst scenario: 8 normal samples (~10 ms, light VFX) + 2 slow samples (~18 ms, heavy lightning VFX)
    {
        IntervalPoint pts[10] = {};
        for (int i = 0; i < 8; ++i) {
            pts[i].avgMs = 10.0;
            pts[i].live = 120;
            pts[i].disp = 20;
            pts[i].nodisp = 40;
            pts[i].gpuGrp = 10;
            pts[i].gpuPart = 1500;
            pts[i].emitPerFrame = 12.0;
        }
        pts[8] = {18.0, 260, 140, 50, 70, 18000, 220.0};
        pts[9] = {20.0, 280, 160, 50, 80, 20000, 260.0};

        WindowSummary w = SummarizeWindow(pts, 10, 11.8);  // slow threshold = 14.75 ms
        assert(w.valid && w.samples == 10);
        assert(w.dispMax == 160 && w.gpuGrpMax == 80 && w.gpuPartMax == 20000);
        assert(w.slowSamples == 2 && w.normSamples == 8);
        assert(w.slowGpuPart == 19000 && w.normGpuPart == 1500);
        assert(w.slowDisp == 150 && w.normDisp == 20);
        assert(std::fabs(w.slowEmitPerFrame - 240.0) < 0.01);
        assert(std::fabs(w.normEmitPerFrame - 12.0) < 0.01);
        assert(std::fabs(w.emitMaxPerFrame - 260.0) < 0.01);
    }

    // 3. Steady non-VFX scene (no slow samples)
    {
        IntervalPoint pts[4] = {
            {12.0, 80, 10, 20, 4, 400, 3.0},
            {12.5, 80, 12, 20, 5, 500, 4.0},
            {11.8, 80, 10, 20, 4, 400, 3.0},
            {12.2, 80, 12, 20, 5, 500, 4.0},
        };
        WindowSummary w = SummarizeWindow(pts, 4, 12.1);
        assert(w.valid && w.slowSamples == 0 && w.normSamples == 4);
        assert(w.slowGpuPart == 0 && w.normGpuPart == 450);
    }

    std::printf("vfxstats_test: ALL PASS\n");
    return 0;
}
