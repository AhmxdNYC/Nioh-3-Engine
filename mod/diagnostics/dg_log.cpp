// dg_log.cpp - see dg_log.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "dg_feed.h"
#include "dg_log.h"

namespace dg {
namespace {

SRWLOCK g_lock = SRWLOCK_INIT;
wchar_t g_path[MAX_PATH] = L"";
HANDLE g_file = INVALID_HANDLE_VALUE;
bool g_alone = false;
std::vector<std::string> g_early;
constexpr size_t kMaxEarly = 200;

void WriteOwn(const char* msg) {
    if (g_file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1100];
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    DWORD w = 0;
    if (n > 0) WriteFile(g_file, line, (DWORD)(n < (int)sizeof line ? n : (int)sizeof line - 1), &w, nullptr);
}

// g_lock held; false = not clear yet where lines go
bool Put(const char* msg) {
    if (const auto f = Feed().log) f(msg);
    else if (g_alone) WriteOwn(msg);
    else return false;
    return true;
}
void Flush() {
    if (g_early.empty() || !Put(g_early[0].c_str())) return;
    for (size_t i = 1; i < g_early.size(); ++i) Put(g_early[i].c_str());
    g_early.clear();
}

}  // namespace

void LogInit(const wchar_t* ownLogPath) { wcsncpy_s(g_path, ownLogPath, _TRUNCATE); }

void Log(const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    AcquireSRWLockExclusive(&g_lock);
    Flush();
    if (!Put(msg) && g_early.size() < kMaxEarly) g_early.push_back(msg);
    ReleaseSRWLockExclusive(&g_lock);
}

void LogMissing(const char* line) {
    Log("%s", line);
    if (const Nioh3CoreApi* c = Core()) c->log("Diagnostics", N3_LOG_WARN, "%s", line);
}

void LogFlush() {
    AcquireSRWLockExclusive(&g_lock);
    Flush();
    ReleaseSRWLockExclusive(&g_lock);
}

void LogAlone() {
    AcquireSRWLockExclusive(&g_lock);
    if (!Feed().log && !g_alone) {
        g_file = CreateFileW(g_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        g_alone = true;
    }
    Flush();
    ReleaseSRWLockExclusive(&g_lock);
}

}  // namespace dg
