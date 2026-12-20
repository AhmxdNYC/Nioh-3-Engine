// livegate.h - live on/off gate for a module (C and C++). [Mods] <Name> in Nioh3Engine.ini stays the single on/off key; Core (API v3)
// owns one flag per name and flips it within ~0.5 s of a Mods-page / Mod Forge change (then calls the module's optional
// Nioh3Mod_SetEnabled(on)). "Off" = idle: every detour / tick returns early and hooks pass through (never unhook: other mods may chain
// onto our stubs, hookchain.h). With no v3 Core (old loader, layout-1 .asi) the gate stays on, so the module behaves as before.
// Usage:
//   int Nioh3Mod_Init(const Nioh3CoreApi* api) { lg_bind(api, "StyleMeter"); ... }
//   detour: if (!lg_on()) return Original(...);   or   LG_GATE(return Original(...));
// The flag pointer is per translation unit (static); a module with two .c files binds in each, or passes lg_flag() along.
#ifndef N3_LIVEGATE_H
#define N3_LIVEGATE_H
#include "../n3engine/src/core_api.h"

static volatile long g_lg_fallback = 1;
static volatile long* g_lg_flag = &g_lg_fallback;

// Cache the Core flag for name. Returns 1 when bound to a live Core flag, 0 = fallback (always on).
static inline int lg_bind(const Nioh3CoreApi* api, const char* name) {
    if (!NIOH3_CORE_HAS_V3(api) || !api->mod_flag || !name) return 0;
    volatile long* f = api->mod_flag(name);
    if (!f) return 0;
    g_lg_flag = f;
    return 1;
}
static inline void lg_bind_ptr(volatile long* f) { g_lg_flag = f ? f : &g_lg_fallback; }
static inline volatile long* lg_flag(void) { return g_lg_flag; }
// Lock-free read, one load per call. Pump-style ticks: if (!lg_tick_enabled()) return;
static inline int lg_on(void) { return *g_lg_flag != 0; }
static inline int lg_tick_enabled(void) { return lg_on(); }
#define LG_GATE(off_stmt) do { if (!lg_on()) { off_stmt; } } while (0)
#endif
