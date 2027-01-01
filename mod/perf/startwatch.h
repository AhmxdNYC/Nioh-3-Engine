// startwatch.h - what a report needs when the game does not start ("Failed to initialize.", GH #373): which step gave up and with what
// code, every D3D12 memory request that failed, and the card's and the system's free memory around the one big upload heap.
// The lines go to the log and to the Reports tool (states start_* and alloc_fail). Called by gpu_uploadheap.cpp; nothing here runs in play
// except on a failed request.
#pragma once
#include <cstdint>
struct ID3D12Device;

namespace startwatch {
using LogFn = void (*)(const char* fmt, ...);

// The game's D3D12CreateDevice came back (on the game's start thread). The first good one places the notes in the start code.
void DeviceCreated(uint8_t* base, long hr, LogFn log);
// A request failed. `what` = the method, `as` = "moved" (to the card) or "stock" (as the game asked).
void AllocFailed(ID3D12Device* dev, const char* what, const char* as, uint64_t bytes, int heapType, unsigned flags, long hr);
// The big upload heap was moved to the card: its local budget and use before and after.
void BigMove(uint64_t bytes, uint64_t budget, uint64_t usedBefore, uint64_t usedAfter);
}  // namespace startwatch
