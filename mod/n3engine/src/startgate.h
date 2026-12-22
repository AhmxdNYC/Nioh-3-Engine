// startgate.h - the game's main waits until the modules that have to be there first are there. The ASI loader calls our InitializeASI on
// the game's main thread, outside the loader lock and before the game's own main, and Nioh 3 creates its device and sizes its thread pools
// soon after that. Our modules load on a thread of their own (load_all), so on a slow start the game used to win that race.
// A module asks for the time with BeforeGame=1 in its manifest and says "loader.ready.<Name>" (shared/loader_ctx.h) once its hooks are in,
// or its wait for the unpacked code is running. The game is held until each of them has said so, or is known not to come (off, missing, failed,
// Init returned 0 or less). It is never held longer than g_limitMs, and never under the loader lock: no module could load then.
// The held thread owns no lock while it waits. Tests: loader_smoke "gate", with the real ASI loader tests/overlay/overlaytest.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <utility>
#include <vector>
#include "core_api.h"
#include "liveflag_calc.h"
#include "overlay.h"
#include "../../common/engine_paths.h"
#include "../../shared/loader_ctx.h"
#include "../../shared/n3manifest.h"

namespace startgate {
inline ULONGLONG g_limitMs = 10000;  // NIOH3_TEST_GATE_LIMIT_MS (tests only) makes it shorter

struct State {
    SRWLOCK lock = SRWLOCK_INIT;
    std::vector<std::pair<std::string, bool>> told;  // name in lower case, true = loaded and its Init is through; the first word counts
    bool noMore = false;                             // every module the game may wait for had its turn
    const Nioh3CoreApi* api = nullptr;
};
inline State g_s;
struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_s.lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_s.lock); }
};

// ---- the loader's thread
inline void Core(const Nioh3CoreApi* api) { Lock l; g_s.api = api; }
inline void Tell(const std::string& name, bool in) {
    Lock l;
    g_s.told.push_back({n3m::Lower(name), in});
}
inline void NoMore() { Lock l; g_s.noMore = true; }
// For tests, also of the real game: NIOH3_TEST_GATE_DELAY_MS makes a slow start, the loader sleeps that long before one module's turn. An
// environment variable only, no ini can set it. With NIOH3_TEST_GATE_LIMIT_MS=1 besides, the game starts as if nobody waited for our mods.
inline DWORD DelayFrom(const wchar_t* text) {  // 0 = none: not a whole number above 0
    wchar_t* end = nullptr;
    const long n = wcstol(text, &end, 10);
    return end == text || *end || n <= 0 ? 0 : n > 60000 ? 60000 : (DWORD)n;
}
inline std::string g_delayAt;  // loader thread only, as the next one; empty = no delay (any more)
inline DWORD g_delayMs = 0;
inline void DelayBefore(const Nioh3CoreApi* api, const std::string& name) {
    wchar_t t[16] = L"";
    const DWORD got = GetEnvironmentVariableW(L"NIOH3_TEST_GATE_DELAY_MS", t, 16);
    g_delayMs = got && got < 16 ? DelayFrom(t) : 0;
    if (!g_delayMs || name.empty()) return;
    g_delayAt = name;
    api->log("Loader", N3_LOG_WARN, "a test delay of %lu ms is active (NIOH3_TEST_GATE_DELAY_MS), before %s: this start is slow on purpose", g_delayMs, name.c_str());
}
// One module's turn. Every way out that is not Ran() says that nobody has to wait for it.
class Turn {
    std::string name_;
    bool in_ = false;

public:
    explicit Turn(const std::string& name) : name_(name) {
        if (g_delayAt.empty() || g_delayAt != name) return;
        g_delayAt.clear();
        Sleep(g_delayMs);
    }
    ~Turn() { Tell(name_, in_); }
    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;
    void Ran(int init) { in_ = init > 0; }  // 0 or less: it said that it cannot work here (N3_CANNOT_WORK)
};

// ---- the game's main thread
// The modules with BeforeGame=1 that are installed and on
inline std::vector<std::string> Wanted(const N3P_Roots& r) {
    std::vector<std::string> out;
    const std::wstring eng = r.engine, mods = r.mods, ini = eng + L"Nioh3Engine.ini";
    for (const int k : {0, 1, 2}) {
        const bool tools = k == 0;
        const std::wstring at = tools ? mods + L"Tools\\" : k == 1 ? eng + L"Performance\\" : mods;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((at + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            const std::wstring dir = at + fd.cFileName + L"\\";
            std::string text, err;
            n3m::Manifest m;
            if (!n3ovl::ReadAll(dir + L"manifest.ini", n3m::kMaxText, text) || !n3m::Parse(text, m, err) || !m.beforeGame || m.tool != tools) continue;
            if (!N3P_IsFile((dir + n3ovl::Wide(m.dll)).c_str())) continue;
            wchar_t val[32] = L"";
            if (!tools) GetPrivateProfileStringW(L"Mods", n3ovl::Wide(m.name).c_str(), L"", val, 32, ini.c_str());
            if (tools || ModOnFromIni(val, m.defaultOn)) out.push_back(m.name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return out;
}
enum class Is { Loading, Silent, Ready, Gone };  // Silent: loaded, but it has not said yet that it is ready
inline Is Look(const std::string& name) {
    const Nioh3CoreApi* api;
    bool in = false, told = false;
    {
        Lock l;
        api = g_s.api;
        for (const auto& t : g_s.told)
            if (!told && t.first == n3m::Lower(name)) { told = true; in = t.second; }
        if (!told && g_s.noMore) return Is::Gone;
    }
    if (!told) return Is::Loading;
    if (!in) return Is::Gone;
    if (!NIOH3_CORE_HAS_V4(api)) return Is::Ready;  // an older Core has no place to say it
    return api->ctx_get((N3CTX_LOADER_READY + name).c_str(), 0) ? Is::Ready : Is::Silent;
}
// The loader lock as the ASI loader looks at it (PEB +0x110): with DontLoadFromDllMain=0 in its ini it calls us from its DllMain
inline bool UnderLoaderLock() {
    const auto* cs = *reinterpret_cast<RTL_CRITICAL_SECTION* const*>(__readgsqword(0x60) + 0x110);
    return cs && (DWORD)(ULONG_PTR)cs->OwningThread == GetCurrentThreadId();
}
inline std::string Hold(const wchar_t* gameDir, int& level) {
    level = N3_LOG_INFO;
    static N3P_Roots roots;
    if (!N3P_Resolve(gameDir, &roots)) return "";
    const std::vector<std::string> want = Wanted(roots);
    if (want.empty()) return "start: no mod asks for time before the game (BeforeGame=1), the game did not wait";
    wchar_t t[16];
    if (GetEnvironmentVariableW(L"NIOH3_TEST_GATE_LIMIT_MS", t, 16) && _wtoi(t) > 0) g_limitMs = (ULONGLONG)_wtoi(t);
    const ULONGLONG t0 = GetTickCount64();
    const char* const let = UnderLoaderLock() ? "the ASI loader called us under the loader lock, where no mod can load" : nullptr;
    for (;;) {
        std::string ready, gone, late;
        auto add = [](std::string& to, const std::string& s) { to += (to.empty() ? "" : ", ") + s; };
        for (const std::string& n : want) {
            const Is s = Look(n);
            if (s == Is::Loading) add(late, n + " (not loaded yet)");
            else if (s == Is::Silent) add(late, n + " (loaded, but has not said it is ready)");
            else add(s == Is::Ready ? ready : gone, n);
        }
        const ULONGLONG ms = GetTickCount64() - t0;
        const std::string rest = (ready.empty() ? "" : "; ready: " + ready) + (gone.empty() ? "" : "; did not start: " + gone);
        if (late.empty()) return "start: the game waited " + std::to_string(ms) + " ms for our mods" + rest;
        if (let || ms >= g_limitMs) {
            level = N3_LOG_WARN;
            return "start: the game went on after " + std::to_string(ms) + " ms without " + late + rest + " (" + (let ? let : "time limit") + "). What they change before the game starts may be missing this time";
        }
        Sleep(1);
    }
}
}  // namespace startgate
