// vfxstats.h - Always-on, zero-hook Special Effects (VFX / particle) performance telemetry.
//
// Reads the engine's own per-frame counters (EffectManager live count, EffectThreadManager Disp/NoDisp queues,
// and per-view GPU particle groups/particles latched before ViewRenderSetupEffectParams zeroes them) plus
// unconditional CPU particle emission counts from the existing PAM1 cave (extraperf.asm).
// Feeds perfsnap (uploaded reports JSON + text with slow-vs-normal correlation), hitchlog (HITCH lines), and
// a 30 s "VFX:" summary line in Nioh3EngineFix.log.
#pragma once
#include <cstddef>
#include <cstdint>

namespace vfxstats {

struct Sample {
    uint32_t live = 0;       // EffectManager std::map _Mysize (total live effect instances)
    uint32_t disp = 0;       // EffectThreadManager visible (Disp) instances queued across workers
    uint32_t nodisp = 0;     // EffectThreadManager invisible (NoDisp) instances queued across workers
    uint32_t gpuGrp = 0;     // Peak GPU particle/effect groups per view (0x45BA554 + 0x45BA564 + 0x45BA560)
    uint32_t gpuPart = 0;    // Peak GPU particles drawn per view (0x45BA568)
    uint64_t emitCalls = 0;  // Cumulative CPU EmitterEmit calls (PAM1, even at stock 100%)
    uint64_t emitPart = 0;   // Cumulative CPU particles emitted (PAM1)
    bool valid = false;
};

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

void Start(uintptr_t base, bool knownBuild, void (*log)(const char* fmt, ...));

// Safe SEH read of current engine VFX counters + PAM1 cumulative totals; resets latched view peaks when consumePeaks=true.
bool ReadSample(Sample& out, bool consumePeaks = false);
uint64_t EmitCalls();

// Callback matching perfsnap::StartInfo::vfxSample
bool SampleForPerfsnap(uint32_t& live, uint32_t& disp, uint32_t& nodisp, uint32_t& gpuGrp, uint32_t& gpuPart,
                       uint64_t& emitCalls, uint64_t& emitPart);

// 30 s summary log line ("VFX: ..."), called from dllmain's 30 s stats tick.
void LogLine();

}  // namespace vfxstats

// ASM-shared counters written by extraperf.asm (PAM1 + EPF2)
extern "C" {
extern volatile uint64_t ep_pamAllCalls;
extern volatile uint64_t ep_pamSpawned;
extern uintptr_t ep_vfxGpuBase;  // base + Grva(0x45BA554); 0 = disabled
extern volatile uint32_t ep_vfxPeakGrp;
extern volatile uint32_t ep_vfxPeakPart;
}
