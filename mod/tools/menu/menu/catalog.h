// catalog.h - the menu's own settings table (menu_catalog_gen.h). Included by menu/items.h, after enum Id (the rows name their item).
//   kConfigSettings (menu_catalog_gen.h)  the settings that are the menu's own: texts, values, saved in Nioh3Menu.ini. Every
//                                         other mod's settings come dynamically at runtime from its own page section (menu/sections.h).
#pragma once
#include <cstring>
#include "../../../settings/store.h"
#include "menu_catalog_gen.h"

constexpr int kConfigN = ownercat::kRowN;
constexpr int kPlaceN = kConfigN;
constexpr auto& kConfigSettings = ownercat::kRows;
setting_ui::Store<kConfigN> g_configValues;

// The menu's own setting at a place (an index into kConfigSettings / g_configValues), -1 = none.
inline int OwnAtPlace(int place) {
    return place >= 0 && place < kConfigN ? place : -1;
}
// Index into kConfigSettings for one of the menu's own settings, -1 = not a menu setting.
inline int OwnConfigIndex(const char* section, const char* key) {
    if (!section || !key) return -1;
    for (int i = 0; i < kConfigN; ++i)
        if (!strcmp(kConfigSettings[i].section, section) && !strcmp(kConfigSettings[i].key, key)) return i;
    return -1;
}
