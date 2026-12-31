// vfxstats.h - Always-on, zero-hook Special Effects (VFX / particle) performance telemetry.
//
// Reads the engine's own per-frame counters (EffectManager live count, EffectThreadManager Disp/NoDisp queues,
// and per-view GPU particle groups/particles). What only a hook can count comes through the Probe tool's feed from Engine Fix
// (mod/perf/vfxlatch.h): the CPU particle emissions, and the per-view GPU counts latched before the engine zeroes them. Without
// the feed the emissions are 0 and the GPU counts are what the engine holds at the moment of the sample.
// Feeds perfsnap (uploaded reports JSON + text with slow-vs-normal correlation), hitchlog (HITCH lines), and
// a 30 s "VFX:" summary line in the log.
#pragma once
#include <cstddef>
#include <cstdint>
#include "vfx_window_calc.h"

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

void Start(uintptr_t base, bool knownBuild, void (*log)(const char* fmt, ...));

// Safe SEH read of current engine VFX counters + PAM1 cumulative totals; resets latched view peaks when consumePeaks=true.
bool ReadSample(Sample& out, bool consumePeaks = false);
uint64_t EmitCalls();

// Callback matching perfsnap::StartInfo::vfxSample
bool SampleForPerfsnap(uint32_t& live, uint32_t& disp, uint32_t& nodisp, uint32_t& gpuGrp, uint32_t& gpuPart,
                       uint64_t& emitCalls, uint64_t& emitPart);

// 30 s summary log line ("VFX: ..."), from the 30 s tick.
void LogLine();

}  // namespace vfxstats
