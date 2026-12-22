// Common/Core.dll (rewrite step 1, #162900): logging, ini, game image, cached sig scan, hook registry; v4: tool services,
// hook owners, the per-frame tick and fight context (tools/README-tools.md).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <locale.h>
#include <map>
#include <string>
#include "core_api.h"
#include "hookreg.h"
#include "sigscan.h"
#include "liveflag_calc.h"
#include <vector>
#include <mutex>
#include "../../common/engine_paths.h"
#include "../../shared/n3modules.h"
#include "../../common/n3logtag.h"
#include "../../shared/hookchain.h"
#include "svc_calc.h"
#include "modtable_calc.h"
#include <set>

static HookRegistry g_hooks;
static std::mutex g_logm, g_scanm;
static std::map<std::string, uintptr_t> g_scan;
static wchar_t g_logpath[MAX_PATH];
static std::mutex g_aream;
static std::map<std::string, int> g_areas;  // log name -> n3lt area, from the manifests (Nioh3Core_NoteArea); guarded by g_aream

static int AreaOf(const char* mod) {
    const int known = n3lt_mod_area(mod);
    if (known != 10) return known;  // a manifest cannot take the loader's own name over
    std::lock_guard<std::mutex> g(g_aream);
    const auto it = g_areas.find(mod);
    return it == g_areas.end() ? known : it->second;
}
// Loader only: ReportArea= of a module it found, under its Name= and its DLL's name (a module may log as either).
extern "C" __declspec(dllexport) void Nioh3Core_NoteArea(const char* name, const char* area) {
    if (!name || !*name || !area) return;
    const int id = n3lt_area_id(area, (int)strlen(area));
    if (id < 0) return;
    char mod[32];
    n3lt_mod_name(name, mod, (int)sizeof mod);
    std::lock_guard<std::mutex> g(g_aream);
    g_areas.insert({mod, id});
}

// Lines the file did not take yet, oldest first (guarded by g_logm). They go in before the next line, or within 500 ms from LiveWatcher:
// "Loader: done:" may be the last line of a start.
static std::string g_unsaved;
static unsigned g_dropped = 0;  // lines that found it full
constexpr size_t kUnsavedMax = 64 * 1024;
static void LiveStartWatcher();
// With g_logm held. true = nothing is left. An antivirus scan or a reader holding the file makes the open or the write fail: 2 ms between tries.
static bool SaveLines(int tries) {
    while (!g_unsaved.empty() && g_logpath[0]) {
        HANDLE f = CreateFileW(g_logpath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD n = 0;
        if (f != INVALID_HANDLE_VALUE) {
            if (!WriteFile(f, g_unsaved.data(), (DWORD)g_unsaved.size(), &n, nullptr)) n = 0;
            CloseHandle(f);
        }
        g_unsaved.erase(0, n);
        if (g_unsaved.empty() && g_dropped) {
            char s[96];
            _snprintf_s(s, sizeof s, _TRUNCATE, "[core][warn][core] Core: %u lines lost here, the log file was busy for too long\r\n", g_dropped);
            g_unsaved = s;
            g_dropped = 0;
            continue;
        }
        if (g_unsaved.empty() || --tries <= 0) break;
        if (!n) Sleep(2);
    }
    return g_unsaved.empty();
}
// 2.0.28 log tags (../../common/n3logtag.h): "[HH:MM:SS.mmm] [mod][level][area] Tag: msg". mod = the caller's tag without
// "Nioh3", lower case (loader, core, stylemeter ...); level = the caller's; area from the "Tag: msg" text, else ReportArea= of its manifest.
// The "Tag: " text stays in the message (Mod Forge reads "] Loader: ").
static void core_log(const char* tag, int level, const char* fmt, ...) {
    char msg[1024], text[1100], mod[32], tags[64];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(msg, sizeof msg, _TRUNCATE, fmt, ap);
    va_end(ap);
    _snprintf_s(text, sizeof text, _TRUNCATE, "%s: %s", tag ? tag : "?", msg);
    n3lt_mod_name(tag ? tag : "?", mod, (int)sizeof mod);
    const char* body = text;
    n3lt_prefix(tags, (int)sizeof tags, mod, AreaOf(mod), (level < 0 || level > 3) ? N3L_INFO : level, &body, nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char at[24];
    _snprintf_s(at, sizeof at, _TRUNCATE, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    std::string line = std::string(at) + tags + body;
    for (size_t i = 0; (i = line.find('\n', i)) != std::string::npos; i += 2) line.insert(i, 1, '\r');  // as a text file
    line += "\r\n";
    bool saved;
    {
        std::lock_guard<std::mutex> g(g_logm);
        if (!g_logpath[0]) return;
        // the first line that finds the file busy waits up to ~100 ms, the ones after it do not wait again
        const int tries = g_unsaved.empty() ? 50 : 1;
        if (g_dropped || g_unsaved.size() + line.size() > kUnsavedMax) ++g_dropped;
        else g_unsaved += line;
        saved = SaveLines(tries);
    }
    if (!saved) LiveStartWatcher();  // outside g_logm: it may log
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
    DWORD n = N3P_EngineExeW(p, MAX_PATH);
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
        {
            std::lock_guard<std::mutex> g(g_logm);
            SaveLines(1);
        }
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


// ---- v4 tools (spec tools/README-tools.md): service registry + refs, hook ownership ledger, tick, fight context ----
static std::mutex g_svcm, g_ledm, g_tickm, g_ctxm;
static n3svc::Registry g_svc;      // guarded by g_svcm
static n3svc::Ledger g_ledger;     // guarded by g_ledm
static std::set<std::string> g_ownerNames;  // interned owner names (stable pointers for hook_owner), guarded by g_ledm
static n3svc::CtxStore g_ctx;      // guarded by g_ctxm

static uint32_t SvcHdrRead(const void* t, uint32_t* ver) {
    __try { *ver = ((const uint32_t*)t)[1]; return ((const uint32_t*)t)[0]; } __except (EXCEPTION_EXECUTE_HANDLER) { *ver = 0; return 0; }
}
static int core_svc_publish(const char* name, uint32_t version, const void* table, uint32_t size, const char* owner) {
    uint32_t hv = 0, hs = table ? SvcHdrRead(table, &hv) : 0;
    int r;
    std::string prev;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        r = g_svc.publish(name, version, table, size, owner, hs, hv);
        if (r == n3svc::kPubTaken) { const char* o = g_svc.owner(name); prev = o ? o : "?"; }
    }
    if (r == n3svc::kPubOk)
        core_log("Core", N3_LOG_INFO, "service '%s' v%u (%u bytes) published by %s", name, version, size, owner);
    else if (r == n3svc::kPubTaken)
        core_log("Core", N3_LOG_WARN, "service '%s' from %s refused: %s already publishes it", name ? name : "?", owner ? owner : "?",
                 prev.c_str());
    else if (r != n3svc::kPubSame)
        core_log("Core", N3_LOG_WARN, "service '%s' from %s refused (%d: bad args / size %u / header %u v%u)", name ? name : "?",
                 owner ? owner : "?", r, size, hs, hv);
    return r > 0 ? 1 : 0;
}
static const void* core_svc_get(const char* name, uint32_t minv, uint32_t* size_out) {
    std::lock_guard<std::mutex> g(g_svcm);
    return g_svc.get(name, minv, size_out);
}
static void SvcNotify(const char* name, const n3svc::Watcher& w, int refs) {
    if (!w.cb) return;
    __try { w.cb(w.ctx, refs); } __except (EXCEPTION_EXECUTE_HANDLER) {
        core_log("Core", N3_LOG_ERROR, "service '%s' refs watcher faulted (0x%08lX)", name, GetExceptionCode());
    }
}
static void SvcTell(const char* name) {  // the watcher gets the current total, one call at a time (n3svc::Registry::tell)
    n3svc::Watcher w;
    int refs = 0;
    for (bool first = true;; first = false) {
        {
            std::lock_guard<std::mutex> g(g_svcm);
            if (!g_svc.tell(name, first, &w, &refs)) return;
        }
        SvcNotify(name, w, refs);
    }
}
static int SvcRef(const char* name, const char* user, bool add) {
    bool ch = false;
    n3svc::Watcher w;
    int r;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        r = add ? g_svc.acquire(name, user, &ch, &w) : g_svc.release(name, user, &ch, &w);
    }
    if (ch) {
        core_log("Core", N3_LOG_DEBUG, "service '%s' %s by %s -> %d", name, add ? "acquired" : "released", user, r);
        SvcTell(name);
    }
    return r;
}
static int core_svc_acquire(const char* name, const char* user) { return SvcRef(name, user, true); }
static int core_svc_release(const char* name, const char* user) { return SvcRef(name, user, false); }
static int core_svc_refs(const char* name) {
    std::lock_guard<std::mutex> g(g_svcm);
    return g_svc.refs(name);
}
static int core_svc_watch(const char* name, void (*cb)(void*, int), void* ctx, const char* owner) {
    int now = 0, r;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        r = g_svc.watch(name, cb, ctx, owner, &now);
    }
    if (!r) {
        core_log("Core", N3_LOG_WARN, "service '%s' watcher from %s refused", name ? name : "?", owner ? owner : "?");
        return 0;
    }
    SvcTell(name);
    return 1;
}

static int core_hook_claim(uintptr_t site, uint32_t len, const char* owner) {
    std::string other;
    int r;
    {
        std::lock_guard<std::mutex> g(g_ledm);
        r = g_ledger.claim(site, len, owner, &other);
        if (r == 1) g_ownerNames.insert(owner);
    }
    const uintptr_t base = core_game_base();
    const unsigned long long rva = site >= base ? (unsigned long long)(site - base) : 0ull;
    if (r == 1) core_log("Core", N3_LOG_DEBUG, "hook site +%llX (%u bytes) owned by %s", rva, len, owner);
    else if (r == 0)
        core_log("Core", N3_LOG_WARN, "hook site +%llX (%u bytes): %s refused, %s already owns it (use its service)", rva, len,
                 owner, other.c_str());
    else core_log("Core", N3_LOG_WARN, "hook_claim bad args (site %p, len %u, owner %s)", (void*)site, len, owner ? owner : "?");
    return r == 1 ? 1 : 0;
}
static const char* core_hook_owner(uintptr_t addr) {
    std::lock_guard<std::mutex> g(g_ledm);
    const n3svc::Claim* c = g_ledger.at(addr);
    if (!c) return nullptr;
    auto it = g_ownerNames.find(c->owner);
    return it == g_ownerNames.end() ? nullptr : it->c_str();
}

// Tick: the game-thread pump call (one E8) chained once through hookchain.h. Subscribers run before the original call, from an
// immutable snapshot swapped in on every change (old snapshots are kept: at most kMaxTicks adds per session).
struct TickRun { n3svc::TickFn fn; void* ctx; volatile long* gate; int handle; char owner[48]; };
struct TickSnap { int n; TickRun r[n3svc::kMaxTicks]; };
static n3svc::TickList g_ticks;                  // guarded by g_tickm
static TickSnap* volatile g_tick_snap;
static volatile long g_tick_fault[n3svc::kMaxTicks + 1];  // by handle: 1 = turned off after a fault
static volatile long g_tick_state;               // 1 hooked, 0 not yet, -1 not on this game version
static volatile long g_tick_install;             // installer thread started
typedef uint64_t (*PumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static PumpFn volatile g_pump_orig;
static volatile long g_tick_first;

static void TickRebuild() {  // under g_tickm
    TickSnap* s = new TickSnap();
    for (auto& t : g_ticks.ordered()) {
        if (s->n >= n3svc::kMaxTicks) break;
        TickRun& r = s->r[s->n++];
        r.fn = t.fn; r.ctx = t.ctx; r.gate = t.gate; r.handle = t.handle;
        strncpy_s(r.owner, sizeof r.owner, t.owner.c_str(), _TRUNCATE);
    }
    InterlockedExchangePointer((PVOID volatile*)&g_tick_snap, s);
}
static int TickCall(const TickRun& r) {
    __try { r.fn(r.ctx); return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return (int)GetExceptionCode(); }
}
static uint64_t CorePump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    const TickSnap* s = g_tick_snap;
    if (s) {
        if (!g_tick_first && !InterlockedExchange(&g_tick_first, 1))
            core_log("Core", N3_LOG_INFO, "tick: first game-thread tick (thread %lu, %d subscribers)", GetCurrentThreadId(), s->n);
        for (int i = 0; i < s->n; ++i) {
            const TickRun& r = s->r[i];
            if (!n3svc::TickShouldRun(r.gate, g_tick_fault[r.handle] != 0)) continue;
            const int e = TickCall(r);
            if (e && !InterlockedExchange(&g_tick_fault[r.handle], 1))
                core_log("Core", N3_LOG_ERROR, "tick: %s (handle %d) faulted (0x%08X): turned off for this session", r.owner, r.handle,
                         (unsigned)e);
        }
    }
    return g_pump_orig(c, d, r8, r9);
}
static void PumpPublish(void*, uintptr_t prev) { g_pump_orig = (PumpFn)prev; }

// Matches of pattern v in the executable sections (stops at 2). -1 = the image is not readable yet.
static int ScanCount(const std::vector<int>& v, uintptr_t* hit) {
    auto b = (const uint8_t*)GetModuleHandleW(nullptr);
    const size_t img = core_game_size();
    if (!b || !img) return -1;
    auto nt = (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    int n = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && n < 2; ++i, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || (sec->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        size_t lo = sec->VirtualAddress, len = sec->Misc.VirtualSize;
        if (lo >= img) continue;
        if (len > img - lo) len = img - lo;
        const uint8_t* p = b + lo;
        while (len >= v.size() && n < 2) {
            DWORD exc = 0;
            const uintptr_t h = sig_scan_range_seh(p, len, v.data(), v.size(), &exc);
            if (exc) return -1;
            if (!h) break;
            if (n++ == 0) *hit = h;
            const size_t adv = (size_t)(h - (uintptr_t)p) + 1;
            p += adv; len -= adv;
        }
    }
    return n;
}
static int TickInstallOnce(int* matchesOut) {
    std::vector<int> v;
    sig_parse(n3svc::kTickPattern, v);
    uintptr_t site = 0;
    const int m = ScanCount(v, &site);
    *matchesOut = m;
    if (m != 1) return 0;
    uint8_t* s = (uint8_t*)site;
    if (s[0] != 0xE8) return n3svc::TickStateFrom(m, s[0], 0, HC_OK);
    if (!core_hook_claim(site, 5, "Core.Tick")) return -1;
    uint8_t* stub = nullptr;
    for (uintptr_t a = (site - 0x70000000) & ~(uintptr_t)0xFFFF; a < site + 0x70000000 && !stub; a += 0x10000)
        stub = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) return -1;
    stub[0] = 0x48; stub[1] = 0xB8; *(uint64_t*)(stub + 2) = (uint64_t)(uintptr_t)&CorePump; stub[10] = 0xFF; stub[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 12);
    uintptr_t prev = 0;
    const int r = HcChainCall(s, (uintptr_t)stub, PumpPublish, nullptr, &prev);
    const int st = n3svc::TickStateFrom(m, 0xE8, r, HC_OK);
    if (st == 1)
        core_log("Core", N3_LOG_INFO, "tick: pump call +%llX chained (previous target %p)",
                 (unsigned long long)(site - core_game_base()), (void*)prev);
    else core_log("Core", N3_LOG_WARN, "tick: pump call +%llX not chained (%d)", (unsigned long long)(site - core_game_base()), r);
    return st;
}
// Retries until the game code is readable (SteamStub decrypts .text after we load): every 250 ms for up to 120 s.
static DWORD WINAPI TickInstaller(LPVOID) {
    int st = 0, m = -1;
    for (int i = 0; i < 480 && st == 0; ++i) {
        __try { st = TickInstallOnce(&m); } __except (EXCEPTION_EXECUTE_HANDLER) { st = 0; }
        if (st == 0) Sleep(250);
    }
    if (st == 0) st = -1;
    InterlockedExchange(&g_tick_state, st);
    if (st < 0)
        core_log("Core", N3_LOG_WARN, "tick: pump call not found (%d pattern matches): ticks are off, not on this game version", m);
    return 0;
}
static int core_tick_add(int order, void (*fn)(void*), void* ctx, volatile long* gate, const char* owner) {
    int h;
    {
        std::lock_guard<std::mutex> g(g_tickm);
        h = g_ticks.add(order, fn, ctx, gate, owner);
        if (h) TickRebuild();
    }
    core_log("Core", h ? N3_LOG_INFO : N3_LOG_WARN, "tick: %s order %d -> handle %d", owner ? owner : "?", order, h);
    if (h && !InterlockedExchange(&g_tick_install, 1)) {
        HANDLE t = CreateThread(nullptr, 0, TickInstaller, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
        else { InterlockedExchange(&g_tick_state, -1); core_log("Core", N3_LOG_ERROR, "tick: installer thread failed (%lu)", GetLastError()); }
    }
    return h;
}
static void core_tick_remove(int handle) {
    bool r;
    {
        std::lock_guard<std::mutex> g(g_tickm);
        r = g_ticks.remove(handle);
        if (r) TickRebuild();
    }
    if (r) core_log("Core", N3_LOG_INFO, "tick: handle %d removed", handle);
}
static int core_tick_state(void) { return (int)g_tick_state; }

static void core_ctx_set(const char* key, int64_t v) {
    bool ok;
    { std::lock_guard<std::mutex> g(g_ctxm); ok = g_ctx.set(key, v); }
    if (!ok) core_log("Core", N3_LOG_WARN, "ctx_set: bad key '%s'", key ? key : "(null)");
}
static int64_t core_ctx_get(const char* key, int64_t def) {
    std::lock_guard<std::mutex> g(g_ctxm);
    return g_ctx.get(key, def);
}

extern "C" __declspec(dllexport) void Nioh3Core_RegisterModule(const wchar_t* name, void* module) {
    if (!name || !module) return;
    std::lock_guard<std::mutex> g(g_livem);
    g_livemods.push_back({name, (HMODULE)module});
}

// ---- service "modules" (shared/abi/modules_abi.h): every mod and tool of this install, kept up to date by the loader ----
static std::mutex g_mtm;             // writers only
static n3svc::ModTable g_modtable;   // readers go without a lock
static int32_t ModTableCount(void) { return g_modtable.count(); }
static const N3ModuleInfo* ModTableGet(int32_t i, uint32_t need) { return g_modtable.get(i, need); }
static const N3ModulesApi g_modules_api = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), ModTableCount, ModTableGet};
extern "C" __declspec(dllexport) int Nioh3Core_ModuleAdd(const N3ModuleInfo* entry) {
    std::lock_guard<std::mutex> g(g_mtm);
    return g_modtable.add(entry);
}
extern "C" __declspec(dllexport) void Nioh3Core_ModuleState(int index, int state, uint32_t code, void* image) {
    std::lock_guard<std::mutex> g(g_mtm);
    g_modtable.set(index, state, code, image);
}

static const Nioh3CoreApi g_api = {NIOH3_CORE_API_VERSION, sizeof(Nioh3CoreApi), core_log,           core_ini_int,
                                   core_game_base,         core_game_size,      core_sig_scan,       core_hook_register,
                                   core_hook_callbacks,    core_module,         core_mod_flag,       core_mods_changed,
                                   core_generation,        core_svc_publish,    core_svc_get,        core_svc_acquire,
                                   core_svc_release,       core_svc_refs,       core_svc_watch,      core_hook_claim,
                                   core_hook_owner,        core_tick_add,       core_tick_remove,    core_tick_state,
                                   core_ctx_set,           core_ctx_get};
// What a v3 module sees: version 3, v3 size (fields past the size are absent for it).
static const Nioh3CoreApi g_api3 = {NIOH3_CORE_API_V3,     (uint32_t)NIOH3_CORE_API_V3_SIZE, core_log, core_ini_int,
                                    core_game_base,        core_game_size,      core_sig_scan,       core_hook_register,
                                    core_hook_callbacks,   core_module,         core_mod_flag,       core_mods_changed,
                                    core_generation,       nullptr,             nullptr,             nullptr,
                                    nullptr,               nullptr,             nullptr,             nullptr,
                                    nullptr,               nullptr,             nullptr,             nullptr,
                                    nullptr,               nullptr};
// What a v2 loader / module sees: same functions, version 2, v2 size (it checks version == 2).
static const Nioh3CoreApi g_api2 = {NIOH3_CORE_API_V2,     (uint32_t)NIOH3_CORE_API_V2_SIZE, core_log, core_ini_int,
                                    core_game_base,        core_game_size,      core_sig_scan,       core_hook_register,
                                    core_hook_callbacks,   core_module,         nullptr,             nullptr,
                                    nullptr,               nullptr,             nullptr,             nullptr,
                                    nullptr,               nullptr,             nullptr,             nullptr,
                                    nullptr,               nullptr,             nullptr,             nullptr,
                                    nullptr,               nullptr};

extern "C" __declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) {
    // %ls in a log line: this DLL's own (static) C runtime converts to UTF-8, so a line with a non-ASCII folder is not dropped
    static const char* const loc = setlocale(LC_CTYPE, ".UTF8");
    (void)loc;
    const uint32_t t = CoreTableFor(want, NIOH3_CORE_API_VERSION);
    if (t == 4) {
        static volatile long said;
        if (!InterlockedExchange(&said, 1)) {
            core_log("Core", N3_LOG_INFO, "Core v4: services ready (registry, hook owners, tick, ctx)");
            g_api.svc_publish(N3_MODULES_SVC, N3_MODULES_VERSION, &g_modules_api, sizeof g_modules_api, "Core");
        }
        return &g_api;
    }
    return t == 3 ? &g_api3 : t == 2 ? &g_api2 : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        // <engine root>\Nioh3Engine.log: next to the exe (classic) or in Nioh3Engine\ (tidy)
        DWORD n = N3P_EngineExeW(g_logpath, MAX_PATH);
        wchar_t* s = wcsrchr(g_logpath, L'\\');
        if (n && n < MAX_PATH && s && (size_t)(s - g_logpath) + 17 < MAX_PATH)
            wcscpy_s(s + 1, MAX_PATH - (size_t)(s + 1 - g_logpath), L"Nioh3Engine.log");
        else
            g_logpath[0] = 0;
    }
    return TRUE;
}
