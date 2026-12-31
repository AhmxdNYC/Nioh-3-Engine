// Stub modules for edge_smoke; the DLL's own file name says what it does. *Fault* publishes, ticks and uses a service, then crashes in its
// Init; *Hang* comes back from its Init, *Block* from its DllMain, once the test sets the event "n3edge_<process>"; every other one logs that it started. None of them asks Core for its flag.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../src/core_api.h"
#include "../../shared/abi/n3svc.h"

static HMODULE g_self;
static const Nioh3CoreApi* g_api;
static char g_name[64];
static const N3SvcHeader g_half = {sizeof(N3SvcHeader), 1};
static void Tick(void*) {}
static void WaitForTest() {
    char n[32];
    snprintf(n, sizeof n, "n3edge_%lu", GetCurrentProcessId());
    HANDLE e = OpenEventA(SYNCHRONIZE, FALSE, n);
    if (e) WaitForSingleObject(e, 120000);
}

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(g_self, p, MAX_PATH);
    wchar_t* const base = wcsrchr(p, L'\\') + 1;
    if (wchar_t* const dot = wcsrchr(base, L'.')) *dot = 0;
    snprintf(g_name, sizeof g_name, "%ls", base);
    if (strstr(g_name, "Fault")) {
        api->svc_publish("edge.half", 1, &g_half, sizeof g_half, g_name);
        api->svc_acquire("edge.used", g_name);
        api->tick_add(1, Tick, nullptr, nullptr, g_name);
        *(volatile int*)nullptr = 1;
    }
    if (strstr(g_name, "Hang")) WaitForTest();
    g_api = api;
    api->log("Edge", N3_LOG_INFO, "%s runs", g_name);
    return 7;
}
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    if (g_api) g_api->log("Edge", N3_LOG_INFO, "%s SetEnabled(%d)", g_name, on);
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        g_self = h;
        wchar_t p[MAX_PATH];
        GetModuleFileNameW(h, p, MAX_PATH);
        if (wcsstr(wcsrchr(p, L'\\'), L"Block")) WaitForTest();
    }
    return TRUE;
}
