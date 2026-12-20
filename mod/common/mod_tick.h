// mod_tick.h - the per-frame game-thread tick of a small mod DLL, from Core v4 (tools plan S13 "Tick (Core)", batch F; user rules 3, 13).
// The four helper mods (Extra Weapons, Arts Proficiency, Player Log, Tokoyami Watch) used to be ticked by Training's pump through a
// *_GetApi / *_Attach table, so they needed Training. Now each one asks Core for its own tick (tick_add) from Nioh3Mod_Init and runs
// with Training off. Header-only C, one translation unit per DLL; needs Log (common/mod_base.h).
// No Core v4 (an older Core.dll): the mod logs once and does nothing this session (never a crash, never Training's pump).
#ifndef N3_MOD_TICK_H
#define N3_MOD_TICK_H
#include "../n3engine/src/core_api.h"
#include "../shared/abi/menustate_abi.h"
#include "../shared/n3modules.h"

static const Nioh3CoreApi* g_mt_core;  // the v4 table, or 0
static volatile long* g_mt_flag;        // Core mod flag ([Mods] <Name>, the Mods page), or 0 = always on
static int g_mt_handle;

// gated = 1: Core skips fn while the mod is off (read-only mods). gated = 0: fn runs every frame and reads MtModOn() itself
// (a mod that must undo something when it is turned off, e.g. Extra Weapons puts weapons 1 / 2 back).
static __attribute__((unused)) int MtStart(const void* api, const char* mod, int order, void (*fn)(void*), int gated) {
    const Nioh3CoreApi* c = (const Nioh3CoreApi*)api;
    if (!NIOH3_CORE_HAS_V4(c) || !c->tick_add) {
        Log("%s: no Core v4 tick (Core.dll older than this mod): the mod does nothing this session", mod);
        return 0;
    }
    g_mt_core = c;
    g_mt_flag = c->mod_flag ? c->mod_flag(mod) : 0;
    g_mt_handle = c->tick_add(order, fn, 0, gated ? g_mt_flag : 0, mod);
    Log("%s: Core tick %s (order %d, %s, tick state %d)", mod, g_mt_handle > 0 ? "added" : "REFUSED", order, gated ? "gated by the Mods page" : "always, checks the Mods page itself",
        c->tick_state ? c->tick_state() : 0);
    return g_mt_handle > 0;
}
static __attribute__((unused)) int MtModOn(void) { return !g_mt_flag || *g_mt_flag != 0; }
// A service table from Core v4 (NULL = absent: the caller falls back).
static __attribute__((unused)) const void* MtSvc(const char* name, uint32_t minVersion) {
    uint32_t sz = 0;
    return g_mt_core && g_mt_core->svc_get ? g_mt_core->svc_get(name, minVersion, &sz) : 0;
}
// 1 while the mod menu is open: EngineFix's Menu State service (menustate_abi.h), else its Nioh3EngineFix_MenuOpen export (the read
// Training's GateMenuOpen did), else 0. Any thread.
static __attribute__((unused)) int MtMenuOpen(void) {
    const N3MenuStateApi* ms = (const N3MenuStateApi*)MtSvc(N3_MENUSTATE_SVC, 1);  // v1 fields only
    if (ms && N3_SVC_HAS(ms, N3MenuStateApi, menu_open) && ms->menu_open) return ms->menu_open();
    static int (*mo)(void); static volatile LONG tried;
    if (!mo && !tried) { HMODULE ef = N3ModA("Nioh3EngineFix"); mo = ef ? (int (*)(void))GetProcAddress(ef, "Nioh3EngineFix_MenuOpen") : 0; InterlockedExchange(&tried, 1); }
    return mo ? mo() : 0;
}
#endif
