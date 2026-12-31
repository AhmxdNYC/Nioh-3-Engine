// Common/Core.dll (rewrite step 1, #162900): logging, ini, game image, cached sig scan, hook registry; v4: tool services,
// hook owners, the per-frame tick and fight context (tools/README-tools.md).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <stdio.h>
#include <stdarg.h>
#include <locale.h>
#include <map>
#include <string>
#include "core_api.h"
#include "hookreg.h"
#include "sigscan.h"
#include "liveflag_calc.h"
#include "switches.h"
#include "logfile.h"
#include <vector>
#include <mutex>
#include "../../common/engine_paths.h"
#include "../../shared/n3modules.h"
#include "../../common/n3logtag.h"
#include "../../shared/hookchain.h"
#include "../../shared/abi/start_abi.h"
#include "svc_calc.h"
#include "modtable_calc.h"
#include "combotable_calc.h"
#include "runtime_snap.h"
#include <set>

static volatile ULONGLONG g_start_tick;
static volatile long g_rt_dirty;
static wchar_t g_rt_dir[MAX_PATH];
static void RtMarkDirty() { InterlockedExchange(&g_rt_dirty, 1); }
static void WriteRuntimeSnap(bool exiting);

static HookRegistry g_hooks;
static std::mutex g_scanm;
static std::map<std::string, uintptr_t> g_scan;
static LogFile g_log;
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

// Whoever is about to end the process with TerminateProcess calls this first: the last lines are then in the file. Waits at most
// about `ms` for a file that does not take them.
extern "C" __declspec(dllexport) int Nioh3Core_LogSync(uint32_t ms) { return g_log.Sync(ms) ? 1 : 0; }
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
    g_log.Put(line.data(), line.size());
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
    const std::string key(pat);  // read before the lock: a bad pointer must not leave it held (n3svc::Text)
    pat = key.c_str();
    std::lock_guard<std::mutex> g(g_scanm);
    auto it = g_scan.find(key);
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
// Nioh3Mod_SetEnabled(on) of each registered module whose flag is not what the module was last told. A flag changes only when the ini
// says so in words: a file that is locked, missing or half written, and a key that is gone, leave it as it was (liveflag_calc.h).
struct LiveFlag { std::string key; std::wstring wname; volatile long* v; long first; };  // first: when it was made (what a module starts with)
struct LiveMod { std::wstring name; HMODULE h; long told; };  // told: -1 = its flag is not known yet
static std::mutex g_livem;
static std::vector<LiveFlag> g_flags;  // guarded by g_livem
static std::vector<LiveMod> g_livemods;  // guarded by g_livem
static volatile long g_gen;
static HANDLE g_live_ev;
static volatile long g_live_thr;
static volatile long g_live_due;  // a flag was made while the ini gave no answer
static std::wstring EngineIniPath() {
    wchar_t p[MAX_PATH];
    DWORD n = N3P_EngineExeW(p, MAX_PATH);
    wchar_t* s = wcsrchr(p, L'\\');
    if (!n || n >= MAX_PATH || !s) return L"";
    s[1] = 0;
    return std::wstring(p) + L"Nioh3Engine.ini";
}
static std::string LowerA(const char* s) { std::string r(s ? s : ""); for (auto& c : r) c = (char)tolower((unsigned char)c); return r; }
static unsigned long long IniStamp(const std::wstring& ini) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (ini.empty() || !GetFileAttributesExW(ini.c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
static std::string U8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? (size_t)n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static bool IniHeld(const std::wstring& ini) {
    HANDLE f = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) { CloseHandle(f); return false; }
    return GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND;
}
static DWORD CallSetEnabledSeh(Nioh3Mod_SetEnabled_t f, int on) {
    __try { f(on); } __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
    return 0;
}
static void CallSetEnabled(HMODULE h, const std::wstring& name, int on) {
    const auto f = (Nioh3Mod_SetEnabled_t)GetProcAddress(h, "Nioh3Mod_SetEnabled");
    const DWORD exc = f ? CallSetEnabledSeh(f, on) : 0;
    if (exc) core_log("Core", N3_LOG_ERROR, "%s Nioh3Mod_SetEnabled(%d) faulted (0x%08lX)", U8(name).c_str(), on, exc);
}
static LiveFlag* FlagOf(const wchar_t* name) {  // under g_livem
    for (auto& f : g_flags) if (!_wcsicmp(f.wname.c_str(), name)) return &f;
    return nullptr;
}
// Re-read every known flag. false = the ini gave no answer (nothing changed): ask again.
static bool LiveRescan(const std::wstring& ini, const char* why) {
    const Switches now = ReadSwitches(ini, L"Mods");
    if (now.empty()) return false;
    std::vector<std::pair<std::wstring, int>> flipped;
    {
        std::lock_guard<std::mutex> g(g_livem);
        for (auto& f : g_flags) {
            const long v = LiveFlagNext(*f.v, now.Find(f.wname.c_str()));
            if (InterlockedExchange(f.v, v) != v) flipped.push_back({f.wname, (int)v});
        }
    }
    if (!flipped.empty()) { InterlockedIncrement(&g_gen); RtMarkDirty(); }
    for (auto& fl : flipped) core_log("Core", N3_LOG_INFO, "live: [Mods] %s=%d (%s)", U8(fl.first).c_str(), fl.second, why);
    return true;
}
// Every registered module hears of its flag when that is not what it was last told. Module callbacks run outside the lock.
static void LiveTell() {
    std::vector<LiveMod> tell;
    {
        std::lock_guard<std::mutex> g(g_livem);
        for (auto& m : g_livemods) {
            const LiveFlag* f = FlagOf(m.name.c_str());
            const long v = f ? *f->v : -1, was = m.told;
            if (v == was) continue;
            m.told = v;
            if (was >= 0) tell.push_back(m);
        }
    }
    for (auto& m : tell) CallSetEnabled(m.h, m.name, (int)m.told);
}
static DWORD WINAPI LiveWatcher(LPVOID) {
    const std::wstring ini = EngineIniPath();
    const std::wstring trig = g_rt_dir[0] ? std::wstring(g_rt_dir) + L"Nioh3Runtime.trigger" : L"";
    unsigned long long seen = 0, tried = 0;
    const char* why = nullptr;  // set while a read is due
    unsigned tries = 0, wait = 0;  // of that read without an answer; rounds until the next
    ULONGLONG lastSnap = 0;
    bool wroteOnce = false;
    for (;;) {
        const DWORD w = WaitForSingleObject(g_live_ev, 500);
        const unsigned long long now = IniStamp(ini);  // before the read: a write after it is a new stamp
        if (InterlockedExchange(&g_live_due, 0) && !why) why = "Nioh3Engine.ini is readable again";
        if (w == WAIT_OBJECT_0) why = "mods_changed", wait = 0;
        else if (now && now != seen) why = why ? why : "Nioh3Engine.ini changed on disk", wait = now != tried ? 0 : wait;
        tried = now;
        if (why && !wait--) {
            if (LiveRescan(ini, why)) {
                seen = now;
                why = nullptr;
                tries = wait = 0;
            } else {  // no answer: again in 0.5 s while another program holds the file; else less and less often, up to every 30 s
                wait = IniHeld(ini) ? 0 : (1u << (tries < 6 ? tries++ : 6)) - 1;
                if (wait > 60) wait = 60;
            }
        }
        LiveTell();
        // Real runtime capture (<engine root>\Nioh3Runtime.json): on-demand via trigger file or periodic when dirty.
        if (g_rt_dir[0]) {
            const ULONGLONG t = GetTickCount64();
            bool force = !trig.empty() && GetFileAttributesW(trig.c_str()) != INVALID_FILE_ATTRIBUTES;
            if (force) DeleteFileW(trig.c_str());
            const bool periodic = (!wroteOnce && t - g_start_tick >= 1000) || (g_rt_dirty && t - lastSnap >= 1500);
            if (force || periodic) {
                InterlockedExchange(&g_rt_dirty, 0);
                WriteRuntimeSnap(false);
                lastSnap = t;
                wroteOnce = true;
            }
        }
    }
}
static void LiveStartWatcher() {
    if (g_live_thr || InterlockedExchange(&g_live_thr, 1)) return;
    if (!g_live_ev) g_live_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE t = g_live_ev ? CreateThread(nullptr, 0, LiveWatcher, nullptr, 0, nullptr) : nullptr;
    if (t) CloseHandle(t);
    else core_log("Core", N3_LOG_ERROR, "live: watcher thread failed (%lu); [Mods] changes apply at the next start", GetLastError());
}
// The flag of this name; made with the value `made()` gives when there is none yet. nullptr = not a name.
template <class Made>
static volatile long* FlagFor(const char* name, Made&& made, bool* isNew) {
    *isNew = false;
    if (!name || !*name) return nullptr;
    const std::string key = LowerA(name);
    wchar_t w[128];
    if (!MultiByteToWideChar(CP_UTF8, 0, key.c_str(), -1, w, 128)) return nullptr;
    std::lock_guard<std::mutex> g(g_livem);
    for (auto& f : g_flags) if (f.key == key) return f.v;
    if (!MultiByteToWideChar(CP_UTF8, 0, name, -1, w, 128)) return nullptr;
    const long v = made(w);
    volatile long* out = new long(v);
    g_flags.push_back({key, w, out, v});
    *isNew = true;
    return out;
}
static volatile long* core_mod_flag(const char* name) {
    static volatile long none = 1;
    bool isNew = false;
    const n3svc::Text n(name);
    volatile long* f = FlagFor(n, [](const wchar_t* w) {
        const Switches now = ReadSwitches(EngineIniPath(), L"Mods");
        if (now.empty()) InterlockedExchange(&g_live_due, 1);
        return LiveFlagNext(1, now.Find(w));
    }, &isNew);
    if (f) LiveStartWatcher();
    return f ? f : &none;
}
// Loader only, before it loads a mod (or leaves it out): what it took the switch for, DefaultOn= included. So Core and the loader agree
// also when the ini could not be read or written, and every mod's switch is watched, not only those somebody asked for.
extern "C" __declspec(dllexport) void Nioh3Core_NoteSwitch(const char* name, int on) {
    bool isNew = false;
    const n3svc::Text n(name);
    const long v = on ? 1 : 0;
    volatile long* f = FlagFor(n, [&](const wchar_t*) { return v; }, &isNew);
    if (!f) return;
    if (!isNew) {  // a plugin asked before
        std::lock_guard<std::mutex> g(g_livem);
        for (auto& e : g_flags) if (e.v == f) e.first = v;
        InterlockedExchange(f, v);
    }
    LiveStartWatcher();
}
static void core_mods_changed(void) {
    LiveStartWatcher();
    if (g_live_ev) SetEvent(g_live_ev);
}
static uint32_t core_generation(void) { return (uint32_t)g_gen; }


// ---- v4 tools (spec tools/README-tools.md): service registry + refs, hook ownership ledger, tick, fight context ----
static std::mutex g_svcm, g_ledm, g_tickm, g_ctxm, g_callm;
static n3svc::Registry g_svc;      // guarded by g_svcm
static n3svc::Ledger g_ledger;     // guarded by g_ledm
static std::set<std::string> g_ownerNames;  // interned owner names (stable pointers for hook_owner), guarded by g_ledm
static n3svc::CtxStore g_ctx;      // guarded by g_ctxm
static std::map<std::string, std::set<std::string>> g_svc_callers;  // service lower -> observed caller module names, guarded by g_callm
static volatile uint64_t g_ret_ring[256];  // lock-free fast-path cache for RecordSvcCaller
static void RecordSvcCaller(void* retAddr, const char* svcName);

static uint32_t SvcHdrRead(const void* t, uint32_t* ver) {
    __try { *ver = ((const uint32_t*)t)[1]; return ((const uint32_t*)t)[0]; } __except (EXCEPTION_EXECUTE_HANDLER) { *ver = 0; return 0; }
}
// Every text a caller hands in goes through n3svc::Text before a lock is taken, and results are written after it is free.
static int core_svc_publish(const char* rawName, uint32_t version, const void* table, uint32_t size, const char* rawOwner) {
    const n3svc::Text name(rawName), owner(rawOwner);
    uint32_t hv = 0, hs = table ? SvcHdrRead(table, &hv) : 0;
    int r;
    std::string prev;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        r = g_svc.publish(name, version, table, size, owner, hs, hv);
        if (r == n3svc::kPubTaken) { const char* o = g_svc.owner(name); prev = o ? o : "?"; }
    }
    if (r == n3svc::kPubOk) {
        RtMarkDirty();
        core_log("Core", N3_LOG_INFO, "service '%s' v%u (%u bytes) published by %s", (const char*)name, version, size, (const char*)owner);
    }
    else if (r == n3svc::kPubTaken)
        core_log("Core", N3_LOG_WARN, "service '%s' from %s refused: %s already publishes it", name ? (const char*)name : "?", owner ? (const char*)owner : "?",
                 prev.c_str());
    else if (r != n3svc::kPubSame)
        core_log("Core", N3_LOG_WARN, "service '%s' from %s refused (%d: bad args / size %u / header %u v%u)", name ? (const char*)name : "?",
                 owner ? (const char*)owner : "?", r, size, hs, hv);
    return r > 0 ? 1 : 0;
}
static const void* core_svc_get(const char* rawName, uint32_t minv, uint32_t* size_out) {
    const n3svc::Text name(rawName);
    uint32_t size = 0;
    const void* t;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        t = g_svc.get(name, minv, &size);
    }
    if (size_out) *size_out = size;
    if (t && (const char*)name) RecordSvcCaller(_ReturnAddress(), (const char*)name);
    return t;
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
static int SvcRef(const char* rawName, const char* rawUser, bool add) {
    const n3svc::Text name(rawName), user(rawUser);
    bool ch = false;
    n3svc::Watcher w;
    int r;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        r = add ? g_svc.acquire(name, user, &ch, &w) : g_svc.release(name, user, &ch, &w);
    }
    if (ch) {
        RtMarkDirty();
        core_log("Core", N3_LOG_DEBUG, "service '%s' %s by %s -> %d", (const char*)name, add ? "acquired" : "released", (const char*)user, r);
        SvcTell(name);
    }
    return r;
}
static int core_svc_acquire(const char* name, const char* user) { return SvcRef(name, user, true); }
static int core_svc_release(const char* name, const char* user) { return SvcRef(name, user, false); }
static int core_svc_refs(const char* rawName) {
    const n3svc::Text name(rawName);
    std::lock_guard<std::mutex> g(g_svcm);
    return g_svc.refs(name);
}
static int core_svc_watch(const char* rawName, void (*cb)(void*, int), void* ctx, const char* rawOwner) {
    const n3svc::Text name(rawName), owner(rawOwner);
    int now = 0, r;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        r = g_svc.watch(name, cb, ctx, owner, &now);
    }
    if (!r) {
        core_log("Core", N3_LOG_WARN, "service '%s' watcher from %s refused", name ? (const char*)name : "?", owner ? (const char*)owner : "?");
        return 0;
    }
    SvcTell(name);
    return 1;
}

static int core_hook_claim(uintptr_t site, uint32_t len, const char* rawOwner) {
    const n3svc::Text owner(rawOwner);
    std::string other;
    int r;
    {
        std::lock_guard<std::mutex> g(g_ledm);
        r = g_ledger.claim(site, len, owner, &other);
        if (r == 1) g_ownerNames.insert((const char*)owner);
    }
    const uintptr_t base = core_game_base();
    const unsigned long long rva = site >= base ? (unsigned long long)(site - base) : 0ull;
    if (r == 1) { RtMarkDirty(); core_log("Core", N3_LOG_DEBUG, "hook site +%llX (%u bytes) owned by %s", rva, len, (const char*)owner); }
    else if (r == 0)
        core_log("Core", N3_LOG_WARN, "hook site +%llX (%u bytes): %s refused, %s already owns it (use its service)", rva, len,
                 (const char*)owner, other.c_str());
    else core_log("Core", N3_LOG_WARN, "hook_claim bad args (site %p, len %u, owner %s)", (void*)site, len, owner ? (const char*)owner : "?");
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
static volatile uint64_t g_tick_calls[n3svc::kMaxTicks + 1];  // game-thread call count per handle (uncontended)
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
            g_tick_calls[r.handle] = g_tick_calls[r.handle] + 1;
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
static int core_tick_add(int order, void (*fn)(void*), void* ctx, volatile long* gate, const char* rawOwner) {
    const n3svc::Text owner(rawOwner);
    int h;
    {
        std::lock_guard<std::mutex> g(g_tickm);
        h = g_ticks.add(order, fn, ctx, gate, owner);
        if (h) TickRebuild();
    }
    if (h) RtMarkDirty();
    core_log("Core", h ? N3_LOG_INFO : N3_LOG_WARN, "tick: %s order %d -> handle %d", owner ? (const char*)owner : "?", order, h);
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
    if (r) { RtMarkDirty(); core_log("Core", N3_LOG_INFO, "tick: handle %d removed", handle); }
}
static int core_tick_state(void) { return (int)g_tick_state; }

static void core_ctx_set(const char* rawKey, int64_t v) {
    const n3svc::Text key(rawKey);
    bool ok;
    size_t before = 0, after = 0;
    { std::lock_guard<std::mutex> g(g_ctxm); before = g_ctx.size(); ok = g_ctx.set(key, v); after = g_ctx.size(); }
    if (after != before) RtMarkDirty();
    if (!ok) core_log("Core", N3_LOG_WARN, "ctx_set: bad key '%s'", key ? (const char*)key : "(null)");
}
static int64_t core_ctx_get(const char* rawKey, int64_t def) {
    const n3svc::Text key(rawKey);
    std::lock_guard<std::mutex> g(g_ctxm);
    return g_ctx.get(key, def);
}

static void DropModule(const char* name, const n3svc::Image& img) {
    std::vector<std::string> changed;
    int ticks;
    {
        std::lock_guard<std::mutex> g(g_svcm);
        g_svc.drop(name, img, &changed);
    }
    {
        std::lock_guard<std::mutex> g(g_tickm);
        ticks = g_ticks.drop(name, img);
        if (ticks) TickRebuild();
    }
    std::string list;
    for (auto& n : changed) {
        list += (list.empty() ? "" : ", ") + n;
        SvcTell(n.c_str());
    }
    if (ticks || !changed.empty())
        core_log("Core", N3_LOG_WARN, "%s crashed while it started: its services and ticks are taken back (%s; %d ticks)", name ? name : "?",
                 list.empty() ? "no service" : list.c_str(), ticks);
}
extern "C" __declspec(dllexport) void Nioh3Core_RegisterModule(const wchar_t* name, void* module) {
    if (!name || !module) return;
    const std::wstring n(name);
    std::lock_guard<std::mutex> g(g_livem);
    const LiveFlag* f = FlagOf(n.c_str());
    g_livemods.push_back({n, (HMODULE)module, f ? f->first : -1});  // a flip while its Init ran is told by the watcher
}
// Loader only: this module's Init faulted. It stays in memory (hooks it already placed may run), but nobody gets a service of its half
// finished start any more, its ticks stop and the services it used are let go.
// Left as they are: its hook callbacks and hook claims (its code may already be in those hooks), its shared values, and a service it used
// under another name than its own.
extern "C" __declspec(dllexport) void Nioh3Core_DropModule(const char* rawName, void* module) {
    const n3svc::Text name(rawName);
    n3svc::Image img;
    __try {
        const auto* b = (const uint8_t*)module;
        const auto* nt = b ? (const IMAGE_NT_HEADERS*)(b + ((const IMAGE_DOS_HEADER*)b)->e_lfanew) : nullptr;
        if (nt) { img.lo = (uintptr_t)b; img.hi = img.lo + nt->OptionalHeader.SizeOfImage; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { img = {}; }
    DropModule(name, img);
}

// ---- service "modules" (shared/abi/modules_abi.h): every mod and tool of this install, kept up to date by the loader ----
static std::mutex g_mtm;             // writers only
static n3svc::ModTable g_modtable;   // readers go without a lock
static int32_t ModTableCount(void) { return g_modtable.count(); }
static const N3ModuleInfo* ModTableGet(int32_t i, uint32_t need) { return g_modtable.get(i, need); }
static const N3ModulesApi g_modules_api = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), ModTableCount, ModTableGet};
extern "C" __declspec(dllexport) int Nioh3Core_ModuleAdd(const N3ModuleInfo* entry) {
    N3ModuleInfo* const e = n3svc::ModTable::Copy(entry);
    std::lock_guard<std::mutex> g(g_mtm);
    const int idx = g_modtable.put(e);
    if (idx >= 0) RtMarkDirty();
    return idx;
}
extern "C" __declspec(dllexport) void Nioh3Core_ModuleState(int index, int state, uint32_t code, void* image) {
    std::lock_guard<std::mutex> g(g_mtm);
    g_modtable.set(index, state, code, image);
    RtMarkDirty();
}

// ---- service "combos" (shared/abi/combos_abi.h): the mod combos of the manifests and their switches ----
static std::mutex g_combom;
static n3combotab::Table g_combos;  // guarded by g_combom; a switch itself is read without it
static int ComboModState(const std::string& mod) {
    int best = -1;
    for (int32_t i = 0; i < g_modtable.count(); ++i) {
        const N3ModuleInfo* const m = g_modtable.get(i, sizeof(N3ModuleInfo));
        if (!m || (m->kind != N3MOD_KIND_MOD && m->kind != N3MOD_KIND_PERFORMANCE) || _stricmp(m->name, mod.c_str())) continue;
        if (best < 0 || m->state == N3MOD_LOADED) best = m->state;  // a second folder of the same name does not hide the one that runs
    }
    const volatile long* const on = core_mod_flag(mod.c_str());
    return n3combotab::StateOf(best, !on || *on);
}
static int32_t ComboCount(void) { std::lock_guard<std::mutex> g(g_combom); return g_combos.count(); }
static int32_t ComboGet(int32_t i, N3ComboInfo* out) {
    if (!out || out->size < sizeof(N3ComboInfo)) return 0;
    const n3combotab::Row* r;
    { std::lock_guard<std::mutex> g(g_combom); r = g_combos.row(i); }  // a listed row does not change any more
    if (!r) return 0;
    out->on = r->on != 0;
    out->mod_state = ComboModState(r->mod);
    out->partner_state = ComboModState(r->partner);
    out->mod = r->mod.c_str(); out->partner = r->partner.c_str();
    out->mod_shown = r->modShown.c_str(); out->partner_shown = r->partnerShown.c_str();
    out->text = r->text.c_str();
    return 1;
}
static const volatile long* ComboFlag(const char* a, const char* b) { std::lock_guard<std::mutex> g(g_combom); return g_combos.flag(a, b); }
static int32_t ComboSet(const char* a, const char* b, int32_t on) { std::lock_guard<std::mutex> g(g_combom); return g_combos.set(a, b, on != 0); }
static int32_t ComboSettingCount(void) { std::lock_guard<std::mutex> g(g_combom); return g_combos.settingCount(); }
static int32_t ComboSettingGet(int32_t i, N3ComboSetting* out) {
    if (!out || out->size < sizeof(N3ComboSetting)) return 0;
    const n3combotab::SettingRow* s;
    { std::lock_guard<std::mutex> g(g_combom); s = g_combos.setting(i); }  // does not change any more
    if (!s) return 0;
    out->kind = s->kind; out->def = s->def; out->lo = s->lo; out->hi = s->hi; out->step = s->step;
    out->mod = s->of->mod.c_str(); out->partner = s->of->partner.c_str();
    out->label = s->label.c_str(); out->help = s->help.c_str();
    out->section = s->section.c_str(); out->key = s->key.c_str();
    out->items = s->items.c_str(); out->ini = s->ini.c_str();
    return 1;
}
static const N3CombosApi g_combos_api = {N3_SVC_HDR(N3CombosApi, N3_COMBOS_VERSION), ComboCount, ComboGet, ComboFlag, ComboSet, ComboSettingCount, ComboSettingGet};
extern "C" __declspec(dllexport) int Nioh3Core_ComboAdd(const char* mod, const char* partner, const char* modShown, const char* partnerShown, const char* text) {
    std::lock_guard<std::mutex> g(g_combom);
    return g_combos.add(mod, partner, modShown, partnerShown, text);
}
extern "C" __declspec(dllexport) int Nioh3Core_ComboSettingAdd(const N3ComboSetting* s) {
    std::lock_guard<std::mutex> g(g_combom);
    return s && s->size >= sizeof *s && g_combos.addSetting(*s);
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

// ---- service "start" (shared/abi/start_abi.h): one owner, the keys are Core's
static std::mutex g_startm;
static std::string g_startOwner;
static int32_t StartMay(const char* rawOwner) {
    const n3svc::Text owner(rawOwner);
    if (!owner || !*(const char*)owner) return 0;
    {
        std::lock_guard<std::mutex> g(g_startm);
        if (g_startOwner.empty()) g_startOwner = (const char*)owner;
        if (g_startOwner == (const char*)owner) return 1;
    }
    core_log("Core", N3_LOG_WARN, "start: '%s' refused, another mod works on the game's start", (const char*)owner);
    return 0;
}
static int32_t StartStage(const char* owner, int32_t v) {
    if (!StartMay(owner)) return 0;
    g_api.ctx_set(N3CTX_START_STAGE, v);
    return 1;
}
static int32_t StartWorkerCap(const char* owner, int32_t v) {
    if (!StartMay(owner)) return 0;
    g_api.ctx_set(N3CTX_START_WORKER_CAP, v);
    return 1;
}
static int32_t StartLoaderCap(const char* owner, int32_t v) {
    if (!StartMay(owner)) return 0;
    g_api.ctx_set(N3CTX_START_LOADER_CAP, v);
    return 1;
}
static const N3StartApi g_start_api = {N3_SVC_HDR(N3StartApi, N3_START_VERSION), StartStage, StartWorkerCap, StartLoaderCap};

static void RecordSvcCaller(void* retAddr, const char* svcName) {
    if (!retAddr || !svcName || !*svcName) return;
    uint64_t h = (uint64_t)(uintptr_t)retAddr * 0x9E3779B97F4A7C15ull;
    for (const char* p = svcName; *p; ++p) h = (h ^ (uint64_t)(unsigned char)tolower((unsigned char)*p)) * 0x100000001B3ull;
    if (!h) h = 1;
    const size_t slot = (size_t)(h & 255u);
    if (g_ret_ring[slot] == h) return;  // fast path: already recorded, zero locks
    HMODULE hm = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)retAddr, &hm) || !hm) return;
    std::string modName;
    const int32_t mc = g_modtable.count();
    for (int32_t i = 0; i < mc; ++i) {
        const N3ModuleInfo* m = g_modtable.get(i, sizeof(N3ModuleInfo));
        if (m && m->image == (void*)hm && m->name && *m->name) { modName = m->name; break; }
    }
    if (modName.empty()) {
        char path[MAX_PATH] = {};
        if (GetModuleFileNameA(hm, path, MAX_PATH)) {
            const char* base = strrchr(path, '\\');
            base = base ? base + 1 : path;
            const char* dot = strrchr(base, '.');
            modName = dot ? std::string(base, (size_t)(dot - base)) : std::string(base);
        }
    }
    if (modName.empty()) return;
    const std::string key = n3svc::Lower(svcName);
    bool added = false;
    {
        std::lock_guard<std::mutex> g(g_callm);
        if (g_svc_callers.size() < 256) added = g_svc_callers[key].insert(modName).second;
    }
    g_ret_ring[slot] = h;
    if (added) RtMarkDirty();
}

static void WriteRuntimeSnap(bool exiting) {
    if (!g_rt_dir[0]) return;
    n3rt::Snapshot snap;
    SYSTEMTIME st;
    GetSystemTime(&st);
    char ts[32];
    _snprintf_s(ts, sizeof ts, _TRUNCATE, "%04u-%02u-%02uT%02u:%02u:%02uZ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    snap.captured_utc = ts;
    snap.pid = GetCurrentProcessId();
    const ULONGLONG nowTick = GetTickCount64();
    snap.uptime_ms = nowTick >= g_start_tick ? (uint64_t)(nowTick - g_start_tick) : 0ull;
    const uintptr_t base = core_game_base();
    snap.game_base = (uint64_t)base;
    snap.game_size = (uint64_t)core_game_size();
    snap.ini_generation = (uint32_t)g_gen;
    snap.tick_state = (int)g_tick_state;
    snap.exiting = exiting;

    std::map<std::string, int> flagMap;
    {
        std::lock_guard<std::mutex> g(g_livem);
        for (const auto& f : g_flags) {
            const int v = f.v ? (int)*f.v : 0;
            flagMap[f.key] = v;
            snap.live_flags.push_back({U8(f.wname), v});
        }
    }
    const int32_t mc = g_modtable.count();
    for (int32_t i = 0; i < mc; ++i) {
        const N3ModuleInfo* m = g_modtable.get(i, sizeof(N3ModuleInfo));
        if (!m) continue;
        n3rt::ModRow r;
        r.name = m->name ? m->name : "";
        r.version = m->version ? m->version : "";
        r.file = m->file ? m->file : "";
        r.kind = n3rt::ModKindName(m->kind);
        r.state = n3rt::ModStateName(m->state);
        r.flags = m->flags;
        r.fault_code = m->fault_code;
        r.image = (uint64_t)(uintptr_t)m->image;
        r.file_size = m->file_size;
        const auto it = flagMap.find(LowerA(r.name.c_str()));
        r.live_flag = it == flagMap.end() ? -1 : it->second;
        snap.modules.push_back(std::move(r));
    }
    std::map<std::string, std::set<std::string>> callersCopy;
    {
        std::lock_guard<std::mutex> g(g_callm);
        callersCopy = g_svc_callers;
    }
    {
        std::lock_guard<std::mutex> g(g_svcm);
        for (const auto& kv : g_svc.all()) {
            const auto& sv = kv.second;
            if (!sv.table && sv.users.empty()) continue;
            n3rt::SvcRow r;
            r.name = kv.first;
            r.owner = sv.owner;
            r.version = sv.version;
            r.size = sv.size;
            r.watched = sv.watch.cb != nullptr;
            for (const auto& u : sv.users) r.acquired_by.push_back(u.first);
            const auto cit = callersCopy.find(kv.first);
            if (cit != callersCopy.end())
                for (const auto& c : cit->second) r.called_by.push_back(c);
            snap.services.push_back(std::move(r));
        }
    }
    {
        std::lock_guard<std::mutex> g(g_ledm);
        for (const auto& c : g_ledger.all()) {
            const uint64_t rva = c.lo >= base ? (uint64_t)(c.lo - base) : (uint64_t)c.lo;
            snap.hooks.push_back({rva, (uint32_t)(c.hi - c.lo), c.owner});
        }
    }
    {
        std::lock_guard<std::mutex> g(g_tickm);
        for (const auto& t : g_ticks.ordered()) {
            const bool faulted = t.handle > 0 && t.handle <= n3svc::kMaxTicks && g_tick_fault[t.handle] != 0;
            const bool active = n3svc::TickShouldRun(t.gate, faulted);
            const uint64_t calls = t.handle > 0 && t.handle <= n3svc::kMaxTicks ? g_tick_calls[t.handle] : 0ull;
            snap.ticks.push_back({t.handle, t.order, t.owner, active, faulted, calls});
        }
    }
    {
        std::lock_guard<std::mutex> g(g_combom);
        for (int32_t i = 0; i < g_combos.count(); ++i) {
            const auto* r = g_combos.row(i);
            if (!r) continue;
            snap.combos.push_back({r->mod, r->partner, r->text, r->on != 0, 0, 0});
        }
    }
    for (auto& c : snap.combos) {
        c.mod_state = ComboModState(c.mod);
        c.partner_state = ComboModState(c.partner);
    }
    {
        std::lock_guard<std::mutex> g(g_ctxm);
        for (const auto& kv : g_ctx.all()) snap.ctx.push_back({kv.first, kv.second});
    }
    const std::string body = n3rt::FormatJson(snap);
    const std::wstring dst = std::wstring(g_rt_dir) + L"Nioh3Runtime.json";
    const std::wstring tmp = dst + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    const BOOL ok = WriteFile(f, body.data(), (DWORD)body.size(), &wr, nullptr) && wr == (DWORD)body.size();
    CloseHandle(f);
    if (ok) MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
    else DeleteFileW(tmp.c_str());
}

extern "C" __declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) {
    // %ls in a module's log line: this DLL's own (static) C runtime converts to UTF-8, so a line with a non-ASCII folder is not dropped
    static const char* const loc = setlocale(LC_CTYPE, ".UTF8");
    (void)loc;
    const uint32_t t = CoreTableFor(want, NIOH3_CORE_API_VERSION);
    if (t == 4) {
        static volatile long said;
        if (!InterlockedExchange(&said, 1)) {
            core_log("Core", N3_LOG_INFO, "Core v4: services ready (registry, hook owners, tick, ctx)");
            g_api.svc_publish(N3_MODULES_SVC, N3_MODULES_VERSION, &g_modules_api, sizeof g_modules_api, "Core");
            g_api.svc_publish(N3_COMBOS_SVC, N3_COMBOS_VERSION, &g_combos_api, sizeof g_combos_api, "Core");
            g_api.svc_publish(N3_START_SVC, N3_START_VERSION, &g_start_api, sizeof g_start_api, "Core");
            LiveStartWatcher();
        }
        return &g_api;
    }
    return t == 3 ? &g_api3 : t == 2 ? &g_api2 : nullptr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID ending) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        g_start_tick = GetTickCount64();
        // <engine root>\Nioh3Engine.log: next to the exe (classic) or in Nioh3Engine\ (tidy)
        wchar_t log[MAX_PATH];
        DWORD n = N3P_EngineExeW(log, MAX_PATH);
        wchar_t* s = wcsrchr(log, L'\\');
        if (n && n < MAX_PATH && s && (size_t)(s - log) + 28 < MAX_PATH) {
            const size_t dirLen = (size_t)(s - log) + 1;
            memcpy(g_rt_dir, log, dirLen * sizeof(wchar_t));
            g_rt_dir[dirLen] = 0;
            wcscpy_s(s + 1, MAX_PATH - (size_t)(s + 1 - log), L"Nioh3Engine.log");
        } else {
            log[0] = 0;
            g_rt_dir[0] = 0;
        }
        g_log.Init(log);
    } else if (reason == DLL_PROCESS_DETACH && ending) {  // the game ends (not FreeLibrary)
        WriteRuntimeSnap(true);
        g_log.AtExit();
    }
    return TRUE;
}
