// Nioh3ColorFilters.dll (TASK #196173; audit crossmod #1 / #3 / #7). Color Filters owns the color filter: its settings ([Look] in its
// own Nioh3ColorFilters.ini, moved once out of Nioh3EngineFix.ini), its page ("page.ColorFilters": Display Overlays > Color Filter, the
// same place and rows as 2.0.27), the grade math (common/colorgrade_calc.h) and the drawer (cf_look.cpp): the game's LUT composite
// PSOs get a graded twin through the Pso tool's service ("pso", shared/abi/pso_abi.h), so the filter works with any other mod off.
// It still publishes the "colorfilters" service (shared/abi/colorfilters_abi.h: the saved look and a generation every change bumps).
// This DLL patches no game code and calls no other mod; the mod menu only hosts the tab.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../shared/loader_ctx.h"
#include "../shared/abi/colorfilters_abi.h"
#include "../shared/abi/pso_abi.h"
#include "../shared/page_kit.h"
#include "cf_settings_calc.h"
#include "cf_look.h"
#include "../shared/n3abort.h"

namespace {

const Nioh3CoreApi* g_core = nullptr;
volatile long* g_flag = nullptr;  // Core [Mods] ColorFilters (null = no v3 Core: on)
char g_dir[MAX_PATH] = "";        // this DLL's folder, trailing backslash
char g_ini[MAX_PATH] = "";        // Nioh3ColorFilters.ini
SRWLOCK g_lock = SRWLOCK_INIT;
colorgrade::Settings g_saved;     // guarded by g_lock
int g_live = 0;                   // [Look] Live
bool g_lastOn = true;             // the flag the generation was last bumped for
volatile LONG g_gen = 1;
FILETIME g_iniTime{};             // last write time this DLL has seen (its own writes included)
char g_note[200] = "";            // the last change's note (shown in the footer of that row)
int g_noteRow = -1;

void Log(const char* fmt, ...) {
    if (!g_core || !g_core->log) return;
    char b[512];
    va_list a;
    va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    g_core->log("ColorFilters", N3_LOG_INFO, "%s", b);
}

bool On() { return !g_flag || *g_flag != 0; }

FILETIME IniTime() {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExA(g_ini, GetFileExInfoStandard, &d)) return FILETIME{};
    return d.ftLastWriteTime;
}

colorgrade::Settings ReadIni(int* live) {
    GetPrivateProfileStringA(nullptr, nullptr, nullptr, nullptr, 0, g_ini);  // drop a cached profile view (Mod Forge writes)
    colorgrade::Settings s;
    for (int k = 0; k < cfrows::kRowN; ++k) *cfrows::Field(s, k) = (int)GetPrivateProfileIntA("Look", cfrows::kKeys[k], 0, g_ini);
    if (live) *live = (int)GetPrivateProfileIntA("Look", "Live", 0, g_ini) != 0;
    return colorgrade::Sanitize(s);
}

void Bump(const char* why) {
    const LONG g = InterlockedIncrement(&g_gen);
    Log("look generation %ld (%s)", (long)g, why);
}

bool Armed() {
    return NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get && g_core->ctx_get(N3CTX_LOOK_ARMED, 0) == 1;
}

// The Pso tool's word on the command-list hook the filter is drawn through (no tool / an older one: NONE).
int64_t Binds() {
    return NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get ? g_core->ctx_get(N3CTX_PSO_LIST_BINDS, N3PSO_BINDS_NONE) : N3PSO_BINDS_NONE;
}

// ---- service ----------------------------------------------------------------------------------------------------------------
colorgrade::Settings FromCf(const N3CfSettings& c) {
    colorgrade::Settings s;
    s.filter = c.filter; s.saturation = c.saturation; s.contrast = c.contrast;
    s.brightness = c.brightness; s.warmth = c.warmth; s.sharpen = c.sharpen;
    return s;
}
N3CfSettings ToCf(const colorgrade::Settings& s) {
    N3CfSettings c{s.filter, s.saturation, s.contrast, s.brightness, s.warmth, s.sharpen};
    return c;
}
uint32_t SvcCurrent(N3CfSettings* out, int32_t* live) {
    const bool on = On();
    AcquireSRWLockExclusive(&g_lock);
    if (on != g_lastOn) { g_lastOn = on; InterlockedIncrement(&g_gen); }  // the mod turned on / off: the drawer re-reads
    const colorgrade::Settings eff = cfrows::Effective(g_saved, on);
    const int lv = g_live;
    const uint32_t gen = (uint32_t)g_gen;
    ReleaseSRWLockExclusive(&g_lock);
    if (out) *out = ToCf(eff);
    if (live) *live = lv;
    return gen;
}
int32_t SvcActive(const N3CfSettings* s) { return colorgrade::Active(s ? FromCf(*s) : colorgrade::Settings{}) ? 1 : 0; }
void SvcSanitize(N3CfSettings* s) {
    if (s) *s = ToCf(colorgrade::Sanitize(FromCf(*s)));
}
void SvcResolve(const N3CfSettings* s, N3CfGrade* out) {
    if (!out) return;
    const colorgrade::Grade g = colorgrade::Resolve(s ? FromCf(*s) : colorgrade::Settings{});
    out->sat = g.sat; out->contrast = g.contrast; out->bright = g.bright; out->warm = g.warm; out->black = g.black;
    for (int i = 0; i < 3; ++i) { out->shadow[i] = g.shadow[i]; out->highlight[i] = g.highlight[i]; }
}
const N3ColorFiltersApi kApi = {
    N3_SVC_HDR(N3ColorFiltersApi, N3_COLORFILTERS_VERSION),
    colorgrade::kFilterCount,
    0,
    colorgrade::kFilterNames,
    SvcCurrent,
    SvcActive,
    SvcSanitize,
    SvcResolve,
};

// ---- page "page.ColorFilters" -----------------------------------------------------------------------------------------------
constexpr uint32_t kGray = 0x0098A3AAu, kYellow = 0x0067B5E5u;  // mod menu cGray / cYellow without alpha
N3Pk g_kit;

void PgRows(N3Pk* pk, int, N3PkSink* s) {
    AcquireSRWLockShared(&g_lock);
    const colorgrade::Settings st = g_saved;
    ReleaseSRWLockShared(&g_lock);
    const int64_t binds = Binds();
    n3pk_title(s, "Color Filter");
    for (int k = 0; k < cfrows::kRowN; ++k) {
        char t[40];
        if (k == cfrows::kFilter) cfrows::FilterText(st, binds, t, sizeof t);
        else cfrows::ValueText(st, k, t, sizeof t);
        n3pk_row_vc(s, k, kGray, cfrows::kLabels[k], t, cfrows::Value(st, k) ? kYellow : kGray);
    }
    n3pk_reset_row(s, pk, 0);
}
void PgAct(N3Pk*, int, int k, uint32_t a) {
    if (a != N3PG_LEFT && a != N3PG_RIGHT && a != N3PG_ACCEPT) return;
    if (k < 0 || k >= cfrows::kRowN) return;
    const int dir = a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0;
    AcquireSRWLockExclusive(&g_lock);
    const colorgrade::Settings st = cfrows::Step(g_saved, k, dir);
    g_saved = st;
    char buf[16];
    snprintf(buf, sizeof buf, "%d", cfrows::Value(st, k));
    WritePrivateProfileStringA("Look", cfrows::kKeys[k], buf, g_ini);
    g_iniTime = IniTime();  // our own write: the watcher does not count it again
    ReleaseSRWLockExclusive(&g_lock);
    cfrows::ChangeNote(st, Armed(), g_note, sizeof g_note);
    g_noteRow = k;
    Bump("page");
    Log("Look row %d -> %d", k, cfrows::Value(st, k));
}
const char* PgHelp(N3Pk*, int, int k) {
    static char out[240];
    if (k < 0 || k >= cfrows::kRowN) return "";
    AcquireSRWLockShared(&g_lock);
    const colorgrade::Settings st = g_saved;
    ReleaseSRWLockShared(&g_lock);
    if (const char* why = cfrows::Blocked(st, Binds())) return why;
    snprintf(out, sizeof out, "%s %s", cfrows::What(k), g_noteRow == k && g_note[0] ? g_note : cfrows::How(Armed()));
    return out;
}
// Reset to defaults (shared/abi/reset_abi.h): every row back to the game's own picture.
int32_t RsDiffer(int32_t page) {
    if (page) return -1;
    AcquireSRWLockShared(&g_lock);
    const colorgrade::Settings st = g_saved;
    ReleaseSRWLockShared(&g_lock);
    int n = 0;
    for (int k = 0; k < cfrows::kRowN; ++k) n += cfrows::Value(st, k) != 0;
    return n;
}
int32_t RsReset(int32_t) {
    int failed = 0;
    AcquireSRWLockExclusive(&g_lock);
    for (int k = 0; k < cfrows::kRowN; ++k)
        if (cfrows::Value(g_saved, k) && !WritePrivateProfileStringA("Look", cfrows::kKeys[k], "0", g_ini)) ++failed;
    g_saved = colorgrade::Settings{};
    g_iniTime = IniTime();
    ReleaseSRWLockExclusive(&g_lock);
    g_noteRow = -1;
    Bump("reset");
    return failed;
}
const N3ResetOwner kReset = {sizeof kReset, N3RESET_F_HARMLESS, "ColorFilters", "Color Filter", nullptr, RsDiffer, RsReset, nullptr};
const N3PkDef kPgDef = {PgRows, PgAct, PgHelp, 1};
N3PK_PROVIDER(CfPages, g_kit, "ColorFilters", "Color Filter")

// Mod Forge writes [Look] while the game runs: re-read the ini when its write time moves (2.0.27: EngineFix's Shrine reload).
DWORD WINAPI Watch(void*) {
    for (;;) {
        Sleep(500);
        const FILETIME t = IniTime();
        AcquireSRWLockShared(&g_lock);
        const bool same = CompareFileTime(&t, &g_iniTime) == 0;
        ReleaseSRWLockShared(&g_lock);
        if (same) continue;
        int live = 0;
        const colorgrade::Settings s = ReadIni(&live);
        AcquireSRWLockExclusive(&g_lock);
        const bool changed = !cfrows::Same(s, g_saved);
        g_saved = s;
        g_live = live;
        g_iniTime = t;
        ReleaseSRWLockExclusive(&g_lock);
        if (changed) Bump("ini changed on disk");
    }
}

}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "ColorFilters", NULL);
    g_core = api;
    HMODULE self = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&Nioh3Mod_Init), &self))
        GetModuleFileNameA(self, g_dir, MAX_PATH);
    if (char* s = strrchr(g_dir, '\\')) s[1] = 0;
    snprintf(g_ini, sizeof g_ini, "%sNioh3ColorFilters.ini", g_dir);
    if (NIOH3_CORE_HAS_V3(api) && api->mod_flag) g_flag = api->mod_flag("ColorFilters");
    g_saved = ReadIni(&g_live);
    g_iniTime = IniTime();
    g_lastOn = On();
    const colorgrade::Settings c = g_saved;
    Log("color filter %s (saturation %+d, contrast %+d, brightness %+d, warmth %+d, sharpen %d)%s", colorgrade::kFilterNames[c.filter],
        c.saturation, c.contrast, c.brightness, c.warmth, c.sharpen, g_live ? ", [Look] Live = 1" : "");
    n3pk_init(&g_kit, &kPgDef);
    if (!N3ResetStart(&g_kit.reset, api, &kReset)) Log(N3_RESET_NONE);
    if (NIOH3_CORE_HAS_V4(api) && api->svc_publish) {
        const int a = api->svc_publish(N3_COLORFILTERS_SVC, N3_COLORFILTERS_VERSION, &kApi, (uint32_t)sizeof kApi, "ColorFilters");
        const int b = api->svc_publish("page.ColorFilters", N3PAGES_VERSION, &CfPages_provider, (uint32_t)sizeof CfPages_provider, "ColorFilters");
        Log("published %s v%d (%s), page.ColorFilters (%s)", N3_COLORFILTERS_SVC, N3_COLORFILTERS_VERSION, a ? "ok" : "REFUSED", b ? "ok" : "REFUSED");
    } else {
        Log("no Core v4: no service, no page this session (the filter stays off)");
    }
    if (HANDLE h = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr)) CloseHandle(h);
    cflook::Start(api, &SvcCurrent, &Log);  // the drawer: arms on the Pso tool when [Look] Live = 1 or the look is on
    if (NIOH3_CORE_HAS_V4(api) && api->ctx_set) api->ctx_set(N3CTX_LOADER_READY "ColorFilters", 1);  // it sees every pipeline from the first on
    return 7;
}

// Core's live on/off: the drawer sees the change through current() (Off while the flag is 0).
extern "C" __declspec(dllexport) void Nioh3Mod_SetEnabled(int on) {
    Log("turned %s", on ? "on" : "off");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
