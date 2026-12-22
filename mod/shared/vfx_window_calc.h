// vfx_window_calc.h - one report window of particle counters: averages, maxima and the slow-vs-normal split (pure; EngineFix's
// tests/vfxstats_test.cpp). EngineFix samples the counters (perf/vfxstats.cpp), Diagnostics' report snapshot sums them up.
#pragma once
#include <cstdint>

namespace vfxstats {

struct WindowSummary {
    bool valid = false;
    int samples = 0;
    uint32_t liveAvg = 0;
    uint32_t dispAvg = 0, dispMax = 0;
    uint32_t nodispAvg = 0;
    uint32_t gpuGrpAvg = 0, gpuGrpMax = 0;
    uint32_t gpuPartAvg = 0, gpuPartMax = 0;
    double emitPerFrame = 0.0, emitMaxPerFrame = 0.0;
    // Slow-vs-normal interval correlation (intervals with avg ms > 1.25x window avg ms)
    int slowSamples = 0, normSamples = 0;
    uint32_t slowGpuPart = 0, normGpuPart = 0;
    uint32_t slowDisp = 0, normDisp = 0;
    double slowEmitPerFrame = 0.0, normEmitPerFrame = 0.0;
};

// Pure interval point for slow-vs-normal correlation (unit-tested in tests/vfxstats_test.cpp)
struct IntervalPoint {
    double avgMs = 0.0;
    uint32_t live = 0, disp = 0, nodisp = 0;
    uint32_t gpuGrp = 0, gpuPart = 0;
    double emitPerFrame = 0.0;
};

inline WindowSummary SummarizeWindow(const IntervalPoint* pts, int n, double windowAvgMs) {
    WindowSummary w;
    if (!pts || n <= 0) return w;
    uint64_t sumLive = 0, sumDisp = 0, sumNodisp = 0, sumGrp = 0, sumPart = 0;
    double sumEmit = 0.0;
    uint64_t slowPart = 0, normPart = 0, slowDisp = 0, normDisp = 0;
    double slowEmit = 0.0, normEmit = 0.0;
    const double slowThresh = windowAvgMs > 0.0 ? windowAvgMs * 1.25 : 16.7;
    for (int i = 0; i < n; ++i) {
        const IntervalPoint& p = pts[i];
        sumLive += p.live;
        sumDisp += p.disp;
        sumNodisp += p.nodisp;
        sumGrp += p.gpuGrp;
        sumPart += p.gpuPart;
        sumEmit += p.emitPerFrame;
        if (p.disp > w.dispMax) w.dispMax = p.disp;
        if (p.gpuGrp > w.gpuGrpMax) w.gpuGrpMax = p.gpuGrp;
        if (p.gpuPart > w.gpuPartMax) w.gpuPartMax = p.gpuPart;
        if (p.emitPerFrame > w.emitMaxPerFrame) w.emitMaxPerFrame = p.emitPerFrame;
        if (p.avgMs > slowThresh) {
            ++w.slowSamples;
            slowPart += p.gpuPart;
            slowDisp += p.disp;
            slowEmit += p.emitPerFrame;
        } else {
            ++w.normSamples;
            normPart += p.gpuPart;
            normDisp += p.disp;
            normEmit += p.emitPerFrame;
        }
    }
    w.valid = true;
    w.samples = n;
    w.liveAvg = (uint32_t)(sumLive / (uint64_t)n);
    w.dispAvg = (uint32_t)(sumDisp / (uint64_t)n);
    w.nodispAvg = (uint32_t)(sumNodisp / (uint64_t)n);
    w.gpuGrpAvg = (uint32_t)(sumGrp / (uint64_t)n);
    w.gpuPartAvg = (uint32_t)(sumPart / (uint64_t)n);
    w.emitPerFrame = sumEmit / (double)n;
    if (w.slowSamples > 0) {
        w.slowGpuPart = (uint32_t)(slowPart / (uint64_t)w.slowSamples);
        w.slowDisp = (uint32_t)(slowDisp / (uint64_t)w.slowSamples);
        w.slowEmitPerFrame = slowEmit / (double)w.slowSamples;
    }
    if (w.normSamples > 0) {
        w.normGpuPart = (uint32_t)(normPart / (uint64_t)w.normSamples);
        w.normDisp = (uint32_t)(normDisp / (uint64_t)w.normSamples);
        w.normEmitPerFrame = normEmit / (double)w.normSamples;
    }
    return w;
}

}  // namespace vfxstats
