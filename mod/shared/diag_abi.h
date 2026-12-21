// diag_abi.h - Performance/Diagnostics table (TASK #196197). The DLL publishes this.
// EngineFix owns every hook these profilers ride. This table is the callback.
// The DLL does not patch game code. A missing DLL leaves profiling off.
#pragma once
#include "diag_host.h"
#include "../crash_guards/dxgidiag.h"
#include "../overlay/hitchlog.h"
#include "../overlay/memstats.h"
#include "../overlay/perfsnap.h"
#include "../perf/fhlinger.h"
#include "../perf/gpuprof.h"
#include "../perf/jt.h"
#include "../perf/livectl.h"
#include "../perf/replayprof.h"
#include "../perf/sp.h"
#include "../loading/fnprobe.h"

#define N3_DIAGNOSTICS_VERSION 1
#define N3_DIAG_HOST_VERSION 2

struct DiagnosticsApi {
    int version;
    void (*BindHost)(const DiagHost* host);
    volatile long* gqHeads;
    volatile long* mlpBarriers;
    volatile long* fcCap;
    volatile long* fcEcl;
    bool (*rpForwards)(const void* slotValue, const void* want);

    void (*dxStart)(const osd::StartupInfo& info);
    bool (*dxEnabled)();
    bool (*dxPassthrough)();
    dxgidiag::Call (*dxBegin)(IDXGISwapChain* sc, dxgidiag::Method method, UINT sync, UINT flags, uint32_t depth,
                              const void* target, const void* caller, const DXGI_PRESENT_PARAMETERS* params);
    void (*dxMark)(dxgidiag::Call& call, dxgidiag::Stage stage, UINT sync, UINT flags);
    void (*dxResult)(dxgidiag::Call& call, HRESULT hr, IDXGISwapChain* sc);
    void (*dxEnd)(dxgidiag::Call& call);
    void (*dxNote)(dxgidiag::Method method, dxgidiag::Stage stage, const void* object, const void* target,
                   HRESULT hr, bool hasHr, uint64_t extra);
    void (*dxQueueInfo)(const void* chain, const void* queue, bool fallback);

    void (*hlStart)(const hitchlog::StartInfo& info);
    bool (*hlEnabled)();
    void (*hlNoteWaitSlow)(int stage, int64_t t0, int64_t t1);
    void (*hlOnGamePresent)(int64_t now);

    bool (*msStart)(const memstats::StartInfo& info);
    bool (*msEnabled)();
    void (*msLogLine)();
    bool (*msVram)(double* localUsed, double* localBudget, double* nonLocalUsed, double* nonLocalBudget);
    void (*msTick1s)();
    bool (*msBootIat)(uintptr_t base, const wchar_t* iniPath, void (*log)(const char*, ...));

    void (*psStart)(const perfsnap::StartInfo& info);
    void (*psOnGamePresent)(int64_t now);
    bool (*psLastFrame)(float& ms, int& ageMs);
    void (*psNoteBackBuffer)(unsigned w, unsigned h);
    size_t (*psJson)(char* out, size_t cap, bool crashPath);
    size_t (*psText)(char* out, size_t cap, bool crashPath);

    void (*gpStart)(const gp::StartInfo& info);
    bool (*gpWantsHooks)();
    void (*gpEnableHooks)(const gpuopt::HookCtx& h);
    void (*gpOnListCall)(void* list, int set, int slot, uintptr_t a1, uintptr_t a2, uintptr_t a3);
    void (*gpOnFrame)();
    void (*gpLogLine)();
    void (*gpSetExternalWindows)(bool on);
    void (*gpLogWindow)(const char* tag);
    const char* (*gpStatusLine)(char* buf, size_t n);
    void (*gpOnListHead)(void* list, int set);
    void (*gpOnEcl)(void* queue, unsigned n, void* const* lists, void* retAddr, bool gameCaller);
    void (*gpOnEclDone)();
    void (*gpOnBarrier)(void* list, int set, unsigned n, const void* barriers, bool post, void* ra);
    void (*gpFcListCall)(void* list, int set, int slot, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t* regs);

    bool (*jtPrepare)(const jt::StartInfo& info, uint8_t* siteW, uint8_t* siteX, uint8_t* siteN1, uint8_t* siteN2);
    void (*jtStart)();
    void (*jtJobBegin)(void* job, void* fn);
    void (*jtJobEnd)(void* job);
    void (*jtWaitBegin)(void* cv, uint32_t ms);
    void (*jtWaitEnd)(void* cv, uint32_t result);
    void (*jtOnWake)(void* cv, uint32_t kind);

    void (*spStart)(const sp::StartInfo& info);
    void (*spSetExternalWindows)(bool on);
    void (*spBeginWindow)();
    void (*spEndWindow)(const char* tag);
    size_t (*spMainTopText)(char* out, size_t cap);

    void (*flStart)(const fhlinger::StartInfo& info);
    bool (*fpStart)(const fnprobe::StartInfo& info);

    void (*lcStart)(const livectl::StartInfo& info);
    bool (*lcEnabled)();
    void (*lcOnFrame)();

    void (*rpStart)(const replayprof::StartInfo& info);
    bool (*rpSetTuning)(const char* key, const char* val, char* reply, size_t n);
};
