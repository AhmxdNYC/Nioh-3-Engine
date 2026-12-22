// steam_text.cpp - see steam_text.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "steam_text.h"

namespace steamtext {
namespace {

void (*g_log)(const char* fmt, ...) = nullptr;
bool g_wanted = true;
#define STLOG(fmt, ...) do { if (g_log) g_log("REPORT: " fmt, ##__VA_ARGS__); } while (0)

// ---- Steam gamepad text input (flat API exports of the steam_api64.dll the game already loaded) --------------------------
using SteamUtilsFn = void* (*)();
using ShowFn = bool (*)(void*, int, int, const char*, uint32_t, const char*);
using LenFn = uint32_t (*)(void*);
using GetFn = bool (*)(void*, char*, uint32_t);
class SteamCb;
using RegFn = void (*)(SteamCb*, int);

struct DismissedMsg { bool submitted; uint32_t length; uint32_t app; };
std::atomic<int> g_steamResult{0};  // 0 waiting, 1 submitted, 2 dismissed
std::atomic<uint32_t> g_steamLen{0};

// Same declaration order as Steam's CCallbackBase, so MSVC lays the vtable out the way steam_api64.dll calls it.
class SteamCb {
public:
    virtual void Run(void* p) {
        const DismissedMsg* m = static_cast<const DismissedMsg*>(p);
        g_steamLen = m ? m->length : 0;
        g_steamResult = m && m->submitted ? 1 : 2;
    }
    virtual void Run(void* p, bool, uint64_t) { Run(p); }
    virtual int GetCallbackSizeBytes() { return (int)sizeof(DismissedMsg); }
    uint8_t flags = 0;
    int id = 714;  // k_iSteamUtilsCallbacks + 14 = GamepadTextInputDismissed_t
};
SteamCb g_steamCb;
bool g_steamLooked = false, g_steamRegistered = false;
void* g_utils = nullptr;
ShowFn g_show = nullptr;
LenFn g_len = nullptr;
GetFn g_get = nullptr;

void LookSteam() {
    if (g_steamLooked) return;
    g_steamLooked = true;
    HMODULE m = GetModuleHandleW(L"steam_api64.dll");
    if (!m) { STLOG("steam_api64.dll is not loaded: built-in key grid only"); return; }
    static const char* kUtils[] = {"SteamAPI_SteamUtils_v010", "SteamAPI_SteamUtils_v009", "SteamAPI_SteamUtils_v008", "SteamUtils"};
    const char* used = "";
    for (const char* n : kUtils)
        if (auto f = reinterpret_cast<SteamUtilsFn>(GetProcAddress(m, n))) {
            __try { g_utils = f(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_utils = nullptr; }
            if (g_utils) { used = n; break; }
        }
    g_show = reinterpret_cast<ShowFn>(GetProcAddress(m, "SteamAPI_ISteamUtils_ShowGamepadTextInput"));
    g_len = reinterpret_cast<LenFn>(GetProcAddress(m, "SteamAPI_ISteamUtils_GetEnteredGamepadTextLength"));
    g_get = reinterpret_cast<GetFn>(GetProcAddress(m, "SteamAPI_ISteamUtils_GetEnteredGamepadTextInput"));
    auto reg = reinterpret_cast<RegFn>(GetProcAddress(m, "SteamAPI_RegisterCallback"));
    if (g_utils && g_show && g_get && reg) {
        __try { reg(&g_steamCb, 714); g_steamRegistered = true; } __except (EXCEPTION_EXECUTE_HANDLER) { g_steamRegistered = false; }
    }
    STLOG("steam: utils %s %p, show %p, get %p, callback %s", used[0] ? used : "(none)", g_utils, (void*)g_show, (void*)g_get,
         g_steamRegistered ? "registered" : "not registered");
}

}  // namespace

void Start(void (*log)(const char* fmt, ...), const wchar_t* iniPath) {
    g_log = log;
    g_wanted = GetPrivateProfileIntW(L"Report", L"SteamKeyboard", 1, iniPath) != 0;
}

bool Enabled() {
    if (!g_wanted) return false;
    LookSteam();
    return g_utils && g_show && g_get;
}

bool Show(const char* existing, unsigned maxChars) {
    if (!Enabled()) return false;
    g_steamResult = 0;
    bool ok = false;
    __try {
        ok = g_show(g_utils, 0 /*normal*/, 1 /*multiple lines*/, "What just went wrong?", maxChars, existing ? existing : "");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
        g_wanted = false;
    }
    STLOG("steam ShowGamepadTextInput -> %d (callback %s)", ok ? 1 : 0, g_steamRegistered ? "registered" : "missing");
    return ok;
}

int Poll(char* out, size_t cap) {
    const int r = g_steamResult.load();
    if (r == 0) return 0;
    g_steamResult = 0;
    if (r == 1 && out && cap) {
        out[0] = 0;
        bool ok = false;
        __try { ok = g_get(g_utils, out, (uint32_t)cap); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
        if (!ok) out[0] = 0;
        out[cap - 1] = 0;
        STLOG("steam keyboard submitted %u chars", (unsigned)strlen(out));
        return 1;
    }
    STLOG("steam keyboard dismissed");
    return 2;
}

}  // namespace steamtext
