// mm_game.cpp - the stand-in game of the mod matrix (run_mod_matrix.py). Built as Nioh3.exe, because Engine Fix does nothing in a
// program with another name. It holds none of the game's code: it loads the real Nioh3Engine.asi from its own (staged) folder, which
// loads the real Core and the real mod DLLs, and then runs frames like the game's main thread does.
//
// The one thing it copies from the game is the shape of the main loop's call (Core's tick pattern, svc_calc.h kTickPattern), so the
// real Core finds it by its own scan, chains it for real and every mod's per-frame tick runs. Everything else a mod looks for in the
// game is absent, exactly as on a game version nobody has seen: mods are expected to say so and stay idle.
//
// Most mods hold their real start-up back until the game's code is unpacked and give up after 60 to 120 s when it never appears
// (Training simply sleeps 45 s, then 150 times 0.1 s). So from the loader's end until the start-up is over this program's clock runs
// 64 times as fast, for the whole process: GetTickCount, GetTickCount64 and every Sleep of 0.1 s or more go by it. Every mod then
// takes its own unchanged "gave up waiting" path. After that the clock runs normally. Shorter sleeps and all other waits always take
// their real time.
//
// It only watches: svc_get in Core's table is wrapped to note who asked for which service and whether they got it, and WinHTTP is
// made to fail as with no network, so nothing leaves this PC. No mod is changed.
//
// mm_case.txt (written by run_mod_matrix.py): "deadline <ms>", "expect <text in Core's log>", "live <mod>",
//   "mile <log file>\t<letters>": a start-up line that log holds with everything present.
// mm_report.txt (read by it), tab separated; every line is flushed at once so a crash keeps what came before it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <intrin.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/pages_abi.h"
#include "../../shared/abi/sections_abi.h"
#include "../../shared/abi/menustate_abi.h"
#include "../../shared/abi/overlay_abi.h"

static std::wstring g_root;
static HANDLE g_rep = INVALID_HANDLE_VALUE;
static std::mutex g_repm;
static void Rep(const char* fmt, ...) {
    char b[6000];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnprintf_s(b, sizeof b - 1, _TRUNCATE, fmt, ap);
    va_end(ap);
    if (n < 0) n = (int)strlen(b);
    for (int i = 0; i < n; ++i) if (b[i] == '\n' || b[i] == '\r') b[i] = ' ';
    b[n++] = '\n';
    std::lock_guard<std::mutex> g(g_repm);
    DWORD w;
    WriteFile(g_rep, b, (DWORD)n, &w, nullptr);
}

// ---- the game's main loop call: E8 pump ; mov rdx,rbx ; E8 other ; mov rcx,[rip+x]
#pragma section(".pump", read, execute)
__declspec(allocate(".pump")) static unsigned char g_site[64] = {
    0x53, 0x48, 0x83, 0xEC, 0x20,              // push rbx ; sub rsp,20h
    0xE8, 0, 0, 0, 0,                          // call Pump        <- the site Core hooks
    0x48, 0x8B, 0xD3,                          // mov rdx,rbx
    0xE8, 0, 0, 0, 0,                          // call AfterPump
    0x48, 0x8B, 0x0D, 0, 0, 0, 0,              // mov rcx,[rip+0]
    0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3,        // add rsp,20h ; pop rbx ; ret
};
static volatile LONG64 g_frames, g_pumped;
static uint64_t Pump(uint64_t, uint64_t, uint64_t, uint64_t) { InterlockedIncrement64(&g_pumped); return 0; }
static void AfterPump() {}
static bool PreparePump() {
    DWORD old;
    if (!VirtualProtect(g_site, sizeof g_site, PAGE_EXECUTE_READWRITE, &old)) return false;
    const int32_t a = (int32_t)((uintptr_t)&Pump - ((uintptr_t)g_site + 10)), b = (int32_t)((uintptr_t)&AfterPump - ((uintptr_t)g_site + 18));
    memcpy(g_site + 6, &a, 4);
    memcpy(g_site + 14, &b, 4);
    VirtualProtect(g_site, sizeof g_site, old, &old);
    FlushInstructionCache(GetCurrentProcess(), g_site, sizeof g_site);
    return true;
}

// ---- no network
static volatile LONG g_net;
static void* WINAPI NoNet(const wchar_t*, DWORD, const wchar_t*, const wchar_t*, DWORD) {
    InterlockedIncrement(&g_net);
    SetLastError(12029);  // ERROR_WINHTTP_CANNOT_CONNECT
    return nullptr;
}
static bool Replace(const wchar_t* dll, const char* name, const void* with) {  // in this process only
    HMODULE h = LoadLibraryW(dll);
    auto* p = h ? (uint8_t*)GetProcAddress(h, name) : nullptr;
    DWORD old;
    if (!p || !VirtualProtect(p, 12, PAGE_EXECUTE_READWRITE, &old)) return false;
    const uint64_t t = (uint64_t)(uintptr_t)with;
    p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &t, 8); p[10] = 0xFF; p[11] = 0xE0;  // mov rax,with ; jmp rax
    VirtualProtect(p, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 12);
    return true;
}
static bool CutNetwork() { return Replace(L"winhttp.dll", "WinHttpOpen", (const void*)&NoNet); }

// ---- the clock
static volatile LONG64 g_ahead;  // ms
static ULONGLONG RealTicks() {
    ULONGLONG t;
    QueryUnbiasedInterruptTime(&t);  // 100 ns units
    return t / 10000;
}
static ULONGLONG WINAPI Ticks64() { return RealTicks() + (ULONGLONG)g_ahead; }
static DWORD WINAPI Ticks32() { return (DWORD)Ticks64(); }
static void WINAPI SleepByClock(DWORD ms) {
    if (ms < 100 || ms == INFINITE) { SleepEx(ms, FALSE); return; }
    const ULONGLONG end = Ticks64() + ms;
    for (ULONGLONG now; (now = Ticks64()) < end;) SleepEx((DWORD)(end - now < 10 ? end - now : 10), FALSE);
}
static bool OwnClock() {
    return Replace(L"kernel32.dll", "Sleep", (const void*)&SleepByClock) && Replace(L"kernelbase.dll", "Sleep", (const void*)&SleepByClock) &&
           Replace(L"kernel32.dll", "GetTickCount", (const void*)&Ticks32) && Replace(L"kernel32.dll", "GetTickCount64", (const void*)&Ticks64) &&
           Replace(L"kernelbase.dll", "GetTickCount", (const void*)&Ticks32) && Replace(L"kernelbase.dll", "GetTickCount64", (const void*)&Ticks64);
}
static volatile LONG g_fast;  // 1 = the clock runs 64 times as fast
static DWORD WINAPI ClockThread(void*) {
    for (ULONGLONG last = RealTicks(), now; g_fast; last = now) {
        SleepEx(5, FALSE);
        now = RealTicks();
        InterlockedAdd64(&g_ahead, (LONG64)(now - last) * 63);
    }
    return 0;
}

static std::string ModuleOf(const void* a, uintptr_t* rva = nullptr) {
    HMODULE h = nullptr;
    char p[MAX_PATH] = "?";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)a, &h) && h)
        GetModuleFileNameA(h, p, MAX_PATH);
    if (rva) *rva = h ? (uintptr_t)a - (uintptr_t)h : (uintptr_t)a;
    const char* s = strrchr(p, '\\');
    return s ? s + 1 : p;
}

// ---- who asked Core for which service
static const void* (*g_svcGet)(const char*, uint32_t, uint32_t*);
static std::mutex g_askm;
static std::map<std::pair<std::string, std::string>, std::pair<long, long>> g_asked;  // (module, service) -> got, refused
static const void* SvcGetWatched(const char* name, uint32_t minv, uint32_t* size) {
    const void* caller = _ReturnAddress();
    const void* t = g_svcGet(name, minv, size);
    if (name) {
        const std::string who = ModuleOf(caller);
        std::lock_guard<std::mutex> g(g_askm);
        auto& c = g_asked[{who, name}];
        ++(t ? c.first : c.second);
    }
    return t;
}

// ---- access violations and the like, guarded by a mod or not
struct Fault { void* at; DWORD code; volatile LONG n; };
static Fault g_faults[256];
static volatile LONG g_faultN;
static LONG CALLBACK OnFault(EXCEPTION_POINTERS* e) {
    const DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c != EXCEPTION_ACCESS_VIOLATION && c != EXCEPTION_ILLEGAL_INSTRUCTION && c != EXCEPTION_STACK_OVERFLOW && c != EXCEPTION_INT_DIVIDE_BY_ZERO &&
        c != EXCEPTION_IN_PAGE_ERROR && c != 0xC0000374)
        return EXCEPTION_CONTINUE_SEARCH;
    void* at = e->ExceptionRecord->ExceptionAddress;
    const LONG n = g_faultN < 256 ? g_faultN : 256;
    for (LONG i = 0; i < n; ++i)
        if (g_faults[i].at == at && g_faults[i].code == c) { InterlockedIncrement(&g_faults[i].n); return EXCEPTION_CONTINUE_SEARCH; }
    const LONG i = InterlockedIncrement(&g_faultN) - 1;
    if (i < 256) { g_faults[i].code = c; g_faults[i].n = 1; g_faults[i].at = at; }
    if (c != EXCEPTION_STACK_OVERFLOW) {  // at once: if nobody handles it, this is the last line
        uintptr_t rva;
        const std::string m = ModuleOf(at, &rva);
        Rep("at\t%08lX in %s +%llX, thread %lu", c, m.c_str(), (unsigned long long)rva, GetCurrentThreadId());
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static std::vector<std::string> Lines(const std::wstring& path) {
    std::vector<std::string> out;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return out;
    std::string all;
    char b[16384];
    DWORD n;
    while (ReadFile(f, b, sizeof b, &n, nullptr) && n) all.append(b, n);
    CloseHandle(f);
    for (size_t a = 0; a < all.size();) {
        size_t e = all.find('\n', a);
        if (e == std::string::npos) break;  // a line still being written
        std::string l = all.substr(a, e - a);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(l);
        a = e + 1;
    }
    return out;
}
// a log line as run_mod_matrix.py names it: only its letters after f, so no time, number or address counts
static std::string Key(const std::string& l) {
    std::string k;
    for (char c : l) if ((c >= 'g' && c <= 'z') || (c >= 'G' && c <= 'Z')) k += c;
    return k;
}
// every log below the game folder: file -> the different lines in it (a line repeated with other numbers is not news)
static std::map<std::string, std::set<std::string>> Logs() {
    std::map<std::string, std::set<std::string>> out;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator i(g_root, ec), e; i != e; i.increment(ec)) {
        if (ec) break;
        if (i->path().extension() != L".log") continue;
        auto& s = out[i->path().lexically_relative(g_root).generic_string()];
        for (auto& l : Lines(i->path().wstring())) s.insert(Key(l));
    }
    return out;
}
// "... service 'combat' v4 (312 bytes) published by Combat"
static std::vector<std::string> Published(const std::vector<std::string>& log) {
    std::vector<std::string> out;
    for (auto& l : log) {
        const size_t a = l.find("service '");
        if (a == std::string::npos || l.find(" published by ", a) == std::string::npos) continue;
        const size_t e = l.find('\'', a + 9);
        if (e != std::string::npos) out.push_back(l.substr(a + 9, e - a - 9));
    }
    return out;
}

// ---- probes: use each service table the way its host does. phase = "" or "off:<Mod>" / "on:<Mod>" (live switch)
static int Guarded(int (*fn)(void*), void* c) {
    __try { return fn(c); } __except (EXCEPTION_EXECUTE_HANDLER) { return -(int)(GetExceptionCode() & 0xFFFF); }
}
struct PageJob { const N3PageProvider* p; const char* svc; const char* phase; N3PageSnapshot s; };
static int ProbePage(void* v) {
    auto& j = *(PageJob*)v;
    uint64_t ses = 0;
    int r = N3PG_BUSY;
    const ULONGLONG end = GetTickCount64() + 3000;
    while ((r = j.p->attach(0x4D4F444D41545258ull, &ses)) == N3PG_BUSY && GetTickCount64() < end) Sleep(5);
    if (r != N3PG_OK) return 100 + r;
    bool asked = false;
    r = 200;
    while (GetTickCount64() < end) {
        memset(&j.s, 0, sizeof j.s);
        j.s.size = sizeof j.s;
        j.s.version = N3PAGES_SNAPSHOT_VERSION;
        const int q = j.p->copy_snapshot(ses, &j.s, sizeof j.s);
        if (q != N3PG_OK && q != N3PG_BUSY) { r = 200 + q; break; }
        if (q == N3PG_OK && (j.s.flags & N3PG_F_READY)) {
            if (!asked) asked = j.p->post(ses, j.s.generation, N3PG_OPEN) == N3PG_OK;
            else if ((j.s.flags & N3PG_F_OPEN) && j.s.row_count) { r = 0; break; }
        }
        Sleep(5);
    }
    j.p->post(ses, j.s.generation, N3PG_CLOSE);
    j.p->detach(ses);
    return r;
}
struct SecJob { const N3SectionProvider* p; const char* svc; const char* phase; };
static int ProbeSection(void* v) {
    auto& j = *(SecJob*)v;
    uint32_t n = 0;
    int r = N3SEC_BUSY;
    const ULONGLONG end = GetTickCount64() + 3000;
    while ((r = j.p->count(&n)) == N3SEC_BUSY && GetTickCount64() < end) Sleep(2);
    if (r != N3SEC_OK) return 100 + r;
    Rep("rows\t%s\t%s\t%u", j.phase, j.svc, n);
    for (uint32_t i = 0; i < n && i < N3SECTIONS_MAX_ROWS; ++i) {
        static N3SectionRow row;  // one probing thread
        memset(&row, 0, sizeof row);
        while ((r = j.p->row(i, &row, sizeof row)) == N3SEC_BUSY && GetTickCount64() < end) Sleep(2);
        if (r != N3SEC_OK) return 200 + r;
        Rep("row\t%s\t%s\t%s\t%s\t%s", j.phase, j.svc, row.anchor, row.label, row.value);
    }
    return 0;
}
// The entries of the menu side that have no page or section to be seen in. Nothing is drawn here and no pad is read, so each must answer
// its "no", whoever publishes it. 0 = right, else the number of the wrong answer.
struct EntryJob { const void* t; };
static int ProbeOverlay(void* v) {
    auto* o = (const N3OverlayApi*)((EntryJob*)v)->t;
    if (!N3_SVC_HAS(o, N3OverlayApi, notice_done) || !o->notice_show || !o->notice_done) return 1;
    static const char* const lines[] = {"mod_matrix", "a notice"};
    o->notice_show(lines, 2, 3.0f);                       // taken, or one of the mod's own is waiting already
    if (o->notice_show(lines, 2, 3.0f) != 0) return 2;  // either way there is one now, and nothing draws it
    return o->notice_done() != 0 ? 3 : 0;
}
static int ProbeMenuState(void* v) {
    auto* m = (const N3MenuStateApi*)((EntryJob*)v)->t;
    if (!N3_SVC_HAS(m, N3MenuStateApi, last_right_stick) || !m->last_right_stick) return 1;
    int x = 7, y = 7;
    uint64_t at = 7;
    m->last_right_stick(&x, &y, &at);
    return x || y || at ? 2 : 0;  // never read
}
static void Probe(const std::vector<std::string>& names, const char* phase) {
    std::set<std::string> once;
    for (auto& n : names) {
        if (!once.insert(n).second) continue;
        uint32_t sz = 0;
        auto* h = (const N3SvcHeader*)g_svcGet(n.c_str(), 1, &sz);
        Rep("svc\t%s\t%s\t%s\t%u\t%u", phase, n.c_str(), !h ? "GONE" : h->size == sz ? "ok" : "BAD HEADER", h ? h->version : 0, sz);
        if (!h) continue;
        int r = 0;
        if (n == N3_OVERLAY_SVC || n == N3_MENUSTATE_SVC) {
            EntryJob j = {h};
            r = Guarded(n == N3_OVERLAY_SVC ? ProbeOverlay : ProbeMenuState, &j);
            Rep("entry\t%s\t%s\t%d", phase, n.c_str(), r);
        } else if (!n.compare(0, 5, "page.")) {
            static PageJob j;
            j.p = (const N3PageProvider*)h; j.svc = n.c_str(); j.phase = phase;
            r = Guarded(ProbePage, &j);
            Rep("page\t%s\t%s\t%s\t%d\t%u", phase, n.c_str(), j.p->title, r, r ? 0 : j.s.row_count);
            for (uint32_t i = 0; !r && i < j.s.row_count && i < N3PAGES_MAX_ROWS; ++i) {
                char* t = j.s.rows[i].text;
                for (char* c = t; *c; ++c) if (*c == '\t') *c = '|';
                Rep("row\t%s\t%s\t\t%s\t", phase, n.c_str(), t);
            }
        } else if (!n.compare(0, 8, "section.")) {
            SecJob j = {(const N3SectionProvider*)h, n.c_str(), phase};
            r = Guarded(ProbeSection, &j);
            Rep("section\t%s\t%s\t%s\t%d", phase, n.c_str(), j.p->host, r);
        }
    }
}

// The in-game menu (Engine Fix) attaches to every page as soon as it draws, which it never does here. So with a menu in the session
// each page is attached once as it appears; Boss Rematch otherwise waits 3 minutes for that and then opens its own window.
static int AttachPage(void* v) {
    auto& p = *(const N3PageProvider**)v;
    uint64_t ses = 0;
    const int r = p->attach(0x4D4F444D41545258ull, &ses);
    if (r == N3PG_OK) p->detach(ses);
    return r;
}
static void AttachLikeTheMenu(const std::vector<std::string>& names) {
    static std::set<std::string> done;
    uint32_t sz;
    if (std::find(names.begin(), names.end(), "menustate") == names.end()) return;
    for (auto& n : names) {
        if (n.compare(0, 5, "page.") || done.count(n)) continue;
        auto* p = (const N3PageProvider*)g_svcGet(n.c_str(), 1, &sz);
        if (p && Guarded(AttachPage, &p) == N3PG_OK) done.insert(n);
    }
}

// ---- where the game thread is, when it stopped making frames
static int StackOf(HANDLE t, void** pc, int max) {
    static CONTEXT c;
    int n = 0;
    if (SuspendThread(t) == (DWORD)-1) return 0;
    c.ContextFlags = CONTEXT_FULL;
    if (GetThreadContext(t, &c)) {
        __try {
            while (n < max && c.Rip) {
                pc[n++] = (void*)c.Rip;
                DWORD64 base;
                void* hd;
                DWORD64 est;
                if (auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &hd, &est, nullptr);
                else { c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    ResumeThread(t);
    return n;
}
static std::string Named(void** pc, int n) {
    std::string s;
    for (int i = 0; i < n; ++i) {
        uintptr_t rva;
        const std::string m = ModuleOf(pc[i], &rva);
        char b[32];
        sprintf_s(b, "+%llX ", (unsigned long long)rva);
        s += m + b;
    }
    return s;
}
static void ReportStuck(HANDLE t, const char* what) {
    void* pc[64];
    const int n = StackOf(t, pc, 64);
    Rep("hang\t%s\t%s", what, Named(pc, n).c_str());
}
// where every thread that runs one of our DLLs is waiting
static void ReportModThreads() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 e = {sizeof e};
    for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME | THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID);
        if (!t) continue;
        void* pc[64];
        const std::string s = Named(pc, StackOf(t, pc, 64));
        if (!s.empty()) Rep("thread\t%lu\t%s", e.th32ThreadID, s.c_str());
        CloseHandle(t);
    }
    CloseHandle(snap);
}

struct Shared { HANDLE game; volatile LONG quit; };
static Shared g_sh;
static bool FramesMove(const char* what) {
    const LONG64 a = g_frames;
    for (int i = 0; i < 500; ++i) { if (g_frames >= a + 2) return true; Sleep(10); }
    ReportStuck(g_sh.game, what);
    return false;
}

static int Watch() {
    DWORD deadline = 12000;
    std::vector<std::string> expect, live;
    std::map<std::string, std::vector<std::string>> mile;
    for (auto& l : Lines(g_root + L"mm_case.txt")) {
        if (!l.compare(0, 9, "deadline ")) deadline = strtoul(l.c_str() + 9, nullptr, 10);
        if (!l.compare(0, 7, "expect ")) expect.push_back(l.substr(7));
        if (!l.compare(0, 5, "live ")) live.push_back(l.substr(5));
        const size_t tab = l.find('\t');
        if (!l.compare(0, 5, "mile ") && tab != std::string::npos) mile[l.substr(5, tab - 5)].push_back(l.substr(tab + 1));
    }
    HMODULE core = LoadLibraryW((g_root + L"Common\\Core.dll").c_str());  // the loader then gets this same module
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    auto* api = get ? const_cast<Nioh3CoreApi*>(get(4)) : nullptr;
    if (!api) { Rep("fatal\tCore did not load or has no v4 table"); return 1; }
    DWORD old;
    g_svcGet = api->svc_get;
    if (!VirtualProtect(api, sizeof *api, PAGE_READWRITE, &old)) { Rep("fatal\tcannot watch svc_get"); return 1; }
    InterlockedExchangePointer((void* volatile*)&api->svc_get, (void*)&SvcGetWatched);
    VirtualProtect(api, sizeof *api, old, &old);

    if (!LoadLibraryW((g_root + L"Nioh3Engine.asi").c_str())) { Rep("fatal\tNioh3Engine.asi did not load (%lu)", GetLastError()); return 1; }
    const std::wstring logp = g_root + L"Nioh3Engine.log";
    const ULONGLONG t0 = GetTickCount64();
    bool done = false;
    while (!done && GetTickCount64() - t0 < 30000) {
        for (auto& l : Lines(logp)) done = done || l.find("Loader: done: ") != std::string::npos;
        if (!done) Sleep(20);
    }
    const ULONGLONG took = GetTickCount64() - t0;
    if (!done) {  // where its threads are now, then whether it was only slow: both fail the case, under different names
        ReportModThreads();
        while (!done && GetTickCount64() - t0 < 60000) {
            for (auto& l : Lines(logp)) done = done || l.find("Loader: done: ") != std::string::npos;
            if (!done) Sleep(100);
        }
        Rep("loader\t%s\t%llu", done ? "DONE LATE, after the 30 s limit" : "NOT DONE in 30 s, nor in 60 s", GetTickCount64() - t0);
        return 1;
    }
    Rep("loader\tdone\t%llu", took);
    g_fast = 1;
    HANDLE clock = CreateThread(nullptr, 0, ClockThread, nullptr, 0, nullptr);
    if (!clock) return 1;
    // until everything expected is in Core's log, every mod's own log holds nine tenths of what it says with everything present and no
    // log says anything new for a moment. A mod may have less to say when another one is away, so 6 s (over 6 minutes on the
    // fast clock) without news end the wait too
    const ULONGLONG t1 = RealTicks();
    ULONGLONG quiet = t1;
    size_t seen = 0;
    std::set<std::string> late, stopped;
    while (RealTicks() - t1 < deadline) {
        SleepEx(200, FALSE);
        const auto log = Lines(logp);
        const auto logs = Logs();
        AttachLikeTheMenu(Published(log));
        size_t n = 0;
        for (auto& f : logs) n += f.second.size();
        if (n != seen) { seen = n; quiet = RealTicks(); }
        late.clear();
        stopped.clear();
        bool all = !expect.empty();
        for (auto& x : expect)
            if (!std::any_of(log.begin(), log.end(), [&](const std::string& l) { return l.find(x) != std::string::npos; })) late.insert(x);
        for (auto& m : mile) {
            const auto f = logs.find(m.first);
            size_t have = 0;
            if (f != logs.end()) for (auto& k : m.second) have += f->second.count(k);
            if (have * 10 < m.second.size() * 9) all = false;
            if (have * 2 < m.second.size()) stopped.insert(m.first);
        }
        if (g_ahead >= 125000 && late.empty() && stopped.empty() && RealTicks() - quiet > (all ? 600u : 6000u)) break;
    }
    InterlockedExchange(&g_fast, 0);
    WaitForSingleObject(clock, INFINITE);
    CloseHandle(clock);
    for (auto& x : late) Rep("late\t%s", x.c_str());
    for (auto& x : stopped) Rep("stopped\t%s", x.c_str());
    if (!stopped.empty()) ReportModThreads();
    const auto logged = Lines(logp);
    const auto names = Published(logged);
    Rep("started\t%zu\t%llu", logged.size(), RealTicks() - t1);  // what comes after this many lines was caused by the checks below
    for (auto& f : Logs()) Rep("log\t%s\t%zu", f.first.c_str(), Lines(g_root + std::filesystem::path(f.first).wstring()).size());
    if (!FramesMove("after start")) return 1;
    Probe(names, "");
    const std::wstring ini = g_root + L"Nioh3Engine.ini";
    for (auto& m : live) {
        const std::wstring wm(m.begin(), m.end());
        for (int on = 0; on < 2; ++on) {
            const std::string ph = (on ? "on:" : "off:") + m;
            WritePrivateProfileStringW(L"Mods", wm.c_str(), on ? L"1" : L"0", ini.c_str());
            WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());
            volatile long* flag = api->mod_flag(m.c_str());
            api->mods_changed();  // what the in-game Mods page calls
            for (int i = 0; i < 300 && *flag != on; ++i) Sleep(10);
            Sleep(250);  // Nioh3Mod_SetEnabled and a few frames
            Rep("live\t%s\t%s\t%ld", m.c_str(), on ? "on" : "off", *flag);
            if (!FramesMove(ph.c_str())) return 1;
            Probe(names, ph.c_str());
        }
    }
    const bool moving = FramesMove("at the end");
    Rep("tick\t%d\t%lld\t%lld", api->tick_state(), g_frames, g_pumped);
    HMODULE mods[1024];
    DWORD need = 0;
    if (K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need))
        for (DWORD i = 0; i < need / sizeof(HMODULE) && i < 1024; ++i) {
            const std::string n = ModuleOf(mods[i]);
            if (!_strnicmp(n.c_str(), "Nioh3", 5) && _stricmp(n.c_str(), "Nioh3.exe") != 0) Rep("module\t%s", n.c_str());
        }
    {
        std::lock_guard<std::mutex> g(g_askm);
        for (auto& a : g_asked) Rep("asked\t%s\t%s\t%ld\t%ld", a.first.first.c_str(), a.first.second.c_str(), a.second.first, a.second.second);
    }
    const LONG fn = g_faultN < 256 ? g_faultN : 256;
    for (LONG i = 0; i < fn; ++i) {
        uintptr_t rva;
        const std::string m = ModuleOf(g_faults[i].at, &rva);
        Rep("fault\t%s\t%llX\t%08lX\t%ld", m.c_str(), (unsigned long long)rva, g_faults[i].code, g_faults[i].n);
    }
    Rep("net\t%ld", g_net);
    return moving ? 0 : 1;
}
static DWORD WINAPI WatchThread(void*) {
    const int r = Watch();
    Rep("end\t%d", r);
    if (r) TerminateProcess(GetCurrentProcess(), 9);  // already reported
    InterlockedExchange(&g_sh.quit, 1);
    return 0;
}

int main() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    g_root.assign(p, wcsrchr(p, L'\\') + 1 - p);
    g_rep = CreateFileW((g_root + L"mm_report.txt").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (g_rep == INVALID_HANDLE_VALUE) return 3;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    if (!CutNetwork()) { Rep("fatal\tcould not cut the network"); return 3; }
    if (!OwnClock()) { Rep("fatal\tclock"); return 3; }
    if (!PreparePump()) { Rep("fatal\tpump"); return 3; }
    AddVectoredExceptionHandler(1, OnFault);
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_sh.game, 0, FALSE, DUPLICATE_SAME_ACCESS);
    HANDLE w = CreateThread(nullptr, 0, WatchThread, nullptr, 0, nullptr);
    if (!w) return 3;
    auto frame = (void (*)())(void*)g_site;
    while (!g_sh.quit) {  // the game thread
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        frame();
        InterlockedIncrement64(&g_frames);
        Sleep(8);
    }
    Rep("exiting");  // then a normal process exit, as the game does: every DLL gets its detach call. Not "return": that would
    ExitProcess(0);             // destroy this program's own globals (g_asked) while the mods' threads still run and ask for services
}
