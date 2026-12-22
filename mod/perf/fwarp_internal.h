// fwarp_internal.h - what the FrameWarp units share. Not for other modules; the API is fwarp.h.
// fwarp.cpp (settings, start / stop, frame-gen callback on and off), fwarp_pose.cpp (camera reading), fwarp_prepare.cpp (optional
// ffxDispatch capture hook), fwarp_shaders.cpp (shaders, formats), fwarp_fgoff.cpp (Mode A drawing), fwarp_fgcopy.cpp (Mode B copies on
// the game queue), fwarp_fgdraw.cpp (Mode B drawing on the presenter thread), fwarp_stats.cpp (cost times, first-frame lines).
#pragma once
#include "fwarp.h"
#include "fwarp_core.h"

#include <windows.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../shared/gamerva.h"
#include "../common/menu_link.h"

namespace fwarp {

// ---- fields of the FFX FG config desc (base: fwarp.cpp FgDesc address) -------------------------------------------------
constexpr uint32_t kOffFgHudless   = 0x40;       //   0x44BB590 HUD-less color FfxApiResource
constexpr uint32_t kOffFgUiMask    = 0xA0;       //   0x44BB5F0 R8 UI mask FfxApiResource

constexpr int kRing = 3;         // Mode A / CopyRing command allocators in flight
constexpr int kCopyRing = 4;     // Game-queue HUD-less / UI-mask copy ring slots

// ---- state (fwarp.cpp) -------------------------------------------------------------------------------------------------
extern LogFn g_log;
extern Cfg g_cfg;
extern uintptr_t g_base;
extern std::atomic<int> g_mode;
extern std::atomic<bool> g_dead;
extern std::atomic<bool> g_fgFaulted;
extern std::atomic<bool> g_fgArmed;
extern std::atomic<bool> g_fgHasGpu;
extern int64_t g_freq;

int64_t Qpc();
double Secs(int64_t d);

#define FLOG(...)                                    \
    do {                                             \
        if (g_log) g_log("FrameWarp: " __VA_ARGS__); \
    } while (0)

template <class T>
void Rel(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

bool Rd(uintptr_t a, void* d, size_t n);  // SEH-guarded read

// ---- camera pose (fwarp_pose.cpp) --------------------------------------------------------------------------------------
// ---- Menu state + right stick: common/menu_link.h (Core services, looked up by its own thread; lock-free reads here) --

bool ReadPose(Pose& p, int64_t now);
bool IsGatedOff();

// ---- Seqlock-protected shared pose state (writer: game thread; reader: presenter thread; NEVER blocks!) --------------
struct SharedPoseState {
    std::atomic<uint64_t> seq{0};
    PoseRing ring{};
    FgFramePoseRing fgRing{};
    StickTurnPredictor predictor{};
    int64_t lastProxyQpc = 0;
    double avgRealFrameSec = 1.0 / 60.0;
};
extern SharedPoseState g_shared;

template <class Fn>
void SharedWrite(Fn&& fn) {
    const uint64_t s = g_shared.seq.load(std::memory_order_relaxed);
    g_shared.seq.store(s + 1, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_acq_rel);
    fn(g_shared);
    std::atomic_thread_fence(std::memory_order_release);
    g_shared.seq.store(s + 2, std::memory_order_release);
}

// Non-blocking snapshot read for the HIGHEST-priority presenter thread (bounded retries, zero locks).
struct FgPoseSnapshot {
    Pose src{};
    Pose newest{};
    StickTurnPredictor predictor{};
    double avgRealFrameSec = 1.0 / 60.0;
    bool haveSrc = false;
    bool haveNewest = false;
};

bool SharedReadForFg(uint64_t frameID, bool isGeneratedFrame, float maxDeg, FgPoseSnapshot& out);

// ---- optional ffxDispatch capture (fwarp_prepare.cpp) ------------------------------------------------------------------
extern std::atomic<bool> g_dispatchHooked;
void TryInstallPrepareHook();
void UninstallPrepareHook(const char* reason);
bool LookupPrepareMeta(uint64_t frameID, PrepareMeta& out);

// ---- shaders and formats (fwarp_shaders.cpp) ---------------------------------------------------------------------------
extern ID3DBlob* g_vs;
extern ID3DBlob* g_ps;
extern ID3DBlob* g_psFg;
bool CompileShaders();
DXGI_FORMAT ResolveSrvFormat(DXGI_FORMAT f);
DXGI_FORMAT ResolveRtvFormat(DXGI_FORMAT f);

// ---- Mode A (FG off) GPU Context & QPC Cost Timing (#192773) ---------------------------------------------------------
struct Ctx {
    ID3D12Device* dev = nullptr;       // not owned
    ID3D12CommandQueue* q = nullptr;   // identity only
    ID3D12RootSignature* rs = nullptr;
    ID3D12PipelineState* pso = nullptr;
    DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
    ID3D12DescriptorHeap* rtv = nullptr;
    ID3D12DescriptorHeap* srv = nullptr;
    UINT rtvInc = 0;
    ID3D12CommandAllocator* alloc[kRing] = {};
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE ev = nullptr;
    uint64_t fenceVal = 0, slotVal[kRing] = {};
    uint64_t frame = 0;
    ID3D12Resource* scratch = nullptr;
    UINT sw = 0, sh = 0;
    DXGI_FORMAT sfmt = DXGI_FORMAT_UNKNOWN;
    bool ok = false;
};
extern Ctx g_c;
void Destroy(Ctx& c);

// ---- Mode A stats + #192773 QPC cost timing --------------------------------------------------------------------------
struct Win {
    int64_t start = 0;
    uint32_t presents = 0, warped = 0, noPose = 0, same = 0, cut = 0, badLens = 0, gated = 0;
    double sumDeg = 0, maxDeg = 0;
    uint32_t logged = 0;
};
extern Win g_w;

constexpr int kParts = 9, kSamples = 8192;
struct Cost {
    uint32_t n[kParts] = {};
    int64_t sum[kParts] = {}, max[kParts] = {};
    int32_t smp[kParts][kSamples];
    uint32_t waits = 0;
};
extern Cost* g_cost;
void CostAdd(int part, int64_t d);
void CostLog();

// ---- Mode B: Safe Game-Queue Resource Copy Ring (HUD-less color + R8 UI mask, NO cross-queue live reads!) -----------
struct CopySlot {
    ID3D12Resource* hudless = nullptr;
    ID3D12Resource* uiMask = nullptr;
    uint32_t hudW = 0, hudH = 0;
    DXGI_FORMAT hudFmt = DXGI_FORMAT_UNKNOWN;
    uint32_t maskW = 0, maskH = 0;
    DXGI_FORMAT maskFmt = DXGI_FORMAT_UNKNOWN;
    std::atomic<uint64_t> frameID{UINT64_MAX};
    std::atomic<bool> hasHudless{false};
    std::atomic<bool> hasUiMask{false};
};

struct GameCopyRing {
    SRWLOCK lock = SRWLOCK_INIT;  // exclusive only during alloc/destroy; presenter uses TryAcquireSRWLockShared!
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* q = nullptr;
    ID3D12CommandAllocator* alloc[kRing] = {};
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE ev = nullptr;
    uint64_t fenceVal = 0;
    uint64_t slotVal[kRing] = {};
    uint64_t submitIdx = 0;
    CopySlot slots[kCopyRing]{};
    bool ok = false;
    bool dead = false;
    bool loggedTexProbe = false;
};
extern GameCopyRing g_copy;
void DestroyCopyRing(GameCopyRing& r);
void CopyGameResourcesOnGameQueue(ID3D12Device* dev, ID3D12CommandQueue* gameQ, uint64_t frameID, uintptr_t fgDescAddr);

// ---- Mode B drawing (fwarp_fgdraw.cpp) ---------------------------------------------------------------------------------
extern "C" int32_t WarpFgPresent(FfxCallbackDescFrameGenerationPresent* d, void* userCtx);
void TeardownFgGpuResources(const char* reason);

// ---- Mode B Stats & One-Shot §5 Diagnostic Log -----------------------------------------------------------------------
struct FgStats {
    int64_t winStart = 0;
    uint32_t calls = 0, genCalls = 0, realCalls = 0;
    uint32_t warpedGen = 0, warpedReal = 0;
    uint32_t copyMode2 = 0, copyGated = 0, copyDeadzone = 0, copyCut = 0, copyNoPose = 0, copyBadLens = 0, copyFallback = 0;
    uint32_t uiSplitUsed = 0, hudlessUsed = 0, predUsed = 0;
    double sumDeg = 0.0, maxDeg = 0.0;
    double sumCpuUs = 0.0, maxCpuUs = 0.0;
    bool loggedGen = false;
    bool loggedReal = false;
    uint64_t lastFrameId = UINT64_MAX;
    uint32_t nonMonoId = 0;
};
extern FgStats g_fgSt;
void LogFgFirstFrameOnce(const FfxCallbackDescFrameGenerationPresent* d, ID3D12Resource* src, const D3D12_RESOURCE_DESC& srcRd,
                         ID3D12Resource* dst, const D3D12_RESOURCE_DESC& dstRd, bool haveHudless, bool haveUiMask);

}  // namespace fwarp
