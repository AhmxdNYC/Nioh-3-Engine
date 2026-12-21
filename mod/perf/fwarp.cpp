// fwarp.cpp - [Latency] FrameWarp: native DX12 late camera warp (Mode A: FG off; Mode B: FSR FG-on presentCallback).
// Refs: notes/framewarp-native-192380.md, notes/framewarp-fgon-192430.md, commits 202ab9117 / 2b482b73c / 17faeb8ed.
#include "fwarp.h"
#include "fwarp_core.h"

#include <windows.h>
#include <d3dcompiler.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

#include "../shared/gamerva.h"
#include "../Nioh3EngineFix/src/menu.h"

namespace fwarp {
namespace {

// ---- Game RVAs (every use goes through Grva() -> rvas.json / rvas_gen.h) ---------------------------------------------
constexpr uint32_t kRvaGameMain    = 0x4759910;  // G: +0x618 game-update tick counter (DLC2 +0x8 shift)
constexpr uint32_t kOffTick        = 0x618;
constexpr uint32_t kRvaCamMgr      = 0x4751490;  // camera manager: +0x40 eye, +0x50 target, +0x08/+0x10 camera list
constexpr uint32_t kOffEye         = 0x40;
constexpr uint32_t kOffTgt         = 0x50;
constexpr uint32_t kOffList        = 0x08;
constexpr uint32_t kOffCamLens     = 0x40;       // active camera lens in radians
constexpr uint32_t kOffCamLockOn   = 0x4D0;      // active camera lock-on byte (CamKiProbe camera.cpp:513)

constexpr uint32_t kRvaGfxDevice   = 0x45BA588;  // CGraphicsDevice*: +0x7748 UI mask, +0x7740 UI velocity
constexpr uint32_t kOffGfxUiMask   = 0x7748;

constexpr uint32_t kRvaFfxFgDesc   = 0x44BB550;  // FFX FG config desc global:
constexpr uint32_t kOffFgSwapChain = 0x10;       //   0x44BB560 swapChain
constexpr uint32_t kOffFgCb        = 0x18;       //   0x44BB568 presentCallback
constexpr uint32_t kOffFgCtx       = 0x20;       //   0x44BB570 presentCallbackUserContext
constexpr uint32_t kOffFgEnabled   = 0x38;       //   0x44BB588 frameGenerationEnabled (byte)
constexpr uint32_t kOffFgHudless   = 0x40;       //   0x44BB590 HUD-less color FfxApiResource
constexpr uint32_t kOffFgUiMask    = 0xA0;       //   0x44BB5F0 R8 UI mask FfxApiResource
constexpr uint32_t kOffFgFrameId   = 0xF8;       //   0x44BB648 frameID (uint64)

constexpr uint32_t kRvaFrameGen    = 0x45BB008;  // game FRAME_GENERATION setting: 0=Off, 1=DLSS-G, 2=FSR, 3=XeSS
constexpr uint32_t kRvaFfxFgCtx    = 0x47092B0;  // g_FfxFgCtx (non-null while FSR FG context exists)
constexpr uint32_t kRvaFfxCfgWrite = 0x18D94E2;  // per-frame configure writes +0x10 and +0x08 only
constexpr uint32_t kRvaFfxDispatch = 0x18DFDF4;  // ffxDispatch thunk (0x23 B)
constexpr uint32_t kRvaFfxProvCmp  = 0x377E302;  // provider cmp [rbx+0x18], r14
constexpr uint32_t kRvaFfxShimCall = 0x377E14C;  // provider shim call [r9+r8+0x100688]
constexpr uint32_t kRvaFfxDefComp  = 0x3777CFF;  // swapchain default composite lea rbp, [0x3780A9C]

constexpr int kRing = 3;         // Mode A / CopyRing command allocators in flight
constexpr int kCopyRing = 4;     // Game-queue HUD-less / UI-mask copy ring slots
constexpr int kFgDescSlots = 4;  // Mode B presenter descriptor ring slots
constexpr int kPrepRing = 16;    // Prepare metadata ring slots

LogFn g_log = nullptr;
Cfg g_cfg;
uintptr_t g_base = 0;
std::atomic<int> g_mode{0};             // live mode: 0 = off, 1 = auto FG-off/FG-on, 2 = identity diagnostic
std::atomic<bool> g_dead{false};        // one-way off for Mode A after fatal failure
std::atomic<bool> g_fgFaulted{false};   // one-way off for Mode B warp after callback fault (falls back to copy)
std::atomic<bool> g_fgVerified{false};
std::atomic<bool> g_fgVerifyOk{false};
std::atomic<bool> g_fgInstalled{false}; // true while we have written WarpFgPresent into 0x44BB568
std::atomic<bool> g_fgArmed{false};     // true only while FSR FG is active & safe for WarpFgPresent to warp
std::atomic<bool> g_fgHasGpu{false};    // true while g_copy or g_fg holds D3D12 resources
std::atomic<int64_t> g_lastFgGpuUseQpc{0}; // QPC timestamp of last presenter warp draw referencing g_fg / g_copy
SRWLOCK g_fgLock = SRWLOCK_INIT;        // shared non-blocking in WarpFgPresentBody; exclusive during teardown

int64_t g_freq = 1;
int64_t Qpc() {
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Secs(int64_t d) { return (double)d / (double)g_freq; }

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

bool Rd(uintptr_t a, void* d, size_t n) {
    if (a < 0x10000) return false;
    __try {
        std::memcpy(d, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WrPtr(uintptr_t a, void* val) {
    if (a < 0x10000) return false;
    __try {
        *reinterpret_cast<void* volatile*>(a) = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Right-stick observation via menu::LastRightStick (lock-free atomic read from menu.cpp PadFeed) ------------------

// ---- Camera pose reader (read-only, SEH-guarded, safe from both game thread and presenter thread) --------------------
bool ReadPoseOnce(Pose& p) {
    p = Pose{};
    uintptr_t G = 0, mgr = 0;
    if (!Rd(g_base + Grva(kRvaGameMain), &G, 8) || G < 0x10000) return false;
    if (!Rd(G + kOffTick, &p.tick, 4)) return false;
    if (!Rd(g_base + Grva(kRvaCamMgr), &mgr, 8) || mgr < 0x10000) return false;
    if (!Rd(mgr + kOffEye, p.eye, 12) || !Rd(mgr + kOffTgt, p.tgt, 12)) return false;
    uintptr_t begin = 0, end = 0, cam = 0;
    if (!Rd(mgr + kOffList, &begin, 8) || !Rd(mgr + kOffList + 8, &end, 8) || end < begin + 8 || end - begin > 0x2000)
        return false;
    if (!Rd(end - 8, &cam, 8) || cam < 0x10000 || !Rd(cam + kOffCamLens, &p.lens, 4)) return false;
    uint8_t lockByte = 0;
    if (Rd(cam + kOffCamLockOn, &lockByte, 1)) p.lockOn = (lockByte != 0);
    if (!Fin3(p.eye) || !Fin3(p.tgt) || !std::isfinite(p.lens)) return false;
    p.valid = true;
    return true;
}

// Consistency retry for cross-thread live camera reads on the presenter thread.
bool ReadPose(Pose& p, int64_t now) {
    for (int tries = 0; tries < 2; ++tries) {
        if (!ReadPoseOnce(p)) return false;
        uintptr_t G = 0;
        uint32_t tick2 = 0;
        if (Rd(g_base + Grva(kRvaGameMain), &G, 8) && G >= 0x10000 && Rd(G + kOffTick, &tick2, 4) && tick2 == p.tick) {
            p.at = now;
            return true;
        }
    }
    p.at = now;
    return p.valid;
}

// Gate off warp & stick regression in menus, pause, loading, cutscenes, and player control-off screens.
bool IsGatedOff() {
    if (menu::IsOpen()) return true;
    if (menu::GamePauseReason() != 0) return true;
    if ((menu::GameMenuRepeatGate() & 3) != 0) return true;
    return false;
}

// ---- Seqlock-protected shared pose state (writer: game thread; reader: presenter thread; NEVER blocks!) --------------
struct SharedPoseState {
    std::atomic<uint64_t> seq{0};
    PoseRing ring{};
    FgFramePoseRing fgRing{};
    StickTurnPredictor predictor{};
    int64_t lastProxyQpc = 0;
    double avgRealFrameSec = 1.0 / 60.0;
};
SharedPoseState g_shared;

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

bool SharedReadForFg(uint64_t frameID, bool isGeneratedFrame, float maxDeg, FgPoseSnapshot& out) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        const uint64_t s1 = g_shared.seq.load(std::memory_order_acquire);
        if (s1 & 1ull) continue;  // writer active; retry without blocking
        FgPoseSnapshot tmp{};
        tmp.haveSrc = g_shared.fgRing.ResolveSourcePose(frameID, isGeneratedFrame, maxDeg, tmp.src);
        if (const Pose* n = g_shared.ring.Newest()) {
            tmp.newest = *n;
            tmp.haveNewest = n->valid;
        }
        tmp.predictor = g_shared.predictor;
        tmp.avgRealFrameSec = g_shared.avgRealFrameSec;
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint64_t s2 = g_shared.seq.load(std::memory_order_acquire);
        if (s1 == s2) {
            out = tmp;
            return true;
        }
    }
    return false;
}

// ---- Optional/guarded ffxDispatch (0x18DFDF4) Prepare (0x20004) metadata capture -------------------------------------
struct PrepareStore {
    std::atomic<uint64_t> seq{0};
    PrepareMeta slots[kPrepRing]{};
    int head = 0;
    std::atomic<uint64_t> count{0};
    std::atomic<bool> loggedFirst{false};
};
PrepareStore g_prep;

using FfxDispatchFn = int32_t (*)(void* ctx, const FfxApiHeader* desc);
FfxDispatchFn g_origFfxDispatch = nullptr;
uint8_t* g_hookPage = nullptr;
std::atomic<bool> g_dispatchHooked{false};

void CapturePrepareBody(const FfxDispatchDescFrameGenerationPrepare* pd) {
    PrepareMeta m{};
    m.frameID = pd->frameID;
    m.flags = pd->flags;
    m.renderW = pd->renderWidth;
    m.renderH = pd->renderHeight;
    m.jitterX = pd->jitterX;
    m.jitterY = pd->jitterY;
    m.mvScaleX = pd->mvScaleX;
    m.mvScaleY = pd->mvScaleY;
    m.dt = pd->frameTimeDelta;
    m.cameraNear = pd->cameraNear;
    m.cameraFar = pd->cameraFar;
    m.fovY = pd->cameraFovAngleVertical;
    m.depthResource = pd->depth.resource;
    m.depthState = pd->depth.state;
    m.depthW = pd->depth.description.width;
    m.depthH = pd->depth.description.height;
    m.depthFmt = pd->depth.description.format;
    m.mvResource = pd->motionVectors.resource;
    m.mvState = pd->motionVectors.state;
    m.mvW = pd->motionVectors.description.width;
    m.mvH = pd->motionVectors.description.height;
    m.mvFmt = pd->motionVectors.description.format;
    m.valid = true;

    const uint64_t s = g_prep.seq.load(std::memory_order_relaxed);
    g_prep.seq.store(s + 1, std::memory_order_release);
    g_prep.slots[g_prep.head] = m;
    g_prep.head = (g_prep.head + 1) % kPrepRing;
    g_prep.seq.store(s + 2, std::memory_order_release);
    g_prep.count.fetch_add(1, std::memory_order_relaxed);

    if (!g_prep.loggedFirst.exchange(true, std::memory_order_acq_rel)) {
        FLOG("FG Prepare (0x20004) first capture: frameID=%llu render=%ux%u near=%.4f far=%.4f fovY=%.4f (%.2f deg) "
             "depth=%p(%ux%u fmt=%u st=0x%X) mv=%p(%ux%u fmt=%u st=0x%X)",
             (unsigned long long)m.frameID, m.renderW, m.renderH, m.cameraNear, m.cameraFar, m.fovY,
             m.fovY * kRadToDeg, m.depthResource, m.depthW, m.depthH, m.depthFmt, m.depthState,
             m.mvResource, m.mvW, m.mvH, m.mvFmt, m.mvState);
    }
}

void CapturePrepareSafe(const FfxApiHeader* desc) {
    __try {
        if (desc && desc->type == kFfxDescTypeFgPrepare) {
            CapturePrepareBody(reinterpret_cast<const FfxDispatchDescFrameGenerationPrepare*>(desc));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

int32_t HkFfxDispatch(void* ctx, const FfxApiHeader* desc) {
    CapturePrepareSafe(desc);
    return g_origFfxDispatch ? g_origFfxDispatch(ctx, desc) : 6;
}

uint8_t* AllocInRange(uintptr_t lo, uintptr_t hi, size_t size) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi{};
    for (uintptr_t a = (lo + gr - 1) & ~(gr - 1); a < hi;) {
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof(mbi))) break;
        const uintptr_t rb = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const uintptr_t re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (std::max)(a, (rb + gr - 1) & ~(gr - 1));
            if (c + size <= re && c + size <= hi) {
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(c), size, MEM_RESERVE | MEM_COMMIT,
                                           PAGE_EXECUTE_READWRITE))
                    return static_cast<uint8_t*>(p);
            }
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

uint8_t* AllocNearExe(uintptr_t target, size_t size) {
    const uintptr_t reach = 0x70000000ull;
    if (uint8_t* p = AllocInRange(target + 0x10000ull, target + reach, size)) return p;
    const uintptr_t lo = target > reach + 0x10000ull ? target - reach : 0x10000ull;
    return AllocInRange(lo, target, size);
}

bool AtomicPatchCode(uintptr_t addr, const uint8_t* bytes, size_t len) {
    const uintptr_t w8 = addr & ~uintptr_t(7);
    const uintptr_t w16 = addr & ~uintptr_t(15);
    const bool fit8 = (addr + len <= w8 + 8);
    const bool fit16 = !fit8 && (addr + len <= w16 + 16);
    void* win = fit8 ? reinterpret_cast<void*>(w8) : (fit16 ? reinterpret_cast<void*>(w16) : reinterpret_cast<void*>(addr));
    const size_t wlen = fit8 ? 8 : (fit16 ? 16 : len);
    DWORD oldProt = 0, tmpProt = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &oldProt)) return false;
    bool ok = false;
    if (fit8) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w8);
        const LONG64 cur = *q;
        LONG64 nw = cur;
        std::memcpy(reinterpret_cast<uint8_t*>(&nw) + (addr - w8), bytes, len);
        ok = (InterlockedCompareExchange64(q, nw, cur) == cur);
    } else if (fit16) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w16);
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        std::memcpy(reinterpret_cast<uint8_t*>(nw) + (addr - w16), bytes, len);
        ok = (_InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0);
    } else {
        std::memcpy(reinterpret_cast<void*>(addr), bytes, len);
        ok = true;
    }
    VirtualProtect(win, wlen, oldProt, &tmpProt);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

void TryInstallPrepareHook() {
    if (g_dispatchHooked.load(std::memory_order_acquire) || !g_cfg.capturePrepare || !g_base) return;
    const uintptr_t target = g_base + Grva(kRvaFfxDispatch);
    static const uint8_t kSig[16] = {
        0x4C, 0x8B, 0xC2,        // mov r8, rdx
        0x48, 0x8B, 0xD1,        // mov rdx, rcx
        0x4D, 0x85, 0xC0,        // test r8, r8
        0x74, 0x12,              // jz +0x12
        0x48, 0x85, 0xC9,        // test rcx, rcx
        0x74, 0x0D               // jz +0x0D
    };
    uint8_t live[16] = {};
    if (!Rd(target, live, sizeof(live)) || std::memcmp(live, kSig, sizeof(kSig)) != 0) {
        FLOG("ffxDispatch (0x18DFDF4) bytes mismatch - Prepare capture skipped");
        return;
    }
    if (!g_hookPage) g_hookPage = AllocNearExe(target, 4096);
    if (!g_hookPage) {
        FLOG("ffxDispatch near-page alloc failed - Prepare capture skipped");
        return;
    }
    // Slot layout: +0x00 detour relay (mov rax, imm64; jmp rax), +0x10 trampoline (stolen 6B + jmp [rip+0])
    uint8_t* thunk = g_hookPage;
    const uint64_t detourAddr = reinterpret_cast<uint64_t>(&HkFfxDispatch);
    thunk[0] = 0x48;
    thunk[1] = 0xB8;
    std::memcpy(thunk + 2, &detourAddr, 8);
    thunk[10] = 0xFF;
    thunk[11] = 0xE0;

    uint8_t* tramp = g_hookPage + 0x10;
    std::memcpy(tramp, live, 6);  // mov r8, rdx; mov rdx, rcx (RIP-independent)
    tramp[6] = 0xFF;
    tramp[7] = 0x25;
    tramp[8] = tramp[9] = tramp[10] = tramp[11] = 0x00;
    const uint64_t resumeAddr = static_cast<uint64_t>(target + 6);
    std::memcpy(tramp + 12, &resumeAddr, 8);

    FlushInstructionCache(GetCurrentProcess(), g_hookPage, 64);
    g_origFfxDispatch = reinterpret_cast<FfxDispatchFn>(tramp);
    MemoryBarrier();

    const intptr_t disp = reinterpret_cast<intptr_t>(thunk) - static_cast<intptr_t>(target + 5);
    if (disp < INT32_MIN || disp > INT32_MAX) {
        g_origFfxDispatch = nullptr;
        return;
    }
    uint8_t patch[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const int32_t rel = static_cast<int32_t>(disp);
    std::memcpy(patch + 1, &rel, 4);
    if (AtomicPatchCode(target, patch, sizeof(patch))) {
        g_dispatchHooked.store(true, std::memory_order_release);
        FLOG("ffxDispatch (0x18DFDF4) Prepare capture hooked");
    } else {
        g_origFfxDispatch = nullptr;
    }
}

void UninstallPrepareHook(const char* reason) {
    if (!g_dispatchHooked.exchange(false, std::memory_order_acq_rel) || !g_base) return;
    const uintptr_t target = g_base + Grva(kRvaFfxDispatch);
    static const uint8_t kOrig[6] = {
        0x4C, 0x8B, 0xC2,  // mov r8, rdx
        0x48, 0x8B, 0xD1   // mov rdx, rcx
    };
    if (AtomicPatchCode(target, kOrig, sizeof(kOrig))) {
        FLOG("ffxDispatch (0x18DFDF4) Prepare capture uninstalled (%s)", reason ? reason : "disarm");
    } else {
        FLOG("ffxDispatch (0x18DFDF4) Prepare capture uninstall failed (%s)", reason ? reason : "disarm");
    }
}

bool LookupPrepareMeta(uint64_t frameID, PrepareMeta& out) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        const uint64_t s1 = g_prep.seq.load(std::memory_order_acquire);
        if (s1 & 1ull) continue;
        PrepareMeta found{};
        for (int i = 0; i < kPrepRing; ++i) {
            const PrepareMeta& m = g_prep.slots[(g_prep.head + kPrepRing - 1 - i) % kPrepRing];
            if (m.valid && m.frameID == frameID) {
                found = m;
                break;
            }
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        if (s1 == g_prep.seq.load(std::memory_order_acquire)) {
            out = found;
            return found.valid;
        }
    }
    return false;
}

// ---- DXGI format helpers (safe for TYPELESS swapchain / HUD-less / R8 UI mask resources) -----------------------------
DXGI_FORMAT ResolveSrvFormat(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
        case DXGI_FORMAT_R8_TYPELESS: return DXGI_FORMAT_R8_UNORM;
        case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_R16_UNORM;
        case DXGI_FORMAT_R32_TYPELESS: return DXGI_FORMAT_R32_FLOAT;
        default: return f;
    }
}

DXGI_FORMAT ResolveRtvFormat(DXGI_FORMAT f) {
    return ResolveSrvFormat(f);
}

// ---- HLSL Shaders (Mode A single-source warp + Mode B HUD-less / R8 UI-mask composite warp) --------------------------
const char* kHlsl = R"(
cbuffer W : register(b0) {
    float4 eyeD; float4 fD; float4 rD; float4 uD;
    float4 eyeS; float4 fS; float4 rS; float4 uS;
    float4 pivot; float4 tans;
};
Texture2D src : register(t0);
Texture2D uiSrc : register(t1);
Texture2D uiMask : register(t2);
SamplerState lin : register(s0);
SamplerState pt  : register(s1);
struct V { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
V vs_main(uint id : SV_VertexID) {
    V o; float2 t = float2((id << 1) & 2, id & 2);
    o.uv = t; o.pos = float4(t * float2(2, -2) + float2(-1, 1), 0, 1); return o;
}
float2 WarpUv(float2 uv) {
    float2 ndc = float2(uv.x * 2 - 1, 1 - uv.y * 2);
    float3 d = fD.xyz + ndc.x * tans.x * rD.xyz + ndc.y * tans.y * uD.xyz;
    float den = dot(d, fS.xyz);
    float2 suv = uv;
    if (den > 1e-4) {
        float t = dot(pivot.xyz - eyeD.xyz, fS.xyz) / den;
        if (t > 0) {
            float3 v = eyeD.xyz + t * d - eyeS.xyz;
            float z = dot(v, fS.xyz);
            if (z > 1e-3) {
                float2 s = float2(dot(v, rS.xyz) / (z * tans.x), dot(v, uS.xyz) / (z * tans.y));
                suv = float2(s.x * 0.5 + 0.5, 0.5 - s.y * 0.5);
            }
        }
    }
    return suv;
}
float4 ps_main(V i) : SV_Target {
    return src.SampleLevel(lin, WarpUv(i.uv), 0);
}
float4 ps_fg_main(V i) : SV_Target {
    float2 suv = WarpUv(i.uv);
    float4 warped = src.SampleLevel(lin, suv, 0);
    if (tans.z > 0.5) {
        float m = saturate(uiMask.SampleLevel(pt, i.uv, 0).r);
        if (m > 0.01) {
            float4 ui = uiSrc.SampleLevel(pt, i.uv, 0);
            return lerp(warped, ui, m);
        }
    }
    return warped;
}
)";

ID3DBlob* g_vs = nullptr;
ID3DBlob* g_ps = nullptr;
ID3DBlob* g_psFg = nullptr;
SRWLOCK g_shaderLock = SRWLOCK_INIT;

bool CompileShaders() {
    AcquireSRWLockExclusive(&g_shaderLock);
    const bool ready = (g_vs && g_ps && g_psFg);
    if (ready) {
        ReleaseSRWLockExclusive(&g_shaderLock);
        return true;
    }
    HMODULE m = LoadLibraryW(L"d3dcompiler_47.dll");
    using Fn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT,
                                UINT, ID3DBlob**, ID3DBlob**);
    auto fn = m ? reinterpret_cast<Fn>(GetProcAddress(m, "D3DCompile")) : nullptr;
    if (!fn) {
        ReleaseSRWLockExclusive(&g_shaderLock);
        FLOG("d3dcompiler_47.dll / D3DCompile not found - off");
        return false;
    }
    auto comp = [&](const char* entry, const char* target, ID3DBlob** out) -> bool {
        if (*out) return true;
        ID3DBlob* err = nullptr;
        HRESULT hr = fn(kHlsl, std::strlen(kHlsl), "fwarp", nullptr, nullptr, entry, target,
                        D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &err);
        if (FAILED(hr)) {
            FLOG("shader %s compile failed: %s", entry, err ? static_cast<const char*>(err->GetBufferPointer()) : "");
            Rel(err);
            return false;
        }
        Rel(err);
        return true;
    };
    const bool ok = comp("vs_main", "vs_5_0", &g_vs) && comp("ps_main", "ps_5_0", &g_ps) &&
                    comp("ps_fg_main", "ps_5_0", &g_psFg);
    ReleaseSRWLockExclusive(&g_shaderLock);
    return ok;
}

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
Ctx g_c;

void WaitIdle(Ctx& c) {
    if (c.fence && c.ev && c.fence->GetCompletedValue() < c.fenceVal &&
        SUCCEEDED(c.fence->SetEventOnCompletion(c.fenceVal, c.ev)))
        WaitForSingleObject(c.ev, 1000);
}

void Destroy(Ctx& c) {
    WaitIdle(c);
    Rel(c.scratch);
    Rel(c.pso);
    Rel(c.rs);
    Rel(c.rtv);
    Rel(c.srv);
    Rel(c.cl);
    for (auto& a : c.alloc) Rel(a);
    Rel(c.fence);
    if (c.ev) {
        CloseHandle(c.ev);
        c.ev = nullptr;
    }
    c = Ctx{};
}

bool Build(Ctx& c, ID3D12Device* dev, ID3D12CommandQueue* q) {
    c.dev = dev;
    c.q = q;
    if (!CompileShaders()) return false;
    for (auto& a : c.alloc)
        if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) return false;
    if (FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, c.alloc[0], nullptr, IID_PPV_ARGS(&c.cl))))
        return false;
    c.cl->Close();
    if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&c.fence)))) return false;
    c.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!c.ev) return false;
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = kRing;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)))) return false;
    c.rtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = 1;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.srv)))) return false;

    using SerializeFn =
        HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    auto serialize = d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    if (!serialize) return false;
    D3D12_ROOT_PARAMETER rp[2]{};
    rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp[0].Constants.ShaderRegister = 0;
    rp[0].Constants.Num32BitValues = 40;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp[1].DescriptorTable.NumDescriptorRanges = 1;
    rp[1].DescriptorTable.pDescriptorRanges = &range;
    rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC ss{};
    ss.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    ss.AddressU = ss.AddressV = ss.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    ss.MaxLOD = D3D12_FLOAT32_MAX;
    ss.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd{};
    rsd.NumParameters = 2;
    rsd.pParameters = rp;
    rsd.NumStaticSamplers = 1;
    rsd.pStaticSamplers = &ss;
    ID3DBlob* blob = nullptr;
    ID3DBlob* err = nullptr;
    HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
    Rel(err);
    if (FAILED(hr)) return false;
    hr = dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
    Rel(blob);
    if (FAILED(hr)) return false;
    c.ok = true;
    return true;
}

bool EnsurePso(Ctx& c, DXGI_FORMAT rawFmt) {
    const DXGI_FORMAT fmt = ResolveRtvFormat(rawFmt);
    if (c.pso && c.psoFmt == fmt) return true;
    WaitIdle(c);
    Rel(c.pso);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = c.rs;
    d.VS = {g_vs->GetBufferPointer(), g_vs->GetBufferSize()};
    d.PS = {g_ps->GetBufferPointer(), g_ps->GetBufferSize()};
    d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    d.SampleMask = UINT_MAX;
    d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.RasterizerState.DepthClipEnable = TRUE;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = 1;
    d.RTVFormats[0] = fmt;
    d.SampleDesc.Count = 1;
    if (FAILED(c.dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)))) {
        FLOG("pipeline for format %d failed - off", (int)fmt);
        return false;
    }
    c.psoFmt = fmt;
    return true;
}

bool EnsureScratch(Ctx& c, const D3D12_RESOURCE_DESC& bd) {
    if (c.scratch && c.sw == (UINT)bd.Width && c.sh == bd.Height && c.sfmt == bd.Format) return true;
    WaitIdle(c);
    Rel(c.scratch);
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = bd.Width;
    rd.Height = bd.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = bd.Format;
    rd.SampleDesc.Count = 1;
    if (FAILED(c.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                              D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                              IID_PPV_ARGS(&c.scratch)))) {
        FLOG("scratch %llux%u format %d failed - off", (unsigned long long)bd.Width, bd.Height, (int)bd.Format);
        return false;
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = ResolveSrvFormat(bd.Format);
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    c.dev->CreateShaderResourceView(c.scratch, &sd, c.srv->GetCPUDescriptorHandleForHeapStart());
    c.sw = (UINT)bd.Width;
    c.sh = bd.Height;
    c.sfmt = bd.Format;
    FLOG("scratch %ux%u format %d ready", c.sw, c.sh, (int)c.sfmt);
    return true;
}

// ---- Mode A stats + #192773 QPC cost timing --------------------------------------------------------------------------
struct Win {
    int64_t start = 0;
    uint32_t presents = 0, warped = 0, noPose = 0, same = 0, cut = 0, badLens = 0, gated = 0;
    double sumDeg = 0, maxDeg = 0;
    uint32_t logged = 0;
};
Win g_w;

constexpr int kParts = 9, kSamples = 8192;
const char* kPartName[kParts] = {"total(warped)", "pose", "setup+GetBuffer", "slot wait", "record",
                                 "ExecuteCommandLists", "Signal", "total(identity)", "RTV"};
struct Cost {
    uint32_t n[kParts] = {};
    int64_t sum[kParts] = {}, max[kParts] = {};
    int32_t smp[kParts][kSamples];
    uint32_t waits = 0;
};
Cost* g_cost = nullptr;

void CostAdd(int part, int64_t d) {
    if (!g_cost || d < 0) return;
    Cost& c = *g_cost;
    if (c.n[part] < (uint32_t)kSamples) c.smp[part][c.n[part]] = (int32_t)(std::min<int64_t>)(d, INT32_MAX);
    ++c.n[part];
    c.sum[part] += d;
    if (d > c.max[part]) c.max[part] = d;
}

void CostLog() {
    if (!g_cost) return;
    Cost& c = *g_cost;
    const double us = 1e6 / (double)g_freq;
    for (int i = 0; i < kParts; ++i) {
        if (!c.n[i]) continue;
        const uint32_t m = (std::min<uint32_t>)(c.n[i], kSamples);
        std::sort(c.smp[i], c.smp[i] + m);
        const uint32_t k99 = (std::min<uint32_t>)(m - 1, (uint32_t)(m * 0.99));
        FLOG("30 s cost %-20s n %u avg %.1f us p50 %.1f p99 %.1f max %.1f us", kPartName[i], c.n[i],
             c.sum[i] * us / c.n[i], c.smp[i][m / 2] * us, c.smp[i][k99] * us, c.max[i] * us);
    }
    FLOG("30 s cost slot fence waits %u", c.waits);
    *g_cost = Cost{};
}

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
GameCopyRing g_copy;

void WaitCopyIdle(GameCopyRing& r) {
    if (r.fence && r.ev && r.fence->GetCompletedValue() < r.fenceVal &&
        SUCCEEDED(r.fence->SetEventOnCompletion(r.fenceVal, r.ev)))
        WaitForSingleObject(r.ev, 1000);
}

void DestroyCopyRing(GameCopyRing& r) {
    AcquireSRWLockExclusive(&r.lock);
    WaitCopyIdle(r);
    for (auto& s : r.slots) {
        s.hasHudless.store(false, std::memory_order_release);
        s.hasUiMask.store(false, std::memory_order_release);
        s.frameID.store(UINT64_MAX, std::memory_order_release);
        Rel(s.hudless);
        Rel(s.uiMask);
        s.hudW = s.hudH = s.maskW = s.maskH = 0;
        s.hudFmt = s.maskFmt = DXGI_FORMAT_UNKNOWN;
    }
    Rel(r.cl);
    for (auto& a : r.alloc) Rel(a);
    Rel(r.fence);
    if (r.ev) {
        CloseHandle(r.ev);
        r.ev = nullptr;
    }
    r.dev = nullptr;
    r.q = nullptr;
    r.fenceVal = 0;
    for (auto& v : r.slotVal) v = 0;
    r.submitIdx = 0;
    r.ok = false;
    ReleaseSRWLockExclusive(&r.lock);
}

bool EnsureCopyRing(GameCopyRing& r, ID3D12Device* dev, ID3D12CommandQueue* q) {
    if (r.dead) return false;
    if (r.ok && r.dev == dev && r.q == q) return true;
    DestroyCopyRing(r);
    AcquireSRWLockExclusive(&r.lock);
    bool built = false;
    do {
        r.dev = dev;
        r.q = q;
        for (auto& a : r.alloc)
            if (FAILED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)))) break;
        if (!r.alloc[kRing - 1]) break;
        if (FAILED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, r.alloc[0], nullptr, IID_PPV_ARGS(&r.cl))))
            break;
        r.cl->Close();
        if (FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&r.fence)))) break;
        r.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!r.ev) break;
        r.ok = true;
        g_fgHasGpu.store(true, std::memory_order_release);
        built = true;
    } while (false);
    ReleaseSRWLockExclusive(&r.lock);
    if (!built) {
        DestroyCopyRing(r);
        r.dead = true;
        FLOG("FG copy ring build failed - UI split disabled (using FI output fallback)");
    }
    return built;
}

// Safely validate whether a game FfxApiResource.resource pointer is a direct ID3D12Resource* or an engine texture
// wrapper with ID3D12Resource* at [tex+0x10] (notes/framewarp-fgon-192430.md §2 & §5 item 2).
// Returns an AddRef'd ID3D12Resource* on success (caller must Release).
bool TryQueryD3D12Resource(void* candidate, ID3D12Resource** outRes) {
    *outRes = nullptr;
    if (!candidate || reinterpret_cast<uintptr_t>(candidate) < 0x10000) return false;
    __try {
        void* vt = *reinterpret_cast<void* const*>(candidate);
        if (!vt || reinterpret_cast<uintptr_t>(vt) < 0x10000) return false;
        IUnknown* unk = reinterpret_cast<IUnknown*>(candidate);
        ID3D12Resource* res = nullptr;
        if (SUCCEEDED(unk->QueryInterface(IID_PPV_ARGS(&res))) && res) {
            *outRes = res;
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

bool ExtractGameD3D12Resource(void* rawPtr, ID3D12Device* expectedDev, ID3D12Resource** outRes, bool* outViaWrapper,
                              D3D12_RESOURCE_DESC* outDesc) {
    *outRes = nullptr;
    *outViaWrapper = false;
    if (!rawPtr || reinterpret_cast<uintptr_t>(rawPtr) < 0x10000) return false;
    ID3D12Resource* res = nullptr;
    bool viaWrap = false;
    if (!TryQueryD3D12Resource(rawPtr, &res)) {
        void* inner = nullptr;
        if (!Rd(reinterpret_cast<uintptr_t>(rawPtr) + 0x10, &inner, 8) || !TryQueryD3D12Resource(inner, &res))
            return false;
        viaWrap = true;
    }
    ID3D12Device* rDev = nullptr;
    const bool sameDev = SUCCEEDED(res->GetDevice(IID_PPV_ARGS(&rDev))) && rDev == expectedDev;
    if (rDev) rDev->Release();
    if (!sameDev) {
        res->Release();
        return false;
    }
    const D3D12_RESOURCE_DESC d = res->GetDesc();
    if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Width < 64 || d.Height < 64 ||
        d.SampleDesc.Count != 1 || d.Format == DXGI_FORMAT_UNKNOWN) {
        res->Release();
        return false;
    }
    *outRes = res;
    *outViaWrapper = viaWrap;
    *outDesc = d;
    return true;
}

bool EnsureCopyTex(ID3D12Device* dev, ID3D12Resource*& tex, uint32_t& curW, uint32_t& curH, DXGI_FORMAT& curFmt,
                   const D3D12_RESOURCE_DESC& srcDesc) {
    if (tex && curW == (uint32_t)srcDesc.Width && curH == srcDesc.Height && curFmt == srcDesc.Format) return true;
    Rel(tex);
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = srcDesc.Width;
    rd.Height = srcDesc.Height;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = srcDesc.Format;
    rd.SampleDesc.Count = 1;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&tex)))) {
        curW = curH = 0;
        curFmt = DXGI_FORMAT_UNKNOWN;
        return false;
    }
    curW = (uint32_t)srcDesc.Width;
    curH = srcDesc.Height;
    curFmt = srcDesc.Format;
    return true;
}

void CopyGameResourcesOnGameQueue(ID3D12Device* dev, ID3D12CommandQueue* gameQ, uint64_t frameID,
                                  uintptr_t fgDescAddr) {
    if (!g_cfg.uiSplit || g_copy.dead || !dev || !gameQ) return;
    FfxApiResource hudDesc{}, maskDesc{};
    if (!Rd(fgDescAddr + kOffFgHudless, &hudDesc, sizeof(hudDesc))) return;
    Rd(fgDescAddr + kOffFgUiMask, &maskDesc, sizeof(maskDesc));

    ID3D12Resource* hudRes = nullptr;
    ID3D12Resource* maskRes = nullptr;
    bool hudWrap = false, maskWrap = false;
    D3D12_RESOURCE_DESC hudRd{}, maskRd{};
    const bool haveHud = ExtractGameD3D12Resource(hudDesc.resource, dev, &hudRes, &hudWrap, &hudRd);
    const bool haveMask = ExtractGameD3D12Resource(maskDesc.resource, dev, &maskRes, &maskWrap, &maskRd);

    if (!g_copy.loggedTexProbe && (haveHud || haveMask)) {
        g_copy.loggedTexProbe = true;
        // Also verify §5 item 2: whether [CGraphicsDevice 0x45BA588]+0x7748 matches desc+0xA0 UI mask.
        uintptr_t gfxDev = 0;
        void* gfxMaskPtr = nullptr;
        if (Rd(g_base + Grva(kRvaGfxDevice), &gfxDev, 8) && gfxDev >= 0x10000)
            Rd(gfxDev + kOffGfxUiMask, &gfxMaskPtr, 8);
        FLOG("FG tex probe: hudless=%p(%s %llux%u fmt=%d ffxSt=0x%X) uiMask=%p(%s %llux%u fmt=%d ffxSt=0x%X) "
             "gfxDev+7748=%p match=%d",
             hudRes, hudWrap ? "wrap+10" : "direct", (unsigned long long)hudRd.Width, hudRd.Height, (int)hudRd.Format,
             hudDesc.state, maskRes, maskWrap ? "wrap+10" : "direct", (unsigned long long)maskRd.Width, maskRd.Height,
             (int)maskRd.Format, maskDesc.state, gfxMaskPtr, (gfxMaskPtr == maskDesc.resource) ? 1 : 0);
    }

    if (!haveHud && !haveMask) {
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    if (!EnsureCopyRing(g_copy, dev, gameQ)) {
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    const int ringSlot = (int)(frameID % (uint64_t)kCopyRing);
    CopySlot& s = g_copy.slots[ringSlot];
    const bool needAlloc =
        (haveHud && (!s.hudless || s.hudW != (uint32_t)hudRd.Width || s.hudH != hudRd.Height || s.hudFmt != hudRd.Format)) ||
        (haveMask && (!s.uiMask || s.maskW != (uint32_t)maskRd.Width || s.maskH != maskRd.Height || s.maskFmt != maskRd.Format));

    if (needAlloc) {
        AcquireSRWLockExclusive(&g_copy.lock);
        WaitCopyIdle(g_copy);
        if (haveHud) EnsureCopyTex(dev, s.hudless, s.hudW, s.hudH, s.hudFmt, hudRd);
        if (haveMask) EnsureCopyTex(dev, s.uiMask, s.maskW, s.maskH, s.maskFmt, maskRd);
        ReleaseSRWLockExclusive(&g_copy.lock);
    }

    const bool copyHud = haveHud && s.hudless != nullptr;
    const bool copyMask = haveMask && s.uiMask != nullptr;
    if (!copyHud && !copyMask) {
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    const int aSlot = (int)(g_copy.submitIdx % kRing);
    if (g_copy.fence->GetCompletedValue() < g_copy.slotVal[aSlot]) {
        if (FAILED(g_copy.fence->SetEventOnCompletion(g_copy.slotVal[aSlot], g_copy.ev)) ||
            WaitForSingleObject(g_copy.ev, 20) != WAIT_OBJECT_0) {
            Rel(hudRes);
            Rel(maskRes);
            return;  // game queue far behind: skip copy this frame, presenter falls back cleanly
        }
    }

    // Mark slot in-progress before recording
    s.hasHudless.store(false, std::memory_order_release);
    s.hasUiMask.store(false, std::memory_order_release);

    if (FAILED(g_copy.alloc[aSlot]->Reset()) || FAILED(g_copy.cl->Reset(g_copy.alloc[aSlot], nullptr))) {
        g_copy.dead = true;
        Rel(hudRes);
        Rel(maskRes);
        return;
    }

    D3D12_RESOURCE_BARRIER pre[4]{};
    D3D12_RESOURCE_BARRIER post[4]{};
    UINT nPre = 0, nPost = 0;
    auto pushB = [](D3D12_RESOURCE_BARRIER* arr, UINT& n, ID3D12Resource* res, D3D12_RESOURCE_STATES before,
                    D3D12_RESOURCE_STATES after) {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER& b = arr[n++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
    };

    const D3D12_RESOURCE_STATES hudEntry = static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(hudDesc.state));
    const D3D12_RESOURCE_STATES maskEntry = static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(maskDesc.state));

    if (copyHud) {
        pushB(pre, nPre, hudRes, hudEntry, D3D12_RESOURCE_STATE_COPY_SOURCE);
        pushB(pre, nPre, s.hudless, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        pushB(post, nPost, hudRes, D3D12_RESOURCE_STATE_COPY_SOURCE, hudEntry);
        pushB(post, nPost, s.hudless, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    if (copyMask) {
        pushB(pre, nPre, maskRes, maskEntry, D3D12_RESOURCE_STATE_COPY_SOURCE);
        pushB(pre, nPre, s.uiMask, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        pushB(post, nPost, maskRes, D3D12_RESOURCE_STATE_COPY_SOURCE, maskEntry);
        pushB(post, nPost, s.uiMask, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    if (nPre) g_copy.cl->ResourceBarrier(nPre, pre);
    if (copyHud) g_copy.cl->CopyResource(s.hudless, hudRes);
    if (copyMask) g_copy.cl->CopyResource(s.uiMask, maskRes);
    if (nPost) g_copy.cl->ResourceBarrier(nPost, post);

    if (SUCCEEDED(g_copy.cl->Close())) {
        ID3D12CommandList* lists[1] = {g_copy.cl};
        gameQ->ExecuteCommandLists(1, lists);
        if (SUCCEEDED(gameQ->Signal(g_copy.fence, ++g_copy.fenceVal))) {
            g_copy.slotVal[aSlot] = g_copy.fenceVal;
            ++g_copy.submitIdx;
            // Ordered before InterpolationFence on gameQ, so presenter's Wait(InterpolationFence) makes this visible!
            s.frameID.store(frameID, std::memory_order_release);
            s.hasHudless.store(copyHud, std::memory_order_release);
            s.hasUiMask.store(copyMask, std::memory_order_release);
        }
    }
    Rel(hudRes);
    Rel(maskRes);
}

// ---- Mode B: Presenter-Owned D3D12 Pipeline (NO swapchain refs, NO command queue ops, NO blocking locks!) ------------
struct FgGpuCtx {
    ID3D12Device* dev = nullptr;
    ID3D12RootSignature* rs = nullptr;
    ID3D12PipelineState* pso = nullptr;
    DXGI_FORMAT psoFmt = DXGI_FORMAT_UNKNOWN;
    ID3D12DescriptorHeap* rtv = nullptr;
    ID3D12DescriptorHeap* srv = nullptr;
    UINT rtvInc = 0;
    UINT srvInc = 0;
    uint64_t slot = 0;
    bool ok = false;
};
FgGpuCtx g_fg;

void DestroyFgGpu(FgGpuCtx& c) {
    Rel(c.pso);
    Rel(c.rs);
    Rel(c.rtv);
    Rel(c.srv);
    c = FgGpuCtx{};
}

bool EnsureFgGpu(FgGpuCtx& c, ID3D12Device* dev, DXGI_FORMAT rawRtvFmt) {
    const DXGI_FORMAT rtvFmt = ResolveRtvFormat(rawRtvFmt);
    if (c.ok && c.dev == dev && c.pso && c.psoFmt == rtvFmt) return true;
    if (c.dev != dev) DestroyFgGpu(c);
    if (!CompileShaders()) return false;

    if (!c.ok) {
        c.dev = dev;
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = kFgDescSlots;
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.rtv)))) {
            DestroyFgGpu(c);
            return false;
        }
        c.rtvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = kFgDescSlots * 3;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&c.srv)))) {
            DestroyFgGpu(c);
            return false;
        }
        c.srvInc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        using SerializeFn =
            HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
        HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
        auto serialize =
            d3d12 ? reinterpret_cast<SerializeFn>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
        if (!serialize) {
            DestroyFgGpu(c);
            return false;
        }

        D3D12_ROOT_PARAMETER rp[2]{};
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rp[0].Constants.ShaderRegister = 0;
        rp[0].Constants.Num32BitValues = 40;
        rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_DESCRIPTOR_RANGE range{};
        range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        range.NumDescriptors = 3;  // t0=warpSrc, t1=uiSrc, t2=uiMask
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[1].DescriptorTable.NumDescriptorRanges = 1;
        rp[1].DescriptorTable.pDescriptorRanges = &range;
        rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_STATIC_SAMPLER_DESC ss[2]{};
        ss[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        ss[0].AddressU = ss[0].AddressV = ss[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        ss[0].MaxLOD = D3D12_FLOAT32_MAX;
        ss[0].ShaderRegister = 0;
        ss[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        ss[1].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
        ss[1].AddressU = ss[1].AddressV = ss[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        ss[1].MaxLOD = D3D12_FLOAT32_MAX;
        ss[1].ShaderRegister = 1;
        ss[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsd{};
        rsd.NumParameters = 2;
        rsd.pParameters = rp;
        rsd.NumStaticSamplers = 2;
        rsd.pStaticSamplers = ss;

        ID3DBlob* blob = nullptr;
        ID3DBlob* err = nullptr;
        HRESULT hr = serialize(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err);
        Rel(err);
        if (FAILED(hr)) {
            DestroyFgGpu(c);
            return false;
        }
        hr = dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&c.rs));
        Rel(blob);
        if (FAILED(hr)) {
            DestroyFgGpu(c);
            return false;
        }
        c.ok = true;
        g_fgHasGpu.store(true, std::memory_order_release);
    }

    if (!c.pso || c.psoFmt != rtvFmt) {
        Rel(c.pso);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.pRootSignature = c.rs;
        d.VS = {g_vs->GetBufferPointer(), g_vs->GetBufferSize()};
        d.PS = {g_psFg->GetBufferPointer(), g_psFg->GetBufferSize()};
        d.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        d.SampleMask = UINT_MAX;
        d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        d.RasterizerState.DepthClipEnable = TRUE;
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        d.NumRenderTargets = 1;
        d.RTVFormats[0] = rtvFmt;
        d.SampleDesc.Count = 1;
        if (FAILED(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&c.pso)))) {
            FLOG("FG pipeline for format %d failed", (int)rtvFmt);
            return false;
        }
        c.psoFmt = rtvFmt;
    }
    return true;
}

// Fallback A: bit-exact copy matching stock FfxFiRecordCompositionPass (0x3780B48..0x3780BD1).
void RecordFallbackCopy(ID3D12GraphicsCommandList* cl, ID3D12Resource* src, D3D12_RESOURCE_STATES srcEntry,
                        ID3D12Resource* dst, D3D12_RESOURCE_STATES dstEntry) {
    if (!cl || !src || !dst) return;
    D3D12_RESOURCE_BARRIER pre[2]{};
    D3D12_RESOURCE_BARRIER post[2]{};
    UINT nPre = 0, nPost = 0;
    auto pushB = [](D3D12_RESOURCE_BARRIER* arr, UINT& n, ID3D12Resource* res, D3D12_RESOURCE_STATES before,
                    D3D12_RESOURCE_STATES after) {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER& b = arr[n++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
    };
    pushB(pre, nPre, src, srcEntry, D3D12_RESOURCE_STATE_COPY_SOURCE);
    pushB(pre, nPre, dst, dstEntry, D3D12_RESOURCE_STATE_COPY_DEST);
    pushB(post, nPost, src, D3D12_RESOURCE_STATE_COPY_SOURCE, srcEntry);
    pushB(post, nPost, dst, D3D12_RESOURCE_STATE_COPY_DEST, dstEntry);
    if (nPre) cl->ResourceBarrier(nPre, pre);
    cl->CopyResource(dst, src);
    if (nPost) cl->ResourceBarrier(nPost, post);
}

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
FgStats g_fgSt;

void LogFgFirstFrameOnce(const FfxCallbackDescFrameGenerationPresent* d, ID3D12Resource* src,
                         const D3D12_RESOURCE_DESC& srcRd, ID3D12Resource* dst, const D3D12_RESOURCE_DESC& dstRd,
                         bool haveHudless, bool haveUiMask) {
    bool& flag = d->isGeneratedFrame ? g_fgSt.loggedGen : g_fgSt.loggedReal;
    if (flag) return;
    flag = true;
    PrepareMeta pm{};
    const bool hasPrep = LookupPrepareMeta(d->frameID, pm);
    FLOG("FG-on first %s frame: tid=%lu frameID=%llu (parity=%llu) src=%p(%llux%u fmt=%d ffxSt=0x%X->d3d=0x%X) "
         "out=%p(%llux%u fmt=%d ffxSt=0x%X->d3d=0x%X) ui=%p(st=0x%X) ringHudless=%d ringMask=%d prep=%d",
         d->isGeneratedFrame ? "GEN" : "REAL", (unsigned long)GetCurrentThreadId(), (unsigned long long)d->frameID,
         (unsigned long long)(d->frameID & 1ull), src, (unsigned long long)srcRd.Width, srcRd.Height, (int)srcRd.Format,
         d->currentBackBuffer.state, FfxStateToD3D12Bits(d->currentBackBuffer.state), dst,
         (unsigned long long)dstRd.Width, dstRd.Height, (int)dstRd.Format, d->outputSwapChainBuffer.state,
         FfxStateToD3D12Bits(d->outputSwapChainBuffer.state), d->currentUI.resource, d->currentUI.state,
         haveHudless ? 1 : 0, haveUiMask ? 1 : 0, hasPrep ? 1 : 0);
}

void WarpFgPresentBody(FfxCallbackDescFrameGenerationPresent* d) {
    if (!d || !d->commandList || !d->device) return;
    ID3D12Device* dev = static_cast<ID3D12Device*>(d->device);
    ID3D12GraphicsCommandList* cl = static_cast<ID3D12GraphicsCommandList*>(d->commandList);
    ID3D12Resource* src = static_cast<ID3D12Resource*>(d->currentBackBuffer.resource);
    ID3D12Resource* dst = static_cast<ID3D12Resource*>(d->outputSwapChainBuffer.resource);
    if (!src || !dst) return;

    const D3D12_RESOURCE_STATES srcEntry =
        static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->currentBackBuffer.state));
    const D3D12_RESOURCE_STATES dstEntry =
        static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->outputSwapChainBuffer.state));

    const int curMode = g_mode.load(std::memory_order_acquire);
    if (g_fgFaulted.load(std::memory_order_acquire) || curMode == 0 || !g_cfg.fgOn ||
        !g_fgArmed.load(std::memory_order_acquire)) {
        RecordFallbackCopy(cl, src, srcEntry, dst, dstEntry);
        return;
    }

    const int64_t t0 = Qpc();
    const D3D12_RESOURCE_DESC srcRd = src->GetDesc();
    const D3D12_RESOURCE_DESC dstRd = dst->GetDesc();

    if (!g_fgSt.winStart) g_fgSt.winStart = t0;
    ++g_fgSt.calls;
    if (d->isGeneratedFrame) ++g_fgSt.genCalls;
    else ++g_fgSt.realCalls;
    if (g_fgSt.lastFrameId != UINT64_MAX && d->frameID < g_fgSt.lastFrameId) ++g_fgSt.nonMonoId;
    g_fgSt.lastFrameId = d->frameID;

    // Non-blocking shared check for game-queue HUD-less + R8 UI mask ring copies
    bool copyLocked = false;
    ID3D12Resource* ringHudless = nullptr;
    ID3D12Resource* ringUiMask = nullptr;
    if (g_cfg.uiSplit && g_copy.ok && TryAcquireSRWLockShared(&g_copy.lock)) {
        copyLocked = true;
        const int rSlot = (int)(d->frameID % (uint64_t)kCopyRing);
        const CopySlot& cs = g_copy.slots[rSlot];
        if (cs.frameID.load(std::memory_order_acquire) == d->frameID) {
            if (cs.hasHudless.load(std::memory_order_acquire) && cs.hudless &&
                cs.hudW == (uint32_t)srcRd.Width && cs.hudH == srcRd.Height) {
                ringHudless = cs.hudless;
            }
            if (cs.hasUiMask.load(std::memory_order_acquire) && cs.uiMask &&
                cs.maskW == (uint32_t)srcRd.Width && cs.maskH == srcRd.Height) {
                ringUiMask = cs.uiMask;
            }
        }
    }

    LogFgFirstFrameOnce(d, src, srcRd, dst, dstRd, ringHudless != nullptr, ringUiMask != nullptr);

    auto finishStats = [&]() {
        const double cpuUs = (double)(Qpc() - t0) * 1e6 / (double)g_freq;
        g_fgSt.sumCpuUs += cpuUs;
        if (cpuUs > g_fgSt.maxCpuUs) g_fgSt.maxCpuUs = cpuUs;
        if (Secs(t0 - g_fgSt.winStart) >= 30.0) {
            const uint32_t totWarp = g_fgSt.warpedGen + g_fgSt.warpedReal;
            FLOG("FG 30 s: calls %u (gen %u real %u) warped %u (gen %u real %u, avg %.2f max %.2f deg) "
                 "uiSplit %u hudless %u pred %u | copy: mode2=%u gated=%u dead=%u cut=%u noPose=%u badLens=%u fb=%u "
                 "nonMono=%u | cb cpu avg %.1f max %.1f us",
                 g_fgSt.calls, g_fgSt.genCalls, g_fgSt.realCalls, totWarp, g_fgSt.warpedGen, g_fgSt.warpedReal,
                 totWarp ? g_fgSt.sumDeg / totWarp : 0.0, g_fgSt.maxDeg, g_fgSt.uiSplitUsed, g_fgSt.hudlessUsed,
                 g_fgSt.predUsed, g_fgSt.copyMode2, g_fgSt.copyGated, g_fgSt.copyDeadzone, g_fgSt.copyCut,
                 g_fgSt.copyNoPose, g_fgSt.copyBadLens, g_fgSt.copyFallback, g_fgSt.nonMonoId,
                 g_fgSt.calls ? g_fgSt.sumCpuUs / g_fgSt.calls : 0.0, g_fgSt.maxCpuUs);
            const bool lg = g_fgSt.loggedGen, lr = g_fgSt.loggedReal;
            const uint64_t lfid = g_fgSt.lastFrameId;
            g_fgSt = FgStats{};
            g_fgSt.winStart = t0;
            g_fgSt.loggedGen = lg;
            g_fgSt.loggedReal = lr;
            g_fgSt.lastFrameId = lfid;
        }
    };

    // Mode 2: identity diagnostic pass (clean bit-exact copy matching 0x3780B48)
    if (curMode == 2) {
        RecordFallbackCopy(cl, src, srcEntry, dst, dstEntry);
        ++g_fgSt.copyMode2;
        if (copyLocked) ReleaseSRWLockShared(&g_copy.lock);
        finishStats();
        return;
    }

    // Resolve absolute source pose R_src (midpoint R_src_mid for generated frame, R_src for held real frame)
    // and latest destination pose R_dst (live camera + optional gated right-stick turn-rate prediction).
    const bool gated = IsGatedOff();
    FgPoseSnapshot snap{};
    const bool gotSnap = SharedReadForFg(d->frameID, d->isGeneratedFrame, g_cfg.maxDeg, snap);
    Pose live{};
    const bool gotLive = ReadPose(live, t0);
    Pose dstPose = gotLive ? live : (snap.haveNewest ? snap.newest : Pose{});

    bool usedPred = false;
    if (!gated && gotSnap && dstPose.valid && g_cfg.predict) {
        const uint64_t nowMs = GetTickCount64();
        int rx = 0, ry = 0;
        uint64_t sAt = 0;
        menu::LastRightStick(&rx, &ry, &sAt);
        if (sAt && nowMs - sAt <= 200ull) {
            float leadSec = 0.f;
            if (d->isGeneratedFrame) {
                // Mid-pair generated frame: if logic hasn't ticked ahead yet, predict half a real frame forward.
                leadSec = (snap.haveNewest && dstPose.tick == snap.newest.tick)
                              ? std::clamp((float)(0.5 * snap.avgRealFrameSec), 0.f, 0.025f)
                              : std::clamp((float)Secs(t0 - dstPose.at), 0.f, 0.012f);
            } else {
                leadSec = std::clamp((float)Secs(t0 - dstPose.at), 0.f, 0.012f);
            }
            const float maxPredDeg = (std::min)(g_cfg.maxDeg * 0.5f, 6.f);
            dstPose = snap.predictor.Predict(dstPose, rx, ry, leadSec, maxPredDeg, gated, &usedPred);
        }
    }

    // Real frame uses HUD-less color copy as warp source + original backbuffer for unwarped UI pixels;
    // Generated frame warps FI output (interpolated animation) + keeps unwarped UI via R8 UI mask.
    const bool useHudless = (!d->isGeneratedFrame && ringHudless != nullptr && ringUiMask != nullptr);
    const bool hasUiMask = (ringUiMask != nullptr);

    const WarpEval ev = EvaluateWarp(snap.haveSrc ? snap.src : Pose{}, dstPose, (uint32_t)dstRd.Width, dstRd.Height,
                                     g_cfg.maxDeg, g_cfg.flip, gated, hasUiMask, useHudless);

    bool fgLocked = false;
    if (ev.decision == WarpDecision::kWarp && TryAcquireSRWLockShared(&g_fgLock)) {
        fgLocked = true;
    }

    if (ev.decision != WarpDecision::kWarp || !fgLocked || !g_fgArmed.load(std::memory_order_acquire) ||
        !EnsureFgGpu(g_fg, dev, dstRd.Format)) {
        if (fgLocked) ReleaseSRWLockShared(&g_fgLock);
        RecordFallbackCopy(cl, src, srcEntry, dst, dstEntry);
        switch (ev.decision) {
            case WarpDecision::kGated: ++g_fgSt.copyGated; break;
            case WarpDecision::kDeadzone: ++g_fgSt.copyDeadzone; break;
            case WarpDecision::kCut: ++g_fgSt.copyCut; break;
            case WarpDecision::kBadLens: ++g_fgSt.copyBadLens; break;
            case WarpDecision::kNoPose: ++g_fgSt.copyNoPose; break;
            default: ++g_fgSt.copyFallback; break;
        }
        if (copyLocked) ReleaseSRWLockShared(&g_copy.lock);
        finishStats();
        return;
    }

    // Record Mode B warp pass into FFX's open PresentQueue command list (never Close/Execute/Signal/Present!).
    ID3D12Resource* warpSrcTex = useHudless ? ringHudless : src;
    ID3D12Resource* maskTex = hasUiMask ? ringUiMask : src;  // valid binding even when tans.z == 0

    const UINT slotIdx = (UINT)(g_fg.slot++ % kFgDescSlots);
    D3D12_CPU_DESCRIPTOR_HANDLE rtvCpu = g_fg.rtv->GetCPUDescriptorHandleForHeapStart();
    rtvCpu.ptr += (SIZE_T)slotIdx * g_fg.rtvInc;
    D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format = ResolveRtvFormat(dstRd.Format);
    rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    dev->CreateRenderTargetView(dst, &rtvDesc, rtvCpu);

    D3D12_CPU_DESCRIPTOR_HANDLE srvCpu = g_fg.srv->GetCPUDescriptorHandleForHeapStart();
    srvCpu.ptr += (SIZE_T)(slotIdx * 3) * g_fg.srvInc;
    D3D12_GPU_DESCRIPTOR_HANDLE srvGpu = g_fg.srv->GetGPUDescriptorHandleForHeapStart();
    srvGpu.ptr += (UINT64)(slotIdx * 3) * g_fg.srvInc;

    auto mkSrv = [&](ID3D12Resource* tex, DXGI_FORMAT fmt, UINT offset) {
        D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = ResolveSrvFormat(fmt);
        sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sd.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE h = srvCpu;
        h.ptr += (SIZE_T)offset * g_fg.srvInc;
        dev->CreateShaderResourceView(tex, &sd, h);
    };
    mkSrv(warpSrcTex, useHudless ? warpSrcTex->GetDesc().Format : srcRd.Format, 0);
    mkSrv(src, srcRd.Format, 1);
    mkSrv(maskTex, hasUiMask ? maskTex->GetDesc().Format : srcRd.Format, 2);

    D3D12_RESOURCE_BARRIER pre[2]{};
    D3D12_RESOURCE_BARRIER post[2]{};
    UINT nPre = 0, nPost = 0;
    auto pushB = [](D3D12_RESOURCE_BARRIER* arr, UINT& n, ID3D12Resource* res, D3D12_RESOURCE_STATES before,
                    D3D12_RESOURCE_STATES after) {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER& b = arr[n++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
    };
    // Note: ringHudless and ringUiMask are ALREADY in PIXEL_SHADER_RESOURCE (ordered before InterpolationFence).
    pushB(pre, nPre, src, srcEntry, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    pushB(pre, nPre, dst, dstEntry, D3D12_RESOURCE_STATE_RENDER_TARGET);
    pushB(post, nPost, src, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, srcEntry);
    pushB(post, nPost, dst, D3D12_RESOURCE_STATE_RENDER_TARGET, dstEntry);

    if (nPre) cl->ResourceBarrier(nPre, pre);
    cl->SetPipelineState(g_fg.pso);
    cl->SetGraphicsRootSignature(g_fg.rs);
    ID3D12DescriptorHeap* heaps[1] = {g_fg.srv};
    cl->SetDescriptorHeaps(1, heaps);
    cl->SetGraphicsRootDescriptorTable(1, srvGpu);
    cl->SetGraphicsRoot32BitConstants(0, 40, ev.cb.k, 0);
    D3D12_VIEWPORT vp{0.f, 0.f, (float)dstRd.Width, (float)dstRd.Height, 0.f, 1.f};
    D3D12_RECT sr{0, 0, (LONG)dstRd.Width, (LONG)dstRd.Height};
    cl->RSSetViewports(1, &vp);
    cl->RSSetScissorRects(1, &sr);
    cl->OMSetRenderTargets(1, &rtvCpu, FALSE, nullptr);
    cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cl->DrawInstanced(3, 1, 0, 0);
    if (nPost) cl->ResourceBarrier(nPost, post);
    g_lastFgGpuUseQpc.store(Qpc(), std::memory_order_release);
    ReleaseSRWLockShared(&g_fgLock);

    if (d->isGeneratedFrame) ++g_fgSt.warpedGen;
    else ++g_fgSt.warpedReal;
    if (hasUiMask) ++g_fgSt.uiSplitUsed;
    if (useHudless) ++g_fgSt.hudlessUsed;
    if (usedPred) ++g_fgSt.predUsed;
    g_fgSt.sumDeg += ev.angleDeg;
    g_fgSt.maxDeg = (std::max)(g_fgSt.maxDeg, (double)ev.angleDeg);

    if (copyLocked) ReleaseSRWLockShared(&g_copy.lock);
    finishStats();
}

void WarpFgPresentFallbackOnly(FfxCallbackDescFrameGenerationPresent* d) {
    __try {
        if (!d || !d->commandList || !d->currentBackBuffer.resource || !d->outputSwapChainBuffer.resource) return;
        RecordFallbackCopy(static_cast<ID3D12GraphicsCommandList*>(d->commandList),
                           static_cast<ID3D12Resource*>(d->currentBackBuffer.resource),
                           static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->currentBackBuffer.state)),
                           static_cast<ID3D12Resource*>(d->outputSwapChainBuffer.resource),
                           static_cast<D3D12_RESOURCE_STATES>(FfxStateToD3D12Bits(d->outputSwapChainBuffer.state)));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

extern "C" int32_t WarpFgPresent(FfxCallbackDescFrameGenerationPresent* d, void* /*userCtx*/) {
    DWORD faultCode = 0;
    __try {
        WarpFgPresentBody(d);
    } __except (faultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        if (!g_fgFaulted.exchange(true, std::memory_order_acq_rel)) {
            FLOG("FG-on callback faulted 0x%08lX - one-way fallback to bit-exact copy", (unsigned long)faultCode);
        }
        WarpFgPresentFallbackOnly(d);
    }
    return kFfxApiReturnOk;
}

uint32_t g_warpCtxMagic = 0x46575250u;  // 'FWRP'

int ReadFrameGenSetting() {
    if (!g_base) return 0;
    int fg = 0;
    return Rd(g_base + Grva(kRvaFrameGen), &fg, 4) ? fg : 0;
}

bool HasLiveFfxFgCtx() {
    if (!g_base) return false;
    uintptr_t fgCtx = 0;
    return Rd(g_base + Grva(kRvaFfxFgCtx), &fgCtx, 8) && fgCtx >= 0x10000;
}

FgHookAction QueryFgHookAction(uintptr_t fgDesc) {
    const int curMode = g_mode.load(std::memory_order_acquire);
    const bool faulted = g_fgFaulted.load(std::memory_order_acquire);
    const int fgSetting = ReadFrameGenSetting();
    const bool hasCtx = HasLiveFfxFgCtx();
    uint8_t fgEnabled = 0;
    uintptr_t scPtr = 0;
    const bool enabledOk = Rd(fgDesc + kOffFgEnabled, &fgEnabled, 1) && fgEnabled != 0;
    const bool scOk = Rd(fgDesc + kOffFgSwapChain, &scPtr, 8) && scPtr >= 0x10000;
    return DecideFgHookAction(curMode, g_cfg.fgOn, faulted, fgSetting, hasCtx, enabledOk, scOk);
}

void UninstallFgCallback(uintptr_t fgDesc, const char* reason) {
    g_fgArmed.store(false, std::memory_order_release);
    bool clearedAny = false;
    if (fgDesc >= 0x10000) {
        void* curCb = nullptr;
        if (Rd(fgDesc + kOffFgCb, &curCb, 8) && curCb == reinterpret_cast<void*>(&WarpFgPresent)) {
            WrPtr(fgDesc + kOffFgCb, nullptr);
            MemoryBarrier();
            clearedAny = true;
        }
        void* curCtx = nullptr;
        if (Rd(fgDesc + kOffFgCtx, &curCtx, 8) && curCtx == &g_warpCtxMagic) {
            WrPtr(fgDesc + kOffFgCtx, nullptr);
        }
    }
    const bool wasInstalled = g_fgInstalled.exchange(false, std::memory_order_acq_rel);
    if (wasInstalled || clearedAny) {
        FLOG("FG-on presentCallback uninstalled (%s)", reason ? reason : "disarm");
    }
}

void TeardownFgGpuResources(const char* reason) {
    if (!g_fgHasGpu.load(std::memory_order_acquire) && !g_copy.ok && !g_fg.ok) return;
    g_fgArmed.store(false, std::memory_order_release);
    AcquireSRWLockExclusive(&g_fgLock);
    // If a presenter-thread warp draw was recorded within the last 100 ms, wait out any in-flight GPU work
    // referencing g_fg / g_copy textures before releasing COM objects. In menus/teardown this is 0 ms.
    const int64_t lastUse = g_lastFgGpuUseQpc.load(std::memory_order_acquire);
    if (lastUse > 0) {
        const double elapsedMs = Secs(Qpc() - lastUse) * 1000.0;
        if (elapsedMs >= 0.0 && elapsedMs < 100.0) {
            const DWORD waitMs = static_cast<DWORD>(std::ceil(100.0 - elapsedMs));
            if (waitMs > 0 && waitMs <= 100) Sleep(waitMs);
        }
    }
    const bool hadAny = g_copy.ok || g_fg.ok;
    DestroyCopyRing(g_copy);
    DestroyFgGpu(g_fg);
    g_fgHasGpu.store(false, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_fgLock);
    if (hadAny) {
        FLOG("FG-on GPU resources released (%s)", reason ? reason : "teardown");
    }
}

// Verify the 4 FFX code sites from notes/framewarp-fgon-192430.md §4 before writing 0x44BB568.
bool VerifyFfxSitesOnce() {
    if (g_fgVerified.load(std::memory_order_acquire)) return g_fgVerifyOk.load(std::memory_order_acquire);
    bool ok = false;
    do {
        if (!g_base) break;
        const uintptr_t fgDesc = g_base + Grva(kRvaFfxFgDesc);
        // 1. 0x18D94E2: per-frame configure writes desc+0x10 and desc+0x08 (never +0x18/+0x20)
        uint8_t bCfg[14] = {};
        if (!Rd(g_base + Grva(kRvaFfxCfgWrite), bCfg, sizeof(bCfg))) break;
        if (bCfg[0] != 0x48 || bCfg[1] != 0x89 || bCfg[2] != 0x05 ||
            bCfg[7] != 0x48 || bCfg[8] != 0x89 || bCfg[9] != 0x1D) {
            FLOG("FG verify failed: 0x18D94E2 configure opcodes mismatch");
            break;
        }
        int32_t disp10 = 0, disp08 = 0;
        std::memcpy(&disp10, bCfg + 3, 4);
        std::memcpy(&disp08, bCfg + 10, 4);
        const uintptr_t addrCfg = g_base + Grva(kRvaFfxCfgWrite);
        if (addrCfg + 7 + disp10 != fgDesc + 0x10 || addrCfg + 14 + disp08 != fgDesc + 0x08) {
            FLOG("FG verify failed: 0x18D94E2 configure targets mismatch");
            break;
        }
        // 2. 0x377E302: cmp [rbx+0x18], r14 (`4C 39 73 18`)
        uint8_t bProv[4] = {};
        if (!Rd(g_base + Grva(kRvaFfxProvCmp), bProv, sizeof(bProv)) ||
            bProv[0] != 0x4C || bProv[1] != 0x39 || bProv[2] != 0x73 || bProv[3] != 0x18) {
            FLOG("FG verify failed: 0x377E302 provider cmp mismatch");
            break;
        }
        // 3. 0x377E14C: call qword ptr [r9+r8+0x100688] (`43 FF 94 01 88 06 10 00`)
        uint8_t bShim[8] = {};
        static const uint8_t kShim[8] = {0x43, 0xFF, 0x94, 0x01, 0x88, 0x06, 0x10, 0x00};
        if (!Rd(g_base + Grva(kRvaFfxShimCall), bShim, sizeof(bShim)) || std::memcmp(bShim, kShim, 8) != 0) {
            FLOG("FG verify failed: 0x377E14C shim call mismatch");
            break;
        }
        // 4. 0x3777CFF: lea rbp, [rip+disp] (`48 8D 2D ...`) followed by `45 33 F6 80 7F 29 00`
        uint8_t bDef[14] = {};
        static const uint8_t kDefTail[7] = {0x45, 0x33, 0xF6, 0x80, 0x7F, 0x29, 0x00};
        if (!Rd(g_base + Grva(kRvaFfxDefComp), bDef, sizeof(bDef)) ||
            bDef[0] != 0x48 || bDef[1] != 0x8D || bDef[2] != 0x2D || std::memcmp(bDef + 7, kDefTail, 7) != 0) {
            FLOG("FG verify failed: 0x3777CFF default composite mismatch");
            break;
        }
        ok = true;
    } while (false);

    g_fgVerifyOk.store(ok, std::memory_order_release);
    g_fgVerified.store(true, std::memory_order_release);
    if (ok) FLOG("FG-on FFX sites verified (0x18D94E2 / 0x377E302 / 0x377E14C / 0x3777CFF)");
    return ok;
}

}  // namespace

void Init(LogFn log, const Cfg& cfg, uintptr_t exeBase) {
    g_log = log;
    g_cfg = cfg;
    g_cfg.mode = std::clamp(g_cfg.mode, 0, 2);
    g_cfg.fgOn = g_cfg.fgOn ? 1 : 0;
    g_cfg.fgOff = g_cfg.fgOff ? 1 : 0;
    g_cfg.lag = std::clamp(g_cfg.lag, 0, 8);
    g_cfg.maxDeg = std::clamp(g_cfg.maxDeg, 0.5f, 45.f);
    g_cfg.flip = g_cfg.flip ? 1 : 0;
    g_cfg.logFrames = std::clamp(g_cfg.logFrames, 0, 10000);
    g_cfg.uiSplit = g_cfg.uiSplit ? 1 : 0;
    g_cfg.predict = g_cfg.predict ? 1 : 0;
    g_cfg.capturePrepare = g_cfg.capturePrepare ? 1 : 0;
    g_base = exeBase;
    g_mode.store(g_cfg.mode, std::memory_order_release);

    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    g_freq = f.QuadPart ? f.QuadPart : 1;

    if (!g_cfg.mode) return;  // default OFF: zero allocations, zero hooks, zero writes!

    if (!g_cost) g_cost = new (std::nothrow) Cost();
    FLOG("on (mode %d%s, fgOn %d, uiSplit %d, predict %d, lag %d, max %.1f deg, flip %d, log %d/30 s)",
         g_cfg.mode, g_cfg.mode == 2 ? " [identity diagnostic]" : " [auto FG-off/FG-on]", g_cfg.fgOn, g_cfg.uiSplit,
         g_cfg.predict, g_cfg.lag, g_cfg.maxDeg, g_cfg.flip, g_cfg.logFrames);

    if (g_cfg.fgOn && g_cfg.capturePrepare) {
        TryInstallPrepareHook();
    }
}

int Mode() { return g_mode.load(std::memory_order_acquire); }

void SetMode(int mode) {
    const int clamped = std::clamp(mode, 0, 2);
    g_cfg.mode = clamped;
    const int prev = g_mode.exchange(clamped, std::memory_order_acq_rel);
    if (clamped == 0) {
        g_fgArmed.store(false, std::memory_order_release);
        UninstallPrepareHook("FrameWarp off");
    }
    if (clamped > 0 && !g_cost) g_cost = new (std::nothrow) Cost();
    if (clamped != prev) {
        if (clamped > 0) {
            FLOG("live toggle -> ON (mode %d%s, fgOn %d, uiSplit %d, predict %d)", clamped,
                 clamped == 2 ? " [identity diagnostic]" : " [auto FG-off/FG-on]", g_cfg.fgOn, g_cfg.uiSplit,
                 g_cfg.predict);
        } else {
            FLOG("live toggle -> OFF");
        }
    }
}

bool On() { return g_mode.load(std::memory_order_acquire) > 0 && !g_dead.load(std::memory_order_acquire); }

bool NeedsProxyTick() {
    return On() || g_fgInstalled.load(std::memory_order_acquire) || g_fgHasGpu.load(std::memory_order_acquire) ||
           g_dispatchHooked.load(std::memory_order_acquire);
}

bool IsFgActive() {
    if (g_fgInstalled.load(std::memory_order_acquire)) return true;
    return On() && g_cfg.fgOn != 0 && !g_fgFaulted.load(std::memory_order_acquire) &&
           ReadFrameGenSetting() == 2 && HasLiveFfxFgCtx();
}

bool Failed() { return g_dead.load(std::memory_order_acquire); }

void Reset() {
    Destroy(g_c);
    if (g_base) UninstallFgCallback(g_base + Grva(kRvaFfxFgDesc), "context reset");
    UninstallPrepareHook("context reset");
    TeardownFgGpuResources("context reset");
}

void OnBottomPresent() {
    if (!g_base) return;
    if (!g_fgInstalled.load(std::memory_order_acquire) && !g_fgHasGpu.load(std::memory_order_acquire) &&
        !g_dispatchHooked.load(std::memory_order_acquire))
        return;
    const uintptr_t fgDesc = g_base + Grva(kRvaFfxFgDesc);
    const FgHookAction act = QueryFgHookAction(fgDesc);
    if (act == FgHookAction::kTeardownAll) {
        UninstallFgCallback(fgDesc, "FG off / bottom present");
        UninstallPrepareHook("FG off / bottom present");
        TeardownFgGpuResources("FG off / bottom present");
    } else if (act == FgHookAction::kUninstallPaused) {
        UninstallFgCallback(fgDesc, "FG paused");
        UninstallPrepareHook("FG paused");
        TeardownFgGpuResources("FG paused");
    }
}

// ---- Mode B Game-Thread Hook (called from osd.cpp HkProxyPresent BEFORE g_origProxyPresent) --------------------------
void OnProxyPresent(ID3D12Device* dev, ID3D12CommandQueue* gameQ, int64_t now) {
    if (!g_base) return;
    const uintptr_t fgDesc = g_base + Grva(kRvaFfxFgDesc);
    const int curMode = g_mode.load(std::memory_order_acquire);
    const FgHookAction act = QueryFgHookAction(fgDesc);

    if (act == FgHookAction::kTeardownAll) {
        const char* why = curMode == 0 ? "FrameWarp off" : "FSR FG off/teardown";
        UninstallFgCallback(fgDesc, why);
        UninstallPrepareHook(why);
        TeardownFgGpuResources(why);
        return;
    }
    if (act == FgHookAction::kUninstallPaused) {
        UninstallFgCallback(fgDesc, "FSR FG paused");
        UninstallPrepareHook("FSR FG paused");
        TeardownFgGpuResources("FSR FG paused");
        return;
    }

    if (!VerifyFfxSitesOnce()) return;
    if (g_cfg.capturePrepare && !g_dispatchHooked.load(std::memory_order_acquire)) {
        TryInstallPrepareHook();
    }

    // Install (or re-assert after unpause/context create): store userCtx first, barrier, arm, then presentCallback
    g_fgArmed.store(true, std::memory_order_release);
    void* curCb = nullptr;
    if (Rd(fgDesc + kOffFgCb, &curCb, 8) && curCb != reinterpret_cast<void*>(&WarpFgPresent)) {
        if (WrPtr(fgDesc + kOffFgCtx, &g_warpCtxMagic)) {
            MemoryBarrier();
            if (WrPtr(fgDesc + kOffFgCb, reinterpret_cast<void*>(&WarpFgPresent))) {
                g_fgInstalled.store(true, std::memory_order_release);
                FLOG("FG-on presentCallback installed at 0x%llX (mode=%d)",
                     (unsigned long long)(fgDesc + kOffFgCb), curMode);
            }
        }
    } else {
        g_fgInstalled.store(true, std::memory_order_release);
    }

    // Record camera pose + FFX frameID into seqlock-protected ring and update right-stick predictor
    Pose p{};
    const bool havePose = ReadPose(p, now);
    uint64_t frameID = 0;
    const bool haveFid = Rd(fgDesc + kOffFgFrameId, &frameID, 8);
    if (havePose) {
        const bool gated = IsGatedOff();
        int rx = 0, ry = 0;
        uint64_t sAt = 0;
        menu::LastRightStick(&rx, &ry, &sAt);
        const uint64_t nowMs = GetTickCount64();
        if (!sAt || nowMs - sAt > 200ull) { rx = 0; ry = 0; }
        SharedWrite([&](SharedPoseState& s) {
            if (s.lastProxyQpc > 0) {
                const double dt = Secs(now - s.lastProxyQpc);
                if (dt > 0.002 && dt < 0.25) {
                    s.avgRealFrameSec = s.avgRealFrameSec * 0.9 + dt * 0.1;
                    s.predictor.Observe(p, (float)dt, rx, ry, gated, g_cfg.maxDeg);
                }
            }
            s.lastProxyQpc = now;
            s.ring.Push(p);
            if (haveFid) s.fgRing.Push(frameID, p);
        });
    }

    // Copy HUD-less color + R8 UI mask on the game queue BEFORE g_origProxyPresent (ordered before InterpolationFence)
    if (haveFid && curMode == 1) {
        CopyGameResourcesOnGameQueue(dev, gameQ, frameID, fgDesc);
    }
}

// ---- Mode A (FG off, opt-in via FrameWarpFgOff = 1): Late Camera Warp at Bottom Present (#192458 + #192773) ----------
bool Apply(ID3D12Device* dev, ID3D12CommandQueue* q, IDXGISwapChain3* sc3, int64_t now) {
    if (!On() || !g_cfg.fgOff || !dev || !q || !sc3) return false;
    if (g_mode.load(std::memory_order_acquire) == 2) return false;  // Mode 2 = Mode B identity diagnostic only
    const int64_t t0 = Qpc();
    bool warped = false;
    struct Done {
        const int64_t t0;
        const bool& w;
        ~Done() { CostAdd(w ? 0 : 7, Qpc() - t0); }
    } doneTimer{t0, warped};

    // ---- poses ----
    Pose p{};
    const bool have = ReadPose(p, now);
    Pose dst{};
    Pose src{};
    bool haveSrc = false;
    if (have) {
        SharedWrite([&](SharedPoseState& s) {
            s.ring.Push(p);
            if (const Pose* n = s.ring.Newest()) {
                dst = *n;
                if (const Pose* sp = s.ring.FindAtOrBefore(dst.tick - (uint32_t)g_cfg.lag)) {
                    src = *sp;
                    haveSrc = true;
                }
            }
        });
    }

    if (!g_w.start) g_w.start = now;
    ++g_w.presents;
    if (Secs(now - g_w.start) >= 30.0) {
        FLOG("30 s: presents %u warped %u (avg %.2f max %.2f deg) identity: same pose %u, no src pose %u, "
             "cut %u, bad lens %u, gated %u",
             g_w.presents, g_w.warped, g_w.warped ? g_w.sumDeg / g_w.warped : 0.0, g_w.maxDeg, g_w.same, g_w.noPose,
             g_w.cut, g_w.badLens, g_w.gated);
        CostLog();
        g_w = Win{};
        g_w.start = now;
    }

    if (!have || !dst.valid || !haveSrc) {
        ++g_w.noPose;
        return false;
    }

    const bool gated = IsGatedOff();
    // Evaluate gating/deadzone/cut before touching the GPU
    const WarpEval preEv = EvaluateWarp(src, dst, 1920, 1080, g_cfg.maxDeg, g_cfg.flip, gated);
    if (preEv.decision != WarpDecision::kWarp) {
        switch (preEv.decision) {
            case WarpDecision::kGated: ++g_w.gated; break;
            case WarpDecision::kDeadzone: ++g_w.same; break;
            case WarpDecision::kCut: ++g_w.cut; break;
            case WarpDecision::kBadLens: ++g_w.badLens; break;
            default: ++g_w.noPose; break;
        }
        return false;
    }

    // ---- GPU ----
    int64_t tp = Qpc();
    CostAdd(1, tp - t0);
    if (g_c.ok && g_c.q != q) Destroy(g_c);
    if (!g_c.ok && !Build(g_c, dev, q)) {
        FLOG("context build failed - off for this session");
        Destroy(g_c);
        g_dead.store(true, std::memory_order_release);
        return false;
    }
    Ctx& c = g_c;
    const UINT idx = sc3->GetCurrentBackBufferIndex();
    ID3D12Resource* bb = nullptr;
    if (FAILED(sc3->GetBuffer(idx, IID_PPV_ARGS(&bb))) || !bb) return false;
    bool done = false;
    WarpEval ev{};
    do {
        const D3D12_RESOURCE_DESC rd = bb->GetDesc();
        if (rd.Width < 64 || rd.Height < 64) break;
        ev = EvaluateWarp(src, dst, (uint32_t)rd.Width, rd.Height, g_cfg.maxDeg, g_cfg.flip, gated);
        if (ev.decision != WarpDecision::kWarp) break;
        if (!EnsurePso(c, rd.Format) || !EnsureScratch(c, rd)) {
            g_dead.store(true, std::memory_order_release);
            break;
        }
        const int slot = (int)(c.frame % kRing);
        {
            const int64_t t = Qpc();
            CostAdd(2, t - tp);
            tp = t;
        }
        if (c.fence->GetCompletedValue() < c.slotVal[slot]) {
            if (g_cost) ++g_cost->waits;
            if (FAILED(c.fence->SetEventOnCompletion(c.slotVal[slot], c.ev)) ||
                WaitForSingleObject(c.ev, 50) != WAIT_OBJECT_0)
                break;  // GPU far behind: no warp this frame
        }
        {
            const int64_t t = Qpc();
            CostAdd(3, t - tp);
            tp = t;
        }
        if (FAILED(c.alloc[slot]->Reset()) || FAILED(c.cl->Reset(c.alloc[slot], c.pso))) {
            g_dead.store(true, std::memory_order_release);
            break;
        }
        D3D12_RESOURCE_BARRIER b[2]{};
        for (auto& x : b) {
            x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        }
        b[0].Transition.pResource = bb;
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        b[1].Transition.pResource = c.scratch;
        b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        c.cl->ResourceBarrier(2, b);
        c.cl->CopyResource(c.scratch, bb);
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        c.cl->ResourceBarrier(2, b);

        D3D12_CPU_DESCRIPTOR_HANDLE rtv = c.rtv->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += (SIZE_T)slot * c.rtvInc;
        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format = ResolveRtvFormat(rd.Format);
        rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        {
            const int64_t t = Qpc();
            c.dev->CreateRenderTargetView(bb, &rtvDesc, rtv);
            const int64_t t2 = Qpc();
            CostAdd(8, t2 - t);
            tp += t2 - t;
        }
        c.cl->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        D3D12_VIEWPORT vp{0, 0, (float)rd.Width, (float)rd.Height, 0, 1};
        D3D12_RECT sr{0, 0, (LONG)rd.Width, (LONG)rd.Height};
        c.cl->RSSetViewports(1, &vp);
        c.cl->RSSetScissorRects(1, &sr);
        c.cl->SetGraphicsRootSignature(c.rs);
        c.cl->SetDescriptorHeaps(1, &c.srv);
        c.cl->SetGraphicsRootDescriptorTable(1, c.srv->GetGPUDescriptorHandleForHeapStart());
        c.cl->SetGraphicsRoot32BitConstants(0, 40, ev.cb.k, 0);
        c.cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c.cl->DrawInstanced(3, 1, 0, 0);
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        c.cl->ResourceBarrier(1, b);
        if (FAILED(c.cl->Close())) {
            g_dead.store(true, std::memory_order_release);
            break;
        }
        {
            const int64_t t = Qpc();
            CostAdd(4, t - tp);
            tp = t;
        }
        ID3D12CommandList* lists[1] = {c.cl};
        q->ExecuteCommandLists(1, lists);
        {
            const int64_t t = Qpc();
            CostAdd(5, t - tp);
            tp = t;
        }
        const HRESULT shr = q->Signal(c.fence, ++c.fenceVal);
        CostAdd(6, Qpc() - tp);
        if (FAILED(shr)) {
            FLOG("Signal failed (device removed?) - off");
            g_dead.store(true, std::memory_order_release);
            break;
        }
        c.slotVal[slot] = c.fenceVal;
        ++c.frame;
        done = true;
    } while (false);
    bb->Release();
    if (g_dead.load(std::memory_order_acquire)) FLOG("disabled after a failure");
    if (!done) return false;
    warped = true;
    ++g_w.warped;
    g_w.sumDeg += ev.angleDeg;
    g_w.maxDeg = (std::max)(g_w.maxDeg, (double)ev.angleDeg);
    if (g_w.logged < (uint32_t)g_cfg.logFrames) {
        ++g_w.logged;
        FLOG("POSE t=%.4f tick %u->%u yaw %.3f->%.3f pitch %.3f->%.3f d=%.3f deg eye moved %.2f lens %.2f deg",
             Secs(now - g_w.start), src.tick, dst.tick, YawDeg(ev.bs), YawDeg(ev.bd), PitchDeg(ev.bs), PitchDeg(ev.bd),
             ev.angleDeg, ev.eyeMove, src.lens * kRadToDeg);
    }
    return true;
}

}  // namespace fwarp
