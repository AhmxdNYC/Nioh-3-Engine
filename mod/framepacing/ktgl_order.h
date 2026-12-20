// ktgl_order.h - the engine's KtglTokenHandlerTable for frame overlap (frameoverlap.cpp). The order in which modules wrap it (frame
// overlap, then Diagnostics' replay profiler) belongs to the Ktgl tool (service "ktgl", shared/abi/ktgl_abi.h), not to any mod.
#pragma once
#include <cstdint>

namespace ktgl {

constexpr uintptr_t kTokenTableRva = 0x3C02220;  // KtglTokenHandlerTable, 185 x u64 (notes/renderer/backend.md section 8)
constexpr int kTokenCount = 185;

enum Wrapper : int { kWrapNone = 0, kWrapFO = 1, kWrapRPF = 2 };  // = N3KTGL_WRAP_*
// The first call of a wrapper's Start: true = in order (the Ktgl tool said go). false = a later wrapper already started, or the
// Ktgl tool is not installed (then nobody can vouch for the order: stay out of the table). framepacing.cpp.
bool StartWrapper(Wrapper w);

}  // namespace ktgl
