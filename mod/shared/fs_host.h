// fs_host.h - services Nioh3FpsShaders.dll may call (TASK #196308).
// Shader-file swap, PSO shader swap, and VRS per-PSO capture live in that DLL.
// EngineFix keeps the command-list hooks. VirtualProtect in the shader bodies goes through protect.
// Skip lines stay on the ASI: PSkip_Off in the DLL calls pskipOff.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define N3_FS_HOST_VERSION 1

struct FsHost {
    int version;
    int grvaKnown;  // gamerva::g_known at Bind. The DLL's copy is inline, so Bind writes it.
    uint32_t (*grvaResolve)(uint32_t rva);
    int (*protect)(void* addr, size_t size, unsigned long newProt, unsigned long* oldProt);
    // pattern_skip.h writes beside the module of the caller. These run in EngineFix so the line stays on the ASI.
    int (*pskipOff)(const char* mod, const char* feature, const char* iniName);
    // gpuopt owns the bind hook. The look worker asks it to route PSO binds.
    void (*setLookBind)(int on);
};
