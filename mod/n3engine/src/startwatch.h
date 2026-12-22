// startwatch.h - names a module that does not come back from its start. The loader runs every module's DllMain and Init on one thread, so one
// that hangs keeps all the modules after it from loading, and until 2.0.28 nothing in the log said which. A second thread writes one line
// after 20 s. Nothing is stopped: the module may only be slow, and going on beside a half-started one is worse. Test: edge_smoke "hang", "dllhang".
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "core_api.h"

namespace startwatch {
inline ULONGLONG g_limitMs = 20000;  // NIOH3_TEST_START_LIMIT_MS (tests only) makes it shorter

struct State {
    SRWLOCK lock = SRWLOCK_INIT;
    char name[96] = "";       // "" = no module is starting
    const char* what = "";
    ULONGLONG since = 0;
    bool told = false;
    const Nioh3CoreApi* api = nullptr;
    HANDLE ready = nullptr, stop = nullptr;
};
inline State g_s;

inline DWORD WINAPI Thread(LPVOID) {
    SetEvent(g_s.ready);
    while (WaitForSingleObject(g_s.stop, g_limitMs < 2000 ? 50 : 500) == WAIT_TIMEOUT) {
        char name[96] = "";
        const char* what = "";
        AcquireSRWLockExclusive(&g_s.lock);
        if (g_s.name[0] && !g_s.told && GetTickCount64() - g_s.since >= g_limitMs) {
            strcpy_s(name, g_s.name);
            what = g_s.what;
            g_s.told = true;
        }
        ReleaseSRWLockExclusive(&g_s.lock);
        if (name[0])
            g_s.api->log("Loader", N3_LOG_WARN, "%s has not come back from its start (%s) for %llu s: the mods after it wait for it. If the game "
                         "stays without mods, turn %s off in Mod Forge", name, what, g_limitMs / 1000, name);
    }
    return 0;
}
// Before the first module: its thread must be running, because a DllMain that hangs keeps every new thread from starting.
inline void Start(const Nioh3CoreApi* api) {
    g_s.api = api;
    wchar_t t0[16];
    if (GetEnvironmentVariableW(L"NIOH3_TEST_START_LIMIT_MS", t0, 16) && _wtoi(t0) > 0) g_limitMs = (ULONGLONG)_wtoi(t0);
    g_s.ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_s.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE t = g_s.ready && g_s.stop ? CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr) : nullptr;
    if (!t) return;
    WaitForSingleObject(g_s.ready, 2000);
    CloseHandle(t);
}
inline void Stop() { if (g_s.stop) SetEvent(g_s.stop); }
inline void Begin(const char* name, const char* what) {
    AcquireSRWLockExclusive(&g_s.lock);
    strncpy_s(g_s.name, name, _TRUNCATE);
    g_s.what = what;
    g_s.since = GetTickCount64();
    g_s.told = false;
    ReleaseSRWLockExclusive(&g_s.lock);
}
inline void End() {
    AcquireSRWLockExclusive(&g_s.lock);
    const bool told = g_s.told;
    const ULONGLONG ms = GetTickCount64() - g_s.since;
    char name[96];
    strcpy_s(name, g_s.name);
    g_s.name[0] = 0;
    ReleaseSRWLockExclusive(&g_s.lock);
    if (told) g_s.api->log("Loader", N3_LOG_WARN, "%s came back from its start after %llu s", name, ms / 1000);
}
}  // namespace startwatch
