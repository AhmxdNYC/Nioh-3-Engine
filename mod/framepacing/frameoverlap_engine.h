// frameoverlap_engine.h - the engine functions FO calls (rewrite M5 F11): frameoverlap.cpp fills them from the game, the harness injects fakes.
#pragma once
#include <cstddef>
#include <cstdint>

namespace frameoverlap {

// ---- engine interface (v2.02 RVAs; the harness injects fakes) ----------------------------------------------------------
struct Engine {
    void (*present)(uintptr_t dev, uintptr_t p2);                                                    // GfxDevicePresent 3D62E4
    void (*ringPush)(uintptr_t ring, const uint64_t* item, uint64_t submit, uintptr_t stats);       // DispatcherRingPush 25426C
    void (*subReset)(uintptr_t sub);                                                                 // 253F2C
    void (*transition)(uintptr_t ctx, uint64_t res, uint64_t st, uint64_t a, uint64_t b, uint64_t c);  // SynTransitionResource 115E24
    uint64_t (*submitFrame)(uintptr_t ring, uintptr_t pool, uint64_t f);                             // GfxSubmitFrameCmdList 252758
    void (*psoMaint)(uintptr_t ctx, uint64_t slot, uint64_t fence);                                  // 8CDA94
    void (*spinPresent)(uintptr_t dev);                                                              // SpinWaitFlagSleep0 7D9E90
    void (*removedReason)(uint64_t device, int64_t hr);                                              // 1896810
    void (*fatal)(uint64_t gdev, int64_t hr);                                                        // 18956D0
    void (*waitFence)(uintptr_t dev, uint64_t v, void* ev);                                          // GfxWaitFenceValue 7D9E1C
    void (*recRebuild)(uintptr_t ctx);                                                               // RenderFrameRecordRebuild 9AFED0
    void (*recycle)(uintptr_t ctx);                                                                  // 2EFB73C (list-ring recycle)
    uint64_t (*qpc)();                                                                               // QpcNow 205530
    // KtglCache frame end 12682C, rebuilt here with a forward fence
    void (*ringNorm)(uintptr_t ring);                                                                // 1263F0
    uint64_t (*tryX2)(uintptr_t srw);                                                                // 1264F0
    uint64_t (*tryX1)(uintptr_t srw);                                                                // 126480
    void (*cacheCompact)(uintptr_t pool, uintptr_t dev);                                             // 250650
    void (*unlockWake)(uintptr_t srw);                                                               // 12645C
    void (*tagFence)(uintptr_t ring, uintptr_t dev, uint64_t v);                                     // 126744
    void (*retire)(uintptr_t ring, uintptr_t a, uintptr_t b, uintptr_t c);                           // 1280C8
    void (*kick)(uintptr_t ev);                                                                      // 126984
    void (*process)(uintptr_t ring, uintptr_t dev, uint64_t stamp, uintptr_t a, uintptr_t b);        // 126A40
    void (*signalPair)(uintptr_t ev);                                                                // 1269D4
    void (*ppUpdate)(uintptr_t pool, uintptr_t dev);                                                 // PagePoolFrameUpdate 252510
    void (*ppOps)(uintptr_t pool, uintptr_t dev);                                                    // 7D9C24
    void (*cacheFlushBegin)(uintptr_t r);                                                            // RenderFrameBeginCacheFlush 32FE938
    void (*endFrame)(uintptr_t dev);                                                                 // CmdStreamEndFrame 418B94
    void (*node130)(uintptr_t r, uintptr_t entry);                                                   // 113150
    uintptr_t gfxGlobal;                                                                             // &g_GfxDevice 45BA588
    uintptr_t slCb[3];                                                                               // 4BD0998 / 9A8 / 9B0
};

}  // namespace frameoverlap
