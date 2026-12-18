// main.cpp - Nioh3BossRematch.asi entry: log, ini, coexistence, decrypt wait, site resolution, feature start.
// Coexistence: a named mutex (Local\Nioh3BossRematch.<pid>) keeps a second copy from installing anything; the perf ASI
// (Nioh3EngineFix >= 1.7.41) hooks no boss site, and the only site both may touch (the per-frame call, used by its debug Tour) is
// chained by hooks.cpp whichever loads first (the Tour refuses to install over us; logged by both).
#include "log_keep.h"
#include "common/addon.h"
#include "../shared/gamerva.h"
#include "common/rvas_gen.h"
#include "common/sites_gen.h"
#include "spirit_upgrade.h"
#include "../shared/known_build.h"
#include "common/ini_defaults_gen.h"  // TASK #142228: shipped default changes reach an updated ini
#include "training_mod.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

extern "C" __declspec(dllexport) const char* Nioh3BossRematch_Version() { return ADDON_VERSION; }

namespace addon {
namespace {
wchar_t g_dir[MAX_PATH] = L"", g_root[MAX_PATH] = L"", g_ini[MAX_PATH] = L"", g_logPath[MAX_PATH] = L"";
SRWLOCK g_logLock = SRWLOCK_INIT;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
HMODULE g_self = nullptr;
}  // namespace

// TASK #148001 (human #147989 'talk about soul cores by names, not ids ... logging should already have names tied'): every BR line that
// prints a soul core writes 'core <hex>' (the seal's spawn character id) or 'core item <hex>' (the core's item id). Log() adds the yokai's
// name after that id from Training's name cache (Nioh3Training_SoulCoreNameCached: cache only, any thread, no game reads; Training fills
// it on its game thread from the game's own tables + text). One rule for every line and every core; no name cached yet = the id alone.
static int LogCoreName(unsigned id, int bySpawn, char* out, int cap) {
    using F = int (*)(unsigned, int, char*, int);
    static std::atomic<F> s_f{nullptr};
    static std::atomic<DWORD> s_tried{0};
    F f = s_f.load();
    if (!f) {
        const DWORD now = GetTickCount(), t = s_tried.load();
        if (t && now - t < 5000) return 0;
        s_tried.store(now ? now : 1);
        HMODULE m = TrainingModule();
        f = m ? (F)GetProcAddress(m, "Nioh3Training_SoulCoreNameCached") : nullptr;
        if (!f) return 0;
        s_f.store(f);
    }
    return f(id, bySpawn, out, cap) > 0 && out[0];
}
static bool LogHex(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'); }
static bool LogWord(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
// in: formatted body. out: the same body with ' (Name)' after each 'core [item ][0x]<hex>' whose name is cached. Returns the new length.
int LogNameCores(const char* in, char* out, int cap) {
    int o = 0;
    for (const char* p = in; *p && o < cap - 1;) {
        const bool word = (p[0] == 'c' || p[0] == 'C') && !strncmp(p + 1, "ore", 3) && (p == in || !LogWord(p[-1])) && (p[4] == ' ' || p[4] == '=');
        if (!word) { out[o++] = *p++; continue; }
        const char* q = p + 5;
        int bySpawn = 1;
        if (p[4] == ' ' && !strncmp(q, "item ", 5)) { q += 5; bySpawn = 0; }
        if (!strncmp(q, "0x", 2)) q += 2;
        const char* h = q;
        unsigned v = 0;
        while (LogHex(*q) && q - h < 8) { v = v * 16 + (unsigned)(*q <= '9' ? *q - '0' : *q - 'A' + 10); ++q; }
        while (p < q && o < cap - 1) out[o++] = *p++;  // 'core [item ][0x]<hex>' as is
        char nm[48];
        if (q - h >= 3 && !LogWord(*q) && v && LogCoreName(v, bySpawn, nm, (int)sizeof nm)) {
            const int k = snprintf(out + o, (size_t)(cap - o), " (%s)", nm);
            o = k < 0 ? o : (o + k > cap - 1 ? cap - 1 : o + k);
        }
    }
    out[o] = 0;
    return o;
}

void Log(const char* fmt, ...) {
    char b[2048];
    SYSTEMTIME st;
    GetLocalTime(&st);
    int n = snprintf(b, sizeof(b), "[%02u:%02u:%02u.%03u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    const int pre = n;
    va_list a;
    va_start(a, fmt);
    const int m = vsnprintf(b + n, sizeof(b) - (size_t)n - 3, fmt, a);
    va_end(a);
    n = m < 0 ? n : n + m;
    if (n > (int)sizeof(b) - 3) n = (int)sizeof(b) - 3;
    b[n] = 0;
    if (strstr(b + pre, "core") || strstr(b + pre, "Core")) {  // TASK #148001: soul core names next to their ids
        char t[2048];
        n = pre + LogNameCores(b + pre, t, (int)sizeof(b) - pre - 3);
        memcpy(b + pre, t, (size_t)(n - pre));
    }
    b[n++] = '\r';
    b[n++] = '\n';
    AcquireSRWLockExclusive(&g_logLock);
    if (g_logFile != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(g_logFile, b, (DWORD)n, &w, nullptr);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}
const wchar_t* IniPath() { return g_ini; }
const wchar_t* ModDir() { return g_dir; }
static bool FileThere(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
std::wstring DataPath(const wchar_t* name) {
    const std::wstring own = std::wstring(g_dir) + name;
    if (FileThere(own)) return own;
    const std::wstring root = std::wstring(g_root) + name;
    return FileThere(root) ? root : own;
}
std::wstring SiblingPath(const wchar_t* base, const wchar_t* name) {
    wchar_t p[MAX_PATH];
    if (N3ModFileW(base, name, g_root, p, MAX_PATH) && FileThere(p)) return p;
    return std::wstring(g_root) + name;
}
int IniInt(const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, g_ini); }

bool Copy(void* dst, uint64_t src, size_t n) {
    if (src < 0x10000) return false;
    __try {
        memcpy(dst, (const void*)src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool WrU32(uint64_t a, uint32_t v) { return WrBytes(a, &v, 4); }
bool WrRaw(uint64_t a, const void* src, size_t n) {
    __try {
        memcpy((void*)a, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool WrBytes(uint64_t a, const void* src, size_t n) {
    if (a < 0x10000) return false;
    // pc #56435: try the plain write first. VirtualQuery on a large heap region walks its pages (~ms per call): frequent
    // WrBytes calls cost ~0.8 s per second (52 -> 16 fps). Only a faulting (read-only / code) target takes the slow path.
    if (WrRaw(a, src, n)) return true;
    MEMORY_BASIC_INFORMATION mbi;
    const DWORD rw = PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY;
    DWORD old = 0;
    bool prot = false;
    if (VirtualQuery((void*)a, &mbi, sizeof(mbi)) && !(mbi.Protect & rw)) {
        if (!VirtualProtect((void*)a, n, PAGE_READWRITE, &old)) return false;
        prot = true;
    }
    const bool ok = WrRaw(a, src, n);
    if (prot) VirtualProtect((void*)a, n, old, &old);
    return ok;
}
void Hex(char* out, size_t cap, uint64_t addr, size_t len) {
    uint8_t tmp[0x100];
    if (len > sizeof(tmp)) len = sizeof(tmp);
    if (!Copy(tmp, addr, len)) {
        snprintf(out, cap, "<unreadable>");
        return;
    }
    size_t o = 0;
    for (size_t i = 0; i < len && o + 4 < cap; ++i) o += (size_t)snprintf(out + o, cap - o, i ? " %02X" : "%02X", tmp[i]);
    out[o < cap ? o : cap - 1] = 0;
}

namespace {

void Feature(const char* name, const char* group) {
    const char* why = nullptr;
    if (InstallGroup(group, &why)) Log("%s: group %s installed", name, group);
    else Log("%s: group %s OFF - %s", name, group, why ? why : "?");
}

// One installer and dispatcher for both independently enabled modules.
void SharedPump() {
    keepgear::Tick();
    training::Pump();
    if (rematch::Live()) rematch::Pump();
}

bool StartRematchPump() {
    // Registration precedes every FIGHT installer, including debug logging.
    const bool observing = training::Prepare();
    const bool rematching = IniInt(L"Rematch", L"Enable", 1) != 0 && rematch::Prepare();
    const char* why = nullptr;
    const bool fight = observing && InstallGroup("FIGHT", &why);
    if (observing && !fight) Log("Training entries: off - FIGHT: %s", why ? why : "?");
    if (!fight && !rematching) return false;
    const bool installed = InstallPump(&SharedPump, &why);
    rematch::SetPumpLive(installed && rematching);
    training::SetPumpLive(installed && fight);
    if (!installed) Log("Shared pump: off - %s", why ? why : "?");
    return rematch::Live();
}

// gamerva Verify (logs "game RVAs ...") once the player exists: code is decrypted and the globals are live by then.
DWORD WINAPI VerifyRvas(void*) {
    for (int i = 0; i < 600 && !rematch::PlayerExists(); ++i) Sleep(1000);
    gamerva::Verify();
    return 0;
}

// Init helpers (split #163430)
static __forceinline void InitFeatures(const bool boss, const bool rm, const bool inv) {
    if (boss || rm) {
        Feature("BossLog", "FIGHT");
        Feature("BossLog", "BOSSLOG");
    }
    if (rm) Feature("RematchLog", "RLOG");
    if (inv) Feature("InvLog", "INV");
#if BR_SOULCORE
    if (inv) Feature("InvLog", "SC");
    if (IniInt(L"Spirit", L"FormKey", 0)) bosslog::FormKeyInstall();  // own switch: installs its SC hooks even with InvLog=0
#endif  // BR_SOULCORE
    keepgear::Install();  // site report #7: after every OnEntry group, so a shared slot keeps its handlers
}
DWORD WINAPI Init(void*) {
    const DWORD t0 = GetTickCount();
    const int waitSec = IniInt(L"General", L"DecryptWaitSeconds", 120);
    while (!CodeReady()) {
        if (GetTickCount() - t0 > (DWORD)waitSec * 1000) {
            Log("code did not reach a known state within %d s - resolving anyway (every site is still pattern-checked)", waitSec);
            break;
        }
        Sleep(g_img.knownBuild ? 20 : 250);
    }
    Sleep(200);
    Log("code ready %lu ms after start", GetTickCount() - t0);
    ResolveAll();
    {
        const char* lw = nullptr;
        if (!InstallLerpNodeGuard(&lw)) Log("TimedLerp guard off: %s", lw ? lw : "?");
    }
#if BR_SOULCORE
    // Before any [Spirit] FormKey / SoulCoreForms read: a 1.7.90 ini has no SoulCoreForms key.
    if (const int n = UpgradeAbsentSoulCoreForms(g_ini))
        Log("pre-1.8 ini: SoulCoreForms was absent; wrote FormKey=1 AttackCancel=1 FormHide=4 SealIdleLog=0 SoulCoreForms=1 (%d keys). Other values kept.", n);
#endif  // BR_SOULCORE
    const bool boss = IniInt(L"Debug", L"BossLog", 0) != 0, rm = IniInt(L"Debug", L"RematchLog", 0) != 0, inv = IniInt(L"Debug", L"InvLog", 0) != 0
#if BR_SOULCORE
                     || (IniInt(L"Spirit", L"Body", 0) != 0 || IniInt(L"Spirit", L"FormKey", 0) != 0)  // #54190: FormKey needs MotionReq + 65A8A8  // #54000: the body copy runs from the SC hooks (MotionReq, TenshinInput tick)
#endif  // BR_SOULCORE
        ;
    bosslog::Register(boss, rm, inv);
    const bool live = StartRematchPump();
    InitFeatures(boss, rm, inv);
    if (HANDLE t = CreateThread(nullptr, 0, VerifyRvas, nullptr, 0, nullptr)) CloseHandle(t);
    ui::Start();  // settings remain reachable with Rematch disabled; no rematch hooks are added
    remote::Start();
    Log("ready (%lu ms): BossLog %d, RematchLog %d, InvLog %d, Rematch %s", GetTickCount() - t0, boss, rm, inv, live ? "live" : "off");
    return 0;
}

void Boot() {
    GetModuleFileNameW(g_self, g_dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dir, L'\\')) s[1] = 0;
    GetModuleFileNameW(nullptr, g_root, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_root, L'\\')) s[1] = 0;
    wcscpy_s(g_ini, DataPath(L"Nioh3BossRematch.ini").c_str());  // layout 2 before the installer moves it: the root ini keeps the player's settings
    swprintf_s(g_logPath, L"%sNioh3BossRematch.log", g_dir);
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* en = wcsrchr(exe, L'\\');
    en = en ? en + 1 : exe;
    if (_wcsnicmp(en, L"nioh3", 5) != 0) return;  // ASI loaders can load us into helper processes: do nothing there
    if (!GetPrivateProfileIntW(L"General", L"Enabled", 1, g_ini)) return;
    wchar_t mx[64];
    swprintf_s(mx, L"Local\\Nioh3BossRematch.%lu", GetCurrentProcessId());
    HANDLE m = CreateMutexW(nullptr, TRUE, mx);
    if (!m || GetLastError() == ERROR_ALREADY_EXISTS) return;  // a second copy (renamed ASI): the first one owns every site
    // #139042: keep the previous run as .old, so a crash log survives the next launch (two sweep crashes lost theirs).
    // #146370: never wipe the previous run when .old or the log is held (log_keep.h).
    wchar_t keepNote[MAX_PATH + 96] = {};
    const DWORD logDisp = LogKeepPrevious(g_logPath, keepNote, _countof(keepNote));
    g_logFile = CreateFileW(g_logPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, logDisp, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_logFile != INVALID_HANDLE_VALUE && logDisp == OPEN_ALWAYS) SetFilePointer(g_logFile, 0, nullptr, FILE_END);
    if (keepNote[0]) Log("LogKeep: %ls", keepNote);
    {   // TASK #142228 (human #142225): the updater never rewrites an ini, so carry changed/added shipped defaults in before any setting is read
        const int n = IniDefaultsApply(g_ini, kIniDefaults, INI_DEFAULTS_N, INI_DEFAULTS_REV,
            [](const wchar_t* sec, const wchar_t* key, const wchar_t* from, const wchar_t* to, const char* why) {
                Log("IniDefaults: [%ls] %ls %ls -> %ls (%s)", sec, key, from, to, why);
            });
        if (n > 0) Log("IniDefaults: %d key(s) moved to the shipped defaults (rev %d)", n, INI_DEFAULTS_REV);
    }
    g_img.base = (uintptr_t)GetModuleHandleW(nullptr);
    const auto* dos = (const IMAGE_DOS_HEADER*)g_img.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_img.base + dos->e_lfanew);
    g_img.end = g_img.base + nt->OptionalHeader.SizeOfImage;
    g_img.timestamp = nt->FileHeader.TimeDateStamp;
    g_img.sizeOfImage = nt->OptionalHeader.SizeOfImage;
    // sites.json / rvas.json store v2.02 RVAs as fast-path keys and resolve DLC2 / newer builds via pattern scan.
    // known_build.h targets the latest supported Steam/Steamless exe (DLC2), so only take the v2.02 fast path when
    // the running exe matches sites.json + rvas.json; on DLC2, force pattern scan so Grva/Site resolve shifted RVAs.
    const int buildKind = n3kb_classify(g_img.base);
    static_assert(sites::kKnownTimestamp == gamerva::rvas::kBuildTimestamp &&
                  sites::kKnownSizeOfImage == gamerva::rvas::kBuildSizeOfImage, "sites.json vs rvas.json");
    g_img.knownBuild = (g_img.timestamp == sites::kKnownTimestamp && g_img.sizeOfImage == sites::kKnownSizeOfImage);
    g_img.dlc2 = (!g_img.knownBuild && (buildKind != N3KB_UNKNOWN || g_img.timestamp >= N3KB_DLC2_FIRST_STAMP));  // not N3KB_STAMP: that is the newest known build (3.0.2), 3.0.1 is DLC2 too
    // Grva: identity on v2.02, byte-pattern lookup (rvas.json) on DLC2 / any other build
    gamerva::Init(g_img.base, g_img.knownBuild, Log);
    if (buildKind != N3KB_UNKNOWN && !g_img.knownBuild) Log("known-build (DLC2, kind=%d): resolving sites/RVAs by pattern scan", buildKind);
    const HMODULE perf = N3ModW(L"Nioh3EngineFix");
    Log("Nioh3BossRematch %s (separate add-on; boss logger + rematch). Game %ls, TimeDateStamp 0x%08X, SizeOfImage 0x%X: %s. Nioh3EngineFix.asi %s.",
        ADDON_VERSION, en, g_img.timestamp, g_img.sizeOfImage, g_img.knownBuild ? "known build v2.02 (fast path)" : (buildKind != N3KB_UNKNOWN ? "known build DLC2 (pattern scan)" : "UNKNOWN build - every site by pattern scan"),
        perf ? "loaded (no shared boss sites)" : "not loaded (fine)");
    if (HANDLE t = CreateThread(nullptr, 0, Init, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace
}  // namespace addon

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        addon::g_self = h;
        addon::Boot();
    }
    return TRUE;
}
