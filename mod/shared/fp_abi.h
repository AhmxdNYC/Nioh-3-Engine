// fp_abi.h - Performance/FramePacing table (TASK #196252). The DLL publishes this.
// EngineFix owns the present, wait, and timer patches these bodies ride.
// A missing DLL leaves pacing stock (one log line). Ini keys are not rewritten.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fp_host.h"

#define N3_FRAMEPACING_VERSION 1

struct FramePacingApi {
    int version;
    void (*BindHost)(const FpHost* host);
    void (*FoStart)(const void* info);  // frameoverlap::StartInfo*
    bool (*FoSetTuning)(const char* key, const char* val, char* reply, size_t n);
    void (*FoStatusLine)(char* buf, unsigned n, unsigned secs);
    void (*AtStart)(const void* info);  // aitimer120::StartInfo*
    void (*FrStart)(const void* info);  // fullrate120::StartInfo*
    void (*GtStart)(const void* info);  // groupthink120::StartInfo*
    void (*TrStart)(const void* info);  // timerres::StartInfo*
    volatile uint32_t* (*TrSwitch)();
    void (*TrSync)();
    void (*TrStatusLine)(char* buf, unsigned n, unsigned secs);
    void (*TsStart)(const void* info);  // thrsched::StartInfo*
    volatile uint32_t* (*TsRtpSwitch)();
    void (*TsRtpStatusLine)(char* buf, unsigned n);
    void (*TsFlpStatusLine)(char* buf, unsigned n);
    void (*RnStart)(const void* info);  // rnt::StartInfo*
    void (*PmStart)(const void* info);  // pmode::StartInfo*
    void (*PmSetWriterProbes)(int installed);
    int (*PmWantsPresentHook)();
    bool (*PmFilter)(void* sc, unsigned* sync, unsigned* flags, const void* caller, int role);
    void (*PmRefused)(void* sc, long hr);
};
