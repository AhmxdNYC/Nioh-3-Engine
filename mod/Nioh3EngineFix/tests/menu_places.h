// menu_places.h - test-only helper over mod/settings/catalog.json (all_rows_gen.h, made by tests/menu_src.py):
// lets the menu integration tests verify that every mod's settings appear dynamically from its live section (or Menu's own table)
// without any other mod's settings compiled into Nioh3Menu.dll.
#pragma once
#include <string>
#include "all_rows_gen.h"  // every row of mod/settings/catalog.json, made by the runner (tests/menu_src.py)

namespace places {
using namespace menu;

constexpr int kRowN = allrows::kRowN;
constexpr int kTestPlaceBase = 200000;  // test-only synthetic id for catalog rows that have no fixed host id in Nioh3Menu.dll

struct Entry {
    const char *section, *key, *owner;
    int group;
};

inline int IdForIdx(int i) {
    if (i < 0 || i >= kRowN) return -1;
    const auto& d = allrows::kRows[i];
    if (const int own = OwnConfigIndex(d.section, d.key); own >= 0) return kSettingRow + own;
    if (!strcmp(d.section, "Debug") && !strcmp(d.key, "AssetLog")) return kAssetLogRow;
    if (const int slot = optpage::PlaceSlot(d.section, d.key); slot >= 0) return kOptPlaceFirst + slot;
    return kTestPlaceBase + i;
}
inline int IndexOfAnchor(const char* anchor) {
    if (!anchor || !anchor[0]) return -1;
    const char* dot = strchr(anchor, '.');
    if (!dot || dot == anchor || !dot[1]) return -1;
    const size_t slen = (size_t)(dot - anchor);
    for (int i = 0; i < kRowN; ++i)
        if (strlen(allrows::kRows[i].section) == slen && !strncmp(allrows::kRows[i].section, anchor, slen) && !strcmp(allrows::kRows[i].key, dot + 1)) return i;
    return -1;
}
inline int IndexOfId(int id) {
    if (id >= kTestPlaceBase && id < kTestPlaceBase + kRowN) return id - kTestPlaceBase;
    if (const setting_ui::Def* d = ConfigDef(id)) {
        for (int i = 0; i < kRowN; ++i)
            if (!strcmp(allrows::kRows[i].section, d->section) && !strcmp(allrows::kRows[i].key, d->key)) return i;
    }
    if (id == kAssetLogRow) {
        for (int i = 0; i < kRowN; ++i)
            if (!strcmp(allrows::kRows[i].section, "Debug") && !strcmp(allrows::kRows[i].key, "AssetLog")) return i;
    }
    if (id >= kOptPlaceFirst && id < kOptPlaceFirst + kOptPlaceMax) {
        const char *sec = nullptr, *key = nullptr;
        if (optpage::AnchorOfId(id, sec, key)) {
            for (int i = 0; i < kRowN; ++i)
                if (!strcmp(allrows::kRows[i].section, sec) && !strcmp(allrows::kRows[i].key, key)) return i;
        }
    }
    if (const N3SectionRow* r = secs::RowOf(id)) return IndexOfAnchor(r->anchor);
    return -1;
}

inline bool Is(int id) { return IndexOfId(id) >= 0; }
inline Entry At(int id) {
    const int i = IndexOfId(id);
    if (i < 0) return {"", "", "", -1};
    return {allrows::kRows[i].section, allrows::kRows[i].key, allrows::kOwners[i], allrows::kRows[i].group};
}
inline bool OwnedBy(int id, const char* mod) { const int i = IndexOfId(id); return i >= 0 && !strcmp(allrows::kOwners[i], mod); }
inline std::string Anchor(int id) { const Entry e = At(id); return std::string(e.section) + "." + e.key; }
inline int Row(const char* section, const char* key) {
    for (int i = 0; i < kRowN; ++i)
        if ((!section || !strcmp(allrows::kRows[i].section, section)) && !strcmp(allrows::kRows[i].key, key)) return IdForIdx(i);
    return -1;
}
inline bool Absent(int id, const char* loaded) { return Is(id) && !OwnedBy(id, "Menu") && !OwnedBy(id, "EngineFix") && !OwnedBy(id, loaded); }
inline setting_ui::Value& Own(int id) { return g_configValues.values[(size_t)ConfigIndex(id)]; }
inline const setting_ui::Def* DefOf(int id) {
    const int i = IndexOfId(id);
    return i >= 0 ? &allrows::kRows[i] : nullptr;
}
inline int Shown(int id) {
    secs::RefreshAll();
    const int i = IndexOfId(id);
    if (i < 0) return secs::MapId(id, false);
    const auto& d = allrows::kRows[i];
    if (const int own = OwnConfigIndex(d.section, d.key); own >= 0) return kSettingRow + own;
    const int s = secs::SlotWith(d.section, d.key);
    return s < secs::kSlotN ? secs::AnchoredId(s, d.section, d.key, -1, false) : -1;
}
inline std::string Raw(int id) {
    const N3SectionRowV3* r = secs::DataOf(Shown(id));
    return r ? r->raw : "(no row)";
}
inline int CfgGroupOf(const char* sec) {
    for (int g = 0; g < modtabs::CfgGroupCount(); ++g)
        if (!_stricmp(modtabs::CfgGroupName(g), sec)) return g;
    return -1;
}
}  // namespace places
