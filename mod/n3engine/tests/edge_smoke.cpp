// The real Core.dll and Nioh3Engine.asi in odd situations (review of Core, 2.0.28). No game, no window.
//   edge_smoke run <case>|all <bin folder> <stub_edge.dll> <work folder>
// Each case gets a game folder of its own; this exe runs there as Nioh3.exe, so Core and the loader find that folder as they find the game's.
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <share.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "../src/core_api.h"
#include "../../shared/abi/n3svc.h"

static std::wstring g_root;  // with a backslash
static int g_bad;
#define CHECK(c) do { if (!(c)) { ++g_bad; printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static bool Put(const std::wstring& path, const std::string& text) {
    for (size_t k = path.find(L'\\', 3); k != std::wstring::npos; k = path.find(L'\\', k + 1)) CreateDirectoryW(path.substr(0, k).c_str(), nullptr);
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    const bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, text.data(), (DWORD)text.size(), &n, nullptr) && n == text.size();
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    return ok;
}
static std::string Log() {
    std::string s;
    FILE* f = _wfsopen((g_root + L"Nioh3Engine.log").c_str(), L"rb", _SH_DENYNO);
    if (!f) return s;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    fclose(f);
    return s;
}
static int Count(const std::string& what) {
    const std::string s = Log();
    int n = 0;
    for (size_t k = 0; (k = s.find(what, k)) != std::string::npos; k += what.size()) ++n;
    return n;
}
static bool Wait(const std::string& what, int ms) {
    for (int t = 0; t <= ms; t += 50, Sleep(50)) if (Count(what)) return true;
    return false;
}
static bool WaitFlag(volatile long* f, long v, int ms) {
    for (int t = 0; t <= ms; t += 20, Sleep(20)) if (*f == v) return true;
    return false;
}
static bool Mod(const std::wstring& folder, const std::string& name, const std::string& keys) {
    const std::wstring d = g_root + L"Mods\\" + folder + L"\\";
    return Put(d + L"manifest.ini", "[Mod]\nName=" + name + "\nDll=" + name + ".dll\n" + keys) &&
           CopyFileW((g_root + L"stub.dll").c_str(), (d + std::wstring(name.begin(), name.end()) + L".dll").c_str(), FALSE);
}
static std::wstring Ini() { return g_root + L"Nioh3Engine.ini"; }
static bool SetIni(const std::string& t) { return Put(Ini(), t); }
static HANDLE Hold(const std::wstring& p) { return CreateFileW(p.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); }
static bool Load() { return LoadLibraryW((g_root + L"Nioh3Engine.asi").c_str()) != nullptr; }
static const Nioh3CoreApi* Core() {
    HMODULE h = LoadLibraryW((g_root + L"Common\\Core.dll").c_str());
    auto get = h ? (Nioh3Core_GetApi_t)GetProcAddress(h, "Nioh3Core_GetApi") : nullptr;
    return get ? get(NIOH3_CORE_API_VERSION) : nullptr;
}

// A switched-off mod stays off while the ini is locked, away or half written, and hears of a real change once it can be read.
static void Live() {
    CHECK(Mod(L"Dorm", "Dorm", "LiveToggle=1\n") && Mod(L"Plain", "Plain", "") && SetIni("[Mods]\nDorm=0\nPlain=1\n") && Load() && Wait("Loader: done:", 60000));
    volatile long* f = Core()->mod_flag("Dorm");
    CHECK(*f == 0);
    Sleep(1200);
    // written again with the same switches, and locked at the next check
    CHECK(SetIni("[Mods]\nDorm=0\nPlain=1\n;\n"));
    HANDLE h = Hold(Ini());
    CHECK(h != INVALID_HANDLE_VALUE && !WaitFlag(f, 1, 1500));
    CloseHandle(h);
    CHECK(!WaitFlag(f, 1, 1500));
    // away for a moment
    CHECK(MoveFileW(Ini().c_str(), (g_root + L"away.ini").c_str()) && !WaitFlag(f, 1, 1500) && MoveFileW((g_root + L"away.ini").c_str(), Ini().c_str()) && !WaitFlag(f, 1, 1200));
    // half written: empty, then cut before and inside the key
    for (const char* t : {"", "[Mo", "[Mods]\n", "[Mods]\nDo", "[Mods]\nDorm="}) CHECK(SetIni(t) && !WaitFlag(f, 1, 1100));
    CHECK(Count("SetEnabled(") == 0);
    // a real change that is locked at the next check still arrives
    CHECK(SetIni("[Mods]\nDorm=1\nPlain=1\n"));
    h = Hold(Ini());
    const bool early = WaitFlag(f, 1, 1200);
    CloseHandle(h);
    CHECK(h == INVALID_HANDLE_VALUE || !early || Count("live: [Mods] Dorm=1") == 1);
    CHECK(WaitFlag(f, 1, 30000) && Wait("Dorm SetEnabled(1)", 30000));
    // a mod that never asked for its flag hears of its switch too
    CHECK(SetIni("[Mods]\nDorm=1\nPlain=0\n") && Wait("Plain SetEnabled(0)", 30000) && Count("Plain SetEnabled(") == 1 && Count("Dorm SetEnabled(") == 1);
}
// A switch written while the game starts: after the loader read it, before Core's watcher looks for the first time.
static void EarlyWrite() {
    CHECK(SetIni("[Mods]\nLate=0\n") && Core());
    const auto note = (Nioh3Core_NoteSwitch_t)GetProcAddress(GetModuleHandleW(L"Core.dll"), "Nioh3Core_NoteSwitch");
    volatile long* f = nullptr;
    if (note) note("Late", 1), f = Core()->mod_flag("Late");  // the loader saw Late=1
    CHECK(f && WaitFlag(f, 0, 30000));
}
// DefaultOn=0 and an ini nobody can write; an ini that is locked while the game starts.
static void Default() {
    CHECK(Mod(L"Quiet", "Quiet", "LiveToggle=1\nDefaultOn=0\n") && Mod(L"Off", "Off", "") && SetIni("[Mods]\nOff=0\n") && SetFileAttributesW(Ini().c_str(), FILE_ATTRIBUTE_READONLY));
    HANDLE h = Hold(Ini());
    CHECK(h != INVALID_HANDLE_VALUE && Load());
    Sleep(700);
    CloseHandle(h);
    CHECK(Wait("Loader: done:", 60000));
    CHECK(Count("Quiet loaded dormant") == 1 && *Core()->mod_flag("Quiet") == 0);
    CHECK(Count("Off off ([Mods] Off=0)") == 1 && Count("Off runs") == 0);
    Sleep(1200);
    CHECK(*Core()->mod_flag("Quiet") == 0 && Count("SetEnabled(") == 0);
    SetFileAttributesW(Ini().c_str(), FILE_ATTRIBUTE_NORMAL);
}
// A log file nobody can write: the lines wait in memory and are all there once it can be written.
static void ReadOnlyLog() {
    const std::wstring log = g_root + L"Nioh3Engine.log";
    CHECK(Put(log, "old\n") && SetFileAttributesW(log.c_str(), FILE_ATTRIBUTE_READONLY));
    const Nioh3CoreApi* a = Core();
    for (int i = 0; i < 40; ++i) a->log("Edge", N3_LOG_INFO, "line %d", i);
    SetFileAttributesW(log.c_str(), FILE_ATTRIBUTE_NORMAL);
    CHECK(Wait("Edge: line 39", 30000) && Count("Edge: line ") == 40);
}
// Opening the log blocks for as long as this test wants (what a virus scanner or a sleeping disk does): the caller goes on at once.
static const Nioh3CoreApi* g_a;
static DWORD WINAPI Log20(LPVOID) {
    for (int i = 0; i < 20; ++i) g_a->log("Edge", N3_LOG_INFO, "slow %d.", i);
    return 0;
}
static void SlowLog() {
    const std::wstring log = g_root + L"Nioh3Engine.log";
    g_a = Core();
    g_a->log("Edge", N3_LOG_INFO, "first");
    CHECK(Wait("Edge: first", 30000));
    HANDLE f = CreateFileW(log.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr), th = nullptr;
    OVERLAPPED o = {};
    o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    // an oplock: Windows holds the next open of the file until this handle lets go
    BOOL got = FALSE;
    for (int i = 0; i < 200 && !got; ++i, Sleep(got ? 0 : 20))  // the writer may still be closing it
        got = !DeviceIoControl(f, FSCTL_REQUEST_BATCH_OPLOCK, nullptr, 0, nullptr, 0, nullptr, &o) && GetLastError() == ERROR_IO_PENDING;
    CHECK(got);
    th = CreateThread(nullptr, 0, Log20, nullptr, 0, nullptr);
    CHECK(WaitForSingleObject(o.hEvent, 30000) == WAIT_OBJECT_0);    // the open came and is held...
    CHECK(WaitForSingleObject(th, 30000) == WAIT_OBJECT_0);          // ...and the thread that logged is through
    CloseHandle(f);
    CHECK(Wait("Edge: slow 19.", 30000));
    const std::string s = Log();
    size_t at = 0;
    for (int i = 0; i < 20 && at != std::string::npos; ++i) at = s.find("Edge: slow " + std::to_string(i) + ".\r\n", at);
    CHECK(at != std::string::npos);
}
// The game dies right after a line. These cases do not come back; the parent looks at the log.
static const int kLast = 1500;
static void LogMany() {
    const Nioh3CoreApi* a = Core();
    for (int i = 1; i <= kLast; ++i) a->log("Edge", N3_LOG_INFO, "last %d.", i);
}
static void DieCrash() { LogMany(); *(volatile int*)nullptr = 1; }
static void DieExit() { LogMany(); ExitProcess(7); }
static void DieKill() {
    LogMany();
    const auto sync = (int (*)(uint32_t))GetProcAddress(GetModuleHandleW(L"Core.dll"), "Nioh3Core_LogSync");
    if (sync) sync(5000);
    TerminateProcess(GetCurrentProcess(), 7);
}
// A mod that does not come back is named; the mods after it load once it does.
static void HangIn(const char* mod, const char* where) {
    char n[32];
    snprintf(n, sizeof n, "n3edge_%lu", GetCurrentProcessId());
    HANDLE go = CreateEventA(nullptr, TRUE, FALSE, n);
    SetEnvironmentVariableA("NIOH3_TEST_START_LIMIT_MS", "1000");
    const std::string m = mod;
    CHECK(Mod(std::wstring(m.begin(), m.end()), m, "") && Mod(L"ZLast", "ZLast", "") && SetIni("[Mods]\nX=1\n") && Load());
    CHECK(Wait(m + " has not come back from its start (" + where + ") for 1 s", 60000) && Count("ZLast runs") == 0);
    SetEvent(go);
    CHECK(Wait("Loader: done:", 60000) && Count(m + " came back from its start after ") == 1 && Count("ZLast loaded + init (7)") == 1 && Count(m + " has not come back") == 1);
}
static void Hang() { HangIn("AHang", "Nioh3Mod_Init"); }
static void DllHang() { HangIn("ABlock", "loading its DLL"); }
// A plugin of the other loader in a mod folder starts after the mods, once the game has its mutex. One that crashes or refuses does not count.
static void WrappedPlugins() {
    HANDLE m = CreateMutexA(nullptr, FALSE, "Nioh3_Mutex");
    for (const std::string a : {"PGood", "PCrash", "PRefuse"}) {
        const std::wstring w(a.begin(), a.end());
        CHECK(Mod(w, a, "") && CopyFileW((g_root + L"plugin.dll").c_str(), (g_root + L"Mods\\" + w + L"\\" + w + L".dll").c_str(), FALSE));
        CHECK(Mod(L"Needs" + w, "Needs" + a, "Requires=" + a + "\n"));
    }
    CHECK(m && SetIni("[Mods]\nX=1\n") && Load() && Wait("Loader: done:", 60000));
    CHECK(Count("done: 4 of ") == 1 && Count("PGood loaded from manifest + plugin init") == 1);
    CHECK(Count("NeedsPCrash needs PCrash, which crashed while it started") == 1 && Count("NeedsPRefuse needs PRefuse, which refused to start") == 1 && Count("NeedsPGood needs") == 0);
}
// A mod that crashed in its Init is not loaded: whoever needs it is told, and nothing of its half start is left in Core.
static void Crash() {
    CHECK(Mod(L"BFault", "BFault", "") && Mod(L"CNeeds", "CNeeds", "Requires=BFault\n") && SetIni("[Mods]\nBFault=1\n") && Load() && Wait("Loader: done:", 60000));
    CHECK(Count("CNeeds needs BFault, which crashed while it started") == 1);
    const std::string s = Log();
    const size_t k = s.find("done: 1 of ");
    CHECK(k != std::string::npos);
    const Nioh3CoreApi* a = Core();
    CHECK(Count("service 'edge.half' v1") == 1 && !a->svc_get("edge.half", 1, nullptr) && a->svc_refs("edge.used") == 0);
    static const N3SvcHeader whole = {sizeof(N3SvcHeader), 1};
    CHECK(a->svc_publish("edge.half", 1, &whole, sizeof whole, "CNeeds") == 1 && a->svc_get("edge.half", 1, nullptr) == &whole);
    CHECK(Count("BFault crashed while it started: its services and ticks are taken back (edge.half, edge.used; 1 ticks)") == 1);
}
// Folder names in any language, more than 64 mods, and slips in a manifest.
static void Folders() {
    CHECK(Mod(L"\x30B5\x30E0\x30E9\x30A4", "Samurai", "") && Mod(L"\x00C9t\x00E9 \x043C\x043E\x0434", "Summer", ""));
    CHECK(Mod(L"Slip", "Slip", "Tab=My\tmod\nno equals sign\nRequires=Samurai\n[Row]\nType=toggle\nLabel=x\nSection=s\nKey=k\nDefault=abc\n"));
    for (int i = 0; i < 70; ++i) { const std::string n = "Many" + std::to_string(i); CHECK(Mod(std::wstring(n.begin(), n.end()), n, "")); }
    // the reason why a mod is left out names its folder, whatever the language
    CHECK(Put(g_root + L"Mods\\\x30B5\x30E0\x30E9\x30A4 2\\manifest.ini", "[Mod]\nDll=x.dll\n") && Put(g_root + L"Mods\\\x043C\x043E\x0434\\manifest.ini", "[Mod]\nName=Gone\nDll=Gone.dll\n"));
    CHECK(SetIni("[Mods]\nX=1\n") && Load() && Wait("Loader: done:", 120000));
    CHECK(Count("manifest Mods\\\xE3\x82\xB5\xE3\x83\xA0\xE3\x83\xA9\xE3\x82\xA4 2\\manifest.ini skipped: ") == 1);
    CHECK(Count("Gone missing (Mods\\\xD0\xBC\xD0\xBE\xD0\xB4\\Gone.dll), skipped") == 1);
    CHECK(Count("Samurai loaded + init (7)") == 1 && Count("Summer loaded + init (7)") == 1 && Count("Slip loaded + init (7)") == 1 && Count(" runs") == 73);
    CHECK(Count("Slip needs") == 0 && Count("Slip\\manifest.ini: line 5: expected key=value") == 1 && Count("row Default must be a whole number: this [Row] is left out") == 1);
}
// A bad pointer from one mod that catches its own crash: every other thread still gets its answer.
template <class F> static void Try(F f) { __try { f(); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
static DWORD WINAPI Others(LPVOID) {
    static const N3SvcHeader t = {sizeof(N3SvcHeader), 1};
    static void* cb = (void*)1;
    void* out[1];
    g_a->svc_publish("edge.t", 1, &t, sizeof t, "Edge");
    g_a->svc_get("edge.t", 1, nullptr);
    g_a->svc_watch("edge.t", [](void*, int) {}, nullptr, "Edge");
    g_a->svc_acquire("edge.t", "Edge"), g_a->svc_release("edge.t", "Edge"), g_a->svc_refs("edge.t");
    g_a->ctx_set("edge.k", 1), g_a->ctx_get("edge.k", 0);
    g_a->hook_claim(0x5000, 5, "Edge"), g_a->hook_register(0x1234, 1, &cb, "Edge"), g_a->hook_callbacks(0x1234, out, 1);
    g_a->tick_add(1, [](void*) {}, nullptr, nullptr, "Edge");
    g_a->mod_flag("Edge"), g_a->sig_scan("AA BB CC DD EE FF 00 11 22 33"), g_a->log("Edge", N3_LOG_INFO, "others are through");
    return 0;
}
static void Pointers() {
    CHECK(SetIni("[Mods]\nX=1\n"));
    g_a = Core();
    static const N3SvcHeader t = {sizeof(N3SvcHeader), 1};
    static void* cb = (void*)2;
    g_a->svc_publish("edge.p", 1, &t, sizeof t, "Edge");
    g_a->hook_register(0x1234, 1, &cb, "Edge");
    void (*const calls[])() = {
        [] { g_a->svc_get((const char*)8, 1, nullptr); }, [] { g_a->svc_get("edge.p", 1, (uint32_t*)8); }, [] { g_a->svc_publish("edge.q", 1, &t, sizeof t, (const char*)8); },
        [] { g_a->svc_publish((const char*)8, 1, &t, sizeof t, "Edge"); }, [] { g_a->svc_acquire("edge.p", (const char*)8); }, [] { g_a->svc_release((const char*)8, "Edge"); },
        [] { g_a->svc_refs((const char*)8); }, [] { g_a->svc_watch("edge.p", [](void*, int) {}, nullptr, (const char*)8); }, [] { g_a->ctx_set((const char*)8, 1); },
        [] { g_a->ctx_get((const char*)8, 1); }, [] { g_a->hook_claim(0x6000, 5, (const char*)8); }, [] { g_a->hook_register(0x2234, 1, &cb, (const char*)8); },
        [] { g_a->hook_callbacks(0x1234, (void**)8, 1); }, [] { g_a->tick_add(1, [](void*) {}, nullptr, nullptr, (const char*)8); }, [] { g_a->mod_flag((const char*)8); },
        [] { g_a->sig_scan((const char*)8); }, [] { g_a->log((const char*)8, N3_LOG_INFO, "x"); }};
    for (auto c : calls) Try(c);
    HANDLE th = CreateThread(nullptr, 0, Others, nullptr, 0, nullptr);
    CHECK(WaitForSingleObject(th, 10000) == WAIT_OBJECT_0);
}

static const struct { const wchar_t* name; void (*run)(); } kCases[] = {
    {L"live", Live}, {L"earlywrite", EarlyWrite}, {L"default", Default}, {L"readonlylog", ReadOnlyLog}, {L"slowlog", SlowLog}, {L"diecrash", DieCrash}, {L"dieexit", DieExit}, {L"diekill", DieKill}, {L"hang", Hang}, {L"dllhang", DllHang},
    {L"wrapped", WrappedPlugins}, {L"crash", Crash}, {L"folders", Folders}, {L"pointers", Pointers}};

static int Child(const wchar_t* name) {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    *(wcsrchr(p, L'\\') + 1) = 0;
    g_root = p;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    for (auto& c : kCases) if (!wcscmp(c.name, name)) c.run();
    if (g_bad) printf("--- log ---\n%s", Log().c_str());
    printf("edge_smoke %ls %s\n", name, g_bad ? "FAILED" : "OK");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_bad ? 1 : 0);  // a watcher thread or a hanging stub must not keep the test alive
    return 1;
}
int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && !wcscmp(argv[1], L"child")) return Child(argv[2]);
    if (argc != 6) { puts("usage: edge_smoke run <case>|all <bin folder> <stub_edge.dll> <work folder>"); return 2; }
    wchar_t self[MAX_PATH], work[MAX_PATH];
    const std::wstring stub = argv[4], plugin = stub.substr(0, stub.find_last_of(L"\\/") + 1) + L"stub_plugin.dll";
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    if (!GetFullPathNameW(argv[5], MAX_PATH, work, nullptr)) return 2;
    int bad = 0;
    for (auto& c : kCases) {
        if (wcscmp(argv[2], L"all") && wcscmp(argv[2], c.name)) continue;
        g_root = std::wstring(work) + L"\\" + c.name + L"\\";
        const std::wstring bin = std::wstring(argv[3]) + L"\\", exe = g_root + L"Nioh3.exe";
        if (!Put(g_root + L"Common\\x", "") || !CopyFileW(self, exe.c_str(), FALSE) || !CopyFileW((bin + L"Nioh3Engine.asi").c_str(), (g_root + L"Nioh3Engine.asi").c_str(), FALSE) ||
            !CopyFileW((bin + L"Common\\Core.dll").c_str(), (g_root + L"Common\\Core.dll").c_str(), FALSE) || !CopyFileW(argv[4], (g_root + L"stub.dll").c_str(), FALSE) || !CopyFileW(plugin.c_str(), (g_root + L"plugin.dll").c_str(), FALSE)) {
            printf("FAIL staging %ls (%lu)\n", c.name, GetLastError());
            return 1;
        }
        std::wstring cmd = L"\"" + exe + L"\" child " + c.name;
        STARTUPINFOW si = {sizeof si};
        PROCESS_INFORMATION pi;
        DWORD code = 1;
        if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE, 0, nullptr, g_root.c_str(), &si, &pi)) { printf("FAIL start %ls\n", c.name); return 1; }
        if (WaitForSingleObject(pi.hProcess, 180000) != WAIT_OBJECT_0) { printf("FAIL %ls: no end after 180 s\n", c.name); TerminateProcess(pi.hProcess, 1); }
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
        if (!wcsncmp(c.name, L"die", 3)) {  // every line is there, in order, and it did die the way it should
            const std::string s = Log();
            size_t at = 0;
            int n = 0;
            for (size_t to = 0; n < kLast && (to = s.find("Edge: last " + std::to_string(n + 1) + ".\r\n", at)) != std::string::npos; ++n) at = to;
            const bool ok = n == kLast && code == (wcscmp(c.name, L"diecrash") ? 7u : 0xC0000005u);
            printf("edge_smoke %ls %s (%d of %d lines, exit 0x%lX)\n", c.name, ok ? "OK" : "FAILED", n, kLast, code);
            fflush(stdout);
            code = !ok;
        }
        bad += code != 0;
    }
    return bad ? 1 : 0;
}
