// Common/Core.dll (rewrite step 1, #162900): logging, ini, game image, cached sig scan, hook registry.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <share.h>
#include <stdio.h>
#include <stdarg.h>
#include <map>
#include <string>
#include "core_api.h"
#include "hookreg.h"
#include "sigscan.h"
#include "liveflag_calc.h"
#include <vector>
#include <mutex>
#include "../../shared/n3modules.h"

static HookRegistry g_hooks;
static std::mutex g_logm, g_scanm;
static std::map<std::string, uintptr_t> g_scan;
static wchar_t g_logpath[MAX_PATH];

static void core_log(const char* tag, int level, const char* fmt, ...) {
    static const char* L[] = {"ERR", "WRN", "INF", "DBG"};
    char msg[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(msg, sizeof msg, _TRUNCATE, fmt, ap);
    va_end(ap);
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::lock_guard<std::mutex> g(g_logm);
    FILE* f = nullptr;
    // _wfsopen + _SH_DENYNO, retried for up to ~100 ms: an antivirus scan or a reader holding the log made the open fail and
    // that line was lost (whole runs of "loaded" lines were missing from Nioh3Engine.log).
    for (int i = 0; g_logpath[0] && !f && i < 50; ++i) {
        f = _wfsopen(g_logpath, L"a", _SH_DENYNO);
        if (!f) Sleep(2);
    }
    if (f) {
        fprintf(f, "%02d:%02d:%02d.%03d [%s] %s: %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
                L[(level < 0 || level > 3) ? 2 : level], tag ? tag : "?", msg);
        fclose(f);
    }
}

static int core_ini_int(const wchar_t* ini, const char* sec, const char* key, int def) {
    if (!ini || !sec || !key) return def;
    wchar_t s[128], k[128];
    if (!MultiByteToWideChar(CP_UTF8, 0, sec, -1, s, 128) || !MultiByteToWideChar(CP_UTF8, 0, key, -1, k, 128)) return def;
    return (int)GetPrivateProfileIntW(s, k, def, ini);
}

static uintptr_t core_game_base(void) { return (uintptr_t)GetModuleHandleW(nullptr); }

static size_t core_game_size(void) {
    auto b = (const uint8_t*)GetModuleHandleW(nullptr);
    if (!b) return 0;
    auto dos = (const IMAGE_DOS_HEADER*)b;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew >= 0x100000) return 0;
    auto nt = (const IMAGE_NT_HEADERS*)(b + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    return nt->OptionalHeader.SizeOfImage;
}

// SEH frame (plain C types only, C2712): protects early-startup scans if SteamStub marks pages PAGE_NOACCESS / PAGE_GUARD.
static uintptr_t sig_scan_range_seh(const uint8_t* p, size_t n, const int* pat, size_t m, DWORD* out_exc) {
    __try {
        if (!p || !pat || m == 0 || n < m) return 0;
        const uint8_t first = (uint8_t)pat[0];
        for (size_t i = 0; i + m <= n; ++i) {
            if (p[i] != first) continue;
            size_t j = 1;
            for (; j < m; ++j)
                if (pat[j] >= 0 && p[i + j] != (uint8_t)pat[j]) break;
            if (j == m) return (uintptr_t)(p + i);
        }
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (out_exc) *out_exc = GetExceptionCode();
        return 0;
    }
}

// One scan per pattern per session; result (hit or 0) cached.
static uintptr_t core_sig_scan(const char* pat) {
    if (!pat) return 0;
    std::lock_guard<std::mutex> g(g_scanm);
    auto it = g_scan.find(pat);
    if (it != g_scan.end()) return it->second;
    std::vector<int> v;
    uintptr_t hit = 0;
    if (sig_parse(pat, v)) {
        auto b = (const uint8_t*)GetModuleHandleW(nullptr);
        const size_t imgSize = core_game_size();
        if (b && imgSize) {
            auto nt = (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
            auto sec = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && !hit; ++i, ++sec) {
                if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                if (sec->Characteristics & IMAGE_SCN_MEM_DISCARDABLE) continue;
                const size_t lo = sec->VirtualAddress;
                if (lo >= imgSize) continue;
                size_t len = sec->Misc.VirtualSize;
                if (len > imgSize - lo) len = imgSize - lo;
                DWORD exc = 0;
                hit = sig_scan_range_seh(b + lo, len, v.data(), v.size(), &exc);
                if (exc)
                    core_log("Core", N3_LOG_WARN, "sig_scan faulted (0x%08lX) in section %u, uncached", exc, i);
            }
        }
    } else {
        core_log("Core", N3_LOG_ERROR, "bad pattern '%s'", pat);
    }
    // Cache hits only: a scan before SteamStub decrypts .text (loader thread starts at dinput8 load, later on Proton)
    // must not pin 0 for the whole session (#163291).
    if (hit) g_scan[pat] = hit;
    return hit;
}

static int core_hook_register(uintptr_t t, int order, void* cb, const char* owner) {
    int r = g_hooks.add(t, order, cb, owner);
    core_log("Core", r ? N3_LOG_WARN : N3_LOG_DEBUG, "hook %p order %d owner %s -> %d", (void*)t, order,
             owner ? owner : "?", r);
    return r;
}

static int core_hook_callbacks(uintptr_t t, void** out, int max) { return g_hooks.list(t, out, max < 0 ? 0 : max); }

// v2. The menu must not name ".asi" or ".dll" itself (TASK #197037).
static void* core_module(const wchar_t* base) { return (void*)N3ModW(base); }

// ---- v3 live on/off (flag per [Mods] name, one watcher thread) ----
// Flags are created on first use and never freed (callers cache the pointer). The watcher re-reads [Mods] when mods_changed() is
// called (the Mods page) or Nioh3Engine.ini's write time changes (Mod Forge, 500 ms poll), sets the flags and calls the optional
// Nioh3Mod_SetEnabled(on) of each registered module whose flag flipped.
struct LiveFlag { std::string key; std::wstring wname; volatile long* v; };
struct LiveMod { std::wstring name; HMODULE h; };
static std::mutex g_livem;
static std::vector<LiveFlag> g_flags;  // guarded by g_livem
static std::vector<LiveMod> g_livemods;  // guarded by g_livem
static volatile long g_gen;
static HANDLE g_live_ev;
static volatile long g_live_thr;
static std::wstring EngineIniPath() {
    wchar_t p[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH);
    wchar_t* s = wcsrchr(p, L'\\');
    if (!n || n >= MAX_PATH || !s) return L"";
    s[1] = 0;
    return std::wstring(p) + L"Nioh3Engine.ini";
}
static std::string LowerA(const char* s) { std::string r(s ? s : ""); for (auto& c : r) c = (char)tolower((unsigned char)c); return r; }
static long ReadModsFlag(const std::wstring& ini, const std::wstring& name) {
    return LiveFlagFromIni((int)GetPrivateProfileIntW(L"Mods", name.c_str(), 1, ini.c_str()));
}
static unsigned long long IniStamp(const std::wstring& ini) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (ini.empty() || !GetFileAttributesExW(ini.c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
static void CallSetEnabled(HMODULE h, const std::wstring& name, int on) {
    auto f = (Nioh3Mod_SetEnabled_t)GetProcAddress(h, "Nioh3Mod_SetEnabled");
    if (!f) return;
    __try { f(on); } __except (EXCEPTION_EXECUTE_HANDLER) {
        core_log("Core", N3_LOG_ERROR, "%ls Nioh3Mod_SetEnabled(%d) faulted (0x%08lX)", name.c_str(), on, GetExceptionCode());
    }
}
// Re-read every known flag; returns the number that flipped. Module callbacks run outside the lock.
static int LiveRescan(const char* why) {
    const std::wstring ini = EngineIniPath();
    std::vector<std::pair<std::wstring, int>> flipped;
    {
        std::lock_guard<std::mutex> g(g_livem);
        for (auto& f : g_flags) {
            const long v = ReadModsFlag(ini, f.wname);
            if (InterlockedExchange(f.v, v) != v) flipped.push_back({f.wname, (int)v});
        }
    }
    if (flipped.empty()) return 0;
    InterlockedIncrement(&g_gen);
    for (auto& fl : flipped) {
        core_log("Core", N3_LOG_INFO, "live: [Mods] %ls=%d (%s)", fl.first.c_str(), fl.second, why);
        std::vector<HMODULE> hs;
        {
            std::lock_guard<std::mutex> g(g_livem);
            for (auto& m : g_livemods) if (!_wcsicmp(m.name.c_str(), fl.first.c_str())) hs.push_back(m.h);
        }
        for (HMODULE h : hs) CallSetEnabled(h, fl.first, fl.second);
    }
    return (int)flipped.size();
}
static DWORD WINAPI LiveWatcher(LPVOID) {
    const std::wstring ini = EngineIniPath();
    unsigned long long seen = IniStamp(ini);
    for (;;) {
        const DWORD w = WaitForSingleObject(g_live_ev, 500);
        const unsigned long long now = IniStamp(ini);
        if (w == WAIT_OBJECT_0) { seen = now; LiveRescan("mods_changed"); continue; }
        if (now != seen) { seen = now; LiveRescan("Nioh3Engine.ini changed on disk"); }
    }
}
static void LiveStartWatcher() {
    if (g_live_thr || InterlockedExchange(&g_live_thr, 1)) return;
    if (!g_live_ev) g_live_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE t = g_live_ev ? CreateThread(nullptr, 0, LiveWatcher, nullptr, 0, nullptr) : nullptr;
    if (t) CloseHandle(t);
    else core_log("Core", N3_LOG_ERROR, "live: watcher thread failed (%lu); [Mods] changes apply at the next start", GetLastError());
}
static volatile long* core_mod_flag(const char* name) {
    static volatile long none = 1;
    if (!name || !*name) return &none;
    const std::string key = LowerA(name);
    volatile long* out = nullptr;
    {
        std::lock_guard<std::mutex> g(g_livem);
        for (auto& f : g_flags) if (f.key == key) { out = f.v; break; }
        if (!out) {
            wchar_t w[128];
            if (!MultiByteToWideChar(CP_UTF8, 0, name, -1, w, 128)) return &none;
            out = new long(ReadModsFlag(EngineIniPath(), w));
            g_flags.push_back({key, w, out});
        }
    }
    LiveStartWatcher();
    return out;
}
static void core_mods_changed(void) {
    LiveStartWatcher();
    if (g_live_ev) SetEvent(g_live_ev);
}
static uint32_t core_generation(void) { return (uint32_t)g_gen; }

extern "C" __declspec(dllexport) void Nioh3Core_RegisterModule(const wchar_t* name, void* module) {
    if (!name || !module) return;
    std::lock_guard<std::mutex> g(g_livem);
    g_livemods.push_back({name, (HMODULE)module});
}

static const Nioh3CoreApi g_api = {NIOH3_CORE_API_VERSION, sizeof(Nioh3CoreApi), core_log,           core_ini_int,
                                   core_game_base,         core_game_size,      core_sig_scan,       core_hook_register,
                                   core_hook_callbacks,    core_module,         core_mod_flag,       core_mods_changed,
                                   core_generation};
// What a v2 loader / module sees: same functions, version 2, v2 size (it checks version == 2).
static const Nioh3CoreApi g_api2 = {NIOH3_CORE_API_V2,     (uint32_t)NIOH3_CORE_API_V2_SIZE, core_log, core_ini_int,
                                    core_game_base,        core_game_size,      core_sig_scan,       core_hook_register,
                                    core_hook_callbacks,   core_module,         nullptr,             nullptr,
                                    nullptr};

extern "C" __declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) {
    const uint32_t t = CoreTableFor(want, NIOH3_CORE_API_VERSION);
    return t == 3 ? &g_api : t == 2 ? &g_api2 : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        // <game>/Nioh3Engine.log next to the exe
        DWORD n = GetModuleFileNameW(nullptr, g_logpath, MAX_PATH);
        wchar_t* s = wcsrchr(g_logpath, L'\\');
        if (n && n < MAX_PATH && s && (size_t)(s - g_logpath) + 17 < MAX_PATH)
            wcscpy_s(s + 1, MAX_PATH - (size_t)(s + 1 - g_logpath), L"Nioh3Engine.log");
        else
            g_logpath[0] = 0;
    }
    return TRUE;
}
