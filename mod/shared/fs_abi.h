// fs_abi.h - Performance/FpsShaders table (TASK #196308). The DLL publishes this.
// Shader-file swap, PSO bytecode swap, and VRS per-PSO capture live in Nioh3FpsShaders.dll.
// EngineFix owns the command-list hooks. A missing DLL leaves shaders stock (one log line).
// Ini keys are not rewritten.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fs_host.h"

#define N3_FPSSHADERS_VERSION 1

struct FpsShadersApi {
    int version;
    void (*BindHost)(const FsHost* host);
    void (*SfRun)(void* asiModule);                 // shaderfile::RunAtStartup. Resources are the DLL's.
    int (*SfCount)();
    int (*SfLine)(int i, int* act, char* buf, int n);
    void (*PsStart)(const void* info);              // psoswap::StartInfo*
    int (*PsInstallNow)();
    int (*PsGetState)();
    const char* (*PsStateName)(int state);
    void (*PsGetStats)(void* stats);                // psoswap::Stats*
    const char* (*PsStatusLine)(char* buf, size_t n);
    int (*PsTracking)();
    unsigned (*PsPsoSetId)(const void* pso);
    int (*PsDescribeSet)(unsigned id, char* buf, size_t n);
    int (*PsHotEnabled)();
    int (*PsHotSetCount)();
    int (*PsHotSet)(const char* name, int on, char* reply, size_t n);
    int (*PsHotGet)(const char* name);
    uintptr_t (*PsHotMap)(uintptr_t pso);
    const char* (*PsHotStatus)(char* buf, size_t n);
    int (*PsLookArmed)();
    int (*PsLookNeedsBindHook)();
    void (*PsLookApply)(int filter, int saturation, int contrast, int brightness, int warmth, int sharpen);
    const char* (*PsLookStatus)(char* buf, size_t n);
};
