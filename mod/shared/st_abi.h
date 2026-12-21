// st_abi.h - Performance/Streaming table (TASK #196279). The DLL publishes this.
// Load, stream, and IO bodies live in Nioh3Streaming.dll. EngineFix owns the timing
// patches those bodies gate, including the VRR online disarm.
// A missing DLL leaves loads stock (one log line). Ini keys are not rewritten.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "st_host.h"

#define N3_STREAMING_VERSION 2  // v2: LoWanted (Streaming owns [Patches] LoadOnlyCpuFixes in its own ini, audit #1)

struct StreamingApi {
    int version;
    void (*BindHost)(const StHost* host);
    bool (*BiBootWanted)(const void* ctx, void* cfg);  // ioctx::Ctx*, bootio::BootCfg*
    bool (*BiBootTry)(const void* ctx, void* cfg, int wcCap, unsigned long logical);
    void (*BiBootGiveUp)(const void* ctx, void* cfg);
    void (*BiWcSettled)(const void* ctx, int wcCap);
    bool (*PtsBootWanted)(const wchar_t* iniPath);
    bool (*PtsBootTry)(uintptr_t base, void* log);  // ptstart::LogFn
    bool (*PtsApplied)();
    long (*PtsWaitRounds)();
    bool (*LmStart)(const void* info);  // loadmem::StartInfo*
    void (*LmLogLine)();
    bool (*ZiStart)(const void* ctx, const void* timer);  // timer: loadstats::InflateTimer or null
    bool (*LsWants)(const void* ctx);
    const void* (*LsInflateTimer)(int w, void* inner);
    bool (*LsStart)(const void* ctx, int loaderCap, int readsByProbe);
    bool (*LsLoaderQueues)(int act[2], int pend[2]);
    int (*LsInflatesNow)();
    bool (*RhWantsReads)(const void* ctx);
    bool (*RhStartLoadStats)(const void* ctx);
    bool (*RhStart)(const void* ctx, int loadStatsOn);
    bool (*RpStart)(const void* ctx, int loadStatsOn);
    bool (*LoStart)(const void* info);  // loadonly::StartInfo*
    int (*LoWanted)();                  // v2: [Patches] LoadOnlyCpuFixes from Nioh3Streaming.ini
};
