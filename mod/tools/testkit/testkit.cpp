// Nioh3TestKit.dll - developer tool, never shipped (ship.ini Ship=0; Mods\\Tools\\TestKit). The automatic tour (tour.h), the
// virtual pad and the pad recorder (vpad.h). All off by default: then this DLL starts no thread, hooks nothing and only says so in its log.
// It names no mod. What it needs comes through services (tk_services.h): GameState (menu / pause / loading), menustate (mod menu items
// and scripted keys), Probe (profiler windows, a copy of its log lines). Without one, only what needs it is off, and the log says so.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "tk_services.h"
#include "tour.h"
#include "vpad.h"
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/gamerva.h"
#include "../../shared/known_build.h"
#include "../../shared/start_line.h"
#include "../../common/logprev.h"

namespace {

constexpr char kVersion[] = "1.0";
constexpr int kTickOrder = 500;  // after GameState's sample (-200)
wchar_t g_ini[MAX_PATH] = L"", g_logPath[MAX_PATH] = L"";
volatile long g_gate = 0;  // 1 = the tour runs
vpad::StartInfo g_pad;

// ---- log: Nioh3TestKit.log beside the DLL, and a copy into the Probe feed's log once somebody feeds (harness scripts and reports
// read that one) ----
SRWLOCK g_logLock = SRWLOCK_INIT;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
std::vector<std::string> g_early;  // lines from before the feed was there
constexpr size_t kMaxEarly = 200;

void Log(const char* fmt, ...) {
    char msg[1024], line[1100];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile == INVALID_HANDLE_VALUE)
        g_logFile = logprev::Open(g_logPath);  // the previous session stays as -prev
    DWORD w = 0;
    if (g_logFile != INVALID_HANDLE_VALUE && n > 0) WriteFile(g_logFile, line, (DWORD)n, &w, nullptr);
    if (g_early.empty() ? !tk::FeedLog(msg) : !tk::FeedLog(g_early[0].c_str())) {
        if (g_early.size() < kMaxEarly) g_early.push_back(msg);
    } else if (!g_early.empty()) {
        for (size_t i = 1; i < g_early.size(); ++i) tk::FeedLog(g_early[i].c_str());
        g_early.clear();
        tk::FeedLog(msg);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

// ---- the virtual pad's view of the mod menu ----
int PadMenu(const char* key, int set, int value, char* reply, size_t n, unsigned ms) { return tk::MenuRemote(key, set, value, nullptr, reply, n, ms); }
int PadHudIds(const char* ids, char* reply, size_t n, unsigned ms) { return tk::MenuRemote("HideHudIds", ids != nullptr, 0, ids, reply, n, ms); }
int PadKeys(uint8_t* keys, int readOk) { return vpad::KeyFilter(keys, readOk != 0) ? 1 : 0; }
int PadIsVirtual(int dev, uint32_t idx) { return vpad::InputVirtual(dev, idx) ? 1 : 0; }

void ConnectMenu() {  // the menu starts after the tools
    for (int i = 0; i < 1200; ++i, Sleep(100)) {
        const N3MenuStateApi* m = tk::Menu();
        if (!m || !N3SvcGet(tk::g_core, N3_MENUSTATE_WRITE, 1)) continue;
        tk::g_core->svc_acquire(N3_MENUSTATE_WRITE, "TestKit");
        const int rc = m->virtual_input(&PadKeys, &PadIsVirtual);
        Log(rc == 1 ? "VPad: mod menu connected - 'menu' and 'key' commands work" : "VPad: the mod menu refused the virtual keyboard (%d)", rc);
        return;
    }
    Log("VPad: no mod menu (service \"menustate\" v4) after 2 minutes - 'menu' and 'key' commands do not work, the pad does");
}

// 1 = Core ticks (the game code is readable), else it does not tick on this game version or nobody can tell
int WaitForGame(int tick) {
    for (DWORD waited = 0; tk::g_core->tick_state() == 0; waited += 50, Sleep(50))
        if (!tick && waited > 60000) return 0;
    return tk::g_core->tick_state();
}

// [General] ControllerFeatures = 0: no mod code touches the controller. Published while the mods load, right after the tools.
bool PadAllowed() {
    int64_t v = N3CTX_EF_NONE;
    for (int i = 0; i < 100 && (v = tk::g_core->ctx_get(N3CTX_EF_CTLFEAT, N3CTX_EF_NONE)) == N3CTX_EF_NONE; ++i) Sleep(50);
    return v != 0;  // nobody publishes it: allowed
}

void StartPad(bool known) {
    int hook = vpad::Hook(g_pad);
    for (int i = 0; hook == -1 && i < 50; ++i, Sleep(100)) hook = vpad::Hook(g_pad);
    if (hook == -1) Log("VPad: no XInputGetState import to hook in this game exe - VirtualPad / InputRecord off");
    if (hook != 1) return;
    if (!PadAllowed()) {
        Log("VPad: off - [General] ControllerFeatures = 0 (no mod code may touch the controller)");
        return;
    }
    g_pad.knownBuild = known;
    vpad::Arm(g_pad);
    if (vpad::KeysWanted()) ConnectMenu();
}

DWORD WINAPI Worker(void*) {
    const Nioh3CoreApi* c = tk::g_core;
    const uintptr_t base = c->game_base();
    const bool tourOn = tour::Mode(g_ini) != 0, padOn = vpad::Wanted(g_pad);
    const int tick = c->tick_add(kTickOrder, &tour::Tick, nullptr, &g_gate, "TestKit");  // gate shut: also Core's sign that the code is readable
    if (!tick) Log("TestKit: Core refused the per-frame tick");
    WaitForGame(tick);
    const bool known = n3kb_classify(base) != N3KB_UNKNOWN;
    gamerva::Init(base, known, &Log);
    if (!tourOn) gamerva::QuietFile("tour.cpp");
    if (!padOn) gamerva::QuietFile("vpad.cpp");
    gamerva::Verify();
    tk::UseGameState();
    if (tourOn) {  // first: it blocks the game's saves before the player can reach a save point
        tour::StartInfo ti;
        ti.log = &Log;
        ti.iniPath = g_ini;
        ti.base = base;
        ti.knownBuild = known;
        ti.core = c;
        if (!tick) Log("Tour: not installed (no per-frame tick) - saves are NOT blocked, the tour does not run");
        else if (tour::Start(ti)) InterlockedExchange(&g_gate, 1);
    }
    if (padOn) StartPad(known);
    return 0;
}

bool Beside(HINSTANCE dll, const wchar_t* ext, wchar_t (&out)[MAX_PATH]) {
    const DWORD n = GetModuleFileNameW(dll, out, MAX_PATH);
    wchar_t* dot = n && n < MAX_PATH ? wcsrchr(out, L'.') : nullptr;
    if (!dot || (size_t)(dot - out) + wcslen(ext) >= MAX_PATH) return false;
    wcscpy_s(dot, MAX_PATH - (dot - out), ext);
    return true;
}
HINSTANCE g_dll = nullptr;

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!Beside(g_dll, L".ini", g_ini) || !Beside(g_dll, L".log", g_logPath)) return N3_CANNOT_WORK(api, "its own folder cannot be read");
    N3_START_LOG(Log, api);
    g_pad.log = &Log;
    g_pad.iniPath = g_ini;
    g_pad.version = kVersion;
    g_pad.menuRemote = &PadMenu;
    g_pad.hudIdsRemote = &PadHudIds;
    g_pad.pauseReason = &tk::PauseReason;
    g_pad.menuRepeatGate = &tk::MenuRepeatGate;
    if (!tour::Mode(g_ini) && !vpad::Wanted(g_pad)) {  // nothing asked for
        vpad::Hook(g_pad);                             // hooks nothing; logs a key whose value is not allowed
        Log("TestKit: nothing is switched on in Nioh3TestKit.ini - everything off");
        return 0;
    }
    if (!NIOH3_CORE_HAS_V4(api) || !api->game_base()) {
        Log("TestKit: needs a Core with version 4 of its table - everything off");
        return 0;
    }
    tk::g_core = api;
    g_pad.base = reinterpret_cast<uint8_t*>(api->game_base());
    // Before any mod can hook the pad, so the virtual pad sits innermost. It only passes calls on until StartPad.
    vpad::Hook(g_pad);
    HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!t) return N3_CANNOT_WORK(api, "Windows gave it no thread");
    CloseHandle(t);
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_dll = h;
        DisableThreadLibraryCalls(h);
    }
    return TRUE;
}
