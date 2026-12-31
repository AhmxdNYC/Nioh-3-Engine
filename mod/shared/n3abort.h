/* n3abort.h - abort(), a bad C runtime argument and a pure virtual call in one of our modules become a crash report. C and C++.
 * Such an end raises no exception, and its handlers belong to the C runtime it happens in: every DLL built with /MT has its own, the
 * zig ones share ucrtbase.dll with whoever else uses it. So each module calls this once, right after its start line (start_line.h):
 *     N3Abort_Install(api, "Training", Log);     api: Core's table, or NULL = found by itself
 *     N3Abort_Install(api, "Present", NULL);     a module without a log file of its own (manifest Log=Nioh3Engine.log): Core's log
 * The handler hands its place in the code to the Reports tool ("reports", shared/abi/reports_abi.h), waits for the report and ends the
 * process as the runtime would have. Without Reports nothing is installed (one line in the module's own log), and a handler somebody set before us stays.
 * Include from one file per module. Test: mod/tools/reports/tests/abort_test.c. */
#ifndef N3_ABORT_H
#define N3_ABORT_H
#include <windows.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "../n3engine/src/core_api.h"
#include "abi/reports_abi.h"

static const N3ReportsApi* g_n3abort_reports;
static const char* g_n3abort_module;
typedef void (*N3AbortLog)(const char* fmt, ...);
static int (*g_n3abort_log_sync)(uint32_t ms);  /* Core's log writer: brings the last lines into the file; NULL with an older Core */

static inline void N3Abort_End(const char* reason, UINT code) {
    static volatile LONG once;
    CONTEXT ctx;
    N3ReportCrash r;
    if (InterlockedExchange(&once, 1)) {  /* a second thread, or a fault on the way: the first one ends the process */
        Sleep(10000);
        TerminateProcess(GetCurrentProcess(), code);
    }
    RtlCaptureContext(&ctx);
    ZeroMemory(&r, sizeof r);
    r.size = sizeof r;
    r.wait_ms = 8000;
    r.module = g_n3abort_module;
    r.reason = reason;
    r.context = &ctx;
    g_n3abort_reports->submit(&r);
    if (g_n3abort_log_sync) g_n3abort_log_sync(200);
    TerminateProcess(GetCurrentProcess(), code);
}
static inline void __cdecl N3Abort_OnAbort(int sig) { (void)sig; N3Abort_End("abort() / SIGABRT (CRT abort path)", 3); }
static inline void __cdecl N3Abort_OnParam(const wchar_t* e, const wchar_t* f, const wchar_t* file, unsigned line, uintptr_t x) {
    (void)e; (void)f; (void)file; (void)line; (void)x;
    N3Abort_End("CRT invalid parameter handler", 0xC000000Du);
}
#if defined(__cplusplus) && defined(_MSC_VER) && !defined(__MINGW32__)
static inline void __cdecl N3Abort_OnPurecall(void) { N3Abort_End("CRT pure virtual call", 3); }
#endif

/* 1 = this module's handlers report, 0 = no Reports tool */
static inline int N3Abort_Install(const void* core, const char* module, N3AbortLog log) {
    const Nioh3CoreApi* api = (const Nioh3CoreApi*)core;
    const N3ReportsApi* rp;
    uint32_t size = 0;
    if (!api) {
        const HMODULE h = GetModuleHandleW(L"Core.dll");
        const Nioh3Core_GetApi_t get = h ? (Nioh3Core_GetApi_t)(void*)GetProcAddress(h, "Nioh3Core_GetApi") : NULL;
        api = get ? get(NIOH3_CORE_API_VERSION) : NULL;
    }
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_get) return 0;
    rp = (const N3ReportsApi*)api->svc_get(N3_REPORTS_SVC, 1, &size);
    if (!rp || size < offsetof(N3ReportsApi, submit) + sizeof rp->submit || !rp->submit) {
        static const char why[] = "the Reports tool is missing: an abort() in this module leaves no crash report";
        if (log) log("%s", why);
        else if (api->log) api->log(module, N3_LOG_INFO, "%s", why);
        return 0;
    }
    g_n3abort_reports = rp;
    g_n3abort_module = module;
    {   /* looked up now: in an abort() somebody may hold the loader lock */
        const HMODULE h = GetModuleHandleW(L"Core.dll");
        if (h) g_n3abort_log_sync = (int (*)(uint32_t))(void*)GetProcAddress(h, "Nioh3Core_LogSync");
    }
    {
        void(__cdecl * old)(int) = signal(SIGABRT, N3Abort_OnAbort);
        if (old != SIG_DFL && old != SIG_ERR) signal(SIGABRT, old);
        else _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);  /* no message box in front of the report */
    }
    {
        const _invalid_parameter_handler old = _set_invalid_parameter_handler(N3Abort_OnParam);
        if (old) _set_invalid_parameter_handler(old);
    }
#if defined(__cplusplus) && defined(_MSC_VER) && !defined(__MINGW32__)
    {
        const _purecall_handler old = _set_purecall_handler(N3Abort_OnPurecall);
        if (old) _set_purecall_handler(old);
    }
#endif
    return 1;
}
#endif
