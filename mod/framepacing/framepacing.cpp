// Nioh3FramePacing.dll (TASK #196252; 2.0.28 audit crossmod #1/#3: standalone). CPU pacing (timer resolution TR, render-thread
// priority RTP, file-load priority / poll FLP / FPW / PollFix, thread census), frame overlap (FO), the render-node timer, the
// 120 fps AI timers and the present-mode log / VrrPresent. Everything starts from here: own settings file (Nioh3FramePacing.ini,
// moved once out of Nioh3EngineFix.ini), own log (Nioh3FramePacing.log), own byte-pattern table (rvas.json -> rvas_gen.h).
// Shared capabilities come from tools, never from another mod: Ktgl (the token-table wrapper order with the replay profiler)
// and Present (the present filter; EngineFix's overlay is the hook site in 2.0.28). This DLL calls no other mod.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/ktgl_abi.h"
#include "../shared/abi/present_abi.h"
#include "../shared/gamerva.h"
#include "../shared/known_build.h"
#include "../shared/n3modules.h"
#include "../common/own_ini_calc.h"
#include "fp_ini_calc.h"
#include "fp_scan.h"
#include "ktgl_order.h"
#include "frameoverlap.h"
#include "timerres.h"
#include "thrsched.h"
#include "rnt.h"
#include "pmode.h"
#include "pm_probes.h"
#include "aitimer120.h"
#include "fullrate120.h"
#include "groupthink120.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;  // Core [Mods] FramePacing (null = no v3 Core: on)
wchar_t g_dirW[MAX_PATH] = L"";   // this DLL's folder, trailing backslash
wchar_t g_ini[MAX_PATH] = L"";    // Nioh3FramePacing.ini
HANDLE g_logFile = INVALID_HANDLE_VALUE;
SRWLOCK g_logLock = SRWLOCK_INIT;
uintptr_t g_base = 0;
const N3PresentApi* g_present = nullptr;

void Log(const char* fmt, ...) {
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1100];
    const int n = snprintf(line, sizeof line, "[%02u:%02u:%02u.%03u] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msg);
    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile != INVALID_HANDLE_VALUE && n > 0) {
        DWORD w = 0;
        WriteFile(g_logFile, line, (DWORD)(n < (int)sizeof line ? n : (int)sizeof line - 1), &w, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

bool On() { return !g_flag || *g_flag != 0; }
int Ini(const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, g_ini); }

// ---- one-time move out of Nioh3EngineFix.ini (common/own_ini_calc.h rules: the own value wins, never twice) -------------
void Migrate() {
    if (!OwnIniNeedRun(GetPrivateProfileIntW(L"Migrated", L"FromEngineFix", 0, g_ini) != 0)) return;
    wchar_t cand[4][MAX_PATH];
    int n = 0;
    wchar_t loaded[MAX_PATH];
    if (N3ModDirW(L"Nioh3EngineFix", loaded, MAX_PATH)) _snwprintf_s(cand[n++], MAX_PATH, _TRUNCATE, L"%sNioh3EngineFix.ini", loaded);
    _snwprintf_s(cand[n++], MAX_PATH, _TRUNCATE, L"%s..\\EngineFix\\Nioh3EngineFix.ini", g_dirW);  // Performance\FramePacing
    _snwprintf_s(cand[n++], MAX_PATH, _TRUNCATE, L"%s..\\..\\Performance\\EngineFix\\Nioh3EngineFix.ini", g_dirW);
    _snwprintf_s(cand[n++], MAX_PATH, _TRUNCATE, L"%sNioh3EngineFix.ini", g_dirW);  // layout 1: one folder
    const wchar_t* old = nullptr;
    for (int i = 0; i < n && !old; ++i)
        if (GetFileAttributesW(cand[i]) != INVALID_FILE_ATTRIBUTES) old = cand[i];
    int moved = 0, flipped = 0;
    if (old) {
        const fpini::Stamps st{(int)GetPrivateProfileIntW(L"Patches", L"WalkFixDefaultV", 0, old) >= 1,
                               (int)GetPrivateProfileIntW(L"Patches", L"LoadFixDefaultV", 0, old) >= 1,
                               (int)GetPrivateProfileIntW(L"Patches", L"StreamFixDefaultV", 0, old) >= 1};
        for (const fpini::Key& k : fpini::kKeys) {
            wchar_t sec[32], key[48];
            MultiByteToWideChar(CP_ACP, 0, k.section, -1, sec, 32);
            MultiByteToWideChar(CP_ACP, 0, k.key, -1, key, 48);
            wchar_t v[128], nv[8];
            const bool haveOld = GetPrivateProfileStringW(sec, key, L"\x01", v, 128, old) != 1 || v[0] != L'\x01';
            const bool haveNew = GetPrivateProfileStringW(sec, key, L"\x01", nv, 8, g_ini) != 1 || nv[0] != L'\x01';
            const int plan = OwnIniKeyPlan(0, haveOld, haveNew, k.shared);
            if (plan == OWNINI_KEEP) continue;
            if (!haveNew) {
                char a[128];
                WideCharToMultiByte(CP_ACP, 0, v, -1, a, sizeof a, nullptr, nullptr);
                int iv = 0;
                if (fpini::IsInt(a, &iv)) {
                    const int f = fpini::FlipOnMove(k.key, iv, st);
                    if (f != iv) {
                        _snwprintf_s(v, 128, _TRUNCATE, L"%d", f);
                        ++flipped;
                    }
                }
                WritePrivateProfileStringW(sec, key, v, g_ini);
            }
            if (plan == OWNINI_MOVE) WritePrivateProfileStringW(sec, key, nullptr, old);
            ++moved;
        }
    }
    WritePrivateProfileStringW(L"Migrated", L"FromEngineFix", L"1", g_ini);
    Log("settings file %ls (%d key(s) taken over once from %ls, %d old default(s) flipped on the way)", g_ini, moved,
        old ? old : L"no EngineFix ini", flipped);
}

// ---- tools -----------------------------------------------------------------------------------------------------------------
template <class T>
const T* Svc(const char* name, uint32_t ver) {
    return static_cast<const T*>(N3SvcGet(g_core, name, ver));
}

int32_t PrFilter(void*, void* sc, uint32_t* sync, uint32_t* flags, const void* caller, int32_t role) {
    unsigned s = *sync, f = *flags;
    const bool rw = pmode::Filter(static_cast<IDXGISwapChain*>(sc), s, f, caller, role);
    *sync = s;
    *flags = f;
    return rw ? 1 : 0;
}
void PrRefused(void*, void* sc, int32_t hr) { pmode::Refused(static_cast<IDXGISwapChain*>(sc), hr); }
unsigned long PresentTid() { return g_present && g_present->present_tid ? g_present->present_tid() : 0; }

const char* WineVersion() {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    auto f = nt ? reinterpret_cast<const char* (*)()>(GetProcAddress(nt, "wine_get_version")) : nullptr;
    return f ? f() : nullptr;
}

// SteamStub decrypts .text after we load: wait until known code bytes appear (fixed or found by pattern on any build), then
// every feature checks its own bytes. 60 s like EngineFix's [General] DecryptWaitSeconds default.
bool WaitDecrypted() {
    static const char* const kSentinels[] = {
        "48 83 EC 28 E8 ?? ?? ?? ?? 45 33 C0 84 C0 75 10 85 D2 B0 01 41 0F 48 D0 89 91 4C 42 00 00",  // SyncInterval setter
        "83 FA 1E 74 18 83 FA 3C 74 0C 83 FA 78 75 14 66 C7 41 1D 01 00 C3",                              // SetFrameMode
    };
    const DWORD t0 = GetTickCount();
    for (;;) {
        for (const char* s : kSentinels)
            if (fpscan::Unique(g_base, s)) return true;
        if (GetTickCount() - t0 > 60000) return false;
        Sleep(250);
    }
}

void StartAll() {
    const bool known = n3kb_classify(g_base) != N3KB_UNKNOWN;
    gamerva::Init(g_base, known, &Log);
    const DWORD t0 = GetTickCount();
    const bool ready = WaitDecrypted();
    Log(ready ? "code is decrypted (%lu ms)" : "code did not reach the expected state within %lu ms - starting anyway, each feature checks its bytes",
        GetTickCount() - t0);
    gamerva::Verify();
    if (!On()) {
        Log("turned off in Mod Forge before the start - nothing installed");
        return;
    }
    {  // TR: hold 1 ms once, skip the HID threads' per-loop timeBeginPeriod pairs
        timerres::StartInfo ti;
        ti.log = &Log;
        ti.iniPath = g_ini;
        ti.base = g_base;
        timerres::Start(ti);
    }
    {  // TSTATE census + RTP render-thread priority + FLP / FPW / PollFix
        thrsched::StartInfo ti;
        ti.log = &Log;
        ti.iniPath = g_ini;
        ti.base = g_base;
        ti.presentTid = &PresentTid;
        thrsched::Start(ti);
    }
    {  // render-node timer ([Profiler] NodeTimer = 0, F11). No code patch.
        rnt::StartInfo ri;
        ri.log = &Log;
        ri.iniPath = g_ini;
        ri.base = g_base;
        ri.knownBuild = known;
        rnt::Start(ri);
    }
    {  // FO frame overlap ([GpuOpt] FrameOverlap = 0)
        frameoverlap::StartInfo fi;
        fi.log = &Log;
        fi.iniPath = g_ini;
        fi.base = g_base;
        fi.knownBuild = known;
        frameoverlap::Start(fi);
    }
    {  // AiTimer120 ([General] AiTimer120 = 1); AiLog lines carry no TG rates (EngineFix's governor is not ours to read)
        aitimer120::StartInfo ai;
        ai.log = &Log;
        ai.iniPath = g_ini;
        ai.base = g_base;
        ai.knownBuild = known;
        aitimer120::Start(ai);
    }
    {  // FullRate120 ([General] FullRate120 = 0)
        fullrate120::StartInfo fr;
        fr.log = &Log;
        fr.iniPath = g_ini;
        fr.base = g_base;
        fr.knownBuild = known;
        fullrate120::Start(fr);
    }
    {  // GroupTimer120 ([General] GroupTimer120 = 1)
        groupthink120::StartInfo gt;
        gt.log = &Log;
        gt.iniPath = g_ini;
        gt.base = g_base;
        gt.knownBuild = known;
        groupthink120::Start(gt);
    }
    {  // present-mode log + VrrPresent: the filter is already added (Nioh3Mod_Init); it runs once Start has read the ini
        pmode::StartInfo pi;
        pi.log = &Log;
        pi.iniPath = g_ini;
        pi.base = reinterpret_cast<uint8_t*>(g_base);
        pi.knownBuild = known;
        pi.wine = WineVersion();
        if (Ini(L"Debug", L"PresentModeLog", 1) != 0)
            pmode::SetWriterProbes(pmprobe::Install(g_base, &Log, NIOH3_CORE_HAS_V4(g_core) ? g_core->hook_claim : nullptr));
        pmode::Start(pi);
    }
}

void StatsTick() {
    struct Row {
        const char* fmt;
        void (*line)(char*, unsigned);
    };
    static const Row kRows[] = {
        {"stats/s %s", [](char* b, unsigned n) { timerres::StatusLine(b, n, 30); }},      // [Patches] TR
        {"stats/s %s", [](char* b, unsigned n) { frameoverlap::StatusLine(b, n, 30); }},  // FrameOverlap
        {"stats %s", [](char* b, unsigned n) { thrsched::RtpStatusLine(b, n); }},         // [Patches] RTP
        {"stats %s", [](char* b, unsigned n) { thrsched::FlpStatusLine(b, n); }},         // FLP / FPW / PollFix
    };
    for (const Row& r : kRows) {
        char b[768];
        b[0] = 0;
        r.line(b, sizeof b);
        if (b[0]) Log(r.fmt, b);
    }
}

DWORD WINAPI Worker(void*) {
    StartAll();
    for (unsigned sec = 30;; sec += 30) {
        Sleep(30000);
        StatsTick();
        if (sec == 90 && g_present && (Ini(L"Debug", L"PresentModeLog", 1) || Ini(L"Latency", L"VrrPresent", 0)) && !g_present->site())
            Log("Present: no hook site attached (EngineFix off or its overlay not started) - VrrPresent and the present-mode log are "
                "inactive this session");
    }
}

}  // namespace

// The ktgl token-table wrapper order (FO first, then the replay profiler), through the Ktgl tool.
namespace ktgl {
bool StartWrapper(Wrapper w) {
    const N3KtglApi* k = Svc<N3KtglApi>(N3_KTGL_SVC, N3_KTGL_VERSION);
    if (!k || !k->start_wrapper) {
        Log("Ktgl tool not loaded (Mods\\Tools\\Ktgl) - the token-table wrapper is not started");
        return false;
    }
    return k->start_wrapper((int32_t)w, "FramePacing") != 0;
}
}  // namespace ktgl

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_core = api;
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameW(self, g_dirW, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dirW, L'\\')) s[1] = 0;
    _snwprintf_s(g_ini, MAX_PATH, _TRUNCATE, L"%sNioh3FramePacing.ini", g_dirW);
    wchar_t logPath[MAX_PATH];
    _snwprintf_s(logPath, MAX_PATH, _TRUNCATE, L"%sNioh3FramePacing.log", g_dirW);
    g_logFile = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("FramePacing");
    Log("Nioh3FramePacing.dll started (Core v%u)", api ? api->version : 0u);
    Migrate();
    g_present = Svc<N3PresentApi>(N3_PRESENT_SVC, N3_PRESENT_VERSION);
    if (Ini(L"Debug", L"PresentModeLog", 1) != 0 || Ini(L"Latency", L"VrrPresent", 0) != 0) {
        // added now so the hook site (EngineFix's overlay) sees wanted() when it decides on its Present hook
        const int h = g_present && g_present->filter_add ? g_present->filter_add(100, &PrFilter, &PrRefused, nullptr, g_flag, "FramePacing") : 0;
        Log(h ? "Present: filter added (present-mode log / VrrPresent run inside the hook site's Present hook)"
              : "Present tool not loaded (Mods\\Tools\\Present) - VrrPresent and the present-mode log are inactive this session");
    }
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    return 7;
}

extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s (installed patches stay until the game restarts; the present filter follows the switch)", on ? "on" : "off");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
