// Stub modules for loader_smoke "gate"; the DLL's own file name says what it does. *Slow* needs 3 s in its Init, *Crash* faults there,
// *Refuse* says that it cannot work, *Never* starts and never says it is ready, *Ready* says so from a thread of its own, 300 ms later.
// *Later* has a patch for after the drop-in plugins, as Engine Fix, FramePacing and Streaming do: it writes the test program's own
// g_laterPlace once shared/plugins_wait.h lets it (NIOH3_TEST_LATER_LIMIT_MS: with that time limit).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/core_api.h"
#include "../../shared/loader_ctx.h"
#include "../../shared/plugins_wait.h"

static HMODULE g_self;
static const Nioh3CoreApi* g_api;
static char g_name[64];
static DWORD WINAPI SayLater(LPVOID) {
    char key[96];
    Sleep(300);
    snprintf(key, sizeof key, N3CTX_LOADER_READY "%s", g_name);
    g_api->ctx_set(key, 1);
    return 0;
}
static DWORD WINAPI PatchLater(LPVOID) {
    char t[16];
    const bool own = GetEnvironmentVariableA("NIOH3_TEST_LATER_LIMIT_MS", t, sizeof t) != 0;
    N3PluginsWait plugins(g_api, g_name, own ? (ULONGLONG)atoi(t) : N3PluginsWait::kLimitMs);
    while (plugins.Pending()) Sleep(5);
    if (auto* const at = (volatile LONG*)GetProcAddress(GetModuleHandleW(nullptr), "g_laterPlace")) InterlockedExchange(at, 1);
    return 0;
}
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    char p[MAX_PATH];
    g_api = api;
    GetModuleFileNameA(g_self, p, MAX_PATH);
    char* const base = strrchr(p, '\\') + 1;
    if (char* const dot = strrchr(base, '.')) *dot = 0;
    strcpy_s(g_name, base);
    if (strstr(g_name, "Slow")) Sleep(3000);
    if (strstr(g_name, "Crash")) *(volatile int*)nullptr = 1;
    if (strstr(g_name, "Refuse")) return 0;
    if (strstr(g_name, "Ready"))
        if (HANDLE h = CreateThread(nullptr, 0, SayLater, nullptr, 0, nullptr)) CloseHandle(h);
    if (strstr(g_name, "Later"))
        if (HANDLE h = CreateThread(nullptr, 0, PatchLater, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) g_self = h;
    return TRUE;
}
