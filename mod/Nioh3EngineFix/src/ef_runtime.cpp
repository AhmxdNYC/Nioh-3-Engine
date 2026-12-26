// ef_runtime.cpp - see ef_runtime.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <share.h>

#include <cstdarg>
#include <cstdio>

#include "ef_runtime.h"
#include "../../common/logprev.h"  // #292: previous session log -> -prev
#include "../../common/n3logtag.h"  // 2.0.28: [mod][level][area] log line tags
#include "../../common/reports_client.h"
#include "../../shared/ef_feature.h"

// the log for the feature files' tick / tuning / stats
void (*N3EngineFix_Log)(const char* fmt, ...) = &efrt::Log;

namespace efrt {
namespace {

HMODULE g_self = nullptr;
FILE* g_log = nullptr;
bool g_skipOds = false;

std::wstring InstanceName() { return L"Local\\Nioh3EngineFix." + std::to_wstring(GetCurrentProcessId()); }

}  // namespace

void SetSelf(HMODULE self) { g_self = self; }
HMODULE Self() { return g_self; }

std::wstring SelfPathWithExt(const wchar_t* ext) {
    wchar_t p[MAX_PATH * 2] = {};
    DWORD n = GetModuleFileNameW(g_self, p, (DWORD)(sizeof(p) / sizeof(p[0])));
    std::wstring s(p, n);
    size_t dot = s.find_last_of(L'.');
    size_t sep = s.find_last_of(L"\\/");
    if (dot != std::wstring::npos && (sep == std::wstring::npos || dot > sep)) s.resize(dot);
    return s + ext;
}

void Log(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    const char* msg = buf;
    char tag[64];
    n3lt_prefix(tag, (int)sizeof tag, "enginefix", 10, N3L_KEYWORD, &msg, n3lt_enginefix_words());
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1100];
    snprintf(line, sizeof(line), "[%02u:%02u:%02u.%03u] %s%s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, tag, msg);
    // 1.7.45 SkipDebugString: under Proton every OutputDebugStringA is a raised exception + a DBWIN mapping lookup through
    // wineserver (91 calls/s in the Ally PROTON_LOG run, all from this function); keep it only when a debugger listens
    if (!g_skipOds || IsDebuggerPresent()) OutputDebugStringA(line);
    reports::NoteLog("EngineFix", line);
    if (g_log) {
        fputs(line, g_log);
        fflush(g_log);
    }
}

void SkipDebugString(bool skip) { g_skipOds = skip; }

std::string OpenLog() {
    std::string prevNote;
    const std::wstring lp = SelfPathWithExt(L".log");
    // #292: the previous session stays as <name>-prev.log, or a hang + Alt+F4 leaves the next report without its STALL lines
    const DWORD how = logprev::Keep(lp, prevNote);
    g_log = _wfsopen(lp.c_str(), how == OPEN_ALWAYS ? L"a" : L"w", _SH_DENYWR);
    return prevNote;
}

bool ClaimInstance() {
    HANDLE hm = CreateMutexW(nullptr, FALSE, InstanceName().c_str());
    if (hm && GetLastError() == ERROR_ALREADY_EXISTS) { Log("another Nioh3EngineFix instance is already active - this copy does nothing"); return false; }
    return true;
}

bool AnyCopyRuns() {
    HANDLE hm = OpenMutexW(SYNCHRONIZE, FALSE, InstanceName().c_str());
    if (hm) CloseHandle(hm);
    return hm != nullptr;
}

}  // namespace efrt
