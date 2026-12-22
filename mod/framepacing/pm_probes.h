// pm_probes.h - the PM writer probes of the present-mode log ([Debug] PresentModeLog), now Frame Pacing's own (2.0.28, audit
// crossmod #1/#3: they were EngineFix's patches.json PM group + pmode.asm caveSiW / caveSiS, read through the host table).
// Who writes the engine's Present SyncInterval (GfxDevice+424Ch): two of its three writers are 6-byte store instructions that
// become `call cave; nop`; each cave does the ORIGINAL store first, then records value / device / sequence (and the setter's
// caller). Flags and registers are preserved: measurement only. Sites are found by byte pattern on any build (no build gate);
// each is claimed through Core hook_claim before it is written.
#pragma once
#include <cstdint>

namespace pmprobe {

struct Cells {  // what the caves store; pmode.cpp reads it (all zero until installed)
    volatile uint64_t wSeq, wDev;
    volatile uint32_t wVal, pad0;
    volatile uint64_t sSeq, sDev, sRet;
    volatile uint32_t sVal, pad1;
};
extern Cells* volatile g_cells;  // never null: a static zero block until Install succeeds

// hookClaim: Core's hook_claim (null = no Core v4: the sites are written unclaimed). Returns true when both probes are in.
bool Install(uintptr_t base, void (*log)(const char*, ...), int (*hookClaim)(uintptr_t site, uint32_t len, const char* owner));

}  // namespace pmprobe
