// dxb_pack.h - Engine-native DX12 Barrier & Cleanup Pack (100% same-look, zero vtable overhead).
//
// Targets verified against Nioh3.exe Steam v2.02 (Nioh3.dump.exe):
//   bit 0 (0x01) ClearState : CmdListRingClose (0x490D5C, site 0x490D9B..0x490DA5)
//                             Skip redundant ID3D12GraphicsCommandList::ClearState(NULL) immediately before Close().
//   bit 1 (0x02) ClearBatch : SynClearRtvDsvTracked (0x4591DC) + SynTokClearRtvDsv05 (0x2EFBDA4)
//                             Hoist all RTV->RENDER_TARGET and DSV->DEPTH_WRITE transitions into ONE ResourceBarrier(N)
//                             call before emitting ClearRenderTargetView / ClearDepthStencilView back-to-back.
//   bit 2 (0x04) CopyBatch  : SynUpdateBufferCopyA (0x7F6574, tok 0x95 KtglCache buffer uploads)
//                             Hoist ->COPY_DEST transitions into 1 batched ResourceBarrier(N) (deduplicating disjoint
//                             copies to the same resource & splitting on src/dst or overlapping-range hazards), run all
//                             CopyBufferRegion calls back-to-back, then emit 1 batched ResourceBarrier(M) for restores.
//   bit 3 (0x08) RtBatch    : SynFlushGfxStateForDraw (0x1180D0, dirtyFlags&1 block at 0x118235..0x1182C1)
//                             Batch all RT->RENDER_TARGET + DSV transition barriers into ONE ResourceBarrier(N) before
//                             OMSetRenderTargets, with zero overhead on draws where dirtyFlags&1 == 0.
//   bit 4 (0x10) UavBatch   : SynTokUavBarrier (0x113A0C, tok 0x8A) + SynTokComputeEnd (0x8988A8, tok 0x7D)
//                             Coalesce strictly adjacent tok 0x8A / 0x7D UAV barriers in the command stream (e.g.
//                             MeshletPrecullingRecord 0x532110..0x5321C0's 3x tok 0x8A) into ONE ResourceBarrier(N)
//                             (or 1 global UAV(NULL) barrier when any token in the adjacent run is global / tok 0x7D).
//
// INI bitmask convention ([Patches] DXB = 0..31):
//   0     = disabled
//   1     = enable all safe proven bits (kAllSafeMask = 0x1F)
//   2..31 = explicit 5-bit mask (bit0=ClearState, bit1=ClearBatch, bit2=CopyBatch, bit3=RtBatch, bit4=UavBatch)
//   0x21  = diagnostic escape hatch for ClearState-only (bit5 selects raw low 5 bits)
#pragma once

#include <cstddef>
#include <cstdint>

namespace dxb {

using LogFn = void (*)(const char* fmt, ...);

constexpr uint32_t kBitClearState = 0x01u;
constexpr uint32_t kBitClearBatch = 0x02u;
constexpr uint32_t kBitCopyBatch  = 0x04u;
constexpr uint32_t kBitRtBatch    = 0x08u;
constexpr uint32_t kBitUavBatch   = 0x10u;
constexpr uint32_t kAllSafeMask   = kBitClearState | kBitClearBatch | kBitCopyBatch | kBitRtBatch | kBitUavBatch;

struct Config {
    bool clearState = false;  // [Patches] DXB bit 0 (0x01)
    bool clearBatch = false;  // [Patches] DXB bit 1 (0x02)
    bool copyBatch  = false;  // [Patches] DXB bit 2 (0x04)
    bool rtBatch    = false;  // [Patches] DXB bit 3 (0x08)
    bool uavBatch   = false;  // [Patches] DXB bit 4 (0x10)

    bool AnyEnabled() const {
        return clearState || clearBatch || copyBatch || rtBatch || uavBatch;
    }

    uint32_t ToMask() const {
        return (clearState ? kBitClearState : 0u) |
               (clearBatch ? kBitClearBatch : 0u) |
               (copyBatch  ? kBitCopyBatch  : 0u) |
               (rtBatch    ? kBitRtBatch    : 0u) |
               (uavBatch   ? kBitUavBatch   : 0u);
    }

    // Decodes [Patches] DXB integer value:
    //   <= 0  -> all off
    //   1     -> kAllSafeMask (0x1F)
    //   2..31 -> exact 5-bit mask
    //   >= 32 -> raw low 5 bits (e.g. 0x21 = ClearState only)
    static Config FromMask(int raw);

    // Convenience helper: reads [Patches] DXB plus optional [Tuning] DXB_ClearState / DXB_ClearBatch /
    // DXB_CopyBatch / DXB_RtBatch / DXB_UavBatch overrides (-1 = inherit from DXB, 0 = off, 1 = on).
    static Config FromIni(const wchar_t* iniPath);
};

struct Stats {
    uint64_t clearStateSkipped  = 0;
    uint64_t clearBatchCalls    = 0;
    uint64_t clearBarriersSaved = 0;
    uint64_t copyBatchCalls     = 0;
    uint64_t copyItemsTotal     = 0;
    uint64_t copyBarriersSaved  = 0;
    uint64_t rtBatchCalls       = 0;
    uint64_t rtBarriersSaved    = 0;
    uint64_t uavBatchCalls      = 0;
    uint64_t uavBarriersSaved   = 0;
};

// Stores configuration and logger. Call before Apply().
void Init(const Config& cfg, LogFn log);

// Verifies exact v2.02 signatures and installs all enabled DXB patches/detours.
// Safe to call once .text is decrypted (e.g., alongside other post-decrypt patches).
// If imageSize == 0, SizeOfImage is read from the PE header at `base`.
void Apply(uint8_t* base, size_t imageSize);

// Returns a snapshot of live hit counters and barriers saved.
Stats GetStats();

// Returns bitmask of features successfully installed by Apply().
uint32_t ActiveMask();

// Logs live counters to the configured LogFn (no-op if no features are active).
void LogStats();

}  // namespace dxb
