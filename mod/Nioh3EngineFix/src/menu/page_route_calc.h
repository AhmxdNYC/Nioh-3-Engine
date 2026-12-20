// page_route_calc.h - which code draws each hosted tab (Page Provider service, shared/abi/pages_abi.h; tools plan batch D).
// The menu keeps the tab slots players know (user: the layout does not change; the provider system changes who draws a tab, not
// what the player sees). Each slot names the Page Provider service of the mod that owns it. A slot is drawn by:
//   1. that provider, when its table is published and the owner mod is on (Core [Mods] flag);
//   2. else, only for Boss Matches (Boss Rematch's own page), Boss Rematch's old bridge (rematch_menu_bridge.h). Training / Player
//      (page.Training[.Player]), Soul Cores (page.SoulCores) and Boss Rush (page.BossRush) have no fallback: only their own DLL draws
//      them;
//   3. else nobody: no tab.
// So every mod has exactly one entry: a published provider replaces the interim BR page instead of adding a second one.
// Pure: no Windows calls (tests/page_route_test.cpp).
#pragma once
#include <cstdint>
#include <cstring>

namespace pageroute {

enum Route : int { kNone = 0, kProvider = 1, kLegacy = 2 };
enum Legacy : int { kNoLegacy = 0, kLegacyOwn = 1 };  // why BR's bridge may draw the slot (2 was the interim TOOLS-F route; retired)

struct Slot {
    const char* svc;    // Page Provider service name
    const char* mod;    // owner mod ([Mods] key / Core flag name)
    int legacy;         // Legacy
    uint32_t openAct, resumeAct;  // BR bridge actions for the legacy route (rematch_menu_bridge::Action values)
    bool needsModule;   // the legacy route also needs the owner's own DLL loaded (no slot needs it now)
};

// Fixed order = today's layout: Boss Matches, Training, Player, Soul Cores, Boss Rush, Frame Meter (HUD & Meters), Camera
// Customization (QoL & Visuals), Color Filter (QoL & Visuals / Display Overlays). Index = slot.
// Bridge action numbers: OpenRematch 10, ResumeRematch 12 (static_assert in menu_rematch_host.h).
// Training, Player, Soul Cores, Boss Rush, Frame Meter, Camera, Color Filter: provider only (no bridge action).
enum : int { kSlotRematch = 0, kSlotTraining, kSlotPlayer, kSlotSoulCores, kSlotBossRush, kSlotFrameMeter, kSlotCamKi, kSlotColorFilters, kSlots };
inline constexpr Slot kSlotTable[kSlots] = {
    {"page.BossRematch", "BossRematch", kLegacyOwn, 10, 12, false},
    {"page.Training", "Training", kNoLegacy, 0, 0, false},           // Training's own tab (F-tr); BR no longer hosts it
    {"page.Training.Player", "Training", kNoLegacy, 0, 0, false},    // Training's own Player tab (F-tr)
    {"page.SoulCores", "SoulCores", kNoLegacy, 0, 0, false},         // Nioh3SoulCores' own page (F-sc); BR's OpenSoulCores is gone
    {"page.BossRush", "BossRush", kNoLegacy, 0, 0, false},           // Nioh3BossRush's own page (batch E); never the BR bridge
    {"page.FrameMeter", "FrameMeter", kNoLegacy, 0, 0, false},       // Nioh3FrameMeter's own settings page (batch B): HUD & Meters
    {"page.CamKi", "CamKi", kNoLegacy, 0, 0, false},                 // CamKi's own Camera Customization page (audit #6)
    {"page.ColorFilters", "ColorFilters", kNoLegacy, 0, 0, false},   // Nioh3ColorFilters' own [Look] page (audit #7): Color Filter
};

struct Facts {
    bool provider;      // svc_get(slot.svc) returned a valid table (size, version, required caps)
    int modFlag;        // owner's Core flag: 1 on, 0 off, -1 unknown (no flag / no v3 Core: treated as on when loaded)
    bool modLoaded;     // owner's DLL is loaded
    bool bridge;        // Boss Rematch's bridge session is attached
    int brFlag;         // Boss Rematch's Core flag (1, 0, -1 unknown)
};

inline Route Pick(const Slot& s, const Facts& f) {
    if (f.provider) return f.modFlag == 0 ? kNone : kProvider;
    if (s.legacy == kNoLegacy || !f.bridge || f.brFlag == 0) return kNone;
    if (s.needsModule && (!f.modLoaded || f.modFlag == 0)) return kNone;
    return kLegacy;
}

inline int SlotOfSvc(const char* svc) {
    if (!svc) return -1;
    for (int i = 0; i < kSlots; ++i)
        if (!strcmp(kSlotTable[i].svc, svc)) return i;
    return -1;
}

// A provider snapshot carries flags the old bridge validator does not know (EDITING 32, GOTO 64). The host validates the rest.
constexpr uint32_t kProviderOnlyFlags = 32u | 64u;
constexpr uint32_t kFlagGoto = 64u;

}  // namespace pageroute
