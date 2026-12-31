// vfxlatch.cpp - see vfxlatch.h.
#define WIN32_LEAN_AND_MEAN
#include "vfxlatch.h"
#include "../shared/gamerva.h"
#include "../shared/older_layout.h"

#include <windows.h>

extern "C" {  // extraperf.cpp; written by extraperf.asm
extern volatile uint64_t ep_pamAllCalls;
extern volatile uint64_t ep_pamSpawned;
extern uintptr_t ep_vfxGpuBase;  // 0 = no peaks
extern volatile uint32_t ep_vfxPeakGrp;
extern volatile uint32_t ep_vfxPeakPart;
}

namespace vfxlatch {
namespace {
constexpr uintptr_t kRvaGpuEff10 = 0x45BA554;  // u32 GPU effect type-10 groups (+0x0C, +0x10 other groups, +0x14 particles)
const char* const kAnyBuildVfxLatch[] = {"vfxlatch.cpp", nullptr};
uint32_t Peak(volatile uint32_t& v, bool reset) {
    return reset ? (uint32_t)InterlockedExchange(reinterpret_cast<volatile LONG*>(&v), 0) : v;
}
}  // namespace

void Start(uintptr_t base, bool knownBuild) {
    ep_vfxGpuBase = base && gamerva::LayoutOk(base, knownBuild, kAnyBuildVfxLatch, nullptr, 0) ? base + Grva(kRvaGpuEff10) : 0;
}
Counts Read(bool resetPeaks) {
    Counts c;
    c.emitCalls = ep_pamAllCalls;
    c.emitPart = ep_pamSpawned;
    c.peakGrp = Peak(ep_vfxPeakGrp, resetPeaks);
    c.peakPart = Peak(ep_vfxPeakPart, resetPeaks);
    return c;
}
uint64_t EmitCalls() { return ep_pamAllCalls; }

}  // namespace vfxlatch
