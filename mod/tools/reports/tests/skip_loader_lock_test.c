// skip_loader_lock_test.c - the "pattern not found" line (shared/pattern_skip.h) never waits for the loader while it holds its own lock.
// Proton, game 2.02: Trips' worker held the line's lock and asked for its module path, which on Wine waits for the loader lock; Training's
// DllMain had that one and wrote such a line in Trips. Neither came back and the game hung before its window.
// Windows answers those questions without the loader lock, so here they take it as Wine does. The bad order is forced, not hoped for.
// Build + run: run_skip_loader_lock_test.py. PATTERN_SKIP_H: another copy of the header (the old one hangs: exit code 1).
#include <windows.h>
#include <stdio.h>

typedef LONG(NTAPI* LockFn)(ULONG, ULONG*, ULONG_PTR*);
typedef LONG(NTAPI* UnlockFn)(ULONG, ULONG_PTR);
static LockFn g_take;
static UnlockFn g_give;
static HANDLE g_asking;         // somebody asks the loader now
static SRWLOCK* volatile g_lk;  // set = only one thread runs: is the line's lock free during such a call?
static int g_asked, g_held;

static ULONG_PTR AskLoader(void) {
    ULONG_PTR c = 0;
    ++g_asked;
    if (g_lk) { if (TryAcquireSRWLockExclusive(g_lk)) ReleaseSRWLockExclusive(g_lk); else ++g_held; }
    SetEvent(g_asking);
    g_take(0, NULL, &c);
    return c;
}
static BOOL WineHandleEx(DWORD f, LPCWSTR a, HMODULE* m) { const ULONG_PTR c = AskLoader(); const BOOL r = GetModuleHandleExW(f, a, m); g_give(0, c); return r; }
static DWORD WineFileName(HMODULE m, LPWSTR p, DWORD n) { const ULONG_PTR c = AskLoader(); const DWORD r = GetModuleFileNameW(m, p, n); g_give(0, c); return r; }
static DWORD WineSections(LPWSTR p, DWORD n, LPCWSTR f) { const ULONG_PTR c = AskLoader(); const DWORD r = GetPrivateProfileSectionNamesW(p, n, f); g_give(0, c); return r; }
#define GetModuleHandleExW WineHandleEx
#define GetModuleFileNameW WineFileName
#define GetPrivateProfileSectionNamesW WineSections
#ifndef PATTERN_SKIP_H
#define PATTERN_SKIP_H "../../../shared/pattern_skip.h"
#endif
#include PATTERN_SKIP_H

static HANDLE g_go, g_done[2];
static const char* g_ini;  // the setting to look up; NULL = none
static DWORD WINAPI TheWorker(LPVOID x) {  // Trips' worker
    (void)x;
    WaitForSingleObject(g_go, INFINITE);
    PSkip_Off("Test", "worker", g_ini);
    SetEvent(g_done[0]);
    return 0;
}
static DWORD WINAPI TheDllMain(LPVOID x) {  // Training's DllMain: has the loader lock, then needs the line
    ULONG_PTR c = 0;
    (void)x;
    g_take(0, NULL, &c);
    ResetEvent(g_asking);
    SetEvent(g_go);
    WaitForSingleObject(g_asking, 5000);  // the worker is now in front of the loader lock
    Sleep(20);
    PSkip_Off("Test", "DllMain", g_ini);
    g_give(0, c);
    SetEvent(g_done[1]);
    return 0;
}
int main(void) {
    static const char* const ini[2] = {NULL, "SomeKey"};
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    g_take = (LockFn)(void*)GetProcAddress(nt, "LdrLockLoaderLock");
    g_give = (UnlockFn)(void*)GetProcAddress(nt, "LdrUnlockLoaderLock");
    g_asking = CreateEventW(0, TRUE, FALSE, 0);
    for (int k = 0; k < 2; ++k) {
        PSkip_SetPathForTest(NULL);  // a fresh start: the path is not known yet
        g_ini = ini[k];
        g_go = CreateEventW(0, TRUE, FALSE, 0);
        g_done[0] = CreateEventW(0, TRUE, FALSE, 0);
        g_done[1] = CreateEventW(0, TRUE, FALSE, 0);
        CreateThread(0, 0, TheWorker, 0, 0, 0);
        Sleep(50);  // a new thread needs the loader lock itself
        CreateThread(0, 0, TheDllMain, 0, 0, 0);
        if (WaitForMultipleObjects(2, g_done, TRUE, 8000) != WAIT_OBJECT_0) {
            printf("FAIL: deadlock, the worker and the DllMain wait for each other (%s)\n", k ? "with a setting" : "no setting");
            fflush(stdout);
            TerminateProcess(GetCurrentProcess(), 1);
        }
        if (g_pskip.count[0] != 2) { printf("FAIL: %d lines instead of 2\n", g_pskip.count[0]); return 1; }
    }
    PSkip_SetPathForTest(NULL);
    g_asked = 0;
    g_lk = &g_pskip.lock;
    PSkip_Off("Test", "alone", "SomeKey");
    PSkip_NoteAddr("Test", 0x1234, NULL);
    if (!g_asked || g_held) { printf("FAIL: %d of %d questions to the loader were asked with the lock held\n", g_held, g_asked); return 1; }
    DeleteFileW(g_pskip.path);
    printf("PASS: skip_loader_lock (%d questions to the loader, none with the lock held)\n", g_asked);
    return 0;
}
