// dxb_pack_internal.h - what dxb_pack.cpp (addresses, install, settings, counters) and dxb_batches.cpp (the replacement routines)
// share. Not for other modules; the API is dxb_pack.h.
#pragma once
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

namespace dxb {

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

extern AtomicCounters g_counters;

// ---- game functions, set by the installers -----------------------------------------------------------------------
extern GetCurrentPassRecordFn g_fnGetPassRecord;
extern GetCurrentScissorFn    g_fnGetScissor;
extern ClearRtvDsvTrackedFn   g_origClearTracked;
extern ClearTok05Fn           g_origClearTok05;
extern CopyBufferAFn          g_origCopyA;
extern TokUavBarrierFn        g_origUavTok8A;
extern TokComputeEndFn        g_origComputeEnd7D;

// ---- replacement routines (dxb_batches.cpp) ----------------------------------------------------------------------
void __fastcall HookSynClearRtvDsvTracked(uint8_t* ctx, uint32_t clearMask, uint32_t rgba8, float depth, uint32_t stencil);
void __fastcall HookSynTokClearRtvDsv05(uint8_t* ctx, uint32_t clearMask, const float* colorRGBA, float depth, uint32_t stencil);
void __fastcall HookSynUpdateBufferCopyA(uint8_t* resList, uint8_t* synCtx);
void __fastcall FlushRtDsvHelper(uint8_t* ctx, uint8_t* pass);
void __fastcall HookSynTokUavBarrier(uint8_t* ctx, SynTokCursor* cursor);
void __fastcall HookSynTokComputeEnd(uint8_t* ctx, SynTokCursor* cursor);

}  // namespace dxb
