// Offline check of the menu Report snapshot (crashreport.cpp): the file must carry the system section, the mod / Training
// settings (comments removed, user names redacted) and the Training / summoned-boss section. No game: Training is not loaded,
// so that section must say so. Build next to a copy of Nioh3Training.ini (the report reads the .ini files beside the module).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>
#include <stdexcept>
#include "../../crash_guards/crashreport.h"
#include "../../crash_guards/crashupload.h"
#include "../../shared/single_instance_calc.h"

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
    // GH #234: a popup upload carries the game-caught AV only when one was stored and it is fresh (also across tick wrap).
    CHECK(!crashreport::PopupUsesGameAv(100000, 99000, 0));
    CHECK(crashreport::PopupUsesGameAv(100000, 99000, 1));
    CHECK(crashreport::PopupUsesGameAv(100000, 100000 - crashreport::kPopupAvMaxAgeMs, 3));
    CHECK(!crashreport::PopupUsesGameAv(100000, 100000 - crashreport::kPopupAvMaxAgeMs - 1, 3));
    CHECK(crashreport::PopupUsesGameAv(500, 0xFFFFFF00ul, 1));  // GetTickCount wrapped between the AV and the popup
    printf("popup game AV age (#234): checked\n");
    // report #303: the loader's single-instance page as it looks with three copies (game folder active, two inert)
    HANDLE dupMap = nullptr;
    {
        wchar_t nm[64];
        n3single::TableName(GetCurrentProcessId(), nm, 64);
        dupMap = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD)sizeof(n3single::Table), nm);
        auto* tb = dupMap ? (n3single::Table*)MapViewOfFile(dupMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(n3single::Table)) : nullptr;
        CHECK(tb != nullptr);
        if (tb) {
            auto inc = [](volatile long* p) { return InterlockedIncrement(p); };
            auto cas = [](volatile long* p, long v, long c) { return InterlockedCompareExchange(p, v, c); };
            CHECK(n3single::Register(*tb, L"F:\\Games\\Nioh_3\\Nioh3Engine.asi", true, true, inc, cas).active);
            CHECK(!n3single::Register(*tb, L"F:\\Games\\Nioh_3\\scripts\\Nioh3Engine.asi", false, true, inc, cas).active);
            CHECK(!n3single::Register(*tb, L"F:\\Games\\Nioh_3\\update\\Nioh3Engine.asi", false, true, inc, cas).active);
            UnmapViewOfFile(tb);
        }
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
                             "Nioh3Training: not loaded", ", game build ", "-- mod settings (Nioh3EngineFix.ini)", "[SaveFiles]", "Native=1",
                             "-- Training settings (Nioh3Training.ini)", "-- Boss Rematch settings", "-- last mod state --",
                             "-- newest access violation in game code (first-chance, 1 seen", "access:    read of 0x38",
                             "stack (unwound at the fault):", "#01 0x"})
        if (t.find(need) == std::string::npos) { ++fails; fprintf(stderr, "missing: %s\n", need); }
    CHECK(t.find("loader:    3 copies of Nioh3Engine.asi registered (0 mapped), active F:\\Games\\Nioh_3\\Nioh3Engine.asi; "
                 "inert duplicate F:\\Games\\Nioh_3\\scripts\\Nioh3Engine.asi; inert duplicate F:\\Games\\Nioh_3\\update\\Nioh3Engine.asi\r\n") != std::string::npos);  // #303
    char user[260] = {};
    if (GetEnvironmentVariableA("USERNAME", user, sizeof user) && strlen(user) >= 3) {
        const size_t s = t.find("-- mod settings"), e = t.find("-- loaded modules --");
        CHECK(s != std::string::npos && e != std::string::npos && t.substr(s, e - s).find(user) == std::string::npos);
    }
    CHECK(t.find("\n  ;") == std::string::npos);  // comment lines removed
    const size_t a = t.find("-- system --");
    if (a != std::string::npos) printf("%s\n", t.substr(a, t.find("-- mod settings") - a).c_str());
    // GH #234 end to end (only with [Report] ShareData = 1 in the test ini): the engine's "Fatal error" box after the AV it caught
    // (CaughtAv above) must upload a record WITH that fault: access, registers and the unwound stack (was registers null).
    if (GetPrivateProfileIntW(L"Report", L"ShareData", 0, argv[1]) != 0) {
        wchar_t dir[MAX_PATH] = {};
        DWORD n = GetModuleFileNameW(nullptr, dir, MAX_PATH);
        while (n && dir[n - 1] != L'\\') --n;
        dir[n] = 0;
        std::wstring pend = std::wstring(dir) + L"Nioh3CrashReports\\pending\\";
        auto countPending = [&](std::wstring* newest) {
            int c = 0;
            FILETIME best = {};
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW((pend + L"*.json").c_str(), &fd);
            if (h == INVALID_HANDLE_VALUE) return 0;
            do {
                ++c;
                if (newest && CompareFileTime(&fd.ftLastWriteTime, &best) > 0) { best = fd.ftLastWriteTime; *newest = pend + fd.cFileName; }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
            return c;
        };
        const int before = countPending(nullptr);
        HANDLE box = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            MessageBoxW(nullptr, L"Fatal error!  [Code] 0xC0000005 (test 234)", L"Nioh 3 v.2.02", MB_OK | MB_ICONERROR);
            return 0;
        }, nullptr, 0, nullptr);
        std::wstring rec;
        for (int i = 0; i < 80 && countPending(&rec) <= before; ++i) Sleep(100);
        CHECK(countPending(&rec) > before);
        std::string j;
        if (FILE* jf = _wfopen(rec.c_str(), L"rb")) { char b[4096]; size_t m; while ((m = fread(b, 1, sizeof b, jf)) > 0) j.append(b, m); fclose(jf); }
        CHECK(j.find("error popup shown: Nioh 3 v.2.02") != std::string::npos);
        CHECK(j.find("(AV the game caught ") != std::string::npos);
        CHECK(j.find("\"access\":\"read 0x38\"") != std::string::npos);
        CHECK(j.find("\"code\":\"0xC0000005\"") != std::string::npos);
        CHECK(j.find("\"registers\":null") == std::string::npos && j.find("\"Rip\"") != std::string::npos);
        CHECK(j.find("\"stack\":[]") == std::string::npos);
        if (HWND w = FindWindowW(L"#32770", L"Nioh 3 v.2.02")) PostMessageW(w, WM_CLOSE, 0, 0);
        WaitForSingleObject(box, 3000);
        printf("popup upload carries the caught AV (#234): %s\n", j.find("\"access\":\"read 0x38\"") != std::string::npos ? "yes" : "NO");
        // #192567: the unhandled-crash path. Filter already stored a record WITH the exception (the record above stands in for it),
        // then the engine/WER box shows while a fresh game-caught AV is stored: the box is a follow-up, so still ONE record.
        CHECK(crashupload::ExceptionRecordedRecently());
        CHECK(CaughtAv((volatile int*)(uintptr_t)0x40) == -1);
        const int afterFirst = countPending(nullptr);
        HANDLE box2 = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
            MessageBoxW(nullptr, L"Fatal error!  [Code] 0xC0000005 (test 234 follow-up)", L"Nioh 3 v.2.02", MB_OK | MB_ICONERROR);
            return 0;
        }, nullptr, 0, nullptr);
        Sleep(6000);  // the first popup above was recorded in well under this
        const int afterSecond = countPending(nullptr);
        CHECK(afterSecond == afterFirst);
        if (HWND w = FindWindowW(L"#32770", L"Nioh 3 v.2.02")) PostMessageW(w, WM_CLOSE, 0, 0);
        WaitForSingleObject(box2, 3000);
        printf("popup after an exception record stays one record (#192567): %s\n", afterSecond == afterFirst ? "yes" : "NO");
    }

    // M3 behaviour change 4 (#161490): a crash whose RSP is unreadable and whose RIP has no unwind data (leaf frame) must
    // still give a report. Before, the report unwinder read [rsp] unguarded: the writer thread faulted, the report was
    // lost and the process ended. The unhandled-exception filter crashreport::Start installed gets a made-up fault.
    LPTOP_LEVEL_EXCEPTION_FILTER filter = SetUnhandledExceptionFilter(nullptr);
    SetUnhandledExceptionFilter(filter);
    CHECK(filter != nullptr);
    if (filter) {
        EXCEPTION_RECORD er = {};
        er.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
        er.ExceptionAddress = (void*)0x20000;
        er.NumberParameters = 2;
        er.ExceptionInformation[1] = 0x20000;
        CONTEXT ctx = {};
        ctx.ContextFlags = CONTEXT_FULL;
        ctx.Rip = 0x20000;  // no module there: no unwind data -> leaf frame, return address at [rsp]
        ctx.Rsp = 0x18;     // unreadable
        EXCEPTION_POINTERS ep = {&er, &ctx};
        filter(&ep);
        std::wstring crash = argv[1];
        crash = crash.substr(0, crash.find_last_of(L"\\/") + 1) + L"Nioh3EngineFix-crash-latest.txt";
        std::string c;
        FILE* cf = nullptr;
        if (_wfopen_s(&cf, crash.c_str(), L"rb") == 0 && cf) {
            char b[4096];
            size_t n;
            while ((n = fread(b, 1, sizeof b, cf)) > 0) c.append(b, n);
            fclose(cf);
        }
        CHECK(c.find("-- stack (module+offset") != std::string::npos);
        CHECK(c.find("#00 0x0000000000020000") != std::string::npos);
        // only the unwound stack section: main's "newest access violation" section (#170698) has its own #01.. frames
        const size_t stk = c.find("-- stack (module+offset");
        const size_t stkEnd = stk == std::string::npos ? std::string::npos : c.find("\n--", stk + 1);
        CHECK(c.substr(stk == std::string::npos ? 0 : stk, stkEnd == std::string::npos ? std::string::npos : stkEnd - stk).find("#01 ") == std::string::npos);
        CHECK(c.find("-- last mod state --") != std::string::npos);  // the report goes on after the stack
        printf("crash report: %zu bytes\n", c.size());
    }
    printf("%s (%zu bytes)\n", fails ? "FAILED" : "ALL PASSED", t.size());
    return fails ? 1 : 0;
}
