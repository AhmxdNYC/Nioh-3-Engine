// ef_runtime_test.cpp - the real src/ef_runtime.cpp: the previous session's log is kept as -prev, and a second copy of Engine Fix
// in one process refuses to run. Every "session" is a process of its own (this exe with an argument). No game.
#include "../src/ef_runtime.cpp"

#include <process.h>

#include <string>

namespace reports { void NoteLog(const char*, const char*) {} }

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

static std::string Read(const std::wstring& p) {
    std::string s;
    FILE* f = _wfsopen(p.c_str(), L"rb", _SH_DENYNO);
    if (!f) return "(no file)";
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    fclose(f);
    return s;
}
static bool Has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

// One start of the mod: opens the log, writes what happened to the old one and its own name.
static int Session(const wchar_t* name) {
    efrt::SetSelf(GetModuleHandleW(nullptr));
    efrt::SkipDebugString(true);
    efrt::Log("before the log is open %ls", name);
    const std::string note = efrt::OpenLog();
    efrt::Log("note: %s", note.empty() ? "none" : note.c_str());
    efrt::Log("session %ls", name);
    // the first copy runs, a second one in the same process does not; a copy in another process (the parent holds its own) is no matter
    if (!efrt::ClaimInstance()) return 10;
    if (efrt::ClaimInstance()) return 11;
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc > 1) return Session(argv[1]);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    efrt::SetSelf(GetModuleHandleW(nullptr));
    efrt::SkipDebugString(true);
    const std::wstring log = efrt::SelfPathWithExt(L".log"), prev = logprev::PrevPath(log);
    CHECK(efrt::SelfPathWithExt(L".ini") == std::wstring(self, wcslen(self) - 4) + L".ini");
    DeleteFileW(log.c_str());
    DeleteFileW(prev.c_str());
    CHECK(!efrt::AnyCopyRuns());
    CHECK(efrt::ClaimInstance());  // held for the whole test: the sessions are other processes
    const auto run = [&](const wchar_t* name) { return (int)_wspawnl(_P_WAIT, self, self, name, nullptr); };

    CHECK(run(L"one") == 0);  // never started before: nothing to keep
    std::string l = Read(log);
    CHECK(Has(l, "session one") && Has(l, "note: none") && !Has(l, "before the log is open"));
    CHECK(Has(l, "another Nioh3EngineFix instance is already active"));
    CHECK(GetFileAttributesW(prev.c_str()) == INVALID_FILE_ATTRIBUTES);

    CHECK(run(L"two") == 0);
    CHECK(Read(prev) == l);  // the whole old log, unchanged
    l = Read(log);
    CHECK(Has(l, "session two") && Has(l, "note: none") && !Has(l, "session one"));

    CHECK(run(L"three") == 0);  // an older -prev is replaced
    CHECK(Read(prev) == l && Has(Read(log), "session three"));

    // someone has the log open and it cannot be moved: a copy is kept
    l = Read(log);
    HANDLE h = CreateFileW(log.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE && run(L"four") == 0);
    CloseHandle(h);
    CHECK(Read(prev) == l && Has(Read(log), "session four") && Has(Read(log), "copied to -prev"));

    // locked completely: the start goes on without a log, both files stay as they were
    l = Read(log);
    const std::string p = Read(prev);
    h = CreateFileW(log.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE && run(L"five") == 0);
    CloseHandle(h);
    CHECK(Read(log) == l && Read(prev) == p);

    CHECK(!efrt::ClaimInstance());
    CHECK(efrt::AnyCopyRuns());
    printf(g_bad ? "FAILED (%d)\n" : "ef_runtime_test: ALL PASSED\n", g_bad);
    return g_bad != 0;
}
