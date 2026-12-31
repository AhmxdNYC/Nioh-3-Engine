// Nioh3Audio.dll - Standalone Arch 3.0 Audio & Live Music mod.
// Provides the in-game F10 "Audio & Live Music" tab ("page.Audio"):
//   1. Live Boss Music Jukebox using verified PlayBossBGM / StopBossBGM / RequestBossBattleBgmEndState natives
//      (runs safely on the main game tick via Core's tick_add; plays vanilla or Shadow78-replaced boss BGM live).
//   2. Installed Loose Audio Mods manager (<game>/mods/<Folder>/*.srsa|.srst, synced 1:1 with Mod Forge).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "../common/logprev.h"
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/code_ready.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "../shared/n3abort.h"
#include "../shared/start_line.h"
#include "audio_page.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
uintptr_t g_base = 0;
volatile LONG g_ready = 0;

// Queued actions from F10 UI -> executed safely on main game tick inside SEH
enum : LONG { kCmdNone = 0, kCmdPlay = 1, kCmdStop = 2, kCmdSting = 3 };
volatile LONG g_pendingCmd = kCmdNone;
volatile LONG g_pendingHash = 0;
volatile LONG g_cachedHash = 0;

void Log(const char* fmt, ...) {
    char msg[1400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1450];
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n",
                           st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile != INVALID_HANDLE_VALUE && n > 0) {
        DWORD w = 0;
        WriteFile(g_logFile, line, (DWORD)n, &w, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

bool On() { return !g_flag || *g_flag != 0; }

bool BgmSitesReady() {
    return InterlockedCompareExchange(&g_ready, 0, 0) != 0
        && gamerva::Grva(0x29057EC) != 0
        && gamerva::Grva(0x59FFDC) != 0
        && gamerva::Grva(0x2906098) != 0;
}

uint32_t ReadSoundStateHashSafe() {
    uintptr_t fn = gamerva::Grva(0x5A16F8);
    if (!fn) return 0;
    __try {
        uint64_t S = ((uint64_t (*)(void))fn)();
        if (!S) return 0;
        return *(const uint32_t*)(S + 0xB4);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void ExecPlaySafe(uint32_t h) {
    uintptr_t fn = gamerva::Grva(0x29057EC);
    if (!fn) return;
    __try {
        ((void (*)(uint32_t, uint32_t))fn)(0, h);
        Log("Live BGM: PlayBossBGM(0x%08X)", h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("Live BGM: PlayBossBGM(0x%08X) exception 0x%08lX", h, GetExceptionCode());
    }
}

void ExecStopSafe() {
    uintptr_t fn = gamerva::Grva(0x59FFDC);
    if (!fn) return;
    __try {
        ((void (*)(void))fn)();
        Log("Live BGM: StopBossBGM()");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("Live BGM: StopBossBGM() exception 0x%08lX", GetExceptionCode());
    }
}

void ExecStingSafe() {
    uintptr_t fn = gamerva::Grva(0x2906098);
    if (!fn) return;
    __try {
        ((void (*)(void))fn)();
        Log("Live BGM: RequestBossBattleBgmEndState()");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("Live BGM: RequestBossBattleBgmEndState() exception 0x%08lX", GetExceptionCode());
    }
}

void TickStep(void*) {
    if (!On() || !BgmSitesReady()) return;
    const LONG cmd = InterlockedExchange(&g_pendingCmd, kCmdNone);
    if (cmd == kCmdPlay) {
        ExecPlaySafe((uint32_t)InterlockedCompareExchange(&g_pendingHash, 0, 0));
    } else if (cmd == kCmdStop) {
        ExecStopSafe();
    } else if (cmd == kCmdSting) {
        ExecStingSafe();
    }
    static ULONGLONG lastPoll = 0;
    const ULONGLONG now = GetTickCount64();
    if (cmd != kCmdNone || now - lastPoll >= 350) {
        lastPoll = now;
        InterlockedExchange(&g_cachedHash, (LONG)ReadSoundStateHashSafe());
    }
}

bool QueuePlay(uint32_t h) {
    if (!BgmSitesReady()) return false;
    InterlockedExchange(&g_pendingHash, (LONG)h);
    InterlockedExchange(&g_pendingCmd, kCmdPlay);
    return true;
}

bool QueueStop() {
    if (!BgmSitesReady()) return false;
    InterlockedExchange(&g_pendingCmd, kCmdStop);
    return true;
}

bool QueueSting() {
    if (!BgmSitesReady()) return false;
    InterlockedExchange(&g_pendingCmd, kCmdSting);
    return true;
}

uint32_t CurrentHash() {
    return (uint32_t)InterlockedCompareExchange(&g_cachedHash, 0, 0);
}

std::wstring ResolveGameRoot(const wchar_t* dllDir) {
    // EXE folder is always the game root (<game>/Nioh3.exe), regardless of tidy/classic layout.
    wchar_t exePath[MAX_PATH] = L"";
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
        if (wchar_t* s = wcsrchr(exePath, L'\\')) {
            *s = 0;
            return exePath;
        }
    }
    return dllDir ? std::wstring(dllDir) : std::wstring();
}

codeready::Result WaitDecrypted() {
    codeready::Result r{0};
    if (g_core && g_core->sig_scan) {
        r = codeready::Wait(
            [](const char* s) { return g_core->sig_scan(s) != 0; },
            [] { return (uint32_t)GetTickCount(); },
            [](uint32_t ms) { Sleep(ms); });
    }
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
        Log("code check finished in %llu ms (%d/%d spots: %s)", GetTickCount64() - t0, code.found, codeready::kSpotN, code.Why());
    gamerva::Verify();
    InterlockedExchange(&g_ready, 1);
    Log("BGM sites ready: %s", BgmSitesReady() ? "yes" : "no");
    return 0;
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    wchar_t dir[MAX_PATH] = L"", logPath[MAX_PATH] = L"";
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self)) {
        GetModuleFileNameW(self, dir, MAX_PATH);
    }
    if (wchar_t* s = wcsrchr(dir, L'\\')) s[1] = 0;
    _snwprintf_s(logPath, MAX_PATH, _TRUNCATE, L"%sNioh3Audio.log", dir);
    g_logFile = logprev::Open(logPath);
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Audio", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("Audio");
    Log("Nioh3Audio.dll started (Core v%u)", api ? api->version : 0u);

    audiopage::HostOps ops{&QueuePlay, &QueueStop, &QueueSting, &CurrentHash, &BgmSitesReady};
    audiopage::Init(g_flag, ResolveGameRoot(dir), ops);

    if (!NIOH3_CORE_HAS_V4(api)) {
        Log("this Core has no v4 services: no Audio page this session");
        return 0;
    }
    if (!api->svc_publish("page.Audio", N3PAGES_VERSION, audiopage::Provider(),
                          (uint32_t)sizeof(N3PageProvider), "Audio")) {
        Log("page.Audio publish refused");
    }
    if (api->tick_add) api->tick_add(920, &TickStep, nullptr, g_flag, "Audio");
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}

extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s", on ? "on" : "off");
    if (!on) {
        InterlockedExchange(&g_pendingCmd, kCmdNone);
        audiopage::Off();
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
