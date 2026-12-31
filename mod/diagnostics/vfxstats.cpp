// vfxstats.cpp - Special Effects (VFX / particle) performance telemetry (zero new hooks). See vfxstats.h.
#define WIN32_LEAN_AND_MEAN
#include "vfxstats.h"
#include "dg_feed.h"
#include "../shared/gamerva.h"

#include <windows.h>

#include <cstdio>

#include "../shared/pattern_skip.h"

namespace vfxstats {
namespace {

// v2.02 globals (resolved through Grva() -> rvas.json)
constexpr uintptr_t kRvaEffectMgr    = 0x45B9E38;  // EffectManager*: +0x08 = std::map _Mysize (live effect instances)
constexpr uintptr_t kRvaEffectThrMgr = 0x474F8A8;  // EffectThreadManager*: +0x7000 nDisp, +0x7004 nNoDisp, +0x3500 / +0x6D00 vecs
constexpr uintptr_t kRvaGpuEff10     = 0x45BA554;  // u32 GPU effect type-10 sim/draw groups (+0x0C=45BA560, +0x10=45BA564, +0x14=45BA568)

void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_mgr = 0, g_thrMgr = 0, g_gpu = 0;  // the three globals on this build
bool g_known = false;

// 30 s periodic summary tracking
uint64_t g_prevCalls = 0, g_prevPart = 0;
uint32_t g_30DispMax = 0, g_30GrpMax = 0, g_30PartMax = 0;
uint64_t g_30LiveSum = 0, g_30DispSum = 0, g_30NodispSum = 0, g_30GrpSum = 0, g_30PartSum = 0;
uint32_t g_30Samples = 0;

bool RdPtr(uintptr_t a, uintptr_t& v) {
    if (a < 0x10000) return false;
    __try {
        v = *reinterpret_cast<const volatile uintptr_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RdU32(uintptr_t a, uint32_t& v) {
    if (a < 0x10000) return false;
    __try {
        v = *reinterpret_cast<const volatile uint32_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RdU64(uintptr_t a, uint64_t& v) {
    if (a < 0x10000) return false;
    __try {
        v = *reinterpret_cast<const volatile uint64_t*>(a);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// What the hook side counts: emissions since the start, the newest peaks per view (zeros without a feed).
N3PbVfx Hooks(bool consumePeaks) {
    N3PbVfx v{};
    const auto f = dg::Feed().vfx;
    if (!f || !f(&v, consumePeaks ? 1 : 0)) v = {};
    return v;
}

uint32_t SumEffectVecs(uintptr_t tm, uintptr_t vecBaseOff, uint32_t count) {
    if (count > 32) count = 32;
    uint32_t total = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uintptr_t beg = 0, end = 0;
        const uintptr_t entry = tm + vecBaseOff + (uintptr_t)i * 0x18;
        if (!RdPtr(entry, beg) || !RdPtr(entry + 8, end)) continue;
        if (end > beg && (end - beg) <= 0x30ull * 100000ull) {
            total += (uint32_t)((end - beg) / 0x30ull);
        }
    }
    return total;
}

}  // namespace

void Start(uintptr_t base, bool knownBuild, void (*log)(const char*, ...)) {
    // #anybuild: the known build, or another DLC2 build whose vfxstats.cpp addresses are all found by pattern (reads only,
    // every one guarded)
    uint32_t miss = 0;
    int nMiss = 0;
    g_known = base != 0 && gamerva::SitesOk(knownBuild, "vfxstats.cpp", &miss, &nMiss);
    g_log = log;
    if (!g_known && base && !knownBuild && g_log)
        g_log("VFX: telemetry off on this game build - %s", gamerva::SitesWhy(knownBuild, miss, nMiss));
    if (!g_known) {
        if (base) PSkip_UnknownBuild("Diagnostics", "VFX telemetry", nullptr);
        return;
    }
    g_mgr = base + Grva(kRvaEffectMgr);
    g_thrMgr = base + Grva(kRvaEffectThrMgr);
    g_gpu = base + Grva(kRvaGpuEff10);
    if (g_log)
        g_log("VFX: telemetry active%s (EffectMgr +0x%llX, EffectThrMgr +0x%llX, GpuEff +0x%llX)",
              knownBuild ? "" : " - other game build, addresses found by pattern", (unsigned long long)(g_mgr - base),
              (unsigned long long)(g_thrMgr - base), (unsigned long long)(g_gpu - base));
}

bool ReadSample(Sample& out, bool consumePeaks) {
    out = Sample{};
    const N3PbVfx hooks = Hooks(consumePeaks);
    out.emitCalls = hooks.emit_calls;
    out.emitPart = hooks.emit_part;
    if (!g_known) return out.emitCalls > 0;

    bool any = false;
    // 1. Live effect instances (EffectManager std::map _Mysize at +0x08)
    uintptr_t mgr = 0;
    if (RdPtr(g_mgr, mgr) && mgr >= 0x10000) {
        uint64_t sz = 0;
        if (RdU64(mgr + 8, sz) && sz <= 1000000ull) {
            out.live = (uint32_t)sz;
            any = true;
        }
    }

    // 2. Queued visible (Disp) and invisible (NoDisp) effect instances across EffectThreadManager workers
    uintptr_t tm = 0;
    if (RdPtr(g_thrMgr, tm) && tm >= 0x10000) {
        uint32_t nD = 0, nN = 0;
        if (RdU32(tm + 0x7000, nD) && RdU32(tm + 0x7004, nN) && nD <= 32 && nN <= 32) {
            out.disp = SumEffectVecs(tm, 0x3500, nD);
            out.nodisp = SumEffectVecs(tm, 0x6D00, nN);
            any = true;
        }
    }

    // 3. Per-view GPU particle groups & particles (latched by Engine Fix before the view reset, with direct SEH fallback)
    uint32_t peakGrp = hooks.gpu_grp, peakPart = hooks.gpu_part;
    uint32_t g10 = 0, gGrp = 0, g11 = 0, gPart = 0;
    if (RdU32(g_gpu + 0x00, g10) && RdU32(g_gpu + 0x0C, gGrp) && RdU32(g_gpu + 0x10, g11) && RdU32(g_gpu + 0x14, gPart)) {
        const uint32_t curGrp = g10 + g11 + gGrp;
        if (curGrp > peakGrp && curGrp <= 1000000u) peakGrp = curGrp;
        if (gPart > peakPart && gPart <= 50000000u) peakPart = gPart;
        any = true;
    }
    out.gpuGrp = peakGrp;
    out.gpuPart = peakPart;
    out.valid = any || out.emitCalls > 0;
    return out.valid;
}

uint64_t EmitCalls() {
    const auto f = dg::Feed().vfx_emit_calls;
    return f ? f() : 0;
}

bool SampleForPerfsnap(uint32_t& live, uint32_t& disp, uint32_t& nodisp, uint32_t& gpuGrp, uint32_t& gpuPart,
                       uint64_t& emitCalls, uint64_t& emitPart) {
    Sample s;
    if (!ReadSample(s, true)) return false;
    live = s.live;
    disp = s.disp;
    nodisp = s.nodisp;
    gpuGrp = s.gpuGrp;
    gpuPart = s.gpuPart;
    emitCalls = s.emitCalls;
    emitPart = s.emitPart;
    // Also accumulate for the 30 s periodic VFX: log line (runs at 4 Hz on presenting thread)
    ++g_30Samples;
    g_30LiveSum += s.live;
    g_30DispSum += s.disp;
    g_30NodispSum += s.nodisp;
    g_30GrpSum += s.gpuGrp;
    g_30PartSum += s.gpuPart;
    if (s.disp > g_30DispMax) g_30DispMax = s.disp;
    if (s.gpuGrp > g_30GrpMax) g_30GrpMax = s.gpuGrp;
    if (s.gpuPart > g_30PartMax) g_30PartMax = s.gpuPart;
    return true;
}

void LogLine() {
    if (!g_log || !g_known) return;
    const uint32_t n = g_30Samples;
    if (!n) return;  // no frames in the last 30 s
    const N3PbVfx h = Hooks(false);
    const uint64_t cNow = h.emit_calls, pNow = h.emit_part;
    const uint64_t dCalls = cNow >= g_prevCalls ? cNow - g_prevCalls : 0;
    const uint64_t dPart = pNow >= g_prevPart ? pNow - g_prevPart : 0;
    g_prevCalls = cNow;
    g_prevPart = pNow;

    const uint32_t liveAvg = (uint32_t)(g_30LiveSum / n);
    const uint32_t dispAvg = (uint32_t)(g_30DispSum / n);
    const uint32_t nodispAvg = (uint32_t)(g_30NodispSum / n);
    const uint32_t grpAvg = (uint32_t)(g_30GrpSum / n);
    const uint32_t partAvg = (uint32_t)(g_30PartSum / n);
    const uint32_t dispMax = g_30DispMax, grpMax = g_30GrpMax, partMax = g_30PartMax;

    g_30Samples = 0;
    g_30LiveSum = g_30DispSum = g_30NodispSum = g_30GrpSum = g_30PartSum = 0;
    g_30DispMax = g_30GrpMax = g_30PartMax = 0;

    g_log("VFX: 30s (%u samples) live %u | disp avg %u max %u | nodisp %u | cpu emits %llu calls %llu particles | "
          "gpu grp avg %u max %u | gpu part avg %u max %u",
          n, liveAvg, dispAvg, dispMax, nodispAvg, (unsigned long long)dCalls, (unsigned long long)dPart,
          grpAvg, grpMax, partAvg, partMax);
}

}  // namespace vfxstats
