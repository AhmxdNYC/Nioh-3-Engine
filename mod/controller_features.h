// human 2026-12-13 [General] ControllerFeatures in Nioh3Menu.ini (default 1). 0 = no mod code hooks, reads, masks or injects
// controller input: the game is the only one in this process reading the pad, at its stock time. Keyboard features (F10 menu,
// hotkeys) stay. The pad-list crash guards stay: they only protect the game's own lists. A change applies at the next game start.
// Audit #10 (2.0.28, rules 12 / 13): the setting is Menu & Overlay's (Nioh3Menu.ini); EngineFix still runs its code and publishes the session value as
// the Core ctx key ef.cfg.controller_features (shared/ef_ctx_keys.h) from its DllMain; the loader loads EngineFix before every mod
// (shared/n3modlist.h), so the key is there before any mod asks. Every other mod reads ctx only, never the ini:
//   ControllerFeaturesOn()  this session's value (1 when EngineFix / a v4 Core is absent: the game default)
// The ini side (Ini / Saved / Save and its ControllerFeaturesOn) is Nioh3EngineFix/src/controller_features_ini.h; that
// header defines N3_CONTROLLER_FEATURES_OWNER, so shared headers that include this one use EngineFix's own ControllerFeaturesOn there.
#pragma once
#include <windows.h>
#ifndef N3_CONTROLLER_FEATURES_OWNER  // every mod but EngineFix: the published session value (Core ctx), no ini
#include "common/tool_bind.h"  // N3ToolCore
#include "shared/ef_ctx_keys.h"
static __inline int ControllerFeaturesOn(void) {
    static volatile LONG state;  // 0 = not read yet, 1 = off, 2 = on
    LONG s = state;
    if (!s) {
        const Nioh3CoreApi* c = N3ToolCore();
        const int64_t v = c ? c->ctx_get(N3CTX_EF_CTLFEAT, N3CTX_EF_NONE) : N3CTX_EF_NONE;
        s = v == 0 ? 1 : 2;  // not published (no EngineFix / no v4 Core) = on, the game default
        InterlockedExchange(&state, s);
    }
    return s == 2;
}
#endif
