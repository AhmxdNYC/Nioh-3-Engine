// ktgl_tokens.h - the engine's KtglTokenHandlerTable 3C02220 (v2.02): one owner for its address, size and the order in which
// this mod's modules wrap its entries (rewrite M5 F9).
//   FO  (frameoverlap.cpp) swaps 7 entries (82 83 95 96 97 98 9A) and first checks they still hold the engine's handlers.
//   RPF (replayprof.cpp)   wraps all 185 entries, chaining whatever is there (FO's wrappers count as "wrapped by this mod").
// So FO must start before RPF: with RPF first, FO's engine-handler check fails and FO does not install.
// Known limit (B2 in docs/dev/rewrite-m5.md, kept as shipped): either module restoring its pointers drops the other's wrapper.
#pragma once
#include <cstdint>

namespace ktgl {

constexpr uintptr_t kTokenTableRva = 0x3C02220;  // KtglTokenHandlerTable, 185 x u64 (notes/renderer/backend.md section 8)
constexpr int kTokenCount = 185;

// Wrappers in install order. StartWrapper(w) is the first call of each wrapper's Start; it returns false when a later wrapper
// already started (wrong order), so the caller stays out of the table instead of installing over it.
enum Wrapper : int { kWrapNone = 0, kWrapFO = 1, kWrapRPF = 2 };
// One flag for the whole process. Frame overlap is Nioh3FramePacing.dll and the replay profiler
// is Nioh3Diagnostics.dll, so this function stays in EngineFix and both DLLs call it.
bool StartWrapper(Wrapper w);

}  // namespace ktgl
