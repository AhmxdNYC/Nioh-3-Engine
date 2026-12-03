#include "rt.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

HMODULE g_mod;

static FILE* g_log;
static CRITICAL_SECTION g_logCs;
static volatile LONG g_logCsReady;

int Rd(uintptr_t a, void* dst, size_t n) {
    __try {
        memcpy(dst, (const void*)a, n);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int Wr(uintptr_t a, const void* src, size_t n) {
    __try {
        memcpy((void*)a, src, n);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void Log(const char* fmt, ...) {
    va_list ap;
    if (!g_log) return;
    if (g_logCsReady) EnterCriticalSection(&g_logCs);
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
    if (g_logCsReady) LeaveCriticalSection(&g_logCs);
}

int BesideAsi(const wchar_t* name, wchar_t (&path)[MAX_PATH]) {
    const DWORD n = GetModuleFileNameW(g_mod, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return 0;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return 0;
    wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), name);
    return 1;
}

void OpenLog(void) {
    wchar_t path[MAX_PATH];
    if (!g_logCsReady) {
        InitializeCriticalSection(&g_logCs);
        g_logCsReady = 1;
    }
    if (g_log) return;
    if (BesideAsi(L"Nioh3CamKiProbe.log", path)) g_log = _wfopen(path, L"a");
    if (!g_log) g_log = fopen("Nioh3CamKiProbe.log", "a");
}

void CloseLog(void) {
    if (g_log) fclose(g_log);
    g_log = 0;
}
