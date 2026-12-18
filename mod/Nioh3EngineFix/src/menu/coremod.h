#pragma once
// Sibling modules through Core (API v2, TASK #197037). EngineFix has no Nioh3Mod_Init,
// so the menu loads the table itself. A v1 Core returns null for want=2; the row stays "needs Training".
#include <stddef.h>
#include <stdint.h>
#include <windows.h>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/n3modules.h"  // fallback with no Core.dll (layout 1 built from this branch, #197278)

inline HMODULE CoreModule(const wchar_t* base) {
    static const Nioh3CoreApi* api = nullptr;
    if (!api) {
        HMODULE core = GetModuleHandleW(L"Core.dll");
        auto get = core ? reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")) : nullptr;
        const Nioh3CoreApi* t = get ? get(NIOH3_CORE_API_VERSION) : nullptr;
        const size_t need = offsetof(Nioh3CoreApi, module) + sizeof(void*);
        if (t && t->module && t->size >= need) api = t;
    }
    if (!base) return nullptr;
    if (!api) return N3ModW(base);
    HMODULE h = static_cast<HMODULE>(api->module(base));
    return h ? h : N3ModW(base);
}
