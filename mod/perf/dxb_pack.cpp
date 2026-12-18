// dxb_pack.cpp - Engine-native DX12 Barrier & Cleanup Pack for Nioh 3 (Steam v2.02). See dxb_pack.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <intrin.h>

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "dxb_pack.h"
#include "../shared/gamerva.h"
#include "../Nioh3EngineFix/src/patch_defaults.h"

namespace dxb {
namespace {

// ---- verified v2.02 RVAs (Nioh3.dump.exe, raw file offset == RVA) ----------------------------------------------
constexpr uint32_t kRvaClearStateCheck = 0x00490D97;  // inside CmdListRingClose (0x490D5C)
constexpr uint32_t kRvaClearStatePatch = 0x00490D9B;  // 11 bytes: xor edx,edx; mov rcx,r14; mov rax,[r14]; call [rax+58h]
constexpr uint32_t kRvaClearTracked    = 0x004591DC;  // SynClearRtvDsvTracked (tok 0x02/0x04)
constexpr uint32_t kRvaClearTok05      = 0x02EFBDA4;  // SynTokClearRtvDsv05   (tok 0x05)
constexpr uint32_t kRvaCopyA           = 0x007F6574;  // SynUpdateBufferCopyA  (tok 0x95 KtglCache buffer uploads)
constexpr uint32_t kRvaRtCheck         = 0x0011822C;  // inside SynFlushGfxStateForDraw (0x1180D0)
constexpr uint32_t kRvaRtPatch         = 0x00118235;  // 11 bytes: start of dirtyFlags & 1 block
constexpr uint32_t kRvaRtResume        = 0x001182C1;  // mov edx, [rbx+0xB24] right after OMSetRenderTargets
constexpr uint32_t kRvaUavTok8A        = 0x00113A0C;  // SynTokUavBarrier      (tok 0x8A)
constexpr uint32_t kRvaComputeEnd7D    = 0x008988A8;  // SynTokComputeEnd      (tok 0x7D)

// ---- unique v2.02 byte signatures (every signature verified count == 1 in .text of Nioh3.dump.exe) --------------
constexpr uint8_t kSigClearState[24] = {
    0x4C, 0x8B, 0x34, 0xEF, 0x33, 0xD2, 0x49, 0x8B, 0xCE, 0x49, 0x8B, 0x06,
    0xFF, 0x50, 0x58, 0x49, 0x8B, 0x06, 0x49, 0x8B, 0xCE, 0xFF, 0x50, 0x48};

constexpr uint8_t kSigClearTracked[28] = {
    0xF6, 0xC2, 0x3F, 0x0F, 0x84, 0x25, 0x02, 0x00, 0x00, 0x48, 0x89, 0x5C,
    0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x8B, 0xEC};

constexpr uint8_t kSigClearTok05[28] = {
    0xF6, 0xC2, 0x3F, 0x0F, 0x84, 0xBC, 0x01, 0x00, 0x00, 0x48, 0x89, 0x5C,
    0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x8B, 0xEC};

constexpr uint8_t kSigCopyA[48] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x83, 0xEC, 0x60, 0x83, 0x79, 0x24, 0x01, 0x4C, 0x8B, 0xFA, 0x4C,
    0x8B, 0xF1, 0x0F, 0x82, 0xB3, 0x00, 0x00, 0x00, 0x44, 0x8B, 0x69, 0x24};

constexpr uint8_t kSigRtBatch[28] = {
    0xF6, 0xC2, 0x01, 0x0F, 0x84, 0x92, 0x00, 0x00, 0x00, 0x44, 0x8B, 0x27,
    0x4D, 0x8B, 0xEF, 0x4C, 0x89, 0x7C, 0x24, 0x58, 0x44, 0x89, 0x64, 0x24,
    0x50, 0x45, 0x85, 0xE4};

constexpr uint8_t kSigRtResume[14] = {
    0x8B, 0x93, 0x24, 0x0B, 0x00, 0x00, 0x8B, 0xC2, 0xF7, 0xC2, 0x02, 0x00,
    0x01, 0x00};

constexpr uint8_t kSigUavTok8A[28] = {
    0x48, 0x83, 0xEC, 0x48, 0x48, 0x83, 0x02, 0x04, 0x48, 0x8B, 0x02, 0x83,
    0x64, 0x24, 0x24, 0x00, 0xC7, 0x44, 0x24, 0x20, 0x02, 0x00, 0x00, 0x00,
    0x44, 0x8B, 0x00, 0x44};

constexpr uint8_t kSigComputeEnd7D[28] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x02, 0x04, 0x48, 0x8B,
    0xD9, 0x33, 0xD2, 0xE8, 0x18, 0xB1, 0x87, 0xFF, 0x83, 0x8B, 0x24, 0x0B,
    0x00, 0x00, 0x20, 0xC6};

// ---- verified KTGL struct definitions --------------------------------------------------------------------------
struct CopyDesc {
    uint8_t* dstObj;     // +0x00 (+0x18 ID3D12Resource*, +0x20 uint32_t* statePtr, +0x28 uint64_t* stampPtr)
    uint8_t* srcObj;     // +0x08 (+0x18 ID3D12Resource*)
    uint32_t numBytes;   // +0x10 (zero-extended to uint64_t for CopyBufferRegion)
    uint32_t pad14;      // +0x14
    uint64_t srcOffset;  // +0x18
    uint64_t dstOffset;  // +0x20
};
static_assert(sizeof(CopyDesc) == 0x28, "CopyDesc size");
static_assert(offsetof(CopyDesc, dstObj) == 0x00, "CopyDesc::dstObj");
static_assert(offsetof(CopyDesc, srcObj) == 0x08, "CopyDesc::srcObj");
static_assert(offsetof(CopyDesc, numBytes) == 0x10, "CopyDesc::numBytes");
static_assert(offsetof(CopyDesc, srcOffset) == 0x18, "CopyDesc::srcOffset");
static_assert(offsetof(CopyDesc, dstOffset) == 0x20, "CopyDesc::dstOffset");

struct SynTokRange {
    uint8_t* begin;  // +0x00
    uint8_t* end;    // +0x08
};
static_assert(sizeof(SynTokRange) == 0x10, "SynTokRange size");

struct SynTokCursor {
    uint8_t* cur;              // +0x00
    const SynTokRange* range;  // +0x08
};
static_assert(sizeof(SynTokCursor) == 0x10, "SynTokCursor size");

// ---- engine function typedefs ----------------------------------------------------------------------------------
using GetCurrentPassRecordFn = uint8_t*(__fastcall*)(uint8_t* passTable);
using GetCurrentScissorFn    = void(__fastcall*)(uint8_t* ctx, void* unused, uint32_t outRect[4]);
using ClearRtvDsvTrackedFn   = void(__fastcall*)(uint8_t* ctx, uint32_t clearMask, uint32_t rgba8, float depth, uint32_t stencil);
using ClearTok05Fn           = void(__fastcall*)(uint8_t* ctx, uint32_t clearMask, const float* colorRGBA, float depth, uint32_t stencil);
using CopyBufferAFn          = void(__fastcall*)(uint8_t* resList, uint8_t* synCtx);
using TokUavBarrierFn        = void(__fastcall*)(uint8_t* ctx, SynTokCursor* cursor);
using TokComputeEndFn        = void(__fastcall*)(uint8_t* ctx, SynTokCursor* cursor);
using GetCopyDescVfn         = void(__fastcall*)(void* item, CopyDesc* outDesc);

// ---- atomic counters (8-byte aligned raw LONG64 so ClearState asm stub can lock-inc directly) ------------------
struct AtomicCounters {
    alignas(8) volatile LONG64 clearStateSkipped  = 0;
    alignas(8) volatile LONG64 clearBatchCalls    = 0;
    alignas(8) volatile LONG64 clearBarriersSaved = 0;
    alignas(8) volatile LONG64 copyBatchCalls     = 0;
    alignas(8) volatile LONG64 copyItemsTotal     = 0;
    alignas(8) volatile LONG64 copyBarriersSaved  = 0;
    alignas(8) volatile LONG64 rtBatchCalls       = 0;
    alignas(8) volatile LONG64 rtBarriersSaved    = 0;
    alignas(8) volatile LONG64 uavBatchCalls      = 0;
    alignas(8) volatile LONG64 uavBarriersSaved   = 0;
};

// ---- module state ----------------------------------------------------------------------------------------------
Config g_cfg{};
LogFn g_log = nullptr;
bool g_applied = false;
uint32_t g_activeMask = 0;

uint8_t* g_page = nullptr;
size_t g_pageOff = 0;

AtomicCounters g_counters{};

GetCurrentPassRecordFn g_fnGetPassRecord = nullptr;
GetCurrentScissorFn    g_fnGetScissor    = nullptr;
ClearRtvDsvTrackedFn   g_origClearTracked = nullptr;
ClearTok05Fn           g_origClearTok05   = nullptr;
CopyBufferAFn          g_origCopyA        = nullptr;
TokUavBarrierFn        g_origUavTok8A     = nullptr;
TokComputeEndFn        g_origComputeEnd7D = nullptr;

#define DLOG(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

// ---- barrier construction helpers ------------------------------------------------------------------------------
inline D3D12_RESOURCE_BARRIER MakeTransitionBarrier(ID3D12Resource* res, uint32_t before, uint32_t after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    b.Transition.pResource   = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = static_cast<D3D12_RESOURCE_STATES>(before);
    b.Transition.StateAfter  = static_cast<D3D12_RESOURCE_STATES>(after);
    return b;
}

inline D3D12_RESOURCE_BARRIER MakeUavBarrier(ID3D12Resource* res) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type          = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.Flags         = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    b.UAV.pResource = res;
    return b;
}

inline ID3D12GraphicsCommandList* GetCmdList(uint8_t* synCtx) {
    return *reinterpret_cast<ID3D12GraphicsCommandList**>(synCtx + 0x580);
}

inline bool HasTransitionResource(const D3D12_RESOURCE_BARRIER* arr, uint32_t n, const ID3D12Resource* res) {
    for (uint32_t i = 0; i < n; ++i) {
        if (arr[i].Transition.pResource == res) return true;
    }
    return false;
}

// ---- Target 2: DXB_ClearBatch (SynClearRtvDsvTracked 0x4591DC & SynTokClearRtvDsv05 0x2EFBDA4) -----------------
void ExecuteClearBatched(uint8_t* ctx, uint32_t clearMask, const float colorRGBA[4], float depth, uint32_t stencil) {
    uint8_t* pass = g_fnGetPassRecord(ctx + 0x18);
    if (!pass) return;

    uint32_t rect[4] = {0, 0, 0, 0};
    g_fnGetScissor(ctx, nullptr, rect);
    if (rect[2] == 0 || rect[3] == 0) return;

    uint8_t* baseRt = *reinterpret_cast<uint8_t**>(pass + 0x50);
    D3D12_RECT d3dRect{};
    UINT numRects = 0;
    const D3D12_RECT* pRects = nullptr;
    if (!baseRt || rect[0] != 0 || rect[1] != 0 ||
        rect[2] != *reinterpret_cast<const uint32_t*>(baseRt + 0x48) ||
        rect[3] != *reinterpret_cast<const uint32_t*>(baseRt + 0x4C)) {
        d3dRect.left   = static_cast<LONG>(rect[0]);
        d3dRect.top    = static_cast<LONG>(rect[1]);
        d3dRect.right  = static_cast<LONG>(rect[0] + rect[2]);
        d3dRect.bottom = static_cast<LONG>(rect[1] + rect[3]);
        numRects       = 1;
        pRects         = &d3dRect;
    }

    const bool doColor = (clearMask & 0x0Fu) != 0;
    const int32_t rtCount = *reinterpret_cast<const int32_t*>(pass + 0x00);
    const bool doRtvs = doColor && (rtCount > 0);

    uint8_t* dsv = *reinterpret_cast<uint8_t**>(pass + 0x08);
    const bool doDsv = ((clearMask & 0x30u) != 0) && (dsv != nullptr);
    if (!doRtvs && !doDsv) return;

    ID3D12GraphicsCommandList* list = GetCmdList(ctx);

    D3D12_RESOURCE_BARRIER barriers[9];
    uint32_t bCount = 0;
    uint32_t totalTransitions = 0;
    uint32_t emittedCalls = 0;

    // 1. Collect all RTV -> RENDER_TARGET (4) transitions (stamp == nullptr, exact SynTransitionResource semantics)
    if (doRtvs) {
        uint8_t** rts = reinterpret_cast<uint8_t**>(pass + 0x10);
        for (int32_t i = 0; i < rtCount; ++i) {
            uint8_t* rt = rts[i];
            if (!rt) continue;
            uint32_t* statePtr = *reinterpret_cast<uint32_t**>(rt + 0x18);
            ID3D12Resource* res = *reinterpret_cast<ID3D12Resource**>(rt + 0x10);
            if (!statePtr || !res) continue;
            const uint32_t cur = *statePtr;
            if (cur != static_cast<uint32_t>(D3D12_RESOURCE_STATE_RENDER_TARGET)) {
                if (bCount == 9 || HasTransitionResource(barriers, bCount, res)) {
                    list->ResourceBarrier(bCount, barriers);
                    ++emittedCalls;
                    bCount = 0;
                }
                barriers[bCount++] = MakeTransitionBarrier(res, cur, static_cast<uint32_t>(D3D12_RESOURCE_STATE_RENDER_TARGET));
                *statePtr = static_cast<uint32_t>(D3D12_RESOURCE_STATE_RENDER_TARGET);
                ++totalTransitions;
            }
        }
    }

    // 2. Collect DSV -> DEPTH_WRITE (0x10) transition into the SAME batch
    if (doDsv) {
        uint32_t* statePtr = *reinterpret_cast<uint32_t**>(dsv + 0x18);
        ID3D12Resource* res = *reinterpret_cast<ID3D12Resource**>(dsv + 0x10);
        if (statePtr && res) {
            const uint32_t cur = *statePtr;
            if (cur != static_cast<uint32_t>(D3D12_RESOURCE_STATE_DEPTH_WRITE)) {
                if (bCount == 9 || HasTransitionResource(barriers, bCount, res)) {
                    list->ResourceBarrier(bCount, barriers);
                    ++emittedCalls;
                    bCount = 0;
                }
                barriers[bCount++] = MakeTransitionBarrier(res, cur, static_cast<uint32_t>(D3D12_RESOURCE_STATE_DEPTH_WRITE));
                *statePtr = static_cast<uint32_t>(D3D12_RESOURCE_STATE_DEPTH_WRITE);
                ++totalTransitions;
            }
        }
    }

    // 3. Emit ONE batched ResourceBarrier for all RTVs + DSV
    if (bCount > 0) {
        list->ResourceBarrier(bCount, barriers);
        ++emittedCalls;
    }

    if (totalTransitions > 0) {
        InterlockedIncrement64(&g_counters.clearBatchCalls);
        if (totalTransitions > emittedCalls) {
            InterlockedAdd64(&g_counters.clearBarriersSaved, static_cast<LONG64>(totalTransitions - emittedCalls));
        }
    }

    // 4. Emit all ClearRenderTargetView calls back-to-back
    if (doRtvs) {
        uint8_t** rts = reinterpret_cast<uint8_t**>(pass + 0x10);
        for (int32_t i = 0; i < rtCount; ++i) {
            uint8_t* rt = rts[i];
            if (!rt) continue;
            D3D12_CPU_DESCRIPTOR_HANDLE h{};
            h.ptr = *reinterpret_cast<const SIZE_T*>(rt + 0x30);
            list->ClearRenderTargetView(h, colorRGBA, numRects, pRects);
        }
    }

    // 5. Emit ClearDepthStencilView
    if (doDsv) {
        D3D12_CPU_DESCRIPTOR_HANDLE h{};
        h.ptr = *reinterpret_cast<const SIZE_T*>(dsv + 0x30);
        const UINT clearFlags = ((clearMask & 0x10u) ? static_cast<UINT>(D3D12_CLEAR_FLAG_DEPTH) : 0u) |
                                ((clearMask & 0x20u) ? static_cast<UINT>(D3D12_CLEAR_FLAG_STENCIL) : 0u);
        list->ClearDepthStencilView(h, static_cast<D3D12_CLEAR_FLAGS>(clearFlags), depth, static_cast<UINT8>(stencil), numRects, pRects);
    }
}

void __fastcall HookSynClearRtvDsvTracked(uint8_t* ctx, uint32_t clearMask, uint32_t rgba8, float depth, uint32_t stencil) {
    if ((clearMask & 0x3Fu) == 0) return;

    // Guard against unexpected rtCount > 8 by falling back to original function
    uint8_t* pass = g_fnGetPassRecord(ctx + 0x18);
    if (!pass) return;
    if (*reinterpret_cast<const int32_t*>(pass + 0x00) > 8) {
        g_origClearTracked(ctx, clearMask, rgba8, depth, stencil);
        return;
    }

    constexpr float kInv255 = 1.0f / 255.0f;  // bit-identical to v2.02 constant at 0x3BD44A0 (0x3B808081)
    float colorRGBA[4];
    colorRGBA[0] = static_cast<float>(rgba8 & 0xFFu) * kInv255;
    colorRGBA[1] = static_cast<float>((rgba8 >> 8) & 0xFFu) * kInv255;
    colorRGBA[2] = static_cast<float>((rgba8 >> 16) & 0xFFu) * kInv255;
    colorRGBA[3] = static_cast<float>((rgba8 >> 24) & 0xFFu) * kInv255;

    ExecuteClearBatched(ctx, clearMask, colorRGBA, depth, stencil);
}

void __fastcall HookSynTokClearRtvDsv05(uint8_t* ctx, uint32_t clearMask, const float* colorRGBA, float depth, uint32_t stencil) {
    if ((clearMask & 0x3Fu) == 0) return;

    uint8_t* pass = g_fnGetPassRecord(ctx + 0x18);
    if (!pass) return;
    if (*reinterpret_cast<const int32_t*>(pass + 0x00) > 8) {
        g_origClearTok05(ctx, clearMask, colorRGBA, depth, stencil);
        return;
    }

    float localColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if ((clearMask & 0x0Fu) != 0 && colorRGBA != nullptr) {
        memcpy(localColor, colorRGBA, sizeof(localColor));
    }

    ExecuteClearBatched(ctx, clearMask, localColor, depth, stencil);
}

// ---- Target 3: DXB_CopyBatch (SynUpdateBufferCopyA 0x7F6574) ---------------------------------------------------
constexpr uint32_t kMaxCopyChunk = 64;

struct CopyOp {
    ID3D12Resource* dstRes;
    ID3D12Resource* srcRes;
    uint64_t dstOffset;
    uint64_t srcOffset;
    uint64_t numBytes;
};

struct TrackedCopyDst {
    ID3D12Resource* res;
    uint32_t* statePtr;
    uint64_t* stampPtr;
    uint32_t origState;
};

inline bool RangesOverlap(uint64_t offA, uint64_t lenA, uint64_t offB, uint64_t lenB) {
    const uint64_t endA = offA + lenA;
    const uint64_t endB = offB + lenB;
    return (offA < endB) && (offB < endA);
}

void FlushCopyChunk(ID3D12GraphicsCommandList* list,
                    const CopyOp* ops, uint32_t opCount,
                    const TrackedCopyDst* tracked, uint32_t trackedCount,
                    const D3D12_RESOURCE_BARRIER* preBarriers, uint32_t preCount,
                    uint32_t stockSingleBarrierCalls) {
    if (opCount == 0) return;

    uint32_t ourCalls = 0;

    // 1. Emit ONE batched pre-barrier (all -> COPY_DEST)
    if (preCount > 0) {
        list->ResourceBarrier(preCount, preBarriers);
        ++ourCalls;
    }

    // 2. Emit all CopyBufferRegion calls back-to-back
    for (uint32_t i = 0; i < opCount; ++i) {
        list->CopyBufferRegion(ops[i].dstRes, ops[i].dstOffset, ops[i].srcRes, ops[i].srcOffset, ops[i].numBytes);
    }

    // 3. Collect and emit ONE batched post-barrier (restore each unique dstRes -> origState)
    D3D12_RESOURCE_BARRIER postBarriers[kMaxCopyChunk];
    uint32_t postCount = 0;
    for (uint32_t t = 0; t < trackedCount; ++t) {
        const uint32_t cur = *tracked[t].statePtr;
        if (cur != tracked[t].origState) {
            postBarriers[postCount++] = MakeTransitionBarrier(tracked[t].res, cur, tracked[t].origState);
            *tracked[t].statePtr = tracked[t].origState;
        }
    }
    if (postCount > 0) {
        list->ResourceBarrier(postCount, postBarriers);
        ++ourCalls;
    }

    if (stockSingleBarrierCalls > ourCalls) {
        InterlockedAdd64(&g_counters.copyBarriersSaved, static_cast<LONG64>(stockSingleBarrierCalls - ourCalls));
    }
}

void __fastcall HookSynUpdateBufferCopyA(uint8_t* resList, uint8_t* synCtx) {
    const uint32_t count = *reinterpret_cast<const uint32_t*>(resList + 0x24);
    if (count == 0) return;
    if (count == 1) {
        // Single item: 0 barriers saveable, run original directly.
        g_origCopyA(resList, synCtx);
        return;
    }

    InterlockedIncrement64(&g_counters.copyBatchCalls);
    InterlockedAdd64(&g_counters.copyItemsTotal, static_cast<LONG64>(count));

    const uint8_t* entries = *reinterpret_cast<const uint8_t* const*>(resList + 0x10);
    ID3D12GraphicsCommandList* list = GetCmdList(synCtx);
    const uint64_t curStamp = *reinterpret_cast<const uint64_t*>(synCtx + 0x6D0);

    CopyOp ops[kMaxCopyChunk];
    TrackedCopyDst tracked[kMaxCopyChunk];
    D3D12_RESOURCE_BARRIER preBarriers[kMaxCopyChunk];
    uint32_t opCount = 0;
    uint32_t trackedCount = 0;
    uint32_t preCount = 0;
    uint32_t stockSingleCalls = 0;

    for (uint32_t i = 0; i < count; ++i) {
        void* item = *reinterpret_cast<void* const*>(entries + static_cast<size_t>(i) * 0x10u);
        auto** vtbl = *reinterpret_cast<void***>(item);
        auto getDesc = reinterpret_cast<GetCopyDescVfn>(vtbl[0x58 / sizeof(void*)]);

        CopyDesc desc{};
        getDesc(item, &desc);

        ID3D12Resource* dstRes = *reinterpret_cast<ID3D12Resource**>(desc.dstObj + 0x18);
        uint32_t* statePtr     = *reinterpret_cast<uint32_t**>(desc.dstObj + 0x20);
        uint64_t* stampPtr     = *reinterpret_cast<uint64_t**>(desc.dstObj + 0x28);
        ID3D12Resource* srcRes = *reinterpret_cast<ID3D12Resource**>(desc.srcObj + 0x18);
        const uint64_t nBytes  = static_cast<uint64_t>(desc.numBytes);

        // Check chunk capacity and cross-copy hazards (src==dst, overlapping dst range, or statePtr mismatch).
        bool needFlush = (opCount >= kMaxCopyChunk);
        int existingIdx = -1;

        if (!needFlush) {
            for (uint32_t t = 0; t < trackedCount; ++t) {
                if (tracked[t].res == srcRes) {
                    needFlush = true;
                    break;
                }
                if (tracked[t].res == dstRes) {
                    existingIdx = static_cast<int>(t);
                    if (tracked[t].statePtr != statePtr || tracked[t].stampPtr != stampPtr) {
                        needFlush = true;
                        break;
                    }
                }
            }
        }
        if (!needFlush) {
            for (uint32_t m = 0; m < opCount; ++m) {
                if (ops[m].srcRes == dstRes) {
                    needFlush = true;
                    break;
                }
                if (existingIdx >= 0 && ops[m].dstRes == dstRes &&
                    RangesOverlap(ops[m].dstOffset, ops[m].numBytes, desc.dstOffset, nBytes)) {
                    needFlush = true;
                    break;
                }
            }
        }

        if (needFlush) {
            FlushCopyChunk(list, ops, opCount, tracked, trackedCount, preBarriers, preCount, stockSingleCalls);
            opCount = 0;
            trackedCount = 0;
            preCount = 0;
            stockSingleCalls = 0;
            existingIdx = -1;
        }

        if (existingIdx < 0) {
            // Exact SynUpdateBufferCopyA + SynTransitionResource semantics:
            //   1) Save origState = *statePtr BEFORE the list-stamp reset!
            //   2) If stampPtr && *stampPtr != curStamp: *statePtr = COMMON (0), *stampPtr = curStamp.
            //   3) If *statePtr != COPY_DEST (0x400): emit transition *statePtr -> COPY_DEST, *statePtr = COPY_DEST.
            const uint32_t origState = *statePtr;
            if (stampPtr && *stampPtr != curStamp) {
                *statePtr = 0u;  // D3D12_RESOURCE_STATE_COMMON
                *stampPtr = curStamp;
            }
            const uint32_t curState = *statePtr;
            if (curState != static_cast<uint32_t>(D3D12_RESOURCE_STATE_COPY_DEST)) {
                preBarriers[preCount++] = MakeTransitionBarrier(dstRes, curState, static_cast<uint32_t>(D3D12_RESOURCE_STATE_COPY_DEST));
                *statePtr = static_cast<uint32_t>(D3D12_RESOURCE_STATE_COPY_DEST);
                ++stockSingleCalls;
            }
            if (origState != static_cast<uint32_t>(D3D12_RESOURCE_STATE_COPY_DEST)) {
                ++stockSingleCalls;  // stock post-copy restore call
            }
            tracked[trackedCount++] = TrackedCopyDst{dstRes, statePtr, stampPtr, origState};
        } else {
            // Same dstRes with disjoint byte range: already in COPY_DEST!
            // Stock would have bounced origState -> COPY_DEST -> origState (2 barriers) when origState != COPY_DEST.
            if (tracked[existingIdx].origState != static_cast<uint32_t>(D3D12_RESOURCE_STATE_COPY_DEST)) {
                stockSingleCalls += 2;
            }
        }

        ops[opCount++] = CopyOp{dstRes, srcRes, desc.dstOffset, desc.srcOffset, nBytes};
    }

    FlushCopyChunk(list, ops, opCount, tracked, trackedCount, preBarriers, preCount, stockSingleCalls);
}

// ---- Target 4: DXB_RtBatch (SynFlushGfxStateForDraw 0x1180D0, dirtyFlags&1 block 0x118235..0x1182C1) -----------
void __fastcall FlushRtDsvHelper(uint8_t* ctx, uint8_t* pass) {
    ID3D12GraphicsCommandList* list = GetCmdList(ctx);

    const uint32_t rawRtCount = *reinterpret_cast<const uint32_t*>(pass + 0x00);
    const uint32_t rtCount = rawRtCount <= 8u ? rawRtCount : 8u;

    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles[8]{};
    D3D12_RESOURCE_BARRIER barriers[9];
    uint32_t bCount = 0;
    uint32_t totalTransitions = 0;
    uint32_t emittedCalls = 0;

    // 1. Collect RTV handles and RT -> RENDER_TARGET (4) transitions
    uint8_t** rts = reinterpret_cast<uint8_t**>(pass + 0x10);
    for (uint32_t i = 0; i < rtCount; ++i) {
        uint8_t* rt = rts[i];
        rtvHandles[i].ptr = *reinterpret_cast<const SIZE_T*>(rt + 0x30);
        uint32_t* statePtr = *reinterpret_cast<uint32_t**>(rt + 0x18);
        const uint32_t cur = *statePtr;
        if (cur != static_cast<uint32_t>(D3D12_RESOURCE_STATE_RENDER_TARGET)) {
            ID3D12Resource* res = *reinterpret_cast<ID3D12Resource**>(rt + 0x10);
            if (bCount == 9 || HasTransitionResource(barriers, bCount, res)) {
                list->ResourceBarrier(bCount, barriers);
                ++emittedCalls;
                bCount = 0;
            }
            barriers[bCount++] = MakeTransitionBarrier(res, cur, static_cast<uint32_t>(D3D12_RESOURCE_STATE_RENDER_TARGET));
            *statePtr = static_cast<uint32_t>(D3D12_RESOURCE_STATE_RENDER_TARGET);
            ++totalTransitions;
        }
    }

    // 2. Compute DSV target state identically to 0x118457..0x1184B5 & collect DSV transition
    uint8_t* dsv = *reinterpret_cast<uint8_t**>(pass + 0x08);
    const D3D12_CPU_DESCRIPTOR_HANDLE* pDsvHandle = nullptr;
    if (dsv != nullptr) {
        pDsvHandle = reinterpret_cast<const D3D12_CPU_DESCRIPTOR_HANDLE*>(dsv + 0x30);
        const uint32_t dirty = *reinterpret_cast<const uint32_t*>(ctx + 0xB24);
        uint32_t* dsvStatePtr = *reinterpret_cast<uint32_t**>(dsv + 0x18);
        const uint32_t curDsv = *dsvStatePtr;

        uint32_t targetDsv = 0;
        if (*(ctx + 0x188) != 0 || ((*(ctx + 0x780) & 0x20u) != 0 && *(ctx + 0x785) != 0)) {
            targetDsv = static_cast<uint32_t>(D3D12_RESOURCE_STATE_DEPTH_WRITE);  // 0x10
        } else {
            targetDsv = ((dirty & 0x10000u) != 0) ? 0xC0u : (curDsv & 0xC0u);
            targetDsv |= static_cast<uint32_t>(D3D12_RESOURCE_STATE_DEPTH_READ);  // 0x20
        }

        if (targetDsv != curDsv) {
            ID3D12Resource* dsvRes = *reinterpret_cast<ID3D12Resource**>(dsv + 0x10);
            if (bCount == 9 || HasTransitionResource(barriers, bCount, dsvRes)) {
                list->ResourceBarrier(bCount, barriers);
                ++emittedCalls;
                bCount = 0;
            }
            barriers[bCount++] = MakeTransitionBarrier(dsvRes, curDsv, targetDsv);
            *dsvStatePtr = targetDsv;
            ++totalTransitions;
        }

        // Clear DSV dirty bits (bit 1 and bit 16) before OMSetRenderTargets, matching 0x1184A6.
        *reinterpret_cast<uint32_t*>(ctx + 0xB24) = dirty & 0xFFFEFFFDu;
    }

    // 3. Emit ONE batched ResourceBarrier(N), then OMSetRenderTargets
    if (bCount > 0) {
        list->ResourceBarrier(bCount, barriers);
        ++emittedCalls;
    }

    if (totalTransitions > 0) {
        InterlockedIncrement64(&g_counters.rtBatchCalls);
        if (totalTransitions > emittedCalls) {
            InterlockedAdd64(&g_counters.rtBarriersSaved, static_cast<LONG64>(totalTransitions - emittedCalls));
        }
    }

    list->OMSetRenderTargets(rtCount, rtvHandles, FALSE, pDsvHandle);
}

// ---- Target 5: DXB_UavBatch (SynTokUavBarrier 0x113A0C & SynTokComputeEnd 0x8988A8) ----------------------------
inline bool IsValidCursorRange(const SynTokCursor* cursor) {
    if (!cursor || !cursor->range) return false;
    const uint8_t* begin = cursor->range->begin;
    const uint8_t* end   = cursor->range->end;
    const uint8_t* cur   = cursor->cur;
    if (!begin || !end || cur < begin || cur > end) return false;
    return static_cast<size_t>(end - begin) <= (64u * 1024u * 1024u);
}

inline ID3D12Resource* ReadUnalignedResPtr(const uint8_t* p) {
    uint64_t v = 0;
    memcpy(&v, p, sizeof(v));
    return reinterpret_cast<ID3D12Resource*>(static_cast<uintptr_t>(v));
}

void __fastcall HookSynTokUavBarrier(uint8_t* ctx, SynTokCursor* cursor) {
    // Consume the current tok 0x8A (4-byte header + 8-byte ID3D12Resource* = 12 bytes)
    uint8_t* cur = cursor->cur + 4;
    ID3D12Resource* firstRes = ReadUnalignedResPtr(cur);
    cur += 8;
    cursor->cur = cur;

    constexpr uint32_t kMaxUavBatch = 32;
    D3D12_RESOURCE_BARRIER barriers[kMaxUavBatch];
    uint32_t count = 0;
    bool hasGlobal = (firstRes == nullptr);
    if (!hasGlobal) {
        barriers[count++] = MakeUavBarrier(firstRes);
    }

    uint32_t rawTokens = 1;

    // Coalesce strictly adjacent tok 0x8A (UAV barrier) and tok 0x7D (ComputeEnd = global UAV barrier).
    // Zero GPU commands execute between adjacent tokens, so batching (and global-UAV subsumption) is 100% spec-exact.
    if (IsValidCursorRange(cursor)) {
        const uint8_t* const end = cursor->range->end;
        while (cur + 4 <= end) {
            uint16_t tok = 0;
            memcpy(&tok, cur, sizeof(tok));

            if (tok == 0x008Au && cur + 12 <= end) {
                if (!hasGlobal && count >= kMaxUavBatch) break;
                ID3D12Resource* res = ReadUnalignedResPtr(cur + 4);
                cur += 12;
                ++rawTokens;
                if (res == nullptr) {
                    hasGlobal = true;
                } else if (!hasGlobal) {
                    bool dup = false;
                    for (uint32_t i = 0; i < count; ++i) {
                        if (barriers[i].UAV.pResource == res) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        barriers[count++] = MakeUavBarrier(res);
                    }
                }
            } else if (tok == 0x007Du) {
                // SynTokComputeEnd: consumes 4 bytes, issues global UAV(NULL) barrier, sets dirtyFlags|=0x20 & inCompute=0.
                cur += 4;
                ++rawTokens;
                hasGlobal = true;
                *reinterpret_cast<uint32_t*>(ctx + 0xB24) |= 0x20u;
                *(ctx + 0x541) = 0;
            } else {
                break;
            }
        }
        cursor->cur = cur;
    }

    ID3D12GraphicsCommandList* list = GetCmdList(ctx);
    if (hasGlobal) {
        D3D12_RESOURCE_BARRIER g = MakeUavBarrier(nullptr);
        list->ResourceBarrier(1, &g);
    } else {
        list->ResourceBarrier(count, barriers);
    }

    if (rawTokens > 1) {
        InterlockedIncrement64(&g_counters.uavBatchCalls);
        InterlockedAdd64(&g_counters.uavBarriersSaved, static_cast<LONG64>(rawTokens - 1));
    }
}

void __fastcall HookSynTokComputeEnd(uint8_t* ctx, SynTokCursor* cursor) {
    // Exact SynTokComputeEnd semantics: consume 4-byte header, emit global UAV(NULL) barrier,
    // set ctx+0xB24 |= 0x20 and ctx+0x541 = 0.
    uint8_t* cur = cursor->cur + 4;
    cursor->cur = cur;

    uint32_t absorbed = 0;
    if (IsValidCursorRange(cursor)) {
        const uint8_t* const end = cursor->range->end;
        while (cur + 4 <= end) {
            uint16_t tok = 0;
            memcpy(&tok, cur, sizeof(tok));
            if (tok == 0x008Au && cur + 12 <= end) {
                // Adjacent tok 0x8A immediately after global UAV(NULL) with zero commands between -> redundant.
                cur += 12;
                ++absorbed;
            } else if (tok == 0x007Du) {
                cur += 4;
                ++absorbed;
            } else {
                break;
            }
        }
        cursor->cur = cur;
    }

    ID3D12GraphicsCommandList* list = GetCmdList(ctx);
    D3D12_RESOURCE_BARRIER g = MakeUavBarrier(nullptr);
    list->ResourceBarrier(1, &g);

    *reinterpret_cast<uint32_t*>(ctx + 0xB24) |= 0x20u;
    *(ctx + 0x541) = 0;

    if (absorbed > 0) {
        InterlockedIncrement64(&g_counters.uavBatchCalls);
        InterlockedAdd64(&g_counters.uavBarriersSaved, static_cast<LONG64>(absorbed));
    }
}

// ---- near-page memory allocation & atomic code patching (same proven pattern as poolopt.cpp) -------------------
uint8_t* AllocIn(uintptr_t lo, uintptr_t hi, size_t size) {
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
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(c), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) {
                    return static_cast<uint8_t*>(p);
                }
            }
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

uint8_t* AllocNear(uintptr_t lo, uintptr_t hi, size_t size) {
    const uintptr_t span = hi > lo ? (hi - lo) : 0;
    const uintptr_t reach = span < 0x7FF00000ull ? (0x7FF00000ull - span) : 0x70000000ull;
    if (uint8_t* p = AllocIn(hi, hi + reach, size)) return p;
    return AllocIn(lo > reach + 0x10000ull ? lo - reach : 0x10000ull, lo, size);
}

bool WriteCodeBytes(uintptr_t addr, const uint8_t* bytes, size_t len) {
    const uintptr_t w8  = addr & ~uintptr_t(7);
    const uintptr_t w16 = addr & ~uintptr_t(15);
    const bool fit8  = (addr + len <= w8 + 8);
    const bool fit16 = !fit8 && (addr + len <= w16 + 16);
    void* win = fit8 ? reinterpret_cast<void*>(w8)
                     : (fit16 ? reinterpret_cast<void*>(w16) : reinterpret_cast<void*>(addr));
    const size_t wlen = fit8 ? 8 : (fit16 ? 16 : len);

    DWORD oldProt = 0;
    DWORD tmpProt = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &oldProt)) return false;

    bool ok = false;
    if (fit8) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w8);
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy(reinterpret_cast<uint8_t*>(&nw) + (addr - w8), bytes, len);
        ok = (InterlockedCompareExchange64(q, nw, cur) == cur);
    } else if (fit16) {
        volatile LONG64* q = reinterpret_cast<volatile LONG64*>(w16);
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy(reinterpret_cast<uint8_t*>(nw) + (addr - w16), bytes, len);
        ok = (_InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0);
    } else {
        memcpy(reinterpret_cast<void*>(addr), bytes, len);
        ok = true;
    }

    VirtualProtect(win, wlen, oldProt, &tmpProt);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

uint8_t* AllocSlot(size_t bytes) {
    const size_t aligned = (bytes + 15u) & ~size_t(15u);
    if (!g_page || g_pageOff + aligned > 4096u) return nullptr;
    uint8_t* p = g_page + g_pageOff;
    g_pageOff += aligned;
    return p;
}

bool CheckBoundsAndSig(const uint8_t* base, size_t imageSize, uint32_t rva, const uint8_t* sig, size_t sigLen) {
    if (static_cast<size_t>(Grva(rva)) + sigLen > imageSize) return false;
    return memcmp(base + Grva(rva), sig, sigLen) == 0;
}

bool DecodeRel32Call(const uint8_t* base, size_t imageSize, uint32_t callRva, uintptr_t* outTarget) {
    if (static_cast<size_t>(callRva) + 5u > imageSize) return false;
    if (base[callRva] != 0xE8u) return false;
    int32_t rel = 0;
    memcpy(&rel, base + callRva + 1, sizeof(rel));
    *outTarget = reinterpret_cast<uintptr_t>(base + callRva + 5) + static_cast<intptr_t>(rel);
    return true;
}

bool InstallPrologueHook(uintptr_t target, size_t stealLen, const void* detourFn, void** outOrig,
                         bool isTestDl3FJeRet) {
    if (!outOrig || stealLen < 5 || stealLen > 12) return false;

    uint8_t* slot = AllocSlot(64);
    if (!slot) return false;

    // 1. Detour thunk at slot+0x00: mov rax, imm64 ; jmp rax (12 bytes; rax is dead on entry to all hooked targets)
    uint8_t* thunk = slot;
    const uint64_t fnAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(detourFn));
    thunk[0] = 0x48;
    thunk[1] = 0xB8;
    memcpy(thunk + 2, &fnAddr, 8);
    thunk[10] = 0xFF;
    thunk[11] = 0xE0;

    // 2. Original trampoline at slot+0x10
    uint8_t* tramp = slot + 0x10;
    size_t tLen = 0;
    if (isTestDl3FJeRet) {
        // Relocate `test dl, 0x3f ; je <ret>` (9 bytes) into RIP-independent `test dl, 0x3f ; jne +1 ; ret` (6 bytes)
        tramp[0] = 0xF6;
        tramp[1] = 0xC2;
        tramp[2] = 0x3F;
        tramp[3] = 0x75;
        tramp[4] = 0x01;
        tramp[5] = 0xC3;
        tLen = 6;
    } else {
        memcpy(tramp, reinterpret_cast<const void*>(target), stealLen);
        tLen = stealLen;
    }
    tramp[tLen + 0] = 0xFF;
    tramp[tLen + 1] = 0x25;
    tramp[tLen + 2] = 0x00;
    tramp[tLen + 3] = 0x00;
    tramp[tLen + 4] = 0x00;
    tramp[tLen + 5] = 0x00;
    const uint64_t retAddr = static_cast<uint64_t>(target + stealLen);
    memcpy(tramp + tLen + 6, &retAddr, 8);

    FlushInstructionCache(GetCurrentProcess(), slot, 64);

    // Publish trampoline pointer BEFORE patching entry bytes
    *outOrig = tramp;
    MemoryBarrier();

    // 3. Patch target entry: E9 rel32 + multi-byte NOP pad to stealLen
    const intptr_t disp = reinterpret_cast<intptr_t>(thunk) - static_cast<intptr_t>(target + 5);
    if (disp < INT32_MIN || disp > INT32_MAX) {
        *outOrig = nullptr;
        return false;
    }
    uint8_t patch[12];
    patch[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(disp);
    memcpy(patch + 1, &rel, 4);

    const size_t pad = stealLen - 5;
    if (pad == 1) {
        patch[5] = 0x90;
    } else if (pad == 2) {
        patch[5] = 0x66;
        patch[6] = 0x90;
    } else if (pad == 3) {
        patch[5] = 0x0F;
        patch[6] = 0x1F;
        patch[7] = 0x00;
    } else if (pad == 4) {
        patch[5] = 0x0F;
        patch[6] = 0x1F;
        patch[7] = 0x40;
        patch[8] = 0x00;
    } else if (pad > 4) {
        memset(patch + 5, 0x90, pad);
    }

    if (!WriteCodeBytes(target, patch, stealLen)) {
        *outOrig = nullptr;
        return false;
    }
    return true;
}

// ---- per-feature installers ------------------------------------------------------------------------------------
bool InstallClearState(uint8_t* base, size_t imageSize) {
    if (!CheckBoundsAndSig(base, imageSize, kRvaClearStateCheck, kSigClearState, sizeof(kSigClearState))) {
        DLOG("DXB: ClearState signature mismatch at +0x%X - skipped", kRvaClearStateCheck);
        return false;
    }
    uint8_t* stub = AllocSlot(32);
    if (!stub) return false;

    // mov rax, &g_counters.clearStateSkipped ; lock inc qword ptr [rax] ; ret  (15 bytes)
    const uint64_t cntAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&g_counters.clearStateSkipped));
    stub[0]  = 0x48;
    stub[1]  = 0xB8;
    memcpy(stub + 2, &cntAddr, 8);
    stub[10] = 0xF0;
    stub[11] = 0x48;
    stub[12] = 0xFF;
    stub[13] = 0x00;
    stub[14] = 0xC3;
    FlushInstructionCache(GetCurrentProcess(), stub, 16);

    const uintptr_t patchAddr = reinterpret_cast<uintptr_t>(base + Grva(kRvaClearStatePatch));
    const intptr_t disp = reinterpret_cast<intptr_t>(stub) - static_cast<intptr_t>(patchAddr + 5);
    if (disp < INT32_MIN || disp > INT32_MAX) return false;

    // call stub (5) + 6-byte NOP (replacing 11 bytes 0x490D9B..0x490DA5)
    uint8_t patch[11] = {0xE8, 0, 0, 0, 0, 0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    const int32_t rel = static_cast<int32_t>(disp);
    memcpy(patch + 1, &rel, 4);

    if (!WriteCodeBytes(patchAddr, patch, sizeof(patch))) {
        DLOG("DXB: ClearState WriteCodeBytes failed at +0x%X", kRvaClearStatePatch);
        return false;
    }
    DLOG("DXB: ClearState installed (CmdListRingClose +0x%X: skip redundant ClearState(NULL) before Close)", kRvaClearStatePatch);
    return true;
}

bool InstallClearBatch(uint8_t* base, size_t imageSize) {
    const bool okTracked = CheckBoundsAndSig(base, imageSize, kRvaClearTracked, kSigClearTracked, sizeof(kSigClearTracked));
    const bool okTok05   = CheckBoundsAndSig(base, imageSize, kRvaClearTok05, kSigClearTok05, sizeof(kSigClearTok05));
    if (!okTracked && !okTok05) {
        DLOG("DXB: ClearBatch signature mismatch at +0x%X and +0x%X - skipped", kRvaClearTracked, kRvaClearTok05);
        return false;
    }

    // Resolve engine helpers directly from verified E8 calls inside the matched target (+0x45 / +0x5F)
    const uint32_t srcRva = okTracked ? Grva(kRvaClearTracked) : Grva(kRvaClearTok05);
    uintptr_t passRecAddr = 0;
    uintptr_t scissorAddr = 0;
    if (!DecodeRel32Call(base, imageSize, srcRva + 0x45u, &passRecAddr) ||
        !DecodeRel32Call(base, imageSize, srcRva + 0x5Fu, &scissorAddr)) {
        DLOG("DXB: ClearBatch failed to decode helper calls inside +0x%X - skipped", srcRva);
        return false;
    }

    // Cross-check if both matched that both resolve to identical helper addresses
    if (okTracked && okTok05) {
        uintptr_t p2 = 0;
        uintptr_t s2 = 0;
        if (!DecodeRel32Call(base, imageSize, Grva(kRvaClearTok05) + 0x45u, &p2) ||
            !DecodeRel32Call(base, imageSize, Grva(kRvaClearTok05) + 0x5Fu, &s2) ||
            p2 != passRecAddr || s2 != scissorAddr) {
            DLOG("DXB: ClearBatch helper cross-check mismatch - skipped");
            return false;
        }
    }

    g_fnGetPassRecord = reinterpret_cast<GetCurrentPassRecordFn>(passRecAddr);
    g_fnGetScissor    = reinterpret_cast<GetCurrentScissorFn>(scissorAddr);

    int installed = 0;
    if (okTracked) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaClearTracked)), 9,
                                reinterpret_cast<const void*>(&HookSynClearRtvDsvTracked),
                                reinterpret_cast<void**>(&g_origClearTracked), true)) {
            ++installed;
        } else {
            DLOG("DXB: ClearBatch failed to hook SynClearRtvDsvTracked (+0x%X)", kRvaClearTracked);
        }
    }
    if (okTok05) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaClearTok05)), 9,
                                reinterpret_cast<const void*>(&HookSynTokClearRtvDsv05),
                                reinterpret_cast<void**>(&g_origClearTok05), true)) {
            ++installed;
        } else {
            DLOG("DXB: ClearBatch failed to hook SynTokClearRtvDsv05 (+0x%X)", kRvaClearTok05);
        }
    }

    if (installed > 0) {
        DLOG("DXB: ClearBatch installed (%d/2 hooks: SynClearRtvDsvTracked +0x%X, SynTokClearRtvDsv05 +0x%X)",
             installed, kRvaClearTracked, kRvaClearTok05);
        return true;
    }
    return false;
}

bool InstallCopyBatch(uint8_t* base, size_t imageSize) {
    if (!CheckBoundsAndSig(base, imageSize, kRvaCopyA, kSigCopyA, sizeof(kSigCopyA))) {
        DLOG("DXB: CopyBatch signature mismatch at +0x%X - skipped", kRvaCopyA);
        return false;
    }
    if (!InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaCopyA)), 5,
                             reinterpret_cast<const void*>(&HookSynUpdateBufferCopyA),
                             reinterpret_cast<void**>(&g_origCopyA), false)) {
        DLOG("DXB: CopyBatch failed to hook SynUpdateBufferCopyA (+0x%X)", kRvaCopyA);
        return false;
    }
    DLOG("DXB: CopyBatch installed (SynUpdateBufferCopyA +0x%X)", kRvaCopyA);
    return true;
}

bool InstallRtBatch(uint8_t* base, size_t imageSize) {
    if (!CheckBoundsAndSig(base, imageSize, kRvaRtCheck, kSigRtBatch, sizeof(kSigRtBatch)) ||
        !CheckBoundsAndSig(base, imageSize, kRvaRtResume, kSigRtResume, sizeof(kSigRtResume))) {
        DLOG("DXB: RtBatch signature mismatch at +0x%X/+0x%X - skipped", kRvaRtCheck, kRvaRtResume);
        return false;
    }

    uint8_t* stub = AllocSlot(32);
    if (!stub) return false;

    // sub rsp, 0x28 ; mov rcx, rbx ; mov rdx, rdi ; mov rax, &FlushRtDsvHelper ; call rax ; add rsp, 0x28 ; ret (27 B)
    const uint64_t fnAddr = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&FlushRtDsvHelper));
    stub[0]  = 0x48; stub[1]  = 0x83; stub[2]  = 0xEC; stub[3]  = 0x28;  // sub rsp, 0x28
    stub[4]  = 0x48; stub[5]  = 0x89; stub[6]  = 0xD9;                   // mov rcx, rbx
    stub[7]  = 0x48; stub[8]  = 0x89; stub[9]  = 0xFA;                   // mov rdx, rdi
    stub[10] = 0x48; stub[11] = 0xB8;                                    // mov rax, imm64
    memcpy(stub + 12, &fnAddr, 8);
    stub[20] = 0xFF; stub[21] = 0xD0;                                    // call rax
    stub[22] = 0x48; stub[23] = 0x83; stub[24] = 0xC4; stub[25] = 0x28;  // add rsp, 0x28
    stub[26] = 0xC3;                                                     // ret
    FlushInstructionCache(GetCurrentProcess(), stub, 32);

    const uintptr_t patchAddr  = reinterpret_cast<uintptr_t>(base + Grva(kRvaRtPatch));
    const uintptr_t resumeAddr = reinterpret_cast<uintptr_t>(base + Grva(kRvaRtResume));
    const intptr_t callDisp = reinterpret_cast<intptr_t>(stub) - static_cast<intptr_t>(patchAddr + 5);
    const intptr_t jmpDisp  = static_cast<intptr_t>(resumeAddr) - static_cast<intptr_t>(patchAddr + 10);
    if (callDisp < INT32_MIN || callDisp > INT32_MAX || jmpDisp < INT32_MIN || jmpDisp > INT32_MAX) {
        return false;
    }

    // call stub (5) + jmp 0x1182C1 (5) + nop (1) = 11 bytes replacing 0x118235..0x11823F
    uint8_t patch[11]{};
    patch[0] = 0xE8;
    const int32_t cRel = static_cast<int32_t>(callDisp);
    memcpy(patch + 1, &cRel, 4);
    patch[5] = 0xE9;
    const int32_t jRel = static_cast<int32_t>(jmpDisp);
    memcpy(patch + 6, &jRel, 4);
    patch[10] = 0x90;

    if (!WriteCodeBytes(patchAddr, patch, sizeof(patch))) {
        DLOG("DXB: RtBatch WriteCodeBytes failed at +0x%X", kRvaRtPatch);
        return false;
    }
    DLOG("DXB: RtBatch installed (SynFlushGfxStateForDraw +0x%X -> +0x%X)", kRvaRtPatch, kRvaRtResume);
    return true;
}

bool InstallUavBatch(uint8_t* base, size_t imageSize) {
    const bool ok8A = CheckBoundsAndSig(base, imageSize, kRvaUavTok8A, kSigUavTok8A, sizeof(kSigUavTok8A));
    // kSigComputeEnd7D bytes 16..19 are an E8 rel32 call target that shifts across builds; verify prefix [0..15] + tail [20..27].
    const uint32_t rva7D = Grva(kRvaComputeEnd7D);
    const bool ok7D = rva7D != 0 && static_cast<size_t>(rva7D) + sizeof(kSigComputeEnd7D) <= imageSize &&
                      memcmp(base + rva7D, kSigComputeEnd7D, 16) == 0 &&
                      memcmp(base + rva7D + 20, kSigComputeEnd7D + 20, sizeof(kSigComputeEnd7D) - 20) == 0;
    if (!ok8A && !ok7D) {
        DLOG("DXB: UavBatch signature mismatch at +0x%X and +0x%X - skipped", kRvaUavTok8A, kRvaComputeEnd7D);
        return false;
    }

    int installed = 0;
    if (ok8A) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaUavTok8A)), 8,
                                reinterpret_cast<const void*>(&HookSynTokUavBarrier),
                                reinterpret_cast<void**>(&g_origUavTok8A), false)) {
            ++installed;
        } else {
            DLOG("DXB: UavBatch failed to hook SynTokUavBarrier (+0x%X)", kRvaUavTok8A);
        }
    }
    if (ok7D) {
        if (InstallPrologueHook(reinterpret_cast<uintptr_t>(base + Grva(kRvaComputeEnd7D)), 6,
                                reinterpret_cast<const void*>(&HookSynTokComputeEnd),
                                reinterpret_cast<void**>(&g_origComputeEnd7D), false)) {
            ++installed;
        } else {
            DLOG("DXB: UavBatch failed to hook SynTokComputeEnd (+0x%X)", kRvaComputeEnd7D);
        }
    }

    if (installed > 0) {
        DLOG("DXB: UavBatch installed (%d/2 hooks: SynTokUavBarrier +0x%X, SynTokComputeEnd +0x%X)",
             installed, kRvaUavTok8A, kRvaComputeEnd7D);
        return true;
    }
    return false;
}

size_t ResolveImageSize(const uint8_t* base, size_t imageSize) {
    if (imageSize > 0) return imageSize;
    if (!base) return 0;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    return static_cast<size_t>(nt->OptionalHeader.SizeOfImage);
}

inline uint64_t ReadAtomic64(volatile LONG64& v) {
    return static_cast<uint64_t>(InterlockedOr64(&v, 0));
}

}  // namespace

Config Config::FromMask(int raw) {
    Config c{};
    if (raw <= 0) return c;
    const uint32_t mask = (raw == 1) ? kAllSafeMask : (static_cast<uint32_t>(raw) & kAllSafeMask);
    c.clearState = (mask & kBitClearState) != 0;
    c.clearBatch = (mask & kBitClearBatch) != 0;
    c.copyBatch  = (mask & kBitCopyBatch)  != 0;
    c.rtBatch    = (mask & kBitRtBatch)    != 0;
    c.uavBatch   = (mask & kBitUavBatch)   != 0;
    return c;
}

Config Config::FromIni(const wchar_t* iniPath) {
    Config c{};
    if (!iniPath) return c;
    const int raw = static_cast<int>(patchdef::SecIniInt(L"Patches", L"DXB", 1, iniPath));
    c = FromMask(raw);

    auto applyOverride = [iniPath](const wchar_t* key, bool& field) {
        const int v = static_cast<int>(GetPrivateProfileIntW(L"Tuning", key, -1, iniPath));
        if (v == 0) field = false;
        else if (v > 0) field = true;
    };
    applyOverride(L"DXB_ClearState", c.clearState);
    applyOverride(L"DXB_ClearBatch", c.clearBatch);
    applyOverride(L"DXB_CopyBatch",  c.copyBatch);
    applyOverride(L"DXB_RtBatch",    c.rtBatch);
    applyOverride(L"DXB_UavBatch",   c.uavBatch);
    return c;
}

void Init(const Config& cfg, LogFn log) {
    g_cfg = cfg;
    g_log = log;
}

void Apply(uint8_t* base, size_t imageSize) {
    if (g_applied) return;
    g_applied = true;

    if (!g_cfg.AnyEnabled() || !base) return;

    const size_t imgSz = ResolveImageSize(base, imageSize);
    if (imgSz == 0) {
        DLOG("DXB: invalid imageSize (0) - skipped");
        return;
    }

    const uintptr_t lo = reinterpret_cast<uintptr_t>(base);
    g_page = AllocNear(lo, lo + imgSz, 4096u);
    if (!g_page) {
        DLOG("DXB: could not allocate executable page within 2 GB of image - skipped");
        return;
    }
    memset(g_page, 0xCC, 4096u);
    g_pageOff = 0;

    uint32_t mask = 0;
    if (g_cfg.clearState && InstallClearState(base, imgSz)) mask |= kBitClearState;
    if (g_cfg.clearBatch && InstallClearBatch(base, imgSz)) mask |= kBitClearBatch;
    if (g_cfg.copyBatch  && InstallCopyBatch(base, imgSz))  mask |= kBitCopyBatch;
    if (g_cfg.rtBatch    && InstallRtBatch(base, imgSz))    mask |= kBitRtBatch;
    if (g_cfg.uavBatch   && InstallUavBatch(base, imgSz))   mask |= kBitUavBatch;

    g_activeMask = mask;
    DLOG("DXB: active mask 0x%02X (requested 0x%02X: ClearState=%d ClearBatch=%d CopyBatch=%d RtBatch=%d UavBatch=%d)",
         mask, g_cfg.ToMask(),
         (mask & kBitClearState) ? 1 : 0,
         (mask & kBitClearBatch) ? 1 : 0,
         (mask & kBitCopyBatch)  ? 1 : 0,
         (mask & kBitRtBatch)    ? 1 : 0,
         (mask & kBitUavBatch)   ? 1 : 0);
}

Stats GetStats() {
    Stats s{};
    s.clearStateSkipped  = ReadAtomic64(g_counters.clearStateSkipped);
    s.clearBatchCalls    = ReadAtomic64(g_counters.clearBatchCalls);
    s.clearBarriersSaved = ReadAtomic64(g_counters.clearBarriersSaved);
    s.copyBatchCalls     = ReadAtomic64(g_counters.copyBatchCalls);
    s.copyItemsTotal     = ReadAtomic64(g_counters.copyItemsTotal);
    s.copyBarriersSaved  = ReadAtomic64(g_counters.copyBarriersSaved);
    s.rtBatchCalls       = ReadAtomic64(g_counters.rtBatchCalls);
    s.rtBarriersSaved    = ReadAtomic64(g_counters.rtBarriersSaved);
    s.uavBatchCalls      = ReadAtomic64(g_counters.uavBatchCalls);
    s.uavBarriersSaved   = ReadAtomic64(g_counters.uavBarriersSaved);
    return s;
}

uint32_t ActiveMask() {
    return g_activeMask;
}

void LogStats() {
    if (g_activeMask == 0 || !g_log) return;
    const Stats s = GetStats();
    const uint64_t totalSaved = s.clearBarriersSaved + s.copyBarriersSaved + s.rtBarriersSaved + s.uavBarriersSaved;
    DLOG("DXB stats (mask=0x%02X): ClearStateSkipped=%llu | ClearBatch=%llu (saved %llu) | CopyBatch=%llu (%llu items, saved %llu) | RtBatch=%llu (saved %llu) | UavBatch=%llu (saved %llu) | TotalBarriersSaved=%llu",
         g_activeMask,
         static_cast<unsigned long long>(s.clearStateSkipped),
         static_cast<unsigned long long>(s.clearBatchCalls),
         static_cast<unsigned long long>(s.clearBarriersSaved),
         static_cast<unsigned long long>(s.copyBatchCalls),
         static_cast<unsigned long long>(s.copyItemsTotal),
         static_cast<unsigned long long>(s.copyBarriersSaved),
         static_cast<unsigned long long>(s.rtBatchCalls),
         static_cast<unsigned long long>(s.rtBarriersSaved),
         static_cast<unsigned long long>(s.uavBatchCalls),
         static_cast<unsigned long long>(s.uavBarriersSaved),
         static_cast<unsigned long long>(totalSaved));
}

}  // namespace dxb
