// human 2026-12-13 [General] ControllerFeatures in Nioh3EngineFix.ini (default 1). 0 = no mod code hooks, reads, masks or injects
// controller input: the game is the only one in this process reading the pad, at its stock time. Keyboard features (F10 menu,
// hotkeys) stay. The pad-list crash guards stay: they only protect the game's own lists. A change applies at the next game start.
// Audit #10 (2.0.28, rules 12 / 13): EngineFix owns the setting (its ini, its menu row, Mod Forge) and publishes the session value as
// the Core ctx key ef.cfg.controller_features (shared/ef_ctx_keys.h) from its DllMain; the loader loads EngineFix before every mod
// (shared/n3modlist.h), so the key is there before any mod asks. Every other mod reads ctx only, never EngineFix's ini:
//   ControllerFeaturesOn()  this session's value (1 when EngineFix / a v4 Core is absent: the game default)
// EngineFix (and the tests of the ini path) define N3_CONTROLLER_FEATURES_OWNER first for the ini side:
//   ControllerFeaturesIni / ControllerFeaturesSaved / ControllerFeaturesSave, and its ControllerFeaturesOn reads the ini once.
#pragma once
#include <windows.h>
#include <string.h>
#ifdef N3_CONTROLLER_FEATURES_OWNER
#include "shared/n3modules.h"  // N3ModIniA: a sibling module's ini in its own folder (both layouts)
// EngineFix's own Nioh3EngineFix.ini (audit M3): the one EngineFix and Mod Forge read. Layout 2 keeps it in Performance\EngineFix\,
// not beside Training (Mods\Training\) or Boss Rematch (Mods\BossRematch\), so "beside this mod file" read the wrong file there:
// a Forge ControllerFeatures=0 was ignored and the Boss Rematch row wrote a stray Mods\BossRematch\Nioh3EngineFix.ini.
// Resolved like every other cross-module ini (shared/n3modules.h): EngineFix's loaded module folder; EngineFix not loaded = its
// layout-2 folder when that is installed, else this mod's folder (layout 1: every ini in the game root). 0 = path not available.
static __inline int ControllerFeaturesIni(char* p, DWORD cap) {
    HMODULE self = 0; char own[MAX_PATH], *e; DWORD n;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(const void*)&ControllerFeaturesIni, &self)) return 0;
    n = GetModuleFileNameA(self, own, sizeof own);
    e = (n && n < sizeof own) ? strrchr(own, '\\') : 0;
    if (!e) return 0;
    e[1] = 0;
    if (!N3ModA("Nioh3EngineFix")) {  // not loaded ([Mods] EngineFix=0, or it loads after us): its installed layout-2 folder
        char root[MAX_PATH], *r;
        n = GetModuleFileNameA(0, root, sizeof root);
        r = (n && n < sizeof root) ? strrchr(root, '\\') : 0;
        if (r && N3CatA(root, sizeof root, root, (size_t)(r + 1 - root), "Performance\\EngineFix\\Nioh3EngineFix.dll")
            && GetFileAttributesA(root) != INVALID_FILE_ATTRIBUTES) {
            strrchr(root, '\\')[1] = 0;
            memcpy(own, root, strlen(root) + 1);
        }
    }
    return N3ModIniA("Nioh3EngineFix", own, p, cap);
}
// The saved setting (what the next game start uses).
static __inline int ControllerFeaturesSaved(void) {
    char p[MAX_PATH + 32];
    return !ControllerFeaturesIni(p, sizeof p) || GetPrivateProfileIntA("General", "ControllerFeatures", 1, p) != 0;
}
static __inline int ControllerFeaturesSave(int on) {
    char p[MAX_PATH + 32];
    return ControllerFeaturesIni(p, sizeof p) && WritePrivateProfileStringA("General", "ControllerFeatures", on ? "1" : "0", p);
}
// What this session runs with: read once, never changes until the game restarts.
static __inline int ControllerFeaturesOn(void) {
    static volatile LONG state;  // 0 = not read yet, 1 = off, 2 = on
    LONG s = state;
    if (!s) { s = ControllerFeaturesSaved() ? 2 : 1; InterlockedExchange(&state, s); }
    return s == 2;
}
#else  // every other mod: EngineFix's published session value (Core ctx), no ini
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
