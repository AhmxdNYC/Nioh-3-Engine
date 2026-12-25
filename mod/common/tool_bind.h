// tool_bind.h - bind a tool service from any mod (C and C++). Spec: tools/README-tools.md section 3.
//   N3ToolGet(name, min_version, dll): Core v4 svc_get first; with no v4 Core (an older Core.dll) the tool DLL's own export
//   Nioh3Tool_GetService (the same N3SvcHeader tables, so removing that fallback later is a deletion). NULL = absent: fall back.
//   N3ToolAcquire / N3ToolRelease(name, user, dll): reference counts (Core v4, else the tool's Nioh3Tool_Acquire / _Release).
// dll = the tool's module base name ("Nioh3Bosses"). Nothing here hooks or runs at load.
#ifndef N3_TOOL_BIND_H
#define N3_TOOL_BIND_H
#include <windows.h>
#include <stdint.h>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/n3modules.h"

#ifdef __cplusplus
#define N3TB_FN static inline
#elif defined(_MSC_VER) && !defined(__clang__)
#define N3TB_FN static __inline
#else
#define N3TB_FN static __attribute__((unused))
#endif

typedef const void* (*N3ToolGetService_t)(const char* name, uint32_t min_version, uint32_t* size_out);
typedef int (*N3ToolRef_t)(const char* name, const char* user);

// The v4 Core table, or NULL (no Core.dll, or a Core older than v4). Looked up once.
N3TB_FN const Nioh3CoreApi* N3ToolCore(void) {
    static const Nioh3CoreApi* api;
    static volatile LONG tried;
    if (!api && !InterlockedExchange(&tried, 1)) {
        HMODULE core = GetModuleHandleW(L"Core.dll");
        Nioh3Core_GetApi_t get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : NULL;
        const Nioh3CoreApi* t = get ? get(4u) : NULL;
        if (NIOH3_CORE_HAS_V4(t)) api = t;
    }
    return api;
}
N3TB_FN const void* N3ToolGet(const char* name, uint32_t min_version, const char* dll) {
    const void* t = N3SvcGet(N3ToolCore(), name, min_version);
    if (!t && dll) {
        HMODULE h = N3ModA(dll);
        N3ToolGetService_t f = h ? (N3ToolGetService_t)GetProcAddress(h, "Nioh3Tool_GetService") : NULL;
        uint32_t sz = 0;
        t = f ? f(name, min_version, &sz) : NULL;
        if (t && (sz < sizeof(N3SvcHeader) || ((const N3SvcHeader*)t)->size != sz)) t = NULL;
    }
    return t;
}
N3TB_FN int N3ToolRef(const char* name, const char* user, const char* dll, int acquire) {
    const Nioh3CoreApi* c = N3ToolCore();
    if (c) return acquire ? c->svc_acquire(name, user) : c->svc_release(name, user);
    {
        HMODULE h = dll ? N3ModA(dll) : NULL;
        N3ToolRef_t f = h ? (N3ToolRef_t)GetProcAddress(h, acquire ? "Nioh3Tool_Acquire" : "Nioh3Tool_Release") : NULL;
        return f ? f(name, user) : -1;
    }
}
N3TB_FN int N3ToolAcquire(const char* name, const char* user, const char* dll) { return N3ToolRef(name, user, dll, 1); }
N3TB_FN int N3ToolRelease(const char* name, const char* user, const char* dll) { return N3ToolRef(name, user, dll, 0); }

#define N3_BOSSES_DLL "Nioh3Bosses"

#endif
