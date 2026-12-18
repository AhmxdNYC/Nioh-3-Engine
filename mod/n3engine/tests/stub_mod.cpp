// Stub module for loader_smoke (#162900): records Init into the shared log through the Core API.
// A copy named *Fault* triggers an access violation in Nioh3Mod_Init (loader SEH guard must survive and keep loading).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include "../src/core_api.h"

static HMODULE g_self;

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!api || api->version != NIOH3_CORE_API_VERSION || api->size != sizeof(Nioh3CoreApi)) return -1;
    char me[MAX_PATH];
    if (g_self && GetModuleFileNameA(g_self, me, MAX_PATH)) {
        const char* base = strrchr(me, '\\') ? strrchr(me, '\\') + 1 : me;
        if (strstr(base, "Fault")) { volatile int* z = nullptr; *z = 1; }
    }
    static int cb;
    api->log("Stub", N3_LOG_INFO, "init ok, hook_register=%d", api->hook_register(0x1234, 3, &cb, "Stub"));
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) g_self = h;
    return TRUE;
}
