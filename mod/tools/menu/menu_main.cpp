// Nioh3Menu.dll - the Menu tool: the mod menu, everything mods draw over the game, and what both know about the player's input. It
// publishes "menustate" and "overlay" (shared/abi/); the loader loads tools before mods, so both are there in every mod's Init. It owns
// no other mod's settings: each mod publishes its own rows and saves its own ini, the menu draws them and passes the presses on.
// No switch in the mod list: [Menu] Enabled=0 in Nioh3Menu.ini turns the menu off. It needs nothing but Core; without the Present tool
// nothing is drawn, without GameState it cannot tell when a game menu is open.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../../n3engine/src/core_api.h"
#include "../../common/logprev.h"
#include "../../common/reports_client.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/ef_ctx_keys.h"
#include "../../shared/gamerva.h"
#include "../../shared/known_build.h"
#include "../../shared/loader_ctx.h"
#include "../../shared/n3abort.h"
#include "../../shared/start_line.h"
#include "controller_features_ini.h"
#include "menu_start.h"
#include "titlegate.h"

namespace {

constexpr char kOwner[] = "Menu";
const Nioh3CoreApi* g_core = nullptr;
uint8_t* g_base = nullptr;
char g_version[64] = "";
wchar_t g_ini[MAX_PATH * 2] = L"";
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
    reports::NoteLog(kOwner, line);
    AcquireSRWLockExclusive(&g_logLock);
    DWORD w = 0;
    if (g_logFile != INVALID_HANDLE_VALUE) WriteFile(g_logFile, line, (DWORD)strlen(line), &w, nullptr);
    ReleaseSRWLockExclusive(&g_logLock);
}

template <class F>
bool WaitFor(F ready, DWORD ms) {
    for (const ULONGLONG t0 = GetTickCount64();; Sleep(100)) {
        if (ready()) return true;
        if (GetTickCount64() - t0 >= ms) return false;
    }
}
// SteamStub decrypts .text after this DLL is loaded: wait until code the title screen check reads is there (by pattern, any build).
bool Decrypted() {
    static const char kTopMode[] = "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2 74 1C 4C 8B 42 08 4C 39 02 74 13 49 8B 50 F8 48 85 D2 74 0A 48 8B 01 48 39 42 08 0F 94 C0 C3";
    return g_core->sig_scan(kTopMode) != 0;
}

// Log lines about the title screen's state, for reports. It writes nothing and decides nothing.
DWORD WINAPI TitleWatch(void* known) {
    static const char* const kFiles[] = {"titlegate.h", "titlegate_core.h", nullptr};
    if (!known) {
        uint32_t miss = 0;
        int n = 0;
        if (!gamerva::IsDlc2() || !gamerva::SitesOk(false, kFiles, &miss, &n)) {
            Log("TITLEGATE: off on this game version - %s", gamerva::SitesWhy(false, miss, n));
            return 0;
        }
    }
    for (;; Sleep(100)) titlegate::Tick(reinterpret_cast<uintptr_t>(g_base), &Log);
}

DWORD WINAPI Worker(void*) {
    const bool known = n3kb_classify(reinterpret_cast<uintptr_t>(g_base)) != N3KB_UNKNOWN;
    gamerva::Init(reinterpret_cast<uintptr_t>(g_base), known, &Log);
    if (!WaitFor(Decrypted, 60000)) Log("the title screen's code was not found within 60 s: parts that need game addresses may stay off");
    gamerva::Verify();
    // the other tools' services are there once the loader is done
    if (!WaitFor([] { return g_core->ctx_get(N3CTX_LOADER_DONE, 0) != 0; }, 60000)) Log("the loader was not done within 60 s: starting anyway");
    menustart::StartInfo si;
    si.core = g_core;
    si.owner = kOwner;
    si.version = g_version;
    si.log = &Log;
    si.menuIniPath = g_ini;
    si.base = g_base;
    si.knownBuild = known;
    menustart::Start(si);
    if (HANDLE h = CreateThread(nullptr, 0, TitleWatch, known ? g_base : nullptr, 0, nullptr)) CloseHandle(h);
    return 0;
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish || !api->svc_get || !api->ctx_get || !api->ctx_set || !api->sig_scan)
        return N3_CANNOT_WORK(api, "Core.dll is too old for the menu");
    g_core = api;
    g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    wchar_t dir[MAX_PATH] = L"", path[MAX_PATH + 32];
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(dir, L'\\')) s[1] = 0;
    _snwprintf_s(path, _TRUNCATE, L"%sNioh3Menu.log", dir);
    g_logFile = logprev::Open(path);  // the previous session stays as -prev
    N3_START_LOG(Log, api);
    N3Abort_Install(api, kOwner, Log);
    char name[64];
    n3start_who(name, g_version);
    if (!N3Menu_IniW(g_ini, MAX_PATH * 2)) Log("no path for Nioh3Menu.ini: the menu runs with its default settings and saves nothing");
    // before any mod starts: they read this session's value here (mod/controller_features.h)
    api->ctx_set(N3CTX_EF_CTLFEAT, ControllerFeaturesOn() ? 1 : 0);
    if (!menustart::PublishServices(api)) return N3_CANNOT_WORK(api, "its services were refused: another module has published them");
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    else return N3_CANNOT_WORK(api, "Windows gave it no thread");
    return 1;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    if (reason == DLL_PROCESS_DETACH && g_core) menustart::Detach();
    return TRUE;
}
