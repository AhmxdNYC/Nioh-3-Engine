// fwarp_stats.cpp - FrameWarp: Mode A cost times (30 s lines) and the first-frame lines of Mode B.
#include "fwarp_internal.h"

namespace fwarp {

Win g_w;

namespace {
const char* kPartName[kParts] = {"total(warped)", "pose", "setup+GetBuffer", "slot wait", "record",
                                 "ExecuteCommandLists", "Signal", "total(identity)", "RTV"};
}  // namespace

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

}  // namespace fwarp
