// fp_host.h - services Nioh3FramePacing.dll may call (TASK #196252).
// Present, wait, and timer patches stay in EngineFix, including the VRR online disarm.
// The DLL calls these pointers. VirtualProtect in the pacing bodies goes through protect.
// Skip lines stay on the ASI: PSkip_Off in the DLL calls pskipOff.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define N3_FP_HOST_VERSION 1

struct FpHost {
    int version;
    int grvaKnown;  // gamerva::g_known at Bind. The DLL's copy is inline, so Bind writes it.
    uint32_t (*grvaResolve)(uint32_t rva);
    int (*protect)(void* addr, size_t size, unsigned long newProt, unsigned long* oldProt);
    // One process-wide flag. EngineFix owns it. Frame overlap and the replay profiler both call it.
    bool (*ktglStartWrapper)(int wrapper);
    // pattern_skip.h writes beside the module of the caller. These run in EngineFix so the line stays on the ASI.
    int (*pskipOff)(const char* mod, const char* feature, const char* iniName);
    // pmode.asm caves. EngineFix owns the stores. The present-mode body reads them through these.
    volatile uint64_t* pmWSeq;
    volatile uint64_t* pmWDev;
    volatile uint64_t* pmSSeq;
    volatile uint64_t* pmSDev;
    volatile uint64_t* pmSRet;
    volatile uint32_t* pmWVal;
    volatile uint32_t* pmSVal;
};
