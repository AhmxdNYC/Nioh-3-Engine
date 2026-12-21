// st_host.h - services Nioh3Streaming.dll may call (TASK #196279).
// The read, load, and inflate hooks these bodies install stay in this DLL.
// EngineFix keeps the timing patches they gate (GF, W6, RWb) and the VRR online disarm.
// VirtualProtect in the streaming bodies goes through protect.
// Skip lines stay on the ASI: PSkip_Off in the DLL calls pskipOff.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define N3_ST_HOST_VERSION 1

struct StHost {
    int version;
    int grvaKnown;  // gamerva::g_known at Bind. The DLL's copy is inline, so Bind writes it.
    uint32_t (*grvaResolve)(uint32_t rva);
    int (*protect)(void* addr, size_t size, unsigned long newProt, unsigned long* oldProt);
    // pattern_skip.h writes beside the module of the caller. These run in EngineFix so the line stays on the ASI.
    int (*pskipOff)(const char* mod, const char* feature, const char* iniName);
};
