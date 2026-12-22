// abort_test.c - shared/n3abort.h through a fake Core and a fake Reports: abort(), a bad CRT argument and (C++) a pure virtual call
// reach submit() with a place in the code, then the process ends with the runtime's own code. Without Reports, and with a handler
// of somebody else, nothing is installed; that is said once, in the module's own log, or in Core's when it has none. Each end runs in a child process. C (zig modules) and C++ (/MT modules): abort_test.cpp.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../../../shared/n3abort.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static HANDLE g_out;
static int32_t FakeSubmit(const N3ReportCrash* c) {
    char b[256];
    DWORD w;
    const CONTEXT* x = (const CONTEXT*)c->context;
    const int n = sprintf_s(b, sizeof b, "%s|%s|%d|%u", c->module, c->reason, x && x->Rip && x->Rsp && !c->record && c->size == sizeof *c, c->wait_ms);
    WriteFile(g_out, b, (DWORD)n, &w, NULL);
    return 1;
}
static N3ReportsApi g_rp = {N3_SVC_HDR(N3ReportsApi, N3_REPORTS_VERSION)};
static int g_have = 1;
static const void* FakeGet(const char* name, uint32_t min, uint32_t* size) {
    if (strcmp(name, "reports") || !g_have) return NULL;
    (void)min;
    *size = g_rp.hdr.size;
    return &g_rp;
}
static int g_logs;
static int Says(const char* fmt, va_list ap) {
    char b[300];
    vsnprintf(b, sizeof b, fmt, ap);
    return strstr(b, "Reports tool is missing") != NULL;
}
static void FakeLog(const char* tag, int level, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (!strcmp(tag, "Test") && level == N3_LOG_INFO && Says(fmt, ap)) ++g_logs;
    else g_logs = 100;
    va_end(ap);
}
static int g_own;
static void OwnLog(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    g_own += Says(fmt, ap) ? 1 : 100;
    va_end(ap);
}
static void Theirs(int sig) { (void)sig; ExitProcess(77); }

static int Child(const char* mode) {
    static Nioh3CoreApi core;
    core.version = 4;
    core.size = sizeof core;
    core.svc_get = FakeGet;
    core.log = FakeLog;
    g_rp.submit = FakeSubmit;
    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#ifdef __MINGW32__
    _set_invalid_parameter_handler(NULL);  // MinGW's start code for an EXE (not for a DLL) sets an empty one
#endif
    if (!strcmp(mode, "none")) {
        g_have = 0;
        return N3Abort_Install(&core, "Test", NULL) ? 1 : signal(SIGABRT, SIG_DFL) != SIG_DFL ? 2 : g_logs == 1 ? 40 : 5;  // said once
    }
    if (!strcmp(mode, "own")) {  // a module with a log of its own: there, and not in Core's
        g_have = 0;
        return N3Abort_Install(&core, "Test", OwnLog) ? 1 : g_own == 1 && !g_logs ? 40 : 5;
    }
    if (!strcmp(mode, "old")) {  // a Reports from before submit() existed in its table
        g_rp.hdr.size = (uint32_t)offsetof(N3ReportsApi, submit);
        return N3Abort_Install(&core, "Test", NULL) ? 1 : 40;
    }
    if (!strcmp(mode, "nocore")) return N3Abort_Install(NULL, "Test", NULL) ? 1 : 40;
    if (!strcmp(mode, "theirs")) signal(SIGABRT, Theirs);
    if (!N3Abort_Install(&core, "Test", NULL)) return 3;
    if (g_logs) return 6;  // nothing to say while Reports is there
    if (!strcmp(mode, "abort") || !strcmp(mode, "theirs")) abort();
    if (!strcmp(mode, "param")) {
        char b[2];
        const char* volatile longer = "too long";
        strcpy_s(b, sizeof b, longer);
    }
#ifdef __cplusplus
    if (!strcmp(mode, "pure")) PureCall();
    if (!strcmp(mode, "throw")) ThrowOnThread();
#endif
    return 4;
}

static DWORD Run(const char* self, const char* mode, char* out, DWORD cap) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE r, w;
    char cmd[600];
    DWORD code = 0, n = 0;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    out[0] = 0;
    if (!CreatePipe(&r, &w, &sa, 0)) return 999;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = w;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    sprintf_s(cmd, sizeof cmd, "\"%s\" %s", self, mode);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) return 998;
    CloseHandle(w);
    if (WaitForSingleObject(pi.hProcess, 20000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 997);
    if (!ReadFile(r, out, cap - 1, &n, NULL)) n = 0;
    out[n] = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(r);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

int main(int argc, char** argv) {
    char self[400], out[400];
    if (argc > 1) return Child(argv[1]);
    GetModuleFileNameA(NULL, self, sizeof self);
    CHECK(Run(self, "abort", out, sizeof out) == 3);
    CHECK(!strcmp(out, "Test|abort() / SIGABRT (CRT abort path)|1|8000"));
    CHECK(Run(self, "param", out, sizeof out) == 0xC000000Du);
    CHECK(!strcmp(out, "Test|CRT invalid parameter handler|1|8000"));
    CHECK(Run(self, "none", out, sizeof out) == 40 && !out[0]);    // no Reports: the runtime keeps its own behaviour
    CHECK(Run(self, "own", out, sizeof out) == 40 && !out[0]);
    CHECK(Run(self, "old", out, sizeof out) == 40 && !out[0]);
    CHECK(Run(self, "nocore", out, sizeof out) == 40 && !out[0]);
    CHECK(Run(self, "theirs", out, sizeof out) == 77 && !out[0]);  // somebody else's handler stays
#ifdef __cplusplus
    CHECK(Run(self, "pure", out, sizeof out) == 3);
    CHECK(!strcmp(out, "Test|CRT pure virtual call|1|8000"));
    CHECK(Run(self, "throw", out, sizeof out) == 3);               // std::terminate on any thread ends in abort()
    CHECK(!strcmp(out, "Test|abort() / SIGABRT (CRT abort path)|1|8000"));
#endif
    printf("abort_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad != 0;
}
