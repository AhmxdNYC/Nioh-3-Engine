// Nioh3Present.dll - the Present tool (service "present", shared/abi/present_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\Present, Tool=1): no settings, no tab, no [Mods] switch. It holds the game's hooks on DXGI Present and
// SetColorSpace1 and on the D3D12 queue, and everything modules want from those calls goes through it: Present filters, the call
// trace, frame events, submit clients, frame stages, frame rates and state. It hooks nothing until some module asks for it, writes no
// game code, and finds what it reads from the game by byte pattern.
// Rule for every call out of here: no lock held, no allocation, behind a fault guard. Tables only grow; a new run order is written
// to a list of its own and then published, so readers need no lock.
//   present.c        filters, call trace, the service table
//   present_core.h   client records, fault guard, slow calls
//   present_submit.h ExecuteCommandLists: submit clients
//   present_frame.h  stages, observers, counting, rates, state
//   present_game.h   what is read from the game (byte patterns)
//   present_queue.h  hooks: ExecuteCommandLists, queue Wait; which queue is the game's
//   present_site.h   hooks: Present, Present1, a frame-generation proxy's Present, SetColorSpace1; drawing contexts
//   present_install.h, present_vtdisk.h  putting the hooks in
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <intrin.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/code_settle.h"
#include "../../shared/freeze_guard.h"
#include "../../shared/n3abort.h"
#include "../../shared/pattern_skip.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/present_abi.h"
#include "present_calc.h"
#include "present_submit_calc.h"
#include "present_frame_calc.h"
#include "present_core.h"
#include "present_submit.h"
#include "present_frame.h"
#pragma comment(lib, "dxguid.lib")  // the interface ids
#pragma comment(lib, "user32.lib")

// ---- filters --------------------------------------------------------------------------------------------------------------
static PrTable g_tab;
static PrRuns g_run;
static struct { PrClient c; N3PrFilterFn fn; N3PrRefusedFn refused; } g_f[PR_FILTERS];
static char g_site[24];
static volatile LONG g_siteSet;
static __declspec(thread) int32_t t_rewrote;  // handle of the filter that rewrote this thread's current call (0 = none)

static int32_t PrFilterAdd(int32_t order, N3PrFilterFn fn, N3PrRefusedFn refused, void* ctx, volatile long* gate, const char* owner) {
    int32_t h;
    if (!fn) return 0;
    AcquireSRWLockExclusive(&g_lock);
    h = PrAdd(&g_tab, order);
    if (h) {
        g_f[h - 1].fn = fn;
        g_f[h - 1].refused = refused;
        ClientInit(&g_f[h - 1].c, "filter", owner, NULL, ctx, gate, 0);
        Publish(&g_run, &g_tab);
    }
    ReleaseSRWLockExclusive(&g_lock);
    LogAdded(h, "filter", owner);
    return h;
}
static int32_t PrWanted(void) { return g_tab.n > 0; }
static const char* PrSite(void) { return g_siteSet == 1 ? g_site : NULL; }

static int32_t PrSiteAttach(const char* owner) {
    if (!owner) return 0;
    if (InterlockedCompareExchange(&g_siteSet, 2, 0) == 0) {  // 2 = being written, 1 = set
        snprintf(g_site, sizeof g_site, "%s", owner);
        InterlockedExchange(&g_siteSet, 1);
        Log(N3_LOG_INFO, "PRESENT: hook site %s attached%s", owner, "");
        return 1;
    }
    while (g_siteSet == 2) Sleep(0);
    if (!strcmp(g_site, owner)) return 1;
    Log(N3_LOG_WARN, "PRESENT: hook site %s refused, %s is attached", owner, g_site);
    return 0;
}

static int32_t PrFilter(void* sc, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role) {
    const PrRun* run = g_run.now;
    int32_t any = 0;
    t_rewrote = 0;
    if (!sync || !flags || !run) return 0;
    for (int32_t i = 0; i < run->n; ++i) {
        const int32_t k = run->h[i] - 1;
        PrFault ft = {0};
        int32_t r = 0;
        if (!ClientOn(&g_f[k].c)) continue;
        __try { r = g_f[k].fn(g_f[k].c.ctx, sc, sync, flags, caller, role); }
        __except (Guard(GetExceptionInformation(), &ft)) { r = 0; }
        if (ft.code) ClientFault(&g_f[k].c, &ft);
        if (r) { any = 1; t_rewrote = k + 1; }
    }
    return any;
}
static void PrRefused(void* sc, int32_t hr) {
    const int32_t h = t_rewrote;
    PrFault ft = {0};
    t_rewrote = 0;
    if (h <= 0 || h > PR_FILTERS || !g_f[h - 1].refused || g_f[h - 1].c.off) return;
    __try { g_f[h - 1].refused(g_f[h - 1].c.ctx, sc, hr); }
    __except (Guard(GetExceptionInformation(), &ft)) { }
    if (ft.code) ClientFault(&g_f[h - 1].c, &ft);
}

// ---- v2: the call trace (one per process) ---------------------------------------------------------------------------------
static N3PrTrace g_trace;
static volatile LONG g_traceSet;  // 0 none, 1 set, 2 being written, 3 switched off after a fault

static int32_t PrTraceSet(const N3PrTrace* t, const char* owner) {
    if (!t || !t->begin || !t->mark || !t->result || !t->end || !t->note) return 0;
    if (InterlockedCompareExchange(&g_traceSet, 2, 0) != 0) {
        Log(N3_LOG_WARN, "PRESENT: call trace of %s refused, a trace is already set%s", owner, "");
        return 0;
    }
    g_trace = *t;
    InterlockedExchange(&g_traceSet, 1);
    Log(N3_LOG_INFO, "PRESENT: call trace of %s set%s", owner, "");
    return 1;
}
static int32_t PrTraceOn(void) { return g_traceSet == 1 && (!g_trace.gate || *g_trace.gate); }
static int32_t PrTracePass(void) { return PrTraceOn() && g_trace.passthrough; }
static void TraceFault(void) {
    if (InterlockedExchange(&g_traceSet, 3) == 1) Log(N3_LOG_ERROR, "PRESENT: the call trace faulted: off for this session%s%s", "", "");
}
#define TRACED(call) ((call) && (call)->q[PR_CALL_MARK] && g_traceSet == 1)
static void PrTraceBegin(N3PrCallBuf* c, void* sc, uint32_t method, uint32_t sync, uint32_t flags, uint32_t depth, const void* target,
                         const void* caller, const void* params) {
    if (!c) return;
    c->q[PR_CALL_MARK] = 0;
    if (!PrTraceOn()) return;
    c->q[PR_CALL_MARK] = 1;  // begin .. end go to the same trace even when the gate closes in between
    __try { g_trace.begin(g_trace.ctx, c, sc, method, sync, flags, depth, target, caller, params); }
    __except (EXCEPTION_EXECUTE_HANDLER) { TraceFault(); }
}
static void PrTraceMark(N3PrCallBuf* c, uint32_t stage, uint32_t sync, uint32_t flags) {
    if (!TRACED(c)) return;
    __try { g_trace.mark(g_trace.ctx, c, stage, sync, flags); }
    __except (EXCEPTION_EXECUTE_HANDLER) { TraceFault(); }
}
static void PrTraceResult(N3PrCallBuf* c, int32_t hr, void* sc) {
    if (!TRACED(c)) return;
    __try { g_trace.result(g_trace.ctx, c, hr, sc); }
    __except (EXCEPTION_EXECUTE_HANDLER) { TraceFault(); }
}
static void PrTraceEnd(N3PrCallBuf* c) {
    if (!TRACED(c)) return;
    __try { g_trace.end(g_trace.ctx, c); }
    __except (EXCEPTION_EXECUTE_HANDLER) { TraceFault(); }
    c->q[PR_CALL_MARK] = 0;
}
static void PrTraceNote(uint32_t method, uint32_t stage, const void* object, const void* target, int32_t hr, int32_t has_hr, uint64_t extra) {
    if (!PrTraceOn()) return;
    __try { g_trace.note(g_trace.ctx, method, stage, object, target, hr, has_hr, extra); }
    __except (EXCEPTION_EXECUTE_HANDLER) { TraceFault(); }
}

static int32_t PrHookWanted(void) {
    if (PrWanted() || PrTraceOn()) return 1;
    for (int32_t i = 0; i < g_subTab.n; ++i)
        if (ClientWantsHook(&g_s[i].c)) return 1;
    for (int32_t i = 0; i < g_frTab.n; ++i)
        if (ClientWantsHook(&g_fr[i].c)) return 1;
    return 0;
}

// ---- v4: somebody paces the frames ----
static void PrPaced(const char* owner) {
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set) g_core->ctx_set(N3CTX_PRESENT_PACED, 1);
    Log(N3_LOG_INFO, "PRESENT: %s paces the frames%s", owner ? owner : "?", "");
}

#include "present_vtdisk.h"
#include "present_game.h"
#include "present_queue.h"
#include "present_site.h"
#include "present_install.h"

static const N3PresentApi g_api = {N3_SVC_HDR(N3PresentApi, N3_PRESENT_VERSION), 0u, 0u, PrFilterAdd, PrWanted, PrTid, PrSite,
                                   PrSiteAttach, PrFilter, PrRefused, PrNoteTid,
                                   PrTraceSet, PrObserverAdd, PrLastPresent, PrHookWanted, PrTraceOn, PrTracePass, PrTraceBegin,
                                   PrTraceMark, PrTraceResult, PrTraceEnd, PrTraceNote, PrNotePresent, PrEvent,
                                   PrSubmitAdd, PrSubmit, PrFrameAdd, PrDelivered, PrFrames, PrGetRates, PrGetState, PrDevice, PrRemoved,
                                   PrSiteDelivers, PrQueueSubmit, PrStage, PrInstalled, PrNoteCall, PrLoopEnter, PrLoopLeave,
                                   PrNoteDevice, PrForgetDevice, PrNoteResult, PrPaced};

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "Present", NULL);
    g_core = api;
    ClockInit();
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    const int ok = api->svc_publish(N3_PRESENT_SVC, N3_PRESENT_VERSION, &g_api, (uint32_t)sizeof g_api, "Present");
    Log(ok ? N3_LOG_INFO : N3_LOG_WARN, "published %s (%s)", N3_PRESENT_SVC, ok ? "ok" : "REFUSED");
    if (!ok) return 0;
    InstallStart();
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
