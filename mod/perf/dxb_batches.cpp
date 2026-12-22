// dxb_batches.cpp - DXB: the routines that replace the game's own clear, copy, render-target and UAV barrier code.
#include "dxb_pack_internal.h"

namespace dxb {
namespace {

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

}  // namespace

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

namespace {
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

}  // namespace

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

namespace {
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

}  // namespace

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

}  // namespace dxb
