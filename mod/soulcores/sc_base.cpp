// sc_base.cpp - Nioh3SoulCores: log, ini, memory helpers, the game image and the Core link of the form code (tools plan S25).
// The same helpers Boss Rematch's main.cpp gives its own code; this DLL has its own copies (one DLL never calls into another's).
#include "sc_addon.h"
#include "sc_ini_migrate_io.h"
#include "sc_menu.h"  // ScSwapExport
#include "sc_ini_shipped.h"
#include "sc_ini_defaults.h"
#include "sc_rvas_gen.h"
#include "sc_sites_gen.h"
#include "../shared/known_build.h"
#include "../n3engine/src/core_api.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

extern "C" void ScLogLine(const char* line);  // soulcores.cpp: Nioh3SoulCores.log (mod_base.h writer)

namespace addon {

Image g_img;

namespace {
wchar_t g_dir[MAX_PATH] = L"", g_ini[MAX_PATH] = L"";
const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;
}  // namespace

// TASK #148001 (human #147989 'talk about soul cores by names, not ids ... logging should already have names tied'): every Soul Cores
// line that prints a soul core writes 'core <hex>' (the seal's spawn character id) or 'core item <hex>' (the core's item id). Log() adds
// the yokai's name after that id from the name cache (SoulCoreNameCached, this DLL's swap code: cache only, any thread, no game reads;
// filled on the game thread from the game's own tables + text). One rule for every line and every core; no name cached yet = the id alone.
// Moved from Boss Rematch main.cpp with the form code (S25).
static int LogCoreName(unsigned id, int bySpawn, char* out, int cap) {
    using F = int (*)(unsigned, int, char*, int);
    static std::atomic<F> s_f{nullptr};
    static std::atomic<DWORD> s_tried{0};
    F f = s_f.load();
    if (!f) {
        const DWORD now = GetTickCount(), t = s_tried.load();
        if (t && now - t < 5000) return 0;
        s_tried.store(now ? now : 1);
        f = (F)ScSwapExport("SoulCoreNameCached");  // this DLL's own name cache (soulcores.cpp), not Training's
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
    va_list a;
    va_start(a, fmt);
    const int m = vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    if (m < 0) return;
    if (strstr(b, "core") || strstr(b, "Core")) {  // TASK #148001: soul core names next to their ids
        char t[2048];
        LogNameCores(b, t, (int)sizeof t);
        ScLogLine(t);
        return;
    }
    ScLogLine(b);
}
const wchar_t* IniPath() { return g_ini; }
const wchar_t* ModDir() { return g_dir; }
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
static bool WrRaw(uint64_t a, const void* src, size_t n) {
    __try {
        memcpy((void*)a, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool WrBytes(uint64_t a, const void* src, size_t n) {
    if (a < 0x10000) return false;
    // pc #56435: the plain write first (VirtualQuery on a large heap region walks its pages); only a faulting target takes the slow path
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

// ---- Core v4 link ----
int HookClaim(uintptr_t site, uint32_t len, const char* what) {
    if (!g_core || !NIOH3_CORE_HAS_V4(g_core) || !g_core->hook_claim) return 1;  // no ledger on this install: nobody else asks either
    if (g_core->hook_claim(site, len, "SoulCores")) return 1;
    const char* owner = g_core->hook_owner ? g_core->hook_owner(site) : nullptr;
    char f[160];
    snprintf(f, sizeof f, "%s (bytes held by %s)", what ? what : "hook", owner ? owner : "another mod");
    PSkip_Off("SoulCores", f, nullptr);  // one Report line per capability; the rest of Soul Cores keeps working
    Log("Hook: %s +%llX not patched: %s holds those bytes (Core hook ledger)", what ? what : "?", (unsigned long long)(site - g_img.base),
        owner ? owner : "another mod");
    return 0;
}
bool ModOn() { return !g_flag || *g_flag != 0; }

namespace fight {
double Now() {
    static const LARGE_INTEGER f0 = [] {
        LARGE_INTEGER x;
        QueryPerformanceCounter(&x);
        return x;
    }();
    static const double sec = [] {
        LARGE_INTEGER fq;
        QueryPerformanceFrequency(&fq);
        return 1.0 / (double)fq.QuadPart;
    }();
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (double)(q.QuadPart - f0.QuadPart) * sec;
}
}  // namespace fight

// ---- the one-time ini move out of Nioh3BossRematch.ini (sc_ini_migrate_calc.h) ----
// Nioh3BossRematch.ini: Mods\BossRematch\ (layout 2), else the game root (layout 1 / not moved yet)
static bool BrIniPath(const wchar_t* root, wchar_t* out, DWORD cap) {
    wchar_t p[MAX_PATH];
    if (N3ModFileW(L"Nioh3BossRematch", L"Nioh3BossRematch.ini", root, p, MAX_PATH) && FileThere(p)) { wcsncpy_s(out, cap, p, _TRUNCATE); return true; }
    swprintf_s(p, L"%sMods\\BossRematch\\Nioh3BossRematch.ini", root);
    if (FileThere(p)) { wcsncpy_s(out, cap, p, _TRUNCATE); return true; }
    swprintf_s(p, L"%sNioh3BossRematch.ini", root);
    if (FileThere(p)) { wcsncpy_s(out, cap, p, _TRUNCATE); return true; }
    return false;
}
// Nioh3Training.ini (the crouch cancel trainer's settings before S25): Mods\Training\ (layout 2), else the game root
static bool TrIniPath(const wchar_t* root, wchar_t* out, DWORD cap) {
    wchar_t p[MAX_PATH];
    if (N3ModFileW(L"Nioh3Training", L"Nioh3Training.ini", root, p, MAX_PATH) && FileThere(p)) { wcsncpy_s(out, cap, p, _TRUNCATE); return true; }
    swprintf_s(p, L"%sMods\\Training\\Nioh3Training.ini", root);
    if (FileThere(p)) { wcsncpy_s(out, cap, p, _TRUNCATE); return true; }
    swprintf_s(p, L"%sNioh3Training.ini", root);
    if (FileThere(p)) { wcsncpy_s(out, cap, p, _TRUNCATE); return true; }
    return false;
}
// DllMain: paths, the image, Grva. root = the game folder (trailing backslash added here).
void ScBaseInit(HMODULE self) {
    GetModuleFileNameW(self, g_dir, MAX_PATH);
    if (wchar_t* s = wcsrchr(g_dir, L'\\')) s[1] = 0;
    swprintf_s(g_ini, L"%sNioh3SoulCores.ini", g_dir);
    g_img.base = (uintptr_t)GetModuleHandleW(nullptr);
    const auto* dos = (const IMAGE_DOS_HEADER*)g_img.base;
    const auto* nt = (const IMAGE_NT_HEADERS64*)(g_img.base + dos->e_lfanew);
    g_img.end = g_img.base + nt->OptionalHeader.SizeOfImage;
    g_img.timestamp = nt->FileHeader.TimeDateStamp;
    g_img.sizeOfImage = nt->OptionalHeader.SizeOfImage;
    static_assert(sites::kKnownTimestamp == gamerva::rvas::kBuildTimestamp && sites::kKnownSizeOfImage == gamerva::rvas::kBuildSizeOfImage,
                  "sites.json vs sc rvas.json");
    const int buildKind = n3kb_classify(g_img.base);
    g_img.knownBuild = (g_img.timestamp == sites::kKnownTimestamp && g_img.sizeOfImage == sites::kKnownSizeOfImage);
    g_img.dlc2 = (!g_img.knownBuild && (buildKind != N3KB_UNKNOWN || g_img.timestamp >= N3KB_DLC2_FIRST_STAMP));
    gamerva::Init(g_img.base, g_img.knownBuild, Log);  // Grva: identity on v2.02, byte pattern (sc rvas.json) on any other build
}

// Before any setting is read: the one-time move out of Nioh3BossRematch.ini, then the shipped-default table.
void ScIniInit() {
    wchar_t root[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, root, MAX_PATH);
    if (wchar_t* s = wcsrchr(root, L'\\')) s[1] = 0;
    wchar_t br[MAX_PATH] = L"";
    const bool haveBr = BrIniPath(root, br, MAX_PATH);
    const int plan = sc_mig_plan(FileThere(g_ini), haveBr && sc_mig_br_has(SectionKeyCount(L"Spirit", br)));
    if (plan == SC_MIG_COPY) {
        const int n = MigrateFromBr(br, g_ini);
        Log("Ini: Nioh3SoulCores.ini created from %ls (%d soul core sections / keys copied; that file keeps them, unused)", br, n);
    } else if (plan == SC_MIG_DEFAULTS) {
        Log("Ini: Nioh3SoulCores.ini %s with the shipped defaults (no Boss Rematch ini with soul core settings)",
            WriteShipped(g_ini, kScShippedIni, (DWORD)(sizeof kScShippedIni - 1)) ? "written" : "could NOT be written");
    }
    // the crouch cancel trainer is Soul Cores' (S25): its settings come over once from Nioh3Training.ini
    wchar_t tr[MAX_PATH] = L"";
    const bool haveTr = TrIniPath(root, tr, MAX_PATH);
    const int ccPlan = sc_cc_mig_plan(CcMigrated(g_ini), haveTr ? CcTrainingKeyCount(tr) : 0);
    if (ccPlan != SC_CC_MIG_NONE) {
        const int k = MigrateCcFromTraining(ccPlan == SC_CC_MIG_COPY ? tr : nullptr, g_ini);
        if (k > 0) Log("Ini: crouch cancel settings taken over from %ls (%d keys; that file keeps them, unused here)", tr, k);
    }
    const int n = IniDefaultsApply(g_ini, kScIniDefaults, SC_INI_DEFAULTS_N, SC_INI_DEFAULTS_REV,
        [](const wchar_t* sec, const wchar_t* key, const wchar_t* from, const wchar_t* to, const char* why) {
            Log("IniDefaults: [%ls] %ls %ls -> %ls (%s)", sec, key, from, to, why);
        });
    if (n > 0) Log("IniDefaults: %d key(s) moved to the shipped defaults (rev %d)", n, SC_INI_DEFAULTS_REV);
}

void ScSetCore(const Nioh3CoreApi* core) {
    g_core = NIOH3_CORE_HAS_V3(core) ? core : nullptr;
    if (g_core && g_core->mod_flag) g_flag = g_core->mod_flag("SoulCores");
}
const Nioh3CoreApi* ScCore() { return g_core; }

}  // namespace addon
