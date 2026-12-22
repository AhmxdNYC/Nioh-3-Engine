// fwarp_prepare.cpp - FrameWarp: optional ffxDispatch hook that records what the game hands to frame-gen Prepare (off by default).
#include "fwarp_internal.h"

#include <intrin.h>

#include "../shared/freeze_guard.h"
#include "../shared/pattern_skip.h"

namespace fwarp {
namespace {

// ---- Game RVAs (every use goes through Grva() -> rvas.json / rvas_gen.h) ---------------------------------------------
constexpr uint32_t kRvaFfxDispatch = 0x18DFDF4;  // ffxDispatch thunk (0x23 B)
constexpr int kPrepRing = 16;    // Prepare metadata ring slots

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
}  // namespace

std::atomic<bool> g_dispatchHooked{false};

namespace {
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
    codepatch::PageUnlock page(win, wlen);
    if (!page) return false;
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
    page.Close();
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

}  // namespace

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
        PSkip_Off("EngineFix", "FrameWarp Prepare capture", "FrameWarpCapturePrepare");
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

}  // namespace fwarp
