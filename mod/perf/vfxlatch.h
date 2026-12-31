// vfxlatch.h - the particle counters only the ExtraPerf caves can take (extraperf.asm: PAM1 counts every CPU emission, EPF2 keeps the
// highest per-view GPU counts before the engine zeroes them). Diagnostics reads them through the Probe tool's feed (diag_feed.cpp).
#pragma once
#include <cstdint>

namespace vfxlatch {

struct Counts {
    uint64_t emitCalls = 0, emitPart = 0;  // since the start
    uint32_t peakGrp = 0, peakPart = 0;    // highest per view since the last read with resetPeaks
};

void Start(uintptr_t base, bool knownBuild);  // tells EPF2 where the engine's GPU counters are; not found = the peaks stay 0
Counts Read(bool resetPeaks);
uint64_t EmitCalls();

}  // namespace vfxlatch
