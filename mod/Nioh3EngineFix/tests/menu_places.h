// menu_places.h - the settings the menu has a place for (menu/menu_places_gen.h), for the menu tests: which row id a setting has,
// which mod owns it, and its value and texts at that owner. Included after menu.cpp and ef_rows_up.h.
#pragma once
#include <string>
#include "all_rows_gen.h"  // every row of mod/settings/catalog.json, made by the runner (tests/menu_src.py)

namespace places {
using namespace menu;
using catplace::kRows;
using catplace::kRowN;

inline bool Is(int id) { return id >= kSettingRow && id < kSettingRow + kRowN; }
inline const catplace::Place& At(int id) { return kRows[id - kSettingRow]; }
inline bool OwnedBy(int id, const char* mod) { return Is(id) && !strcmp(At(id).owner, mod); }
inline std::string Anchor(int id) { return std::string(At(id).section) + "." + At(id).key; }
// Row id of a setting, -1 = the menu has no place for it. section null = the first one with that key.
inline int Row(const char* section, const char* key) {
    for (int i = 0; i < kRowN; ++i)
        if ((!section || !strcmp(kRows[i].section, section)) && !strcmp(kRows[i].key, key)) return kSettingRow + i;
    return -1;
}
// A row of a mod that a test did not load: not the menu's own, not Engine Fix's (EngineFixRowsUp) and not `loaded`'s.
inline bool Absent(int id, const char* loaded) { return Is(id) && !OwnedBy(id, "Menu") && !OwnedBy(id, "EngineFix") && !OwnedBy(id, loaded); }

// The menu's own settings (owner "Menu"): value and unsaved mark
inline setting_ui::Value& Own(int id) { return g_configValues.values[(size_t)ConfigIndex(id)]; }
// A setting's texts and limits as the catalog has them for its owner, NULL = no such row
inline const setting_ui::Def* DefOf(int id) {
    for (const auto& d : allrows::kRows)
        if (!strcmp(d.section, At(id).section) && !strcmp(d.key, At(id).key)) return &d;
    return nullptr;
}
// The section row that stands in a setting's place, as its owner has it now: its id (-1 = nothing there) and its raw value
inline int Shown(int id) {
    secs::RefreshAll();
    return secs::MapId(id, false);
}
inline std::string Raw(int id) {
    const N3SectionRowV3* r = secs::DataOf(Shown(id));
    return r ? r->raw : "(no row)";
}
}  // namespace places
