// TASK #146370 (human #146362): the previous run's log survives a held .old or a held log.
// Build: cl /EHsc /Od /UNDEBUG /I ..\src log_keep_test.cpp
#include "../../boss_rematch/log_keep.h"
#include <cstdio>
#include <cstring>
#include <string>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void Put(const wchar_t* p, const char* s) {
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD w = 0;
    WriteFile(h, s, (DWORD)strlen(s), &w, nullptr);
    CloseHandle(h);
}
static std::string Get(const wchar_t* p) {
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "<none>";
    char b[256] = {};
    DWORD r = 0;
    ReadFile(h, b, 255, &r, nullptr);
    CloseHandle(h);
    return b;
}
static int CountDated(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((dir + L"/t.log.2*.old").c_str(), &fd);
    int n = 0;
    if (f != INVALID_HANDLE_VALUE) { do ++n; while (FindNextFileW(f, &fd)); FindClose(f); }
    return n;
}

int main() {
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    const std::wstring dir = std::wstring(cwd) + L"/logkeep146370";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring logS = dir + L"/t.log", oldS = logS + L".old";
    const wchar_t* log = logS.c_str();
    const wchar_t* old = oldS.c_str();
    wchar_t note[400];

    // 1. no log yet: nothing to keep
    DeleteFileW(log); DeleteFileW(old);
    CHECK(LogKeepPrevious(log, note, 400) == CREATE_ALWAYS && !note[0]);

    // 2. normal launch: previous run becomes .old
    Put(log, "run1");
    CHECK(LogKeepPrevious(log, note, 400) == CREATE_ALWAYS && !note[0]);
    CHECK(Get(old) == "run1");

    // 3. .old held like the orphan `tail -f` (read+write share, no delete share): old code truncated run2
    Put(log, "run2");
    HANDLE hold = CreateFileW(old, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(hold != INVALID_HANDLE_VALUE);
    const int d0 = CountDated(dir);
    CHECK(LogKeepPrevious(log, note, 400) == CREATE_ALWAYS && note[0]);
    wprintf(L"held .old -> %ls\n", note);
    CHECK(CountDated(dir) == d0 + 1);
    CHECK(Get(log) == "<none>");
    CloseHandle(hold);

    // 4. the log itself held without delete share: copied first, so the CREATE_ALWAYS truncate loses nothing
    Sleep(1100);  // the dated name has 1 s resolution
    Put(log, "run3");
    hold = CreateFileW(log, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(LogKeepPrevious(log, note, 400) == CREATE_ALWAYS && note[0]);
    wprintf(L"held log -> %ls\n", note);
    CHECK(CountDated(dir) == d0 + 2);
    CloseHandle(hold);

    printf("log_keep_test: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
