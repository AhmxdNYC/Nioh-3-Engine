// gpuopt_internal.h - what the GpuOpt units share. Not for other modules; the API is gpuopt.h.
// gpuopt.cpp (settings, install, watch, live switches), gpuopt_barriers.cpp (batching and rewrites: runs on every barrier call),
// gpuopt_trace.cpp (CSV trace), gpuopt_status.cpp (counters as text).
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <intrin.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>

#include "gpuopt.h"
#include "../shared/cmdlist_slots.h"
#include "../common/listowner.h"
#include "../shared/codepatch.h"
#include "gimerge.h"
#include "diag_site.h"
#include "skipfx.h"
#include "pso_client.h"
#include "fgstamp.h"
#include "vrs_selective.h"
#include "extraperf.h"
#include "vrs_ceiling.h"

extern "C" {
// gpuopt_thunks.asm
extern void* volatile gpuopt_pend[4];
extern void* gpuopt_orig0[cmdlist::kSlots];
extern void* gpuopt_orig1[cmdlist::kSlots];
extern volatile uint8_t gpuopt_flush[cmdlist::kSlots];
extern volatile uint8_t gpuopt_trace;
extern volatile uint8_t gpuopt_hook[cmdlist::kSlots];  // GP profiler (gpuprof.cpp): slots that always take the slow path
extern volatile uint8_t gpuopt_hook2[cmdlist::kSlots];  // 1.7.29 gimerge.cpp: slots that always take the slow path
extern void* volatile gpuopt_hold;         // 1.7.29 gimerge.cpp: list with a held Dispatch (all its calls: slow path)
extern volatile uint8_t gpuopt_hook3[cmdlist::kSlots];  // skipfx.cpp ([Debug] SkipFx diagnostic): slots that always take the slow path
extern volatile uint8_t gpuopt_vrs[cmdlist::kSlots];
extern volatile uint8_t gpuopt_hook5[cmdlist::kSlots];  // #168566 fgstamp.cpp FgStamp = 3: Reset / ClearState / SetPipelineState (first PSO per list)
extern void* gpuopt_thunks0[cmdlist::kSlots];
extern void* gpuopt_thunks1[cmdlist::kSlots];
// != 0: skip the method. regs = the saved argument registers {r9, r8, rdx, rcx} the method is called with afterwards
int GpuOptSlow(void* self, uint32_t setSlot, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t* regs);
}

namespace gpuopt {

// Slot catalogue: cmdlist_slots.h (rewrite M5 F4).
using cmdlist::kSlots;
using cmdlist::kPendSlots;
using cmdlist::Kind;
using cmdlist::kSkip;
using cmdlist::kFlush;
using cmdlist::kBind;
using cmdlist::kBarrier;
using cmdlist::kSlotInfo;
constexpr int kSlotResourceBarrier = cmdlist::slot::ResourceBarrier;
constexpr int kBatchCap = 128;

// ---- configuration / state ---------------------------------------------------------------------------------------------
struct Cfg {
    int barriers = 0;          // 0 off, 1 on, 2 hooks + counters only (batching off; live switchable)
    int mergeAcrossBinds = 1;
    int dropDupUav = 1;
    int dropUndoPairs = 0;
    int anyCaller = 0;
    int maxBatch = 64;
    int r2a = 0, r2b = 0, r1 = 0;  // barrier rewrites (Wine only, dispatcher thread; notes\vkd3d-audit.md Addendum B)
    int traceRecords = 0;
    int traceDelaySec = 30;
    int installDelaySec = 20;
    int allowProxyLists = 0;   // GH #152: 1 = also patch a command-list vtable owned by a proxy DLL (ReShade dxgi.dll ...)
    wchar_t deferThreads[256] = L"SynergisticDispatcher";
};
extern Cfg g_cfg;
extern std::wstring g_iniPath;
extern std::string g_wine;
extern volatile LONG g_state, g_batching, g_dropUndo, g_r2a, g_r2b, g_r1;
extern bool g_giHooks;
extern uintptr_t g_exeLo, g_exeHi;
extern volatile uintptr_t g_slLo, g_slHi;

using RBFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, const D3D12_RESOURCE_BARRIER*);
extern RBFn g_origRB[2];

void LOG(const char* fmt, ...);
std::string ModuleOf(const void* p);
void ResolveStreamline();

// ---- statistics ----------------------------------------------------------------------------------------------------------
struct Counters {
    volatile LONG64 frames, calls, barriers, deferred, passthrough, passCalls, emitCalls, emitBarriers, dupUav, undoSeen, undoDropped,
        conflictSplits, fullSplits, foreignFlushes, r2a, r2b, r1, keptTex, keptUav, keptUnknown, keptForeign;
    volatile LONG maxBatch;
    volatile LONG64 bySlot[kSlots];
};
extern Counters g_c;
inline void Add(volatile LONG64& v, LONG64 d = 1) { InterlockedAdd64(&v, d); }

// ---- trace -----------------------------------------------------------------------------------------------------------------
struct TraceRec {
    int64_t qpc;
    void* list;
    uint32_t tid;
    uint16_t slot;      // vtable slot; 26 = ResourceBarrier struct; 200 = gpuopt emitted a batch
    uint8_t action;     // 0 call, 1 deferred, 2 passed through, 3 dropped dup UAV, 4 dropped undo pair, 5 emit
    uint8_t set;
    uint32_t callerRva; // first return address inside Nioh3.exe (0 = none within 16 frames)
    uint32_t caller2Rva; // second return address inside Nioh3.exe (the caller of the first frame's function)
    uint64_t a1, a2, a3;
    uint32_t resDim, resFlags;  // barrier rows: D3D12_RESOURCE_DIMENSION and D3D12_RESOURCE_FLAGS of the resource (0 = unknown)
};
extern TraceRec* g_trace;
extern LONG g_traceCap;
void TraceAdd(void* list, int set, int slot, int action, uint64_t a1, uint64_t a2, uint64_t a3, bool caller,
              ID3D12Resource* res = nullptr);
void TraceBarrier(void* list, int set, int action, const D3D12_RESOURCE_BARRIER& b, bool caller);
DWORD WINAPI TraceThread(LPVOID);

// ---- per-resource cache: GetDesc once per pointer (trace) + the last tracked state (rewrites) ---------------------------
// Keyed by the ID3D12Resource pointer. A recycled pointer can carry a stale Dimension/Flags here, so every rewrite
// candidate calls GetDesc again (a memcpy in vkd3d); the cached values are only used for the trace columns.
struct ResEnt {
    ID3D12Resource* p;
    uint32_t dim, flags;
    uint32_t last;      // last whole-resource StateAfter the engine's tracker moved it to (0 = COMMON or unknown)
    uint32_t lastTid;
    uint32_t lastGen;   // list generation (thread-local) of that barrier
};
extern SRWLOCK g_resLock;
ResEnt* ResFind(ID3D12Resource* p);  // g_resLock held

// ---- pending batches (one per deferring thread) ----------------------------------------------------------------------
struct Pend {
    SRWLOCK lock;
    void* list;     // mirrors gpuopt_pend[i] while n > 0
    int set;
    UINT n;
    D3D12_RESOURCE_BARRIER b[kBatchCap];
};
extern Pend g_pend[kPendSlots];

// the hook on ResourceBarrier; S = vtable set. Both are instantiated in gpuopt_barriers.cpp.
template <int S>
void STDMETHODCALLTYPE HkResourceBarrier(ID3D12GraphicsCommandList* cl, UINT n, const D3D12_RESOURCE_BARRIER* b);

}  // namespace gpuopt
