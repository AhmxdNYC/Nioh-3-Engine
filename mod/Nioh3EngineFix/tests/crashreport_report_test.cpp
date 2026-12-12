// Offline check of the menu Report snapshot (crashreport.cpp): the file must carry the system section, the mod / Training
// settings (comments removed, user names redacted) and the Training / summoned-boss section. No game: Training is not loaded,
// so that section must say so. Build next to a copy of Nioh3Training.ini (the report reads the .ini files beside the module).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>
#include <stdexcept>
#include "../src/crashreport.h"

static int fails = 0;

// #170698: an AV in "game" code (this exe stands in for Nioh3.exe via si.base) that the code's own __except swallows, like
// the engine before its Fatal box; the report must still carry the fault address, registers and the stack taken at the fault.
static __declspec(noinline) int CaughtAv(volatile int* p) {
    __try { return *p; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// #171640: a C++ throw as the game's "Fatal error" box sees it; the report must name the thrown type and what().
static char g_cxx[512];
static __declspec(noinline) void ThrowIt() { throw std::out_of_range("mpcs test 171640"); }
static int CxxFilter(EXCEPTION_POINTERS* ep) {
    crashreport::CxxExceptionText(ep->ExceptionRecord, g_cxx, sizeof g_cxx);
    return EXCEPTION_EXECUTE_HANDLER;
}
static __declspec(noinline) int CaughtCxx() {
    __try { ThrowIt(); } __except (CxxFilter(GetExceptionInformation())) { return -1; }
    return 0;
}
#define CHECK(x) do { if (!(x)) { ++fails; fprintf(stderr, "FAIL: %s\n", #x); } } while (0)

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { fprintf(stderr, "usage: crashreport_report_test <Nioh3EngineFix.ini>\n"); return 2; }
    crashreport::StartInfo si;
    si.iniPath = argv[1];
    si.selfModule = GetModuleHandleW(nullptr);
    si.base = (uintptr_t)GetModuleHandleW(nullptr);
    crashreport::Start(si);
    CHECK(CaughtAv((volatile int*)(uintptr_t)0x38) == -1);
    CHECK(CaughtCxx() == -1);
    printf("%s", g_cxx);
    CHECK(strstr(g_cxx, "c++ type:  .?AVout_of_range@std@@ : .?AVlogic_error@std@@ : .?AVexception@std@@") != nullptr);
    CHECK(strstr(g_cxx, "what():    mpcs test 171640") != nullptr);
    {
        EXCEPTION_RECORD av = {};
        av.ExceptionCode = 0xC0000005;
        char t[128];
        CHECK(!crashreport::CxxExceptionText(&av, t, sizeof t));
    }
    // GH #214: only a message box is an "error popup"; a folder picker (Edit/ComboBoxEx32/tree children) is not.
    {
        HWND mb = CreateWindowExW(0, L"#32770", L"Nioh 3", WS_POPUP, 0, 0, 200, 100, nullptr, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Static", L"", WS_CHILD, 0, 0, 10, 10, mb, nullptr, nullptr, nullptr);  // icon
        CreateWindowExW(0, L"Static", L"Fatal error! [Code] 0xC0000005", WS_CHILD, 0, 0, 10, 10, mb, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Button", L"OK", WS_CHILD, 0, 0, 10, 10, mb, nullptr, nullptr, nullptr);
        char line[400];
        CHECK(crashreport::PopupLine(mb, line, sizeof line));
        CHECK(strcmp(line, "Nioh 3 | Fatal error! [Code] 0xC0000005") == 0);
        HWND fp = CreateWindowExW(0, L"#32770", L"Klas\u00f6r Se\u00e7", WS_POPUP, 0, 0, 200, 100, nullptr, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Static", L"Klas\u00f6r:", WS_CHILD, 0, 0, 10, 10, fp, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Edit", L"", WS_CHILD, 0, 0, 10, 10, fp, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Button", L"Klas\u00f6r Se\u00e7", WS_CHILD, 0, 0, 10, 10, fp, nullptr, nullptr, nullptr);
        CHECK(!crashreport::PopupLine(fp, line, sizeof line));
        HWND tr = CreateWindowExW(0, L"#32770", L"Hata", WS_POPUP, 0, 0, 200, 100, nullptr, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Static", L"\u00c7\u00f6kt\u00fc", WS_CHILD, 0, 0, 10, 10, tr, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Button", L"Tamam", WS_CHILD, 0, 0, 10, 10, tr, nullptr, nullptr, nullptr);
        CHECK(crashreport::PopupLine(tr, line, sizeof line));
        CHECK(strcmp(line, "Hata | \xC3\x87\xC3\xB6kt\xC3\xBC") == 0);  // UTF-8, not '?' or spaces
        HWND nb = CreateWindowExW(0, L"#32770", L"x", WS_POPUP, 0, 0, 200, 100, nullptr, nullptr, nullptr, nullptr);
        CreateWindowExW(0, L"Static", L"text only", WS_CHILD, 0, 0, 10, 10, nb, nullptr, nullptr, nullptr);
        CHECK(!crashreport::PopupLine(nb, line, sizeof line));  // no button: not a message box
        DestroyWindow(mb); DestroyWindow(fp); DestroyWindow(tr); DestroyWindow(nb);
        printf("popup filter (#214): checked\n");
    }
    crashreport::SetState("menu", "test");
    char path[600] = {};
    CHECK(crashreport::Snapshot(path, sizeof path));
    printf("report: %s\n", path);
    // #171640: a second report in the same second gets its own file (the popup report used to erase the crash report).
    char path2[600] = {};
    CHECK(crashreport::Snapshot(path2, sizeof path2));
    printf("report 2: %s\n", path2);
    CHECK(strcmp(path, path2) != 0);
    // #171767: more than 9 reports in one second are all kept (the 10th used to be dropped).
    {
        char seen[12][600] = {};
        for (int i = 0; i < 12; ++i) {
            CHECK(crashreport::Snapshot(seen[i], sizeof seen[i]));
            for (int j = 0; j < i; ++j) CHECK(strcmp(seen[i], seen[j]) != 0);
        }
        printf("report 14: %s\n", seen[11]);
    }
    FILE* f = nullptr;
    fopen_s(&f, path, "rb");
    std::string t;
    if (f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n); fclose(f); }
    for (const char* need : {"-- system --", "CPU:", "RAM:", "GPU", "OS family:", "-- Training session / summoned bosses --",
                             "Nioh3Training.asi: not loaded", "-- mod settings (Nioh3EngineFix.ini)", "[SaveFiles]", "Native=1",
                             "-- Training settings (Nioh3Training.ini)", "-- Boss Rematch settings", "-- last mod state --",
                             "-- newest access violation in game code (first-chance, 1 seen", "access:    read of 0x38",
                             "stack (unwound at the fault):", "#01 0x"})
        if (t.find(need) == std::string::npos) { ++fails; fprintf(stderr, "missing: %s\n", need); }
    char user[260] = {};
    if (GetEnvironmentVariableA("USERNAME", user, sizeof user) && strlen(user) >= 3) {
        const size_t s = t.find("-- mod settings"), e = t.find("-- loaded modules --");
        CHECK(s != std::string::npos && e != std::string::npos && t.substr(s, e - s).find(user) == std::string::npos);
    }
    CHECK(t.find("\n  ;") == std::string::npos);  // comment lines removed
    const size_t a = t.find("-- system --");
    if (a != std::string::npos) printf("%s\n", t.substr(a, t.find("-- mod settings") - a).c_str());
    printf("%s (%zu bytes)\n", fails ? "FAILED" : "ALL PASSED", t.size());
    return fails ? 1 : 0;
}
