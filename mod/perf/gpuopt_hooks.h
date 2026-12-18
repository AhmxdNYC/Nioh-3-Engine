// gpuopt_hooks.h - what a gpuopt command-list hook client gets at install (M5 F5).
// gpuopt::InstallNow walks its hook-client table (gpuopt.cpp kHookClients: GP, gimerge, skipfx, ShaderHot) and calls each
// wanted client's EnableHooks with this one context. A client marks the slots it wants in `mask` (its own asm mask array in
// gpuopt_thunks.asm); the thunks then send those calls to GpuOptSlow, which runs the clients in the order of kSlowOrder.
#pragma once
#include <cstdint>

namespace gpuopt {

struct HookCtx {
    volatile uint8_t* mask;   // the client's own slot mask (1 = this slot always takes the slow path)
    int slots;                // mask length (cmdlist::kSlots)
    void* const* orig0;       // original methods, vtable set 0 (DIRECT list class)
    void* const* orig1;       // set 1 (COMPUTE list class) or nullptr when both classes share one vtable
    void* volatile* hold;     // gpuopt_hold: a list whose every call takes the slow path (gimerge's held Dispatch)
};

}  // namespace gpuopt
