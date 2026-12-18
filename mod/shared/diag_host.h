// diag_host.h - services the Diagnostics DLL may call (TASK #196197).
// Hooks and the profilers that stay (gpuopt, upmirror, the menu, loader stats) live in EngineFix.
// The DLL calls these pointers. It does not call VirtualProtect itself.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct DiagHost {
    int version;
    int grvaKnown;  // gamerva::g_known at Bind. The DLL's copy is inline, so Bind writes it.
    uint32_t (*grvaResolve)(uint32_t rva);
    int (*protect)(void* addr, size_t size, unsigned long newProt, unsigned long* oldProt);
    bool (*bkCumWaitsMs)(double out[4]);
    bool (*bkLastFrameWaitsMs)(double out[6]);
    bool (*ldLoaderQueues)(int act[2], int pend[2]);
    int (*ldInflatesNow)();
    bool (*menuIsOpen)();
    int (*menuGamePauseReason)();
    void (*pjGetStats)(void* stats);  // pj::Stats*
    bool (*psTracking)();
    uint32_t (*psPsoSetId)(const void* pso);
    int (*psDescribeSet)(uint32_t id, char* buf, size_t n);
    void (*smConfigure)(const wchar_t* iniPath, void (*log)(const char*, ...));
    bool (*smWanted)();
    void (*smOnSrv)(void* dev, void* res, const void* desc, uint64_t cpuHandle, void** use);
    void (*smSetSrvOriginal)(void* fn);
    void (*smSetSysVaTest)(bool (*fn)(uint64_t va));
    bool (*umStart)(const void* info);  // upmirror::StartInfo*
    bool (*umWanted)();
    void (*umOnHeap)(void* dev, void* heap, const void* desc);
    void (*umOnHeapType)(int type);
    bool (*umRedirectCbv)(void* dev, const void* in, void* out, void* retAddr);
    void (*umSetAuto)(double nonLocalUsedMB, int uma, int gpuUploadHeap);
    void (*umLogLine)();
    bool (*mlActive)();
    uint32_t (*mlCallerOf)(unsigned fn, int k, const void* res, bool* exact);
    void (*mlOnFrame)();
    bool (*mcStart)(const void* info);  // mpcck::StartInfo*
    bool (*mcWanted)();
    void (*mcOnRegion)(void* list, int set, int begin);
    void (*mcOnDispatch)(void* list, int set, uint32_t key, uint32_t x, uint32_t y, uint32_t z, int indirect);
    void (*mcOnBarrier)(void* list, int set, unsigned n, const void* barriers);
    void (*mcOnClose)(void* list, int set);
    void (*mcOnFrame)();
    void (*mcLogLine)();
    bool (*ktglStartWrapper)(int wrapper);
    // gpuopt_thunks.asm owns these. The GPU profiler reads the original command-list methods through them.
    void** gpuoptOrig0;
    void** gpuoptOrig1;
    // jt.asm owns these. The probe body in the DLL writes them; the caves in EngineFix read them.
    volatile uint64_t* jtWaitCv;
    volatile uint32_t* jtWaitTid;
    uint64_t* jtIatSleep;
    uint64_t* jtIatWake;
    uint64_t* jtIatWakeAll;
    // vfxstats lives in EngineFix (reads EPF2/PAM1 counters there); hitchlog in Diagnostics calls through here.
    bool (*vfxReadSample)(void* outSample, int resetPeaks);
    const volatile uint64_t* epPamAllCalls;
};
