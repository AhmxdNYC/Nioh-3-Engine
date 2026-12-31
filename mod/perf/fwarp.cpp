// fwarp.cpp - [Latency] FrameWarp: native DX12 late camera warp (Mode A: FG off; Mode B: FSR FG-on presentCallback).
// Refs: notes/framewarp-native-192380.md, notes/framewarp-fgon-192430.md, commits 202ab9117 / 2b482b73c / 17faeb8ed.
// This file: settings, start / stop, live switch, and the frame-gen callback going in and out. The other units: fwarp_internal.h.
#include "fwarp_internal.h"

#include <new>

namespace fwarp {
namespace {

// ---- Game RVAs (every use goes through Grva() -> rvas.json / rvas_gen.h) ---------------------------------------------
constexpr uint32_t kRvaFfxFgDesc   = 0x44BB550;  // FFX FG config desc global:
constexpr uint32_t kOffFgSwapChain = 0x10;       //   0x44BB560 swapChain
constexpr uint32_t kOffFgCb        = 0x18;       //   0x44BB568 presentCallback
constexpr uint32_t kOffFgCtx       = 0x20;       //   0x44BB570 presentCallbackUserContext
constexpr uint32_t kOffFgEnabled   = 0x38;       //   0x44BB588 frameGenerationEnabled (byte)
constexpr uint32_t kOffFgFrameId   = 0xF8;       //   0x44BB648 frameID (uint64)

constexpr uint32_t kRvaFrameGen    = 0x45BB008;  // game FRAME_GENERATION setting: 0=Off, 1=DLSS-G, 2=FSR, 3=XeSS
constexpr uint32_t kRvaFfxFgCtx    = 0x47092B0;  // g_FfxFgCtx (non-null while FSR FG context exists)
constexpr uint32_t kRvaFfxCfgWrite = 0x18D94E2;  // per-frame configure writes +0x10 and +0x08 only
constexpr uint32_t kRvaFfxProvCmp  = 0x377E302;  // provider cmp [rbx+0x18], r14
constexpr uint32_t kRvaFfxShimCall = 0x377E14C;  // provider shim call [r9+r8+0x100688]
constexpr uint32_t kRvaFfxDefComp  = 0x3777CFF;  // swapchain default composite lea rbp, [0x3780A9C]

}  // namespace

LogFn g_log = nullptr;
Cfg g_cfg;
uintptr_t g_base = 0;
std::atomic<int> g_mode{0};             // live mode: 0 = off, 1 = auto FG-off/FG-on, 2 = identity diagnostic
std::atomic<bool> g_dead{false};        // one-way off for Mode A after fatal failure
std::atomic<bool> g_fgFaulted{false};   // one-way off for Mode B warp after callback fault (falls back to copy)
std::atomic<bool> g_fgInstalled{false}; // true while we have written WarpFgPresent into 0x44BB568
std::atomic<bool> g_fgArmed{false};     // true only while FSR FG is active & safe for WarpFgPresent to warp
std::atomic<bool> g_fgHasGpu{false};    // true while g_copy or g_fg holds D3D12 resources
int64_t g_freq = 1;

namespace {
std::atomic<bool> g_fgVerified{false};
std::atomic<bool> g_fgVerifyOk{false};
}  // namespace

int64_t Qpc() {
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Secs(int64_t d) { return (double)d / (double)g_freq; }

bool Rd(uintptr_t a, void* d, size_t n) {
    if (a < 0x10000) return false;
    __try {
        std::memcpy(d, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

namespace {
bool WrPtr(uintptr_t a, void* val) {
    if (a < 0x10000) return false;
    __try {
        *reinterpret_cast<void* volatile*>(a) = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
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
    menulink::Start(log);  // also when off now: the menu can switch it on later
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
        menulink::LastRightStick(&rx, &ry, &sAt);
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

}  // namespace fwarp
