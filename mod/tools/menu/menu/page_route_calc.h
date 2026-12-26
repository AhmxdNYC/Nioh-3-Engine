// page_route_calc.h - the fixed tab slots of the hosted tabs (Page Provider service, shared/abi/pages_abi.h; tools plan batch D).
// The menu keeps the tab slots players know (the layout does not change; the provider system changes who draws a tab, not
// what the player sees). Each slot names the Page Provider service of the mod that owns it: that provider draws the slot while its
// table is published and its mod is on (Core [Mods] flag); else there is no tab. There is no second route, so every mod has exactly
// one entry and none depends on another mod.
// Pure: no Windows calls (tests/menu_tabbar_test.cpp).
#pragma once
#include <cstdint>
#include <cstring>
#include "../../../shared/abi/saves_abi.h"

namespace pageroute {

enum Route : int { kNone = 0, kProvider = 1 };

struct Slot {
    const char* svc;    // Page Provider service name
    const char* mod;    // owner mod ([Mods] key / Core flag name)
    const char* when = nullptr;  // Core ctx key: the tab shows only while it is 1 (absent = 0); nullptr = always
};

// Fixed order: One boss (a page of Boss Rush, without a tab of its own), Training, Player, Soul Cores, Boss Rush, Frame Meter (HUD & Meters), Camera
// Customization (QoL & Visuals), Color Filter (QoL & Visuals / Display Overlays), Carnage Select
// (Combat & Gameplay), Outfits and Outfits > Body (the Outfits top tab), Saves (last in the
// strip, only at the title screen). Index = slot.
enum : int { kSlotRematch = 0, kSlotTraining, kSlotPlayer, kSlotSoulCores, kSlotBossRush, kSlotFrameMeter, kSlotCamKi, kSlotColorFilters, kSlotCarnage,
             kSlotOutfits, kSlotOutfitBody, kSlotSaves, kSlotBossRun, kSlotHudLayout, kSlots };
inline constexpr Slot kSlotTable[kSlots] = {
    {"page.BossRush.Match", "BossRush"},    // Boss Rush > One boss: opened from the tab's first page; also the Return object's and the loading cover's page
    {"page.Training", "Training"},
    {"page.Training.Player", "Training"},   // Training's own Player tab (F-tr)
    {"page.SoulCores", "SoulCores"},
    {"page.BossRush.Home", "BossRush"},     // Boss Rush: its first page, One boss or A run
    {"page.FrameMeter", "FrameMeter"},
    {"page.CamKi", "CamKi"},                // Camera Customization (audit #6)
    {"page.ColorFilters", "ColorFilters"},  // [Look] page (audit #7)
    {"page.Carnage", "Carnage"},            // Carnage Select (its own mod since 2.0.28)
    {"page.Outfits", "Outfits"},            // Outfits (its own mod since 2.0.28)
    {"page.Outfits.Body", "Outfits"},       // Outfits > Body
    {"page.Saves", "Saves", N3CTX_SAVES_PAGE},
    {"page.BossRush", "BossRush"},          // Boss Rush > A run, opened from the tab's first page
    {"page.HudLayout", "Menu"},             // HUD layout (HUD & Meters): the menu's own page, hud_layout.h
};

struct Facts {
    bool provider;      // svc_get(slot.svc) returned a valid table (size, version, required caps)
    int modFlag;        // owner's Core flag: 1 on, 0 off, -1 unknown (no flag / no v3 Core: treated as on when published)
    bool now = true;    // slot.when is 1 (or the slot has none)
};

inline Route Pick(const Facts& f) { return f.provider && f.modFlag != 0 && f.now ? kProvider : kNone; }

inline int SlotOfSvc(const char* svc) {
    if (!svc) return -1;
    for (int i = 0; i < kSlots; ++i)
        if (!strcmp(kSlotTable[i].svc, svc)) return i;
    return -1;
}

// A provider snapshot carries flags the v2 snapshot validator does not know (EDITING 32, GOTO 64). The host validates the rest.
constexpr uint32_t kProviderOnlyFlags = 32u | 64u;
constexpr uint32_t kFlagGoto = 64u;

}  // namespace pageroute
