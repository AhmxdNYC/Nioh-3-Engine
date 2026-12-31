// Nioh3Outfits.dll - Outfits: wear an outfit mod Mod Forge has turned on, live, from the mod menu, and hide / show body parts under it
// (tabs Outfits and Outfits > Body). A mod of its own since 2.0.28 (both tabs were part of Engine Fix's menu before).
//
//   outfits.h / outfits_core.h             the list, the pick, the paced change on the game thread
//   outfitbody.h / outfitbody_*calc.h      body regions per outfit
//   outfits_page.h / outfits_help.h        rows, actions, texts; of_pages.h puts them on the pages service
//   of_run.h / of_gate_calc.h / of_game.h  worker, game-thread tick, safety signals
//
//   outfitany.h / outfitany_calc.h         "Show on any armor"
//
// One setting, AnyArmor in Nioh3Outfits.ini beside this DLL (show on any armor, off): which outfits are on is Mod Forge's (shrine-outfits.tsv, shrine-outfit-body.tsv, shrine-skins\), what you wear
// is in <engine folder>\Nioh3Outfits.state and in the game's own save. Log: Nioh3Outfits.log beside this DLL.
// One change to the game's code, made when that setting is first on (outfitany.h, the call that dresses the player). Every address is found by byte pattern; what is not found leaves the game as it is.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _CRT_SECURE_NO_WARNINGS  // sscanf on our own text file
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cwchar>

#include "of_run.h"
#include "../shared/start_line.h"
#include "../common/logprev.h"
#include "../shared/n3abort.h"

namespace {

HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;

void Log(const char* fmt, ...) {
    char msg[1024], line[1100];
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

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    wchar_t dir[MAX_PATH] = L"", path[MAX_PATH];
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(dir, L'\\')) s[1] = 0;
    _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%sNioh3Outfits.log", dir);
    g_logFile = logprev::Open(path);  // the previous session stays as -prev
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Outfits", Log);
    const int pages = ofrun::Start(api, &Log);
    Log("Nioh3Outfits.dll started (Core v%u, %s), %d of 2 pages published", api ? api->version : 0u, ofrun::On() ? "on" : "off in [Mods]", pages);
    if (!ofrun::g_event) {
        Log("no Core v4: no tabs this session, nothing is changed");
        return 7;
    }
    if (HANDLE h = CreateThread(nullptr, 0, ofrun::Worker, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}

// Core's watcher thread after [Mods] Outfits flipped. The worker drops what waits and closes the tick (off) or reads the files (on).
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("[Mods] Outfits -> %d", on);
    ofrun::Wake();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
