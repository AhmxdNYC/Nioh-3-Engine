/* fake_core.c - stand-in Core.dll (API v4) for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py): the service registry
   (svc_publish / svc_get), per-name live flags (mod_flag, fake_core_set_flag) and the module finder. Enough for EngineFix's
   Page Provider host (menu_rematch_host.h) and the providers in fake_stylemeter.c / fake_extraweapons.c. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/combos_abi.h"
static struct { char name[64]; const void* t; uint32_t v, sz; } reg[32];
static int nreg;
static struct { char name[64]; volatile long v; } flags[64];
static int nflags;
static int Publish(const char* name, uint32_t v, const void* t, uint32_t sz, const char* owner) {
    int i;
    (void)owner;
    if (!name || !t || sz < 8) return 0;
    for (i = 0; i < nreg; ++i) if (!strcmp(reg[i].name, name)) return reg[i].t == t;
    if (nreg >= 32) return 0;
    snprintf(reg[nreg].name, sizeof reg[nreg].name, "%s", name); reg[nreg].t = t; reg[nreg].v = v; reg[nreg].sz = sz; ++nreg;
    return 1;
}
static const void* Get(const char* name, uint32_t minv, uint32_t* sz) {
    int i;
    for (i = 0; name && i < nreg; ++i)
        if (!strcmp(reg[i].name, name) && reg[i].v >= minv) { if (sz) *sz = reg[i].sz; return reg[i].t; }
    return NULL;
}
static volatile long* Flag(const char* name) {
    int i;
    if (!name || !name[0]) return NULL;
    for (i = 0; i < nflags; ++i) if (!_stricmp(flags[i].name, name)) return &flags[i].v;
    if (nflags >= 64) return NULL;
    snprintf(flags[nflags].name, sizeof flags[nflags].name, "%s", name); flags[nflags].v = 1;
    return &flags[nflags++].v;
}
__declspec(dllexport) void fake_core_set_flag(const char* name, int v) { volatile long* f = Flag(name); if (f) *f = v; }
__declspec(dllexport) void fake_core_unpublish(const char* name) {
    int i;
    for (i = 0; i < nreg; ++i) if (!strcmp(reg[i].name, name)) { reg[i] = reg[--nreg]; return; }
}
static struct { char k[48]; int64_t v; } ctx[32];
static int nctx;
static void CtxSet(const char* k, int64_t v) {
    int i;
    for (i = 0; i < nctx; ++i) if (!strcmp(ctx[i].k, k)) { ctx[i].v = v; return; }
    if (nctx < 32) { snprintf(ctx[nctx].k, sizeof ctx[nctx].k, "%s", k); ctx[nctx++].v = v; }
}
static int64_t CtxGet(const char* k, int64_t def) {
    int i;
    for (i = 0; i < nctx; ++i) if (!strcmp(ctx[i].k, k)) return ctx[i].v;
    return def;
}
static void* Module(const wchar_t* base) { wchar_t b[MAX_PATH]; _snwprintf(b, MAX_PATH, L"%s.dll", base); return GetModuleHandleW(b); }
static void Lg(const char* tag, int lvl, const char* fmt, ...) { (void)tag; (void)lvl; (void)fmt; }
static void Changed(void) {}
static uint32_t Gen(void) { return 1; }
static int Acq(const char* n, const char* u) { (void)n; (void)u; return 1; }
static int Refs(const char* n) { (void)n; return 0; }
static uintptr_t Base(void) { return (uintptr_t)GetModuleHandleW(NULL); }
// service "combos": a list as the loader would make it from the manifests, one mod switched off and one not installed
static struct { const char *a, *b, *as, *bs, *text; int bState; volatile long on; } combo[] = {
    {"StyleMeter", "BossRush", "Style Meter", "Boss Rush", "final style score and rank on the Boss Rush clear card", N3COMBO_ON, 1},
    {"BossRush", "Weather", "Boss Rush", "Weather", "random weather for each fight of a run", N3COMBO_ON, 1},
    {"CombatColors", "StyleMeter", "Combat Colors", "Style Meter", "all combat colours turn RGB from style rank S on", N3COMBO_ON, 1},
    {"StyleMeter", "Roguelike", "Style Meter", "Roguelike", "made up: the other mod is off", N3COMBO_OFF, 1},
    {"CamKi", "SoulCores", "Camera Customization", "Soul Cores", "camera follows big soul core forms", N3COMBO_MISSING, 1},
    {"StyleMeter", "SoulCores", "Style Meter", "Soul Cores", "Soul core points for the forms Soul Cores starts", N3COMBO_MISSING, 1}};
enum { COMBOS = sizeof combo / sizeof *combo };
static int32_t ComboCount(void) { return COMBOS; }
static int32_t ComboGet(int32_t i, N3ComboInfo* o) {
    if (i < 0 || i >= COMBOS) return 0;
    o->on = combo[i].on; o->mod_state = N3COMBO_ON; o->partner_state = combo[i].bState; o->mod = combo[i].a; o->partner = combo[i].b;
    o->mod_shown = combo[i].as; o->partner_shown = combo[i].bs; o->text = combo[i].text;
    return 1;
}
static const volatile long* ComboFlag(const char* a, const char* b) {
    int i;
    for (i = 0; i < COMBOS; ++i) if ((!strcmp(a, combo[i].a) && !strcmp(b, combo[i].b)) || (!strcmp(b, combo[i].a) && !strcmp(a, combo[i].b))) return &combo[i].on;
    return NULL;
}
static int32_t ComboSet(const char* a, const char* b, int32_t on) { volatile long* f = (volatile long*)ComboFlag(a, b); if (f) *f = on; return f != NULL; }
/* the manifests' ForCombo= rows: three switches, two of them off at first, and a slider */
static wchar_t comboIni[MAX_PATH];
static const N3ComboSetting comboSet[] = {
    {0, N3COMBO_SET_SWITCH, 0, 0, 1, 1, "BossRush", "Weather", "Random weather", "Each fight of a run gets a random weather.", "BossRush", "RandomWeather", "", comboIni},
    {0, N3COMBO_SET_SWITCH, 0, 0, 1, 1, "CombatColors", "StyleMeter", "RGB at style rank S", "Everything runs through all colours.", "StyleGlow", "Rainbow", "", comboIni},
    {0, N3COMBO_SET_SWITCH, 1, 0, 1, 1, "StyleMeter", "Roguelike", "Boss result card", "Shows your rank and score.", "StyleMeter", "ResultCard", "", comboIni},
    {0, N3COMBO_SET_SLIDER, 40, 0, 200, 5, "StyleMeter", "SoulCores", "Soul core points", "Points for each soul core.", "StyleMeter", "SoulCorePts", "", comboIni}};
static int32_t ComboSettings(void) { return (int32_t)(sizeof comboSet / sizeof *comboSet); }
static int32_t ComboSetting(int32_t i, N3ComboSetting* o) {
    if (i < 0 || i >= ComboSettings()) return 0;
    *o = comboSet[i]; o->size = sizeof *o;
    return 1;
}
static const N3CombosApi combosApi = {N3_SVC_HDR(N3CombosApi, N3_COMBOS_VERSION), ComboCount, ComboGet, ComboFlag, ComboSet, ComboSettings, ComboSetting};
static Nioh3CoreApi api;
__declspec(dllexport) const Nioh3CoreApi* Nioh3Core_GetApi(uint32_t want) {
    if (want < 4) return NULL;
    api.version = 4; api.size = sizeof api; api.log = Lg; api.game_base = Base; api.module = Module; api.mod_flag = Flag; api.mods_changed = Changed;
    api.generation = Gen; api.svc_publish = Publish; api.svc_get = Get; api.svc_acquire = Acq; api.svc_release = Acq; api.svc_refs = Refs;
    if (!comboIni[0]) {
        const DWORD n = GetTempPathW(MAX_PATH, comboIni);
        swprintf(comboIni + n, MAX_PATH - n, L"n3_fake_combo_%lu.ini", GetCurrentProcessId());
        DeleteFileW(comboIni);
    }
    Publish(N3_COMBOS_SVC, N3_COMBOS_VERSION, &combosApi, sizeof combosApi, "Core");
    api.ctx_set = CtxSet; api.ctx_get = CtxGet;
    return &api;
}
