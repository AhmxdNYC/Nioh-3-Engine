// catalog.h - the settings tables the menu works with. Included by menu/items.h, after enum Id (the rows name their item).
//   catplace::kRows (menu_places_gen.h)   the place of every setting on the menu's pages, whoever owns it. A setting's row id is
//                                         kSettingRow + its place, so an id says nothing about whose setting it is.
//   kConfigSettings (menu_catalog_gen.h)  the settings that are the menu's own: texts, values, saved in Nioh3Menu.ini. Every
//                                         other row comes from its owner's page section (menu/sections.h).
#pragma once
#include "../../../settings/store.h"
#include "menu_places_gen.h"
#include "menu_catalog_gen.h"

constexpr int kPlaceN = catplace::kRowN;
constexpr int kConfigN = ownercat::kRowN;
constexpr auto& kConfigSettings = ownercat::kRows;
setting_ui::Store<kConfigN> g_configValues;

// The menu's own setting at a place (an index into kConfigSettings / g_configValues), -1 = another mod's.
int OwnAtPlace(int place) {
    static const auto map = [] {
        std::array<int, kPlaceN> m;
        for (int p = 0; p < kPlaceN; ++p) {
            m[(size_t)p] = -1;
            for (int i = 0; i < kConfigN; ++i)
                if (!strcmp(catplace::kRows[p].section, kConfigSettings[i].section) && !strcmp(catplace::kRows[p].key, kConfigSettings[i].key)) m[(size_t)p] = i;
        }
        return m;
    }();
    return place >= 0 && place < kPlaceN ? map[(size_t)place] : -1;
}
