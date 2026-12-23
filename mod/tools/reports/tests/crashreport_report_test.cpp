// Offline check of the menu Report snapshot (crashreport.cpp): the file must carry the system section, the mod / Training
// settings (comments removed, user names redacted) and the Training / summoned-boss section. No game: Training is not loaded,
// so that section must say so. Build next to a copy of Nioh3Training.ini (the report reads the .ini files beside the module).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <string>
#include <stdexcept>
#include "../src/crash_budget_calc.h"
#include "../src/crashreport.h"
#include "../src/crashupload.h"
#include "../src/loadfaults.h"
#include "../src/sections.h"
#include "../../../shared/own_box.h"
#include "../../../shared/single_instance_calc.h"
#include "fake_modules.h"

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

// The game's error box, one of ours, or both on screen (off every monitor here): only the game's is an error, whoever is in front.
HWND Box(const wchar_t* title, const wchar_t* text) {
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"#32770", title, WS_POPUP, -32000, -32000, 200, 100, nullptr, nullptr, nullptr, nullptr);
    CreateWindowExW(0, L"Static", text, WS_CHILD, 0, 0, 10, 10, w, nullptr, nullptr, nullptr);
    CreateWindowExW(0, L"Button", L"OK", WS_CHILD, 0, 0, 10, 10, w, nullptr, nullptr, nullptr);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    return w;
}
void ToFront(HWND w) { SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
void TestPopups() {
    char line[400];
    HWND ours = Box(n3box::kTitle, L"The mod menu and the FPS counter cannot start.");
    {
        crashreport::PopupsSeen seen;
        CHECK(!crashreport::NextPopup(seen, line, sizeof line) && !line[0]);  // ours only
        HWND real = Box(L"Nioh 3", L"Fatal error! [Code] 0xE0000001");
        ToFront(ours);
        CHECK(crashreport::NextPopup(seen, line, sizeof line) && !strcmp(line, "Nioh 3 | Fatal error! [Code] 0xE0000001"));  // behind ours
        CHECK(!crashreport::NextPopup(seen, line, sizeof line));  // once
        HWND second = Box(L"Nioh 3", L"Fatal error! second");
        ToFront(real);
        CHECK(crashreport::NextPopup(seen, line, sizeof line) && !strcmp(line, "Nioh 3 | Fatal error! second"));  // behind a reported one
        CHECK(!crashreport::NextPopup(seen, line, sizeof line));
        DestroyWindow(second);
        DestroyWindow(ours);
        crashreport::PopupsSeen fresh;
        CHECK(crashreport::NextPopup(fresh, line, sizeof line) && strstr(line, "0xE0000001"));  // the real one only
        DestroyWindow(real);
    }
    {
        crashreport::PopupsSeen seen;
        HWND test = Box(L"Nioh 3", L"Fatal error (CrashTest 4: simulated engine fatal popup)");  // crashreport.cpp TestThread
        CHECK(crashreport::NextPopup(seen, line, sizeof line) && strstr(line, "CrashTest 4"));
        DestroyWindow(test);
        HWND near_ = Box(L"Nioh 3 Engine Fix ", L"x");  // the title is compared as a whole
        CHECK(crashreport::NextPopup(seen, line, sizeof line));
        DestroyWindow(near_);
    }
    {   // the game's real box has line breaks: still once (it was a new one every second, 466 files in one start)
        crashreport::PopupsSeen seen;
        HWND lines = Box(L"Nioh 3 v.3.00.02", L"Fatal error!\n\n[Code] 0xC0000005\r\n[Address] 00007FF657352835");
        CHECK(crashreport::NextPopup(seen, line, sizeof line) && !strcmp(line, "Nioh 3 v.3.00.02 | Fatal error!  [Code] 0xC0000005  [Address] 00007FF657352835"));
        for (int i = 0; i < 5; ++i) CHECK(!crashreport::NextPopup(seen, line, sizeof line));
        DestroyWindow(lines);
    }
    printf("our own boxes: checked\n");
}

// One game start, crash after crash: the crash files in the folder, without -latest.
static std::wstring g_own;
static volatile LONG g_skipLines = 0;
static void Log(const char* fmt, ...) { if (strstr(fmt, "CRASHREPORT: not written")) InterlockedIncrement(&g_skipLines); }
static int CrashFiles() {
    int n = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_own + L"Nioh3EngineFix-crash-*.txt").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do n += wcsstr(fd.cFileName, L"-latest") == nullptr; while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}
static std::string Latest() {
    std::string s;
    if (FILE* f = _wfopen((g_own + L"Nioh3EngineFix-crash-latest.txt").c_str(), L"rb")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s;
}
static void Fault(LPTOP_LEVEL_EXCEPTION_FILTER filter, uintptr_t at) {
    EXCEPTION_RECORD er = {};
    er.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    er.ExceptionAddress = (void*)at;
    er.NumberParameters = 2;
    CONTEXT ctx = {};
    ctx.ContextFlags = CONTEXT_FULL;
    ctx.Rip = at;
    ctx.Rsp = 0x18;
    EXCEPTION_POINTERS ep = {&er, &ctx};
    filter(&ep);
}
// The game's box, open for ms. It answers messages, as a real one does: the watcher asks it for its text from another thread.
static void ShowBox(const wchar_t* text, DWORD ms) {
    HWND w = Box(L"Nioh 3 v.3.00.02", text);
    for (const DWORD t0 = GetTickCount(); GetTickCount() - t0 < ms; Sleep(10))
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
    DestroyWindow(w);
}
void TestSameCrashAgain(LPTOP_LEVEL_EXCEPTION_FILTER filter) {
    const int before = CrashFiles();
    Fault(filter, 0x30000);
    CHECK(CrashFiles() == before + 1);
    const std::string first = Latest();
    CHECK(first.find("#00 0x0000000000030000") != std::string::npos && first.find("(end of report)") != std::string::npos);
    CHECK(g_skipLines == 0);
    for (int i = 0; i < 20; ++i) Fault(filter, 0x30000);
    CHECK(CrashFiles() == before + 1 && Latest() == first);  // the first record stays as it was
    CHECK(g_skipLines == 1);
    Fault(filter, 0x40000);  // a different one
    CHECK(CrashFiles() == before + 2 && Latest().find("#00 0x0000000000040000") != std::string::npos);
    // The box of that crash stays open: one record, and -latest keeps the one with the stack.
    ShowBox(L"Fatal error!\n\n[Code] 0xC0000005\n[Address] 0000000000040000", 4500);
    CHECK(CrashFiles() == before + 3 && Latest().find("#00 0x0000000000040000") != std::string::npos);
    // A box that opens while the exception is still being written gets its record after it.
    N3ReportSection slow = {sizeof slow, 5, "PartMod", "slow part", [](void*, char* o, uint32_t cap, uint32_t) -> uint32_t {
        Sleep(1800);
        return (uint32_t)snprintf(o, cap, "  SLOW\r\n");
    }, nullptr};
    const int32_t handle = sections::Add(&slow);
    static LPTOP_LEVEL_EXCEPTION_FILTER s_filter;
    s_filter = filter;
    HANDLE t = CreateThread(nullptr, 0, [](LPVOID) -> DWORD { Fault(s_filter, 0x50000); return 0; }, nullptr, 0, nullptr);
    ShowBox(L"Fatal error!\n\nwhile a crash is written", 7000);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    sections::Remove(handle);
    CHECK(CrashFiles() == before + 5);
    for (uintptr_t i = 0; i < 30; ++i) Fault(filter, 0x60000 + i * 0x100);  // no end of different ones
    CHECK(CrashFiles() == crash_budget::kMaxRecords);
    CHECK(g_skipLines == 1);
    printf("same crash again: %d files, %ld skip line\n", CrashFiles(), g_skipLines);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { fprintf(stderr, "usage: crashreport_report_test <Nioh3Reports.ini>\n"); return 2; }
    TestPopups();  // before Start: its watcher would report these boxes
    crashreport::StartInfo si;
    si.iniPath = argv[1];
    static wchar_t ownDir[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, ownDir, MAX_PATH * 2);
    wcsrchr(ownDir, L'\\')[1] = 0;
    si.dir = ownDir;
    g_own = ownDir;
    si.log = &Log;
    sections::Start();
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
    auto readAll = [](const char* p) {
        std::string s;
        FILE* rf = nullptr;
        fopen_s(&rf, p, "rb");
        if (rf) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, rf)) > 0) s.append(b, n); fclose(rf); }
        return s;
    };
    {  // no module table: our own settings are there, no other mod is named, the report is whole
        char bare[600] = {};
        CHECK(crashreport::Snapshot(bare, sizeof bare));
        const std::string b = readAll(bare);
        CHECK(b.find("-- mod settings (Nioh3Reports.ini), comments removed --") != std::string::npos && b.find("  (no sha available)") != std::string::npos);
        CHECK(b.find("-- Training settings") == std::string::npos && b.find("-- loaded modules --") != std::string::npos);
    }
    {
        wchar_t here[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, here, MAX_PATH);
        const std::wstring exe = here, d = exe.substr(0, exe.find_last_of(L'\\') + 1);
        auto put = [&](const wchar_t* name, const char* text) {
            FILE* o = _wfopen((d + name).c_str(), L"wb");
            CHECK(o != nullptr);
            if (o) { fputs(text, o); fclose(o); }
        };
        put(L"Nioh3NewThing.ini", "; NEW_COMMENT\r\n[New]\r\nNewKey=7\r\n");
        put(L"Nioh3NewThing.dll", "new");
        put(L"Nioh3Quiet.ini", "[Quiet]\r\nQuietKey=1\r\n");
        put(L"Nioh3FancyHud.ini", "[Fancy]\r\nKey=THIRD_PARTY_TEXT\r\n");
        put(L"Nioh3FancyHud.dll", "fancy");
        put(L"Nioh3FramePacing.dll", "fp");
        constexpr uint32_t kOurs = N3MOD_F_OURS | N3MOD_F_MANIFEST, kIni = kOurs | N3MOD_F_REPORT_INI;
        using fake_modules::AddMod;
        AddMod(d + L"Nioh3FramePacing.dll", kIni, "FramePacing", L"Nioh3FramePacing.ini", L"", N3MOD_OFF);
        AddMod(d + L"Nioh3Streaming.dll", kIni, "Streaming", L"Nioh3Streaming.ini", L"");
        AddMod(d + L"Nioh3EngineFix.dll", kIni, "EngineFix", L"Nioh3EngineFix.ini", L"");
        AddMod(d + L"Nioh3BossRematch.dll", kIni, "BossRematch", L"Nioh3BossRematch.ini", L"");
        AddMod(d + L"Nioh3Training.dll", kIni, "Training", L"Nioh3Training.ini", L"");
        AddMod(d + L"Nioh3NewThing.dll", kIni, "NewThing", L"Nioh3NewThing.ini", L"");
        AddMod(d + L"Nioh3Quiet.dll", kOurs, "Quiet", L"Nioh3Quiet.ini", L"");
        AddMod(d + L"Nioh3FancyHud.dll", kIni & ~N3MOD_F_OURS, "FancyHud", L"Nioh3FancyHud.ini", L"");
    }
    // parts of other modules: scrubbed, in order; one that faults and one that hangs lose their part only
    const auto part = [](int32_t order, const char* title, N3RpWriteFn write) {
        N3ReportSection s = {sizeof s, order, "PartMod", title, write, nullptr};
        CHECK(sections::Add(&s) > 0);
    };
    part(30, "part three", [](void*, char* o, uint32_t cap, uint32_t) -> uint32_t { return (uint32_t)snprintf(o, cap, "  THREE\r\n"); });
    part(10, "part one", [](void*, char* o, uint32_t cap, uint32_t) -> uint32_t {
        return (uint32_t)snprintf(o, cap, "  ONE C:\\Users\\Someone Else\\x.txt /home/deck/y 76561198012345678 jane.doe@example.com\r\n");
    });
    part(20, "part two", [](void*, char*, uint32_t, uint32_t) -> uint32_t { RaiseException(0xC0000005u, 0, 0, nullptr); return 1; });
    part(40, "part empty", [](void*, char*, uint32_t, uint32_t) -> uint32_t { return 0; });
    crashreport::SetState("folder", "D:\\Users\\Someone Else\\y");
    crashreport::NoteLog("OtherMod", "[12:00:00.000] a line of jane.doe@example.com");
    crashreport::NoteLog("TaggedMod", "[12:00:01.000] [taggedmod][info][x] its own tag");
    {
        N3ReportFault lf = {sizeof lf, N3RP_PHASE_DLLMAIN, "BadMod", 0xC0000005u, 0, nullptr, nullptr};
        CHECK(crashreport::LoadFault(&lf));
        bool written = false;
        for (int i = 0; i < 100 && !written; ++i) {
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW((std::wstring(ownDir) + L"Nioh3EngineFix-loadfault-2*.txt").c_str(), &fd);
            written = h != INVALID_HANDLE_VALUE;
            if (written) FindClose(h);
            Sleep(50);
        }
        CHECK(written);
        Sleep(300);
    }
    // report #300: what one of ours could not find in this process
    {
        FILE* o = _wfopen((std::wstring(ownDir) + L"Nioh3Streaming.skipped.txt").c_str(), L"wb");
        if (o) { fprintf(o, "pid=%lu\r\nskipped, pattern not found: Streaming X (no ini key)\r\n", GetCurrentProcessId()); fclose(o); }
    }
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
                             "Nioh3Training: not loaded", ", game build ", "-- mod settings (Nioh3Reports.ini)", "-- mod settings (Nioh3EngineFix.ini)", "[Perf]", "FgSpinTrim = 0",
                             "-- Training settings (Nioh3Training.ini)", "-- Boss Rematch settings (Nioh3BossRematch.ini)", "-- Frame Pacing settings (Nioh3FramePacing.ini)",
                             "-- Streaming settings (Nioh3Streaming.ini)", "RCMB = 77", "-- last mod state --",
                             "-- New Thing settings (Nioh3NewThing.ini)", "NewKey=7", "  Nioh3NewThing.dll  sha256 ",  // a mod our code never names
                             "-- newest access violation in game code (first-chance, 1 seen", "access:    read of 0x38",
                             "stack (unwound at the fault):", "#01 0x", "supported: partly (1 feature off", "\r\n  THREE\r\n",
                             "  ONE C:\\Users\\<user>\\x.txt /home/<user>/y <steamid> <mail>", "(PartMod could not write this part: fault 0xC0000005)",
                             "D:\\Users\\<user>\\y", "a line of <mail>  (OtherMod)", "] its own tag\r\n",
                             "-- modules that faulted while they were loaded", "  BadMod: 0xC0000005 ACCESS_VIOLATION in DllMain"})
        if (t.find(need) == std::string::npos) { ++fails; fprintf(stderr, "missing: %s\n", need); }
    CHECK(t.find("loader:    3 copies of Nioh3Engine.asi registered (0 mapped), active F:\\Games\\Nioh_3\\Nioh3Engine.asi; "
                 "inert duplicate F:\\Games\\Nioh_3\\scripts\\Nioh3Engine.asi; inert duplicate F:\\Games\\Nioh_3\\update\\Nioh3Engine.asi\r\n") != std::string::npos);  // #303
    CHECK(t.find("-- part one --") < t.find("-- part two --") && t.find("-- part two --") < t.find("-- part three --") && t.find("part empty") == std::string::npos);
    for (const char* leak : {"Someone Else", "deck", "76561198012345678", "example.com"}) CHECK(t.find(leak) == std::string::npos);
    // settings only of ours that ask for it, nothing of somebody else's mod; one section each, our own first; an off mod says so
    CHECK(t.find("QuietKey") == std::string::npos && t.find("THIRD_PARTY_TEXT") == std::string::npos);
    CHECK(t.find("Nioh3FancyHud.dll  sha256") == std::string::npos && t.find("NEW_COMMENT") == std::string::npos);
    CHECK(t.find("-- mod settings (Nioh3Reports.ini)") < t.find("-- Frame Pacing settings (") && t.find("-- mod settings (") == t.find("-- mod settings (Nioh3Reports.ini)"));
    {
        const size_t fp = t.find("  Nioh3FramePacing.dll  sha256 "), eol = t.find("\r\n", fp);
        CHECK(fp != std::string::npos && t.substr(fp, eol - fp).find("bytes)  (switched off)") != std::string::npos);
    }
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

    // Two threads crash at once: the second one must wait until the report of the first is on the disk (its thread ends the process).
    {
        static volatile LONG inPart = 0;
        N3ReportSection slow = {sizeof slow, 5, "PartMod", "slow part", [](void*, char* o, uint32_t cap, uint32_t) -> uint32_t {
            InterlockedExchange(&inPart, 1);
            Sleep(500);
            return (uint32_t)snprintf(o, cap, "  SLOW\r\n");
        }, nullptr};
        const int32_t handle = sections::Add(&slow);
        CHECK(handle > 0);
        static N3ReportCrash first = {sizeof first, 8000, "FirstMod", "abort()", nullptr, nullptr};
        HANDLE t1 = CreateThread(nullptr, 0, [](LPVOID) -> DWORD { return crashreport::SubmitCrash(&first) ? 1 : 0; }, nullptr, 0, nullptr);
        while (!inPart) Sleep(1);
        N3ReportCrash second = {sizeof second, 8000, "SecondMod", "abort()", nullptr, nullptr};
        const DWORD t0 = GetTickCount();
        CHECK(!crashreport::SubmitCrash(&second));
        CHECK(GetTickCount() - t0 >= 300);
        const std::string c = readAll("Nioh3EngineFix-crash-latest.txt");
        CHECK(c.find("reason:    abort() in FirstMod") != std::string::npos && c.find("SLOW") != std::string::npos && c.find("(end of report)") != std::string::npos);
        // One that stops waiting early: the next report still waits for its own end, and is not mixed up with the first.
        inPart = 0;
        first.wait_ms = 50;
        CHECK(!crashreport::SubmitCrash(&first));
        second.wait_ms = 8000;
        CHECK(!crashreport::SubmitCrash(&second));  // the same crash; the first is complete now
        second.wait_ms = 8000;
        CHECK(crashreport::SubmitCrash(&second));
        const std::string d = readAll("Nioh3EngineFix-crash-latest.txt");
        CHECK(d.find("reason:    abort() in SecondMod") != std::string::npos && d.find("(end of report)") != std::string::npos);
        sections::Remove(handle);
        WaitForSingleObject(t1, INFINITE);
        CloseHandle(t1);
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
        // what explains the crash is on the disk before the settings of all mods are read
        CHECK(c.find("-- who crashed") != std::string::npos && c.find("-- loaded modules --") < c.find("-- who crashed") && c.find("-- who crashed") < c.find("-- mod settings ("));
        CHECK(c.find("NewKey=7") != std::string::npos && c.find("(end of report)") > c.find("NewKey=7"));
        printf("crash report: %zu bytes\n", c.size());
    }
    if (filter) TestSameCrashAgain(filter);  // last: it uses up all the crash files of this start
    printf("%s (%zu bytes)\n", fails ? "FAILED" : "ALL PASSED", t.size());
    return fails ? 1 : 0;
}
