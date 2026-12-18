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

static const Nioh3CoreApi g_api = {NIOH3_CORE_API_VERSION, sizeof(Nioh3CoreApi), core_log,           core_ini_int,
                                   core_game_base,         core_game_size,      core_sig_scan,       core_hook_register,
                                   core_hook_callbacks,    core_module};

extern "C" __declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) {
    return (want == 0 || want > NIOH3_CORE_API_VERSION) ? nullptr : &g_api;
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
