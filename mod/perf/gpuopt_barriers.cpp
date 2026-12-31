// gpuopt_barriers.cpp - GpuOpt: batches and rewrites ResourceBarrier calls, and the slow path of the hooked slots.
//
// Correctness argument (why the GPU sees the same dependencies):
//   * D3D12 defines ResourceBarrier(n, b) as n sequential ResourceBarrier(1, b[i]) calls. A barrier only orders and
//     transitions the work recorded BEFORE it against the work recorded AFTER it. Moving a barrier later in the list is
//     therefore result-neutral as long as no command that executes or observes GPU work is crossed. gpuopt crosses
//     only pure state setters (PSO, root signature/arguments, descriptor heaps, IA/RS/OM blend/stencil-ref state); every
//     other method of the list (draw, dispatch, copy, clear, resolve, query, ExecuteIndirect/Bundle, markers,
//     predication, render passes, OMSetRenderTargets, SetSamplePositions, Close/Reset/ClearState, QueryInterface,
//     Release, any slot we do not know) first emits the pending batch.
//   * Within a batch the original order is kept. A second barrier on a resource that is already in the batch emits
//     the batch first, so per-resource sequences never depend on in-call ordering inside a driver.
//   * Drops: (a) a UAV barrier on R (or NULL) when the batch already holds a UAV barrier on R or NULL - no command
//     between them, so the first one already orders everything the second would; (b) optional: A:S1->S2 then
//     A:S2->S1 (same subresource, no split flags) for S1 = RENDER_TARGET, DEPTH_WRITE or read-only states: with no
//     command in between the pair is the identity (no write is made visible or ordered by it).
//   * Only calls made on the dispatcher thread from Nioh3.exe / sl.interposer.dll are deferred. Calls from the D3D12
//     runtime itself, upscalers, overlays and other threads pass through after emitting what is pending on the list.
//   * Any call on a list with pending barriers from ANY thread or module goes through the hooked vtable, so the
//     frame-end barrier the main thread records on the dispatcher's list (3D62E4) and upscaler evaluations
//     (QueryInterface unwrap, then their own recording) see the batch first.
#include "gpuopt_internal.h"

#pragma intrinsic(_ReturnAddress)

namespace gpuopt {

SRWLOCK g_resLock = SRWLOCK_INIT;
Pend g_pend[kPendSlots];

namespace {
constexpr int kResBits = 15;
ResEnt g_res[1 << kResBits];
thread_local ID3D12GraphicsCommandList* t_lastCl = nullptr;
thread_local uint32_t t_listGen = 1;  // bumped when the thread moves to another list and on Close(): "same list" test

void DescInto(ResEnt& e) {
    const D3D12_RESOURCE_DESC d = e.p->GetDesc();
    e.dim = (uint32_t)d.Dimension;
    e.flags = (uint32_t)d.Flags;
}

}  // namespace

// lock held. Never returns null.
ResEnt* ResFind(ID3D12Resource* p) {
    const size_t h = (size_t)(((uint64_t)(uintptr_t)p >> 4) * 0x9E3779B97F4A7C15ull >> (64 - kResBits));
    ResEnt* victim = &g_res[h];
    for (int i = 0; i < 8; ++i) {
        ResEnt& e = g_res[(h + i) & ((1 << kResBits) - 1)];
        if (e.p == p) return &e;
        if (!e.p) {
            victim = &e;
            break;
        }
    }
    memset(victim, 0, sizeof *victim);
    victim->p = p;
    DescInto(*victim);
    return victim;
}
namespace {
volatile LONG g_pendOwner[kPendSlots] = {};
thread_local int t_slot = -2;        // -2 unknown, -1 none available
thread_local int t_cls = 0;          // 0 unknown, 1 deferring thread, 2 not (re-checked while the name is empty)
thread_local int t_clsRetry = 0;
thread_local int t_inEmit = 0;       // re-entrancy guard (our own emit calls, third-party detours inside them)
volatile LONG g_loggedFirstDefer = 0, g_loggedCallerReject = 0;

// emits p (lock held)
void EmitLocked(int i, int reasonSlot, bool foreign) {
    Pend& p = g_pend[i];
    if (!p.n) return;
    const UINT n = p.n;
    t_inEmit++;
    g_origRB[p.set]((ID3D12GraphicsCommandList*)p.list, n, p.b);
    t_inEmit--;
    if (gpuopt_trace) TraceAdd(p.list, p.set, 200, 5, n, (uint64_t)reasonSlot, 0, false);
    p.n = 0;
    InterlockedExchangePointer((void* volatile*)&gpuopt_pend[i], nullptr);
    Add(g_c.emitCalls);
    Add(g_c.emitBarriers, n);
    if (reasonSlot >= 0 && reasonSlot < kSlots) Add(g_c.bySlot[reasonSlot]);
    if (foreign) Add(g_c.foreignFlushes);
    LONG m = g_c.maxBatch;
    while ((LONG)n > m && InterlockedCompareExchange(&g_c.maxBatch, (LONG)n, m) != m) m = g_c.maxBatch;
}

// emits whatever is deferred on `list` (any thread's slot except `except`)
void FlushList(void* list, int except, int reasonSlot) {
    for (int i = 0; i < kPendSlots; ++i) {
        if (i == except || gpuopt_pend[i] != list) continue;
        Pend& p = g_pend[i];
        AcquireSRWLockExclusive(&p.lock);
        if (p.list == list && p.n) EmitLocked(i, reasonSlot, i != t_slot);
        ReleaseSRWLockExclusive(&p.lock);
    }
}

bool ThreadDefers() {
    if (t_cls == 1) return true;
    if (t_cls == 2 && t_clsRetry-- > 0) return false;
    using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
    static GetDescFn getDesc = [] {
        HMODULE k = GetModuleHandleW(L"kernel32.dll");
        return k ? reinterpret_cast<GetDescFn>(GetProcAddress(k, "GetThreadDescription")) : nullptr;
    }();
    bool any = !wcscmp(g_cfg.deferThreads, L"*");
    bool match = false, named = false;
    PWSTR d = nullptr;
    if (getDesc && SUCCEEDED(getDesc(GetCurrentThread(), &d)) && d) {
        named = d[0] != 0;
        // ';'-separated substrings
        wchar_t list[256];
        wcsncpy_s(list, g_cfg.deferThreads, _TRUNCATE);
        wchar_t* ctx = nullptr;
        for (wchar_t* tok = wcstok_s(list, L";", &ctx); tok && !match; tok = wcstok_s(nullptr, L";", &ctx))
            if (*tok && wcsstr(d, tok)) match = true;
        LocalFree(d);
    }
    t_cls = (any || match) ? 1 : 2;
    t_clsRetry = named ? 0x7FFFFFFF : 4096;  // unnamed threads are re-checked now and then (names may come later)
    return t_cls == 1;
}

int MySlot() {
    if (t_slot != -2) return t_slot;
    const LONG tid = (LONG)GetCurrentThreadId();
    for (int i = 0; i < kPendSlots; ++i)
        if (InterlockedCompareExchange(&g_pendOwner[i], tid, 0) == 0) {
            t_slot = i;
            return i;
        }
    t_slot = -1;
    LOG("more than %d deferring threads - thread %ld passes through", kPendSlots, tid);
    return -1;
}

bool CallerAllowed(const void* ra) {
    if (g_cfg.anyCaller) return true;
    const uintptr_t a = (uintptr_t)ra;
    if (a >= g_exeLo && a < g_exeHi) return true;
    if (!g_slLo) ResolveStreamline();
    if (g_slLo && a >= g_slLo && a < g_slHi) return true;
    if (!InterlockedExchange(&g_loggedCallerReject, 1))
        LOG("ResourceBarrier on the dispatcher thread from %s is not deferred (only Nioh3.exe / sl.interposer.dll; "
            "[GpuOpt] AnyCaller = 1 to allow)", ModuleOf(ra).c_str());
    return false;
}

constexpr UINT kReadOnlyStates = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER |
                                 D3D12_RESOURCE_STATE_DEPTH_READ | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE |
                                 D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT |
                                 D3D12_RESOURCE_STATE_COPY_SOURCE | D3D12_RESOURCE_STATE_RESOLVE_SOURCE |
                                 D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE;
bool UndoSafeState(D3D12_RESOURCE_STATES s) {
    if (s == D3D12_RESOURCE_STATE_RENDER_TARGET || s == D3D12_RESOURCE_STATE_DEPTH_WRITE) return true;
    return s != 0 && (s & ~kReadOnlyStates) == 0;
}

ID3D12Resource* ResOf(const D3D12_RESOURCE_BARRIER& b) {
    return b.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION ? b.Transition.pResource
           : b.Type == D3D12_RESOURCE_BARRIER_TYPE_UAV      ? b.UAV.pResource
                                                            : nullptr;
}

// ---- barrier rewrites R2a / R2b / R1 (notes\vkd3d-audit.md Addendum B; all default OFF, Wine only, dispatcher thread) ------
// Input: the structs of one ResourceBarrier call. Output: the structs to record (0..2n). glue[j] = out[j] is the second
// half of a rewritten pair and must stay in the same batch as out[j-1].
//   bookkeeping: per resource the engine tracker's last StateAfter ("P"), the recording thread and the list generation.
//   R2a: COMMON -> X on a BUFFER without ALLOW_UNORDERED_ACCESS, P known (set earlier, same thread, an EARLIER list):
//        StateBefore := P | NPSR | PSR when P is read-only; a write P gives {P -> NPSR|PSR} + {NPSR|PSR -> X}.
//   R2b: the same for UAV buffers (EXPERIMENT): {UAV -> X} (+ {P -> X} when P has other bits); UAV -> UAV becomes a UAV barrier.
//   R1 : drop read -> read where the new state is a superset of the old one and only VCB|IB|NPSR|PSR bits are involved.
// Anything that cannot be checked (texture, no P, other thread, same list, partial subresource, split-barrier flags) is passed
// through unchanged and counted (kept_*).
constexpr UINT kReadMask = 0x2AE3;     // VCB|IB|DEPTH_READ|NPSR|PSR|IA|COPY_SOURCE|RESOLVE_SOURCE
constexpr UINT kShaderRead = 0xC0;     // NPSR|PSR
constexpr UINT kR1Mask = 0xC3;         // VCB|IB|NPSR|PSR
thread_local D3D12_RESOURCE_BARRIER t_rw[2 * kBatchCap];
thread_local bool t_glue[2 * kBatchCap];

UINT RewriteBarriers(ID3D12GraphicsCommandList* cl, UINT n, const D3D12_RESOURCE_BARRIER* b, D3D12_RESOURCE_BARRIER* out,
                     bool* glue) {
    const bool r2a = g_r2a != 0, r2b = g_r2b != 0, r1 = g_r1 != 0;
    const uint32_t tid = GetCurrentThreadId();
    if (cl != t_lastCl) {
        t_lastCl = cl;
        ++t_listGen;
    }
    const uint32_t gen = t_listGen;
    UINT m = 0;
    AcquireSRWLockExclusive(&g_resLock);
    for (UINT k = 0; k < n; ++k) {
        const D3D12_RESOURCE_BARRIER& x = b[k];
        if (x.Type == D3D12_RESOURCE_BARRIER_TYPE_UAV) {
            out[m] = x;
            glue[m++] = false;
            continue;
        }
        if (x.Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION) {
            if (x.Type == D3D12_RESOURCE_BARRIER_TYPE_ALIASING) {  // the tracker's picture of both resources is gone
                if (x.Aliasing.pResourceBefore) ResFind(x.Aliasing.pResourceBefore)->last = 0;
                if (x.Aliasing.pResourceAfter) ResFind(x.Aliasing.pResourceAfter)->last = 0;
            }
            out[m] = x;
            glue[m++] = false;
            continue;
        }
        const D3D12_RESOURCE_TRANSITION_BARRIER& t = x.Transition;
        ResEnt* e = ResFind(t.pResource);
        const UINT before = (UINT)t.StateBefore, after = (UINT)t.StateAfter;
        const bool whole = x.Flags == D3D12_RESOURCE_BARRIER_FLAG_NONE &&
                           (t.Subresource == D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES || t.Subresource == 0);
        bool handled = false;
        if ((r2a || r2b) && whole && before == 0 && after != 0) {
            DescInto(*e);
            if (e->dim != D3D12_RESOURCE_DIMENSION_BUFFER) {
                Add(g_c.keptTex);
            } else if (!e->last) {
                Add(g_c.keptUnknown);
            } else if (e->lastTid != tid || e->lastGen == gen) {
                Add(g_c.keptForeign);
            } else {
                const UINT P = e->last;
                if (!(e->flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) {
                    if (r2a) {
                        out[m] = x;
                        glue[m] = false;
                        if ((P & ~kReadMask) == 0) {
                            out[m++].Transition.StateBefore = (D3D12_RESOURCE_STATES)(P | kShaderRead);
                        } else {  // P is a write state (COPY_DEST, STREAM_OUT, ...): P -> reads -> X
                            out[m].Transition.StateBefore = (D3D12_RESOURCE_STATES)P;
                            out[m++].Transition.StateAfter = (D3D12_RESOURCE_STATES)kShaderRead;
                            out[m] = x;
                            out[m].Transition.StateBefore = (D3D12_RESOURCE_STATES)kShaderRead;
                            glue[m++] = true;
                        }
                        Add(g_c.r2a);
                        handled = true;
                    }
                } else if (r2b) {
                    if (P == D3D12_RESOURCE_STATE_UNORDERED_ACCESS && after == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
                        D3D12_RESOURCE_BARRIER u = {};
                        u.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                        u.UAV.pResource = t.pResource;
                        out[m] = u;
                        glue[m++] = false;
                    } else {
                        out[m] = x;
                        out[m].Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
                        glue[m++] = false;
                        if ((P & ~kShaderRead) && P != D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
                            out[m] = x;
                            out[m].Transition.StateBefore = (D3D12_RESOURCE_STATES)P;
                            glue[m++] = true;
                        }
                    }
                    Add(g_c.r2b);
                    handled = true;
                } else {
                    Add(g_c.keptUav);
                }
            }
        } else if (r1 && x.Flags == D3D12_RESOURCE_BARRIER_FLAG_NONE && before && before != after && (before & after) == before &&
                   (after & ~kR1Mask) == 0) {
            Add(g_c.r1);  // dropped: the engine's tracker already holds `after`, later barriers name a covering before-state
            handled = true;
            e->last = after;
            e->lastTid = tid;
            e->lastGen = gen;
            continue;
        }
        if (!handled) {
            out[m] = x;
            glue[m++] = false;
        }
        e->last = whole ? after : 0;
        e->lastTid = tid;
        e->lastGen = gen;
    }
    ReleaseSRWLockExclusive(&g_resLock);
    return m;
}

}  // namespace

template <int S>
void STDMETHODCALLTYPE HkResourceBarrier(ID3D12GraphicsCommandList* cl, UINT n, const D3D12_RESOURCE_BARRIER* b) {
    if (t_inEmit) {
        g_origRB[S](cl, n, b);
        return;
    }
    if (diag::ListHeads()) diag::Sink().on_list_head(cl, S);  // 1.7.40 GQ: a barrier is often a list's first GPU command (stamp before it)
    if (g_giHooks) gimerge::OnBarrier(cl, S, n, b);  // 1.7.29: a transition on a list with a held Dispatch replays it first
    void* const ra = _ReturnAddress();
    Add(g_c.calls);
    Add(g_c.barriers, n);
    const bool* gl = nullptr;  // glue flags of a rewritten call (second half of a pair stays in the batch of the first)
    if ((g_r2a | g_r2b | g_r1) && n && b && n <= (UINT)kBatchCap && !g_wine.empty() && ThreadDefers() && CallerAllowed(ra)) {
        n = RewriteBarriers(cl, n, b, t_rw, t_glue);
        b = t_rw;
        gl = t_glue;
        if (!n) return;  // every struct dropped (R1): no vkd3d call at all
    }
    int i = -1;
    if (g_batching && n && b && n <= (UINT)g_cfg.maxBatch && ThreadDefers() && CallerAllowed(ra)) i = MySlot();
    if (i < 0) {
        FlushList(cl, -1, kSlotResourceBarrier);
        if (gpuopt_trace)
            for (UINT k = 0; k < n && b; ++k) TraceBarrier(cl, S, 2, b[k], true);
        const bool mlp = diag::Barriers() || diag::CaptureLists();   // 1.7.47 MLP / MpcCheck stamps; FC barrier rows
        if (mlp) diag::Sink().on_barrier(cl, S, n, b, 0, ra);
        g_origRB[S](cl, n, b);
        if (mlp) diag::Sink().on_barrier(cl, S, n, b, 1, ra);
        Add(g_c.passthrough, n);
        Add(g_c.passCalls);
        return;
    }
    FlushList(cl, i, kSlotResourceBarrier);  // another thread's pending batch on this list (frame-end hand-over)
    Pend& p = g_pend[i];
    AcquireSRWLockExclusive(&p.lock);
    if (p.n && p.list != cl) EmitLocked(i, kSlotResourceBarrier, false);  // this thread moved to another list
    if (!InterlockedExchange(&g_loggedFirstDefer, 1))
        LOG("first deferred barrier: thread %lu, caller %s, list %p (vtable set %d)", GetCurrentThreadId(),
            ModuleOf(ra).c_str(), (void*)cl, S);
    for (UINT k = 0; k < n; ++k) {
        const D3D12_RESOURCE_BARRIER& x = b[k];
        if (x.Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && x.Type != D3D12_RESOURCE_BARRIER_TYPE_UAV) {
            // aliasing (or unknown): keep it exactly where it was
            EmitLocked(i, kSlotResourceBarrier, false);
            if (gpuopt_trace) TraceBarrier(cl, S, 2, x, true);
            t_inEmit++;
            g_origRB[S](cl, 1, &x);
            t_inEmit--;
            Add(g_c.passthrough);
            Add(g_c.passCalls);
            continue;
        }
        if (gl && gl[k]) {  // second half of a rewritten pair: shares the batch with its first half (room was reserved)
            p.b[p.n++] = x;
            Add(g_c.deferred);
            if (gpuopt_trace) TraceBarrier(cl, S, 1, x, true);
            continue;
        }
        const UINT need = (gl && k + 1 < n && gl[k + 1]) ? 2u : 1u;
        ID3D12Resource* r = ResOf(x);
        int same = -1;          // pending entry on the same resource
        bool uavCovered = false;
        for (UINT j = 0; j < p.n; ++j) {
            const D3D12_RESOURCE_BARRIER& e = p.b[j];
            if (e.Type == D3D12_RESOURCE_BARRIER_TYPE_UAV && (!e.UAV.pResource || e.UAV.pResource == r))
                uavCovered = true;
            if (r && ResOf(e) == r) same = (int)j;
        }
        if (x.Type == D3D12_RESOURCE_BARRIER_TYPE_UAV) {
            // a pending UAV barrier on r (or NULL) with nothing recorded since: this one adds nothing
            bool onlyUav = true;
            for (UINT j = 0; j < p.n && onlyUav; ++j)
                if (r && ResOf(p.b[j]) == r && p.b[j].Type != D3D12_RESOURCE_BARRIER_TYPE_UAV) onlyUav = false;
            if (g_cfg.dropDupUav && uavCovered && onlyUav) {
                Add(g_c.dupUav);
                if (gpuopt_trace) TraceBarrier(cl, S, 3, x, true);
                continue;
            }
            if (same >= 0) {  // a transition of r is pending: keep the per-resource order in separate calls
                EmitLocked(i, kSlotResourceBarrier, false);
                Add(g_c.conflictSplits);
            }
        } else if (same >= 0) {
            const D3D12_RESOURCE_BARRIER& e = p.b[same];
            const bool inverse = e.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION &&
                                 e.Flags == D3D12_RESOURCE_BARRIER_FLAG_NONE && x.Flags == D3D12_RESOURCE_BARRIER_FLAG_NONE &&
                                 e.Transition.Subresource == x.Transition.Subresource &&
                                 e.Transition.StateBefore == x.Transition.StateAfter &&
                                 e.Transition.StateAfter == x.Transition.StateBefore;
            if (inverse) {
                Add(g_c.undoSeen);
                if (g_dropUndo && UndoSafeState(e.Transition.StateBefore)) {
                    // remove e, drop x: different resources in a batch commute, so the rest keeps its meaning
                    if (gpuopt_trace) {
                        TraceBarrier(cl, S, 4, e, false);
                        TraceBarrier(cl, S, 4, x, true);
                    }
                    memmove(&p.b[same], &p.b[same + 1], (p.n - same - 1) * sizeof(D3D12_RESOURCE_BARRIER));
                    p.n--;
                    Add(g_c.undoDropped, 2);
                    if (!p.n) InterlockedExchangePointer((void* volatile*)&gpuopt_pend[i], nullptr);
                    continue;
                }
            }
            EmitLocked(i, kSlotResourceBarrier, false);
            Add(g_c.conflictSplits);
        }
        if (p.n + need > (UINT)g_cfg.maxBatch) {
            EmitLocked(i, kSlotResourceBarrier, false);
            Add(g_c.fullSplits);
        }
        p.b[p.n++] = x;
        p.list = cl;
        p.set = S;
        if (gpuopt_pend[i] != cl) InterlockedExchangePointer((void* volatile*)&gpuopt_pend[i], cl);
        Add(g_c.deferred);
        if (gpuopt_trace) TraceBarrier(cl, S, 1, x, true);
    }
    ReleaseSRWLockExclusive(&p.lock);
}

template void STDMETHODCALLTYPE HkResourceBarrier<0>(ID3D12GraphicsCommandList*, UINT, const D3D12_RESOURCE_BARRIER*);
template void STDMETHODCALLTYPE HkResourceBarrier<1>(ID3D12GraphicsCommandList*, UINT, const D3D12_RESOURCE_BARRIER*);

// ---- asm slow path ---------------------------------------------------------------------------------------------------------
namespace {
// ---- hook clients (M5 F5) ---------------------------------------------------------------------------------------------------
// One call on a hooked slot, as GpuOptSlow sees it. skip = do not call the original method (eax = 1 back to the thunk).
struct SlowCall {
    void* self;
    int set, slot;
    uintptr_t a1, a2, a3;
    uintptr_t* regs;   // saved {r9, r8, rdx, rcx}: a value written here is what the original method is called with
    bool skip;
};

// gimerge first: a held Dispatch is replayed BEFORE the barriers deferred after it are emitted (original order)
__forceinline void SlowGiMerge(SlowCall& c) {
    c.skip = (gpuopt_hook2[c.slot] || c.self == gpuopt_hold) && gimerge::OnListCall(c.self, c.set, c.slot, c.a1, c.a2, c.a3);
}
__forceinline void SlowFlush(SlowCall& c) {
    if (gpuopt_flush[c.slot]) FlushList(c.self, -1, c.slot);
}
// GP: after the batch flush, before the method
__forceinline void SlowGp(SlowCall& c) {
    if (gpuopt_hook[c.slot]) diag::Sink().on_list_call(c.self, c.set, c.slot, c.a1, c.a2, c.a3);
}
// FC frame capture (rides on GP's mask)
__forceinline void SlowFc(SlowCall& c) {
    if (diag::CaptureLists() && gpuopt_hook[c.slot]) diag::Sink().capture_list_call(c.self, c.set, c.slot, c.a1, c.a2, c.a3, c.regs);
}
// SkipFx diagnostic (cost-vs-looks): after the flush, so a skipped draw / dispatch leaves every resource state as recorded
__forceinline void SlowSkipFx(SlowCall& c) {
    if (gpuopt_hook3[c.slot] && skipfx::OnListCall(c.self, c.set, c.slot, c.a1, c.a2, c.a3)) c.skip = true;
}
// #168566 FGS FgStamp = 3: first PSO of each list (observe only; sees the game's own PSO)
__forceinline void SlowFgStamp(SlowCall& c) {
    if (gpuopt_hook5[c.slot]) fgstamp::OnListCall(c.self, c.slot, c.a1, c.a2);
}
// VRS ceiling: LAST; tracks binds on every slow call, applies the rate to a draw the clients above did not skip
__forceinline void SlowVrs(SlowCall& c) {
    if (vrsceil::TrackWanted()) vrsceil::VrsTrack(c.self, c.set, c.slot, c.a1);
    if (vrsceil::g_vrsMode && !c.skip && (c.slot == cmdlist::slot::DrawInstanced || c.slot == cmdlist::slot::DrawIndexedInstanced ||
                                 c.slot == cmdlist::slot::ExecuteBundle || c.slot == cmdlist::slot::ExecuteIndirect ||
                                 c.slot == cmdlist::slot::DispatchMesh))
        vrsceil::VrsApply(c.self, c.set, false, vrsselect::IsExecuteIndirect(c.slot));
}

template <void (*... Steps)(SlowCall&)>
__forceinline void RunSlow(SlowCall& c) { (Steps(c), ...); }

}  // namespace
}  // namespace gpuopt

extern "C" int GpuOptSlow(void* self, uint32_t setSlot, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t* regs) {
    using namespace gpuopt;
    if (t_inEmit) return 0;
    const int slot = (int)(setSlot & 0xFF), set = (int)(setSlot >> 8);
    if (gpuopt_trace) TraceAdd(self, set, slot, 0, a1, a2, a3, kSlotInfo[slot].kind == kFlush);
    SlowCall c{self, set, slot, a1, a2, a3, regs, false};
    // kSlowOrder: the one place that says in which order the hook clients see a slow call
    RunSlow<SlowGiMerge, SlowFlush, SlowGp, SlowFc, SlowSkipFx, SlowFgStamp, SlowVrs>(c);
    return c.skip ? 1 : 0;
}
