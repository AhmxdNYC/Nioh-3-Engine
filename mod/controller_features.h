// human 2026-12-13 [General] ControllerFeatures in Nioh3Menu.ini (default 1). 0 = no mod code hooks, reads, masks or injects
// controller input: the game is the only one in this process reading the pad, at its stock time. Keyboard features (F10 menu,
// hotkeys) stay. The pad-list crash guards stay: they only protect the game's own lists. A change applies at the next game start.
// The setting is the menu's. Nioh3Menu.dll publishes this session's value as the Core ctx key ef.cfg.controller_features
// (shared/ef_ctx_keys.h) in its Nioh3Mod_Init; the loader starts tools before mods, so the key is there before any mod asks:
//   ControllerFeaturesOn()  this session's value (1 without the Menu tool or a v4 Core: the game default)
// The ini side is tools/menu/controller_features_ini.h; it defines N3_CONTROLLER_FEATURES_OWNER, so shared headers that include this one
// use the menu's own ControllerFeaturesOn there.
#pragma once
#include <windows.h>
#ifndef N3_CONTROLLER_FEATURES_OWNER  // every mod but the menu: the published session value (Core ctx), no ini
#include "common/tool_bind.h"  // N3ToolCore
#include "shared/ef_ctx_keys.h"
static __inline int ControllerFeaturesOn(void) {
    static volatile LONG state;  // 0 = not read yet, 1 = off, 2 = on
    LONG s = state;
    if (!s) {
        const Nioh3CoreApi* c = N3ToolCore();
        const int64_t v = c ? c->ctx_get(N3CTX_EF_CTLFEAT, N3CTX_EF_NONE) : N3CTX_EF_NONE;
        s = v == 0 ? 1 : 2;  // not published (no Menu tool / no v4 Core) = on, the game default
        InterlockedExchange(&state, s);
    }
    return s == 2;
}
#endif
