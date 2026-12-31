// page_route_calc.h - the pages mods draw themselves (Page Provider service, shared/abi/pages_abi.h). Which ones there are, how they are called
// and where they stand is in their mods' manifests (n3manifest.h Type=page), filled in once by modtabs.h. A page is there while its provider is
// published and its mod is on (Core [Mods] flag). There is no second route, so every page has one entry and none depends on another mod.
// Pure: no Windows calls (tests/menu_tabbar_test.cpp).
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace pageroute {

enum Route : int { kNone = 0, kProvider = 1 };
constexpr int kSlots = 40;  // of all mods together

struct Slot {
    std::string svc;    // Page Provider service name
    std::string mod;    // owner mod ([Mods] key / Core flag name)
    std::string when;   // Core ctx key: the page is there only while it is 1 (absent = 0); "" = always
};
inline Slot g_pageSlot[kSlots];
inline int g_slotN = 0;
inline int g_home = -1;  // the page with Home=1

struct Facts {
    bool provider;      // svc_get(slot.svc) returned a valid table (size, version, required caps)
    int modFlag;        // owner's Core flag: 1 on, 0 off, -1 unknown (no flag / no v3 Core: treated as on when published)
    bool now = true;    // slot.when is 1 (or the slot has none)
};

inline Route Pick(const Facts& f) { return f.provider && f.modFlag != 0 && f.now ? kProvider : kNone; }

inline int SlotOfSvc(const char* svc) {
    if (svc && *svc)
        for (int i = 0; i < g_slotN; ++i)
            if (g_pageSlot[i].svc == svc) return i;
    return -1;
}

// A provider snapshot carries flags the v2 snapshot validator does not know (EDITING 32, GOTO 64). The host validates the rest.
constexpr uint32_t kProviderOnlyFlags = 32u | 64u;
constexpr uint32_t kFlagGoto = 64u;

}  // namespace pageroute
