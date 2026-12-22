#pragma once
// Sibling modules through Core (API v2, TASK #197037; v3 live on/off flags). The menu loads
// the table itself (its threads can run before the loader calls Nioh3Mod_Init). A v1 Core returns null for want=2; the row stays "needs Training".
#include <stddef.h>
#include <stdint.h>
#include <windows.h>
#include "../n3engine/src/core_api.h"
#include "../shared/n3modules.h"  // fallback with no Core.dll (layout 1 built from this branch, #197278)

// The Core table: v3 first (live on/off flags), else a v2 Core.dll (mixed install). Null with no Core (layout 1) or a v1 Core.
inline const Nioh3CoreApi* CoreApi() {
    static const Nioh3CoreApi* api = nullptr;
    if (!api) {
        HMODULE core = GetModuleHandleW(L"Core.dll");
        auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
        const Nioh3CoreApi* t = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
        if (!t && get) t = get(NIOH3_CORE_API_V3);  // a v3 Core.dll (before the v4 tools): keep the live flags
        if (!t && get) t = get(NIOH3_CORE_API_V2);
        const size_t need = offsetof(Nioh3CoreApi, module) + sizeof(void*);
        if (t && t->module && t->size >= need) api = t;
    }
    return api;
}
inline HMODULE CoreModule(const wchar_t* base) {
    const Nioh3CoreApi* api = CoreApi();
    if (!base) return nullptr;
    if (!api) return N3ModW(base);
    HMODULE h = static_cast<HMODULE>(api->module(base));
    return h ? h : N3ModW(base);
}
// v3 live on/off: tell Core that [Mods] changed (the Mods page just wrote it). Core re-reads it at once and calls Nioh3Mod_SetEnabled
// of every loaded module whose flag flipped. false = no v3 Core (the change applies at the next start, or through a direct SetOn).
// Core v4 Fight Context: another mod's state (shared/session_ctx.h keys) without its exports. false = no v4 Core (*v = def).
inline bool CoreCtx(const char* key, int64_t def, int64_t* v) {
    const Nioh3CoreApi* api = CoreApi();
    const bool ok = NIOH3_CORE_HAS_V4(api) && api->ctx_get;
    *v = ok ? api->ctx_get(key, def) : def;
    return ok;
}
inline int64_t CoreCtxGet(const char* key) { int64_t v = 0; CoreCtx(key, 0, &v); return v; }
inline bool CoreModsChanged() {
    const Nioh3CoreApi* api = CoreApi();
    if (!NIOH3_CORE_HAS_V3(api) || !api->mods_changed) return false;
    api->mods_changed();
    return true;
}
