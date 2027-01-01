// Nioh3Saves.dll - the Saves mod: named copies of the save data, backups, and switching saves at the title screen. The save code
// (savefiles, savelib, savecrypt, savetree) came over from Engine Fix unchanged; this file starts it: own settings file
// (Nioh3Saves.ini), own log (Nioh3Saves.log), own byte-pattern table (rvas.json -> rvas_gen.h), own page ("page.Saves", savespage.cpp).
// It patches no game code and calls no other mod. From the tools it uses Present (its call on the game's present thread).
// Without it Core's tick runs the title watch. The page itself asks its host to close the menu before the title reloads.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../common/logprev.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/present_abi.h"
#include "../shared/abi/saves_abi.h"
#include "../shared/code_ready.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "poll_source_calc.h"
#include "savefiles.h"
#include "savespage.h"
#include "../shared/n3abort.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;  // Core [Mods] Saves (null = no v3 Core: on)
wchar_t g_ini[MAX_PATH] = L"";    // Nioh3Saves.ini beside this DLL
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
uintptr_t g_base = 0;
volatile LONG g_ready = 0;        // savefiles::Configure has run
pollsrc::Picker g_picker;         // under savespage's lock
int64_t g_pageKey = 0;            // the last N3CTX_SAVES_PAGE value; under savespage's lock

void Log(const char* fmt, ...) {
    char msg[1400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1450];
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile != INVALID_HANDLE_VALUE && n > 0) {
        DWORD w = 0;
        WriteFile(g_logFile, line, (DWORD)n, &w, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

bool On() { return !g_flag || *g_flag != 0; }

void SetPageKey(int64_t v) {  // under savespage's lock
    if (v == g_pageKey || !NIOH3_CORE_HAS_V4(g_core) || !g_core->ctx_set) return;
    g_pageKey = v;
    g_core->ctx_set(N3CTX_SAVES_PAGE, v);
}

// One step of the title watch. Never waits: a busy lock means the page or another thread is using savefiles right now.
void Step(pollsrc::Source src) {
    if (!g_ready || !On() || !savespage::TryLock()) return;
    bool closeMenu = false;
    if (g_picker.Drives(src, GetTickCount64())) {
        savefiles::Poll();
        closeMenu = savefiles::TakeMenuCloseRequest();
        SetPageKey(1);  // the tab is always there; away from the title the page says where to go
        savespage::UpdateNotes();
    }
    savespage::Unlock();
    // the open menu pauses the game, and a paused game does not count down to the title reload
    if (closeMenu) savespage::CloseMenu();
}
int32_t PresentStep(void*, void*, uint32_t*, uint32_t*, const void*, int32_t role) {
    Step(pollsrc::OfPresent(role));
    return 0;  // the call itself is never changed
}
void TickStep(void*) { Step(pollsrc::kTick); }

// SteamStub decrypts .text after we load: wait until all of it is there (shared/code_ready.h). Verify looks every address up once, so
// one that is still packed then is lost for the session.
codeready::Result WaitDecrypted() {
    codeready::Result r{0};
    if (g_core && g_core->sig_scan)
        r = codeready::Wait([](const char* s) { return g_core->sig_scan(s) != 0; }, [] { return (uint32_t)GetTickCount(); },
                            [](uint32_t ms) { Sleep(ms); });
    gamerva::g_missWhy = r.Why();
    return r;
}

DWORD WINAPI Worker(void*) {
    const bool known = n3kb_classify(g_base) != N3KB_UNKNOWN;
    gamerva::Init(g_base, known, &Log);
    const ULONGLONG t0 = GetTickCount64();
    const codeready::Result code = WaitDecrypted();
    if (code.All())
        Log("code is decrypted (%llu ms)", GetTickCount64() - t0);
    else
        Log("code did not reach the expected state within %llu ms (%d of %d check spots found: %s) - save actions stay locked where an address is missing",
            GetTickCount64() - t0, code.found, codeready::kSpotN, code.Why());
    gamerva::Verify();
    savespage::Lock();
    savefiles::Configure(reinterpret_cast<uint8_t*>(g_base), known, g_ini, &Log);
    savespage::Unlock();
    InterlockedExchange(&g_ready, 1);
    return 0;
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    wchar_t dir[MAX_PATH] = L"", logPath[MAX_PATH];
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(dir, L'\\')) s[1] = 0;
    _snwprintf_s(g_ini, MAX_PATH, _TRUNCATE, L"%sNioh3Saves.ini", dir);
    _snwprintf_s(logPath, MAX_PATH, _TRUNCATE, L"%sNioh3Saves.log", dir);
    g_logFile = logprev::Open(logPath);  // the previous session stays as -prev
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Saves", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("Saves");
    Log("Nioh3Saves.dll started (Core v%u)", api ? api->version : 0u);
    savespage::Init(g_flag);
    if (!NIOH3_CORE_HAS_V4(api)) {
        Log("this Core has no services: no page and no title watch this session");
        return 0;
    }
    if (!api->svc_publish("page.Saves", N3PAGES_VERSION, savespage::Provider(), (uint32_t)sizeof(N3PageProvider), "Saves"))
        Log("page.Saves was refused: no Saves page this session");
    const auto* pr = static_cast<const N3PresentApi*>(N3SvcGet(api, N3_PRESENT_SVC, 1));
    const bool filter = pr && pr->filter_add && pr->filter_add(900, &PresentStep, nullptr, nullptr, g_flag, "Saves") != 0;
    const bool tick = api->tick_add(900, &TickStep, nullptr, g_flag, "Saves") != 0;
    Log("title watch: present thread %s, game tick %s", filter ? "yes" : "no (Present tool missing)", tick ? "yes" : "no");
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}

// Core's live on / off. Off: the page and its tab are gone, a running operation is cancelled (nothing is published half-way: the save
// code checks the cancel mark and the title gate before every step, and the title watch stands still from here on).
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s", on ? "on" : "off");
    if (on) return;
    savespage::Lock();
    if (savefiles::Pending()) savefiles::CancelPending();
    SetPageKey(0);
    savespage::Unlock();
    savespage::Off();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
