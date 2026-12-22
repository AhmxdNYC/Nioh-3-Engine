// fgstamp.h - FGS (#168393): GPU time of every ExecuteCommandLists call by call site and queue ([Profiler] FgStamp = 0).
// Built to split FSR frame generation's own GPU work (optical flow, interpolation, UI composition, presenter copy) on the
// Ally, where the submit-level vkd3d trace cannot name it. For a stamped call, osd's ECL hook submits
// [our list: TIMESTAMP] + the caller's lists + [our list: TIMESTAMP + resolve] in the same call on the same queue, then signals
// our fence. Lists of one call run in order on the queue, so t1 - t0 = the GPU time of that submission (incl. any gap inside).
// Which calls: return RVA in [FgStamp_Lo, FgStamp_Hi) (hex, default 3770000-3790000 = the statically linked FFX FG code)
// or every call with FgStamp = 2. COPY queues are counted, not stamped. Every 30 s: "FGS: ..." lines per (queue, ECL site,
// parent site): calls/s, mean / p90 GPU us, GPU ms/s. Cost-free when off (one global test in the hook).
// FgStamp = 3 (#168566): as 1, plus every ECL call from FgStamp_Site (hex return RVA, default 4F9114 = the game's main submit)
// is split PER LIST: [T0] L0 [T1] L1 ... [Tn] in the same call, so Tj+1 - Tj = GPU time of list j (lists of one call run in
// order on the queue; with no barrier between them a list's start can overlap the previous one's tail, so split times are
// approximate, their sum is the call's time). Each list is tagged by its first PSO (Reset's initial PSO or the first
// SetPipelineState / ClearState, via gpuopt's hooked slots 10 / 11 / 25) as a shader-set id of the Pso tool (stable across launches,
// "vs=.. ps=.." / "cs=.." in the log) plus its call ordinal in the frame and list index. "FGS3:" lines every 30 s: per
// (ordinal, list, PSO set) and per PSO set alone, calls/s, GPU us p50/p90, GPU ms/s and ms per presented frame -> diff FG OFF vs ON.
#pragma once
#include <d3d12.h>
#include <cstdint>

namespace fgstamp {
extern volatile long g_on;
void Start(void (*log)(const char*, ...), const wchar_t* iniPath, const unsigned char* exeBase);

struct Call {          // one ECL call, on the caller's stack
    ID3D12CommandList* arr[130];   // mode 3: up to 64 caller lists interleaved with 65 timestamp lists
    ID3D12CommandQueue* q = nullptr;
    int qi = -1, ent = -1;
    bool split = false;            // mode 3 per-list entry (ent indexes the queue's split ring)
};
// before the original ECL: true = `lists` / `n` were replaced by c.arr / n + 2 (submit those instead), then call After(c)
bool Before(ID3D12CommandQueue* q, UINT& n, ID3D12CommandList* const*& lists, void* retAddr, Call& c);
void After(Call& c);
void LogLine();        // stats thread, every 30 s
bool WantsHooks();     // FgStamp >= 3: gpuopt must send Reset / ClearState / SetPipelineState to OnListCall
void OnListCall(void* list, int slot, uintptr_t a1, uintptr_t a2);   // gpuopt slow path, before the method (observe only)
void OnFrame();        // osd Present hook (drawing swapchain)
}  // namespace fgstamp
