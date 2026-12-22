// main.cpp - Nioh3BossRematch.asi entry: log, ini, coexistence, decrypt wait, site resolution, feature start.
// Coexistence: a named mutex (Local\Nioh3BossRematch.<pid>) keeps a second copy from installing anything; the perf ASI
// (Nioh3EngineFix >= 1.7.41) hooks no boss site, and the only site both may touch (the per-frame call, used by its debug Tour) is
// chained by hooks.cpp whichever loads first (the Tour refuses to install over us; logged by both).
#include "../common/engine_paths.h"  // our own files: engine root / Mods folder in either layout
#include "log_keep.h"
#include "common/addon.h"
#include "../shared/gamerva.h"
#include "common/rvas_gen.h"
#include "common/sites_gen.h"
#include "../shared/known_build.h"
#include "../shared/freeze_guard.h"
#include "../shared/n3abort.h"
#include "common/ini_defaults_gen.h"  // TASK #142228: shipped default changes reach an updated ini
#include "menu/menu_rules_calc.h"  // B8: [General] Enabled moves onto the Mods page

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include "../common/n3logtag.h"  // 2.0.28: [mod][level][area] log line tags
#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)

extern "C" __declspec(dllexport) const char* Nioh3BossRematch_Version() { return ADDON_VERSION; }

namespace addon {
namespace {
wchar_t g_dir[MAX_PATH] = L"", g_root[MAX_PATH] = L"", g_ini[MAX_PATH] = L"", g_logPath[MAX_PATH] = L"";
SRWLOCK g_logLock = SRWLOCK_INIT;
HANDLE g_logFile = INVALID_HANDLE_VALUE;
HMODULE g_self = nullptr;
}  // namespace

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
    {  // 2.0.28 log tags: "[HH:MM:SS.mmm] [bossrematch][level][area] msg" (../common/n3logtag.h, default area rush)
        const char* msg = b + pre;
        char tag[64];
        const int tl = n3lt_prefix(tag, (int)sizeof tag, "bossrematch", 5, N3L_KEYWORD, &msg, nullptr);
        int body = n - (int)(msg - b);
        if (pre + tl + body > (int)sizeof(b) - 3) body = (int)sizeof(b) - 3 - pre - tl;
        if (body < 0) body = 0;
        memmove(b + pre + tl, msg, (size_t)body);
        memcpy(b + pre, tag, (size_t)tl);
        n = pre + tl + body;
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
    // the whole slow path under the guard: another patcher must not lock or unlock the page between the query and the write
    const codepatch::FreezeGuard guard;
    if (!guard) return false;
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
    const bool rematching = rematch::Prepare();  // B8 (audit M20): no [Rematch] Enable: the Mods page entry is the only on/off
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
    const bool boss = IniInt(L"Debug", L"BossLog", 0) != 0, rm = IniInt(L"Debug", L"RematchLog", 0) != 0, inv = IniInt(L"Debug", L"InvLog", 0) != 0;
    bosslog::Register(boss, rm, inv);
    const bool live = StartRematchPump();
    InitFeatures(boss, rm, inv);
    if (HANDLE t = CreateThread(nullptr, 0, VerifyRvas, nullptr, 0, nullptr)) CloseHandle(t);
    ui::Start();  // settings remain reachable with Rematch disabled; no rematch hooks are added
    remote::Start();
    Log("ready (%lu ms): BossLog %d, RematchLog %d, InvLog %d, Rematch %s", GetTickCount() - t0, boss, rm, inv, live ? "live" : "off");
    rematch::LogPartners();  // waits: keep it last
    return 0;
}

void Boot() {
    GetModuleFileNameW(g_self, g_dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dir, L'\\')) s[1] = 0;
    N3P_EngineExeW(g_root, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_root, L'\\')) s[1] = 0;
    wcscpy_s(g_ini, DataPath(L"Nioh3BossRematch.ini").c_str());  // layout 2 before the installer moves it: the root ini keeps the player's settings
    swprintf_s(g_logPath, L"%sNioh3BossRematch.log", g_dir);
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* en = wcsrchr(exe, L'\\');
    en = en ? en + 1 : exe;
    if (_wcsnicmp(en, L"nioh3", 5) != 0) return;  // ASI loaders can load us into helper processes: do nothing there
    {   // B8 (audit M20): the in-game Mods page entry ([Mods] BossRematch in Nioh3Engine.ini, = Mod Forge) is the only on/off. A player
        // who had the old [General] Enabled = 0 keeps Boss Rematch off: it moves onto the Mods page once and the old key is removed.
        const int genEnabled = (int)GetPrivateProfileIntW(L"General", L"Enabled", (UINT)-1, g_ini);
        if (brmenu::MoveGeneralOff(genEnabled)) {
            WritePrivateProfileStringW(L"Mods", L"BossRematch", L"0", (std::wstring(g_root) + L"Nioh3Engine.ini").c_str());
            WritePrivateProfileStringW(L"General", L"Enabled", nullptr, g_ini);
            return;  // off this session too, as it was
        }
    }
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
    Log("Nioh3BossRematch %s (separate add-on; boss logger + rematch). Game %ls, TimeDateStamp 0x%08X, SizeOfImage 0x%X: %s.",
        ADDON_VERSION, en, g_img.timestamp, g_img.sizeOfImage, g_img.knownBuild ? "known build v2.02 (fast path)" : (buildKind != N3KB_UNKNOWN ? "known build DLC2 (pattern scan)" : "UNKNOWN build - every site by pattern scan"));
    if (HANDLE t = CreateThread(nullptr, 0, Init, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace
}  // namespace addon

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        addon::g_self = h;
        N3Abort_Install(nullptr, "BossRematch");
        addon::Boot();
    }
    return TRUE;
}
