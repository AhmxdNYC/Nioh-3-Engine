// Nioh3SkipLoadPrompt.dll - less waiting at the game's screens, a mod of its own with three switches ([General] of its ini, all off):
//   AutoContinueLoad  the "press a button to continue" page after a load. No game code of ours: the page's hook is the Trips tool's
//                     (tools/trips/trips_tip.h), which has it for its own loading covers, and this mod asks for it through the "trips"
//                     service (tip_skip). Off, removed, or no Trips tool: the prompt shows as in the plain game, and the covers of a trip
//                     or Fight now still answer it by themselves. A press applies at once; an edit of the ini by another program (Mod
//                     Forge) within half a second.
//   SkipStartLogos    the logos at the game's start (startskip.cpp). Read at the start of the game.
//   ShortDeath        the wait of the defeat screen (shortdeath.cpp). Read at the start of the game.
// Their rows are a page section the mod menu shows on its QoL page.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/sections_abi.h"
#include "../shared/abi/trips_abi.h"
#include "../shared/code_ready.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "../shared/n3abort.h"
#include "../shared/start_line.h"
#include "../common/catsec.h"
#include "../common/logprev.h"
#include "shortdeath.h"
#include "slp_catalog_gen.h"  // its rows (mod/settings/catalog.json "owner": "SkipLoadPrompt"; generate_catalog.py)
#include "slp_row_calc.h"
#include "startskip.h"

namespace {

constexpr char kSec[] = "General", kKey[] = "AutoContinueLoad";
constexpr uint32_t kAutoRow = 0, kAutoKey = kAutoRow + 1;  // its place in ownercat::kRows; the two others are plain catalog rows
const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;  // Core [Mods] SkipLoadPrompt, live (null = no v3 Core: on)
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
catsec::Section g_rows;
SRWLOCK g_applyLock = SRWLOCK_INIT;
int g_asked = -1;                       // what the tool was last asked (0 / 1), -1 = nothing yet
volatile long g_countAtOn = 0;          // the tool's answered prompts when the switch went on
volatile long g_used = 0;

void Log(const char* fmt, ...) {
    char msg[600], line[700];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    AcquireSRWLockExclusive(&g_logLock);
    DWORD w = 0;
    if (g_logFile != INVALID_HANDLE_VALUE) WriteFile(g_logFile, line, (DWORD)strlen(line), &w, nullptr);
    ReleaseSRWLockExclusive(&g_logLock);
}

// The Trips tool's table once it is there (it stays for the process), or null: missing, or older than version 10.
const N3TripsApi* Trips() {
    static const N3TripsApi* volatile found;
    if (const N3TripsApi* t = found) return t;
    if (!NIOH3_CORE_HAS_V4(g_core)) return nullptr;
    const auto* t = static_cast<const N3TripsApi*>(N3SvcGet(g_core, N3_TRIPS_SVC, 10));
    if (!N3_SVC_HAS(t, N3TripsApi, tip_count) || !t->tip_state || !t->tip_skip || !t->tip_count) return nullptr;
    found = t;
    return t;
}
bool ModOn() { return !g_flag || *g_flag != 0; }
bool Saved() { return slprow::On(g_rows.Value(kSec, kKey).c_str()); }

// Tells the tool what the player wants now. Any thread; only a change is sent.
void Apply() {
    const N3TripsApi* t = Trips();
    if (!t) return;
    AcquireSRWLockExclusive(&g_applyLock);
    const int want = ModOn() && Saved();
    if (want != g_asked) {
        if (want) {
            g_countAtOn = t->tip_count();
            g_used = 0;
        }
        t->tip_skip(want);
        Log("skip the prompt after a load: %s", want ? "ON" : "OFF (the game waits for a button press)");
        g_asked = want;
    }
    ReleaseSRWLockExclusive(&g_applyLock);
}

slprow::State RowState() {
    slprow::State s;
    s.on = Saved();
    if (const N3TripsApi* t = Trips()) {
        s.hook = t->tip_state() == N3TRIPS_TIP_NONE ? slprow::Hook::NotOnThisGame : slprow::Hook::Usable;
        if (s.on && g_asked == 1 && t->tip_count() != g_countAtOn) g_used = 1;
        s.used = g_used != 0;
    }
    return s;
}

// ---- the rows: Section keeps the values and the ini; slp_row_calc.h has the texts of the load prompt's
int SecCount(uint32_t* n) { return g_rows.Count(n); }
int SecRow(uint32_t i, N3SectionRow* o, uint32_t b) {
    const int rc = g_rows.Row(i, o, b);
    if (rc == N3SEC_OK && i == kAutoRow) slprow::Fill(RowState(), o, b);
    return rc;
}
int SecSet(uint32_t key, const char* raw, char* note, uint32_t cap) {
    if (key != kAutoKey) return g_rows.SetRaw(key, raw, note, cap);
    if (RowState().hook != slprow::Hook::Usable) return N3SEC_UNAVAILABLE;
    const int rc = g_rows.SetRaw(key, raw, note, cap);
    if (rc == N3SEC_OK) Apply();
    return rc;
}
int SecChange(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    if (key != kAutoKey) return g_rows.Change(key, dir, note, cap);
    if (dir != N3SEC_DIR_RESET) return SecSet(key, Saved() ? "0" : "1", note, cap);
    const int rc = g_rows.Change(key, dir, note, cap);
    if (rc == N3SEC_OK) Apply();
    return rc;
}
int SecReset(char* note, uint32_t cap) {
    const int rc = g_rows.Reset(note, cap);
    Apply();
    return rc;
}
int SecHelp(uint32_t key, N3SectionHelp* o, uint32_t b) {
    const int rc = g_rows.Help(key, o, b);
    if (rc != N3SEC_OK || key != kAutoKey) return rc;
    snprintf(o->what, sizeof o->what, "%s", slprow::What(RowState()));
    snprintf(o->effect, sizeof o->effect, "%s", slprow::Effect());
    return rc;
}
// no revision(): the value also shows whether a prompt was skipped, which the tool counts
const N3SectionProvider kPage = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "SkipLoadPrompt", "EngineFix.Game", 0, 0,
                                 SecCount, SecRow, SecChange, SecReset, nullptr, SecHelp, nullptr, SecSet, nullptr, nullptr, "Less Waiting"};

// ---- the two switches that change the game's code
bool StartValue(const char* key) { return g_rows.Value(kSec, key) == "1"; }

// SteamStub decrypts .text after the mods load: wait until all of it is there (shared/code_ready.h)
codeready::Result WaitDecrypted() {
    codeready::Result r{0};
    if (g_core && g_core->sig_scan)
        r = codeready::Wait([](const char* s) { return g_core->sig_scan(s) != 0; }, [] { return (uint32_t)GetTickCount(); },
                            [](uint32_t ms) { Sleep(ms); });
    gamerva::g_missWhy = r.Why();
    return r;
}

// Its own thread: the first logo comes about 9 s after the start, so it waits for nothing but the game's code. No other mod changes these places.
DWORD WINAPI CodeWorker(void* p) {
    const bool logos = ((uintptr_t)p & 1) != 0, death = ((uintptr_t)p & 2) != 0;
    const uintptr_t base = (uintptr_t)GetModuleHandleW(nullptr);
    const slpgame::Game game{&Log, base, n3kb_classify(base) != N3KB_UNKNOWN};
    gamerva::Init(base, game.known, &Log);
    const codeready::Result code = WaitDecrypted();
    if (!code.All()) Log("%d of %d check spots of the game's code found: %s - each part checks its own places", code.found, codeready::kSpotN, code.Why());
    if (!logos) gamerva::QuietFile("startskip.cpp");  // off: a missing address is no report line
    if (!death) gamerva::QuietFile("shortdeath.cpp");
    gamerva::Verify();
    if (logos) startskip::Start(game);
    if (death) shortdeath::Start(game);
    return 0;
}

DWORD WINAPI Worker(void*) {
    bool had = Trips() != nullptr, told = false;
    for (;;) {
        Sleep(500);
        g_rows.Poll();
        shortdeath::Tick();
        const N3TripsApi* t = Trips();
        if (t && !had) Log("the Trips tool is there now");
        had = t != nullptr;
        if (t && !told && t->tip_state() != N3TRIPS_TIP_PENDING) {
            told = true;
            Log("Trips tool: the tip page %s", t->tip_state() == N3TRIPS_TIP_READY ? "is hooked" : "was not found on this game version (Nioh3Trips.log says why): the prompt shows as in the plain game");
        }
        Apply();
    }
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    wchar_t dir[MAX_PATH] = L"", path[MAX_PATH];
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(dir, L'\\')) s[1] = 0;
    _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%sNioh3SkipLoadPrompt.log", dir);
    g_logFile = logprev::Open(path);
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "SkipLoadPrompt", Log);
    _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%sNioh3SkipLoadPrompt.ini", dir);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("SkipLoadPrompt");
    g_rows.Init(ownercat::kRows, ownercat::kRowN, path);
    const bool logos = StartValue("SkipStartLogos"), death = StartValue("ShortDeath");
    Log("Nioh3SkipLoadPrompt.dll started (Core v%u, %s), [General] AutoContinueLoad = %d, SkipStartLogos = %d, ShortDeath = %d", api ? api->version : 0u, ModOn() ? "on" : "off in [Mods]", Saved() ? 1 : 0,
        logos ? 1 : 0, death ? 1 : 0);
    if (!Trips()) Log("the Trips tool (Mods\\Tools\\Trips) is missing or older than this mod: the prompt after a load shows as in the plain game");
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish) {
        const bool row = api->svc_publish("section.EngineFix.Game.SkipLoadPrompt", N3_SECTIONS_VERSION, &kPage, (uint32_t)sizeof kPage, "SkipLoadPrompt") != 0;
        Log(row ? "its settings rows are there for the mod menu (section.EngineFix.Game.SkipLoadPrompt)" : "could not publish its settings rows (section.EngineFix.Game.SkipLoadPrompt)");
    }
    Apply();
    if (logos || death) {
        if (!ModOn())
            Log("SkipStartLogos and ShortDeath count from the next start of the game with this mod on");
        else if (HANDLE h = CreateThread(nullptr, 0, CodeWorker, (void*)(uintptr_t)((logos ? 1 : 0) | (death ? 2 : 0)), 0, nullptr))
            CloseHandle(h);
    }
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}

// The Mods page's switch, live. Core has set the flag before this call.
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s", on ? "on" : "off");
    shortdeath::Live(on != 0);
    Apply();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
