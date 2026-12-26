// Nioh3FpsShaders.dll - Shader Optimizer. A mod of its own: no other mod starts it, binds it or hands it settings.
//   ShaderFiles (shaderfile.cpp, [Shaders] FileSwap = 1): same-picture rewrites of whole game shader files, put in place here in Init,
//   before the engine opens shader_dx12.
//   ShaderSwap / ShaderHot (fs_swap.cpp, fs_hot.cpp, off by default): PSO bytecode replacement and the live shader A/B, on the Pso
//   tool ("pso" service, Mods\Tools\Pso) - this DLL hooks nothing itself.
// Settings: its own Nioh3FpsShaders.ini. Its rows are a page section the mod menu shows in the place they always had.
// It patches and reads no game code (shader files, D3D12 PSO descs and the exe's image range only), so there is no code pattern to
// find and no decrypt wait: it works the same on every game version.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../shared/loader_ctx.h"
#include "../common/logprev.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/sections_abi.h"
#include "../common/catsec.h"
#include "fs_catalog_gen.h"  // its rows (mod/settings/catalog.json "owner": "FpsShaders"; generate_catalog.py)
#include "fs_swap.h"
#include "shaderfile.h"
#include "../shared/n3abort.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;  // Core [Mods] FpsShaders, live (null = no v3 Core: on)
wchar_t g_ini[MAX_PATH] = L"";
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
catsec::Section g_rows;
N3CATSEC_PROVIDER(FsRows, g_rows, "FpsShaders", "EngineFix.Gpu")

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

DWORD WINAPI StatsThread(void*) {  // a line a minute while ShaderSwap / ShaderHot runs
    char last[700] = "", now[700];
    for (;;) {
        Sleep(60000);
        fsswap::StatusLine(now, sizeof now);
        if (!strcmp(now, last)) continue;
        strcpy_s(last, now);
        Log("stats: %s", now);
    }
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    wchar_t dir[MAX_PATH] = L"", logPath[MAX_PATH];
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(dir, L'\\')) s[1] = 0;
    _snwprintf_s(g_ini, MAX_PATH, _TRUNCATE, L"%sNioh3FpsShaders.ini", dir);
    _snwprintf_s(logPath, MAX_PATH, _TRUNCATE, L"%sNioh3FpsShaders.log", dir);
    g_logFile = logprev::Open(logPath);  // the previous session stays as -prev
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "FpsShaders", Log);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("FpsShaders");
    const bool on = !g_flag || *g_flag != 0;
    Log("Nioh3FpsShaders.dll started (Core v%u, %s), settings %ls", api ? api->version : 0u, on ? "on" : "off in [Mods]", g_ini);

    // first: every millisecond counts before the engine opens its shader files. Off = the game's own files go back.
    for (const auto& r : shaderfile::Run(on && GetPrivateProfileIntW(L"Shaders", L"FileSwap", 1, g_ini) != 0)) Log("%s", r.line.c_str());

    fsswap::StartInfo si;
    si.core = api;
    si.flag = g_flag;
    si.log = &Log;
    si.ini = g_ini;
    const auto ready = [&] { if (NIOH3_CORE_HAS_V4(api) && api->ctx_set) api->ctx_set(N3CTX_LOADER_READY "FpsShaders", 1); };
    if (!on) return ready(), 7;  // loaded only to put the files back (LoadWhenOff=1): nothing starts, no settings rows
    fsswap::Start(si);
    ready();  // the files are in place, the Pso tool has the swaps
    char st[700];
    fsswap::StatusLine(st, sizeof st);
    if (st[0])
        if (HANDLE h = CreateThread(nullptr, 0, StatsThread, nullptr, 0, nullptr)) CloseHandle(h);

    g_rows.Init(ownercat::kRows, ownercat::kRowN, g_ini);
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish &&
        !api->svc_publish("section.EngineFix.Gpu.FpsShaders", N3_SECTIONS_VERSION, &FsRows_section, (uint32_t)sizeof FsRows_section, "FpsShaders"))
        Log("could not publish its settings rows (section.EngineFix.Gpu.FpsShaders)");
    return 7;
}

extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s (shader files on disk follow at the next launch)", on ? "on" : "off");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
