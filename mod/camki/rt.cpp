#include "rt.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../common/n3logtag.h"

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

// #184508: Log() used to vfprintf+fflush on the calling thread. The camera hooks log from the game's camera thread
// (OFFSET fire every 600th call), and on Main PC the same per-line file write in Training held the game's logic thread
// 0.55 s. Callers now only copy the line into a memory queue; LogWriter (own thread) writes batches every <=50 ms.
static const DWORD kLogQCap = 1u << 20;
static char g_logQ[kLogQCap], g_logW[kLogQCap];
static DWORD g_logQn;
static volatile LONG g_logDrop, g_logThr;
static HANDLE g_logEv;
static CRITICAL_SECTION g_fileCs;

static DWORD LogTake(void) {  // caller holds g_logCs
    const DWORD n = g_logQn;
    memcpy(g_logW, g_logQ, n);
    g_logQn = 0;
    return n;
}

static void LogWriteBatch(DWORD n) {  // caller holds g_fileCs
    const LONG d = InterlockedExchange(&g_logDrop, 0);
    if (!g_log) return;
    if (n) fwrite(g_logW, 1, n, g_log);
    if (d) fprintf(g_log, "[log] %ld lines dropped (queue full)\n", (long)d);
    if (n || d) fflush(g_log);
}

static DWORD WINAPI LogWriter(LPVOID) {
    for (;;) {
        WaitForSingleObject(g_logEv, 50);
        EnterCriticalSection(&g_fileCs);
        EnterCriticalSection(&g_logCs);
        const DWORD n = LogTake();
        LeaveCriticalSection(&g_logCs);
        LogWriteBatch(n);
        LeaveCriticalSection(&g_fileCs);
    }
}

void Log(const char* fmt, ...) {
    va_list ap;
    char m[2048], buf[2048];
    if (!g_log) return;
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    const char* msg = m;
    char tag[64];  // 2.0.28 log tags: "[camkiprobe][level][area] msg" (../common/n3logtag.h; this log has no time stamp)
    n3lt_prefix(tag, (int)sizeof tag, "camkiprobe", 10, N3L_KEYWORD, &msg, nullptr);
    int n = snprintf(buf, sizeof buf - 1, "%s%s", tag, msg);
    if (n < 0) return;
    if (n > (int)sizeof buf - 2) n = (int)sizeof buf - 2;
    buf[n++] = '\n';
    if (!g_logCsReady) return;
    if (!g_logThr) {  // no writer thread: old synchronous path
        EnterCriticalSection(&g_logCs);
        if (g_log) { fwrite(buf, 1, n, g_log); fflush(g_log); }
        LeaveCriticalSection(&g_logCs);
        return;
    }
    EnterCriticalSection(&g_logCs);
    if (g_logQn + (DWORD)n <= kLogQCap) {
        memcpy(g_logQ + g_logQn, buf, n);
        g_logQn += n;
    } else {
        InterlockedIncrement(&g_logDrop);
    }
    const DWORD q = g_logQn;
    LeaveCriticalSection(&g_logCs);
    if (q > kLogQCap / 2) SetEvent(g_logEv);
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
        InitializeCriticalSection(&g_fileCs);
        g_logCsReady = 1;
    }
    if (g_log) return;
    if (BesideAsi(L"Nioh3CamKiProbe.log", path)) {
        // #184508: one old generation over 64 MB (the Main PC log had reached 72 MB)
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(path, GetFileExInfoStandard, &fa) && (((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow) > (64ull << 20)) {
            wchar_t old[MAX_PATH];
            if (BesideAsi(L"Nioh3CamKiProbe.old.log", old)) MoveFileExW(path, old, MOVEFILE_REPLACE_EXISTING);
        }
        g_log = _wfopen(path, L"a");
    }
    if (!g_log) g_log = fopen("Nioh3CamKiProbe.log", "a");
    if (g_log && !g_logThr) {
        g_logEv = CreateEventW(0, FALSE, FALSE, 0);
        if (g_logEv && CreateThread(0, 0, LogWriter, 0, 0, 0)) InterlockedExchange(&g_logThr, 1);
    }
}

// #184705 review: write what is still queued when the game exits. Process exit already ended the writer thread, maybe
// while it held a lock, so only TryEnter (never wait in DllMain); a held lock costs at most the last 50 ms of lines.
void LogFlushAtDetach(void) {
    if (!g_logCsReady || !g_logThr) return;
    if (!TryEnterCriticalSection(&g_fileCs)) return;
    if (TryEnterCriticalSection(&g_logCs)) {
        const DWORD n = LogTake();
        LeaveCriticalSection(&g_logCs);
        LogWriteBatch(n);
    }
    LeaveCriticalSection(&g_fileCs);
}

void CloseLog(void) {
    if (g_logCsReady && g_logThr) {  // drain what is queued, then close
        EnterCriticalSection(&g_fileCs);
        EnterCriticalSection(&g_logCs);
        const DWORD n = LogTake();
        LeaveCriticalSection(&g_logCs);
        LogWriteBatch(n);
        if (g_log) fclose(g_log);
        g_log = 0;
        LeaveCriticalSection(&g_fileCs);
        return;
    }
    if (g_log) fclose(g_log);
    g_log = 0;
}
