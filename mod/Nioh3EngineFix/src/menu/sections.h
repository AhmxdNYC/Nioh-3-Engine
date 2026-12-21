// sections.h - EngineFix hosts other mods' page sections in place (shared/abi/sections_abi.h; audit #1, user rules 2 / 13).
// Included by menu/items.h after menu_pages.h (needs CoreApi / CoreFlag from menu_rematch_host.h). Pure rules: sections_calc.h.
//
// A section holds the rows another mod owns (its ini, its texts, its live apply), drawn on EngineFix's pages exactly where those
// rows always were. kSecSlots is the fixed list of section services this host knows (one per mod), so nothing depends on load
// order. Placement:
//   - anchored rows: EngineFix keeps walking its own row lists (the catalog loops, kOrder) in their old order. Each catalog key
//     in kOwnedKeys / row id in kOwnedIds belongs to a section owner: in that spot the page shows the owner's row with the same
//     anchor ("Patches.RC"), or nothing when the owner is off (Core flag 0), not loaded or has no such row (rule 13). EngineFix's
//     own row for that key is never shown again. All of it happens in PageRowsBody's add() (MapId), so every page and layout
//     composes the same way.
//   - block rows (no anchor): AddRows(slot) where the page code places the section.
// Row ids: kSectionRowFirst + slot * 48 + index (menu_pages.h). The cursor and presses go by the row's KEY (the cache maps
// id -> key at press time; the provider refuses a key that is gone).
#pragma once
#include "sections_calc.h"

namespace secs {

struct Slot {
    const char* svc;  // "section.EngineFix.<Page>.<Mod>"
    const char* mod;  // owner (Core flag)
};
// Fixed slot indices (a slot's index is part of its row ids, so an index never moves; append-only).
enum : int { kSlotStreaming = 0, kSlotFramePacing = 1, kSlotFpsShaders = 2, kSlotDiagnostics = 3 };
inline const Slot kSecSlots[seccalc::kSlotMax] = {
    /* 0 */ {"section.EngineFix.Cpu.Streaming", "Streaming"},
    /* 1 */ {"section.EngineFix.Game.FramePacing", "FramePacing"},
    /* 2 */ {"section.EngineFix.Gpu.FpsShaders", "FpsShaders"},
    /* 3 */ {"section.EngineFix.Cpu.Diagnostics", "Diagnostics"},
    /* 4..7 free */ {}, {}, {}, {},
};
constexpr int kSlotN = seccalc::kSlotMax;

// Catalog keys ([Section] Key of kConfigSettings) another mod owns now: its section row with anchor "<Section>.<Key>" stands in
// that catalog row's place on every page. Normally set in mod/settings/catalog.json ("owner": "<Mod>", generated into
// kConfigOwner); this list is for keys an owner takes without a catalog change (and the menu tests).
struct OwnedKey {
    const char* section;
    const char* key;
    int slot;
};
inline const OwnedKey kOwnedKeys[] = {
#ifdef N3_SECTIONS_TEST_OWNED
    N3_SECTIONS_TEST_OWNED  // menu_tabbar_test: a key its fake section owns
#endif
    {nullptr, nullptr, -1},  // end
};
// EngineFix row ids (kOrder rows, e.g. an Experimental switch) another mod owns now; same rule with the anchor given here.
struct OwnedId {
    int id;
    const char* section;
    const char* key;
    int slot;
};
inline const OwnedId kOwnedIds[] = {
    {-1, nullptr, nullptr, -1},  // end
};

// The slot of the mod that owns catalog row i now, -1 = EngineFix's own row.
inline int CatalogOwnerSlot(int i) {
    const char* own = kConfigOwner[i];
    if (own && own[0])
        for (int s = 0; s < seccalc::kSlotMax; ++s)
            if (kSecSlots[s].mod && !strcmp(kSecSlots[s].mod, own)) return s;
    const auto& d = kConfigSettings[i];
    for (const OwnedKey* o = kOwnedKeys; o->section; ++o)
        if (!strcmp(o->section, d.section) && !strcmp(o->key, d.key)) return o->slot;
    return own && own[0] ? seccalc::kSlotMax : -1;  // an owner this host has no slot for: still not EngineFix's (no row)
}

inline seccalc::Cache g_cache[seccalc::kSlotMax];
inline int g_hostId[seccalc::kIdSpan];  // the EngineFix row an anchored row stands for (its group header), -1 = a block row
inline char g_note[160] = "";           // last provider note (shown under the list while its row is selected)
inline int g_noteId = -1;

// The provider table, or NULL (not published / wrong size).
inline const N3SectionProvider* Table(int slot) {
    if (slot < 0 || slot >= kSlotN || !kSecSlots[slot].svc) return nullptr;
    const Nioh3CoreApi* c = CoreApi();
    if (!NIOH3_CORE_HAS_V4(c)) return nullptr;
    const auto* p = static_cast<const N3SectionProvider*>(N3SvcGet(c, kSecSlots[slot].svc, N3_SECTIONS_TABLE_MIN));
    return seccalc::ValidTable(p) ? p : nullptr;
}
inline bool On(int slot) { return slot >= 0 && slot < kSlotN && kSecSlots[slot].mod && CoreFlag(kSecSlots[slot].mod) == 1; }

// Once per page build (PageRowsBody): every known section's rows as the owner has them now (BUSY keeps the last ones).
inline void RefreshAll() {
    for (int s = 0; s < kSlotN; ++s) {
        if (!kSecSlots[s].svc) continue;
        const N3SectionProvider* p = Table(s);
        seccalc::Refresh(p, p && On(s), g_cache[s]);
    }
}

inline int AnchoredId(int slot, const char* section, const char* key, int hostId, bool selectable) {
    if (slot < 0 || slot >= kSlotN) return -1;
    const int idx = seccalc::FindAnchor(g_cache[slot], section, key);
    if (idx < 0 || (selectable && !seccalc::Selectable(g_cache[slot].rows[idx]))) return -1;
    const int rid = seccalc::RowId(kSectionRowFirst, slot, idx);
    if (rid >= 0) g_hostId[rid - kSectionRowFirst] = hostId;
    return rid;
}

// add()'s filter: an id EngineFix still owns comes back unchanged; an owned catalog row / row id becomes its owner's anchored row
// id, or -1 (nothing in that spot).
inline bool g_bypass = false;  // menu tests only: compose the page as EngineFix did before any row moved (the golden order)
inline int MapId(int id, bool selectable) {
    if (g_bypass) return id;
    if (id >= kSettingRow && id < kSettingRow + kConfigN) {
        const int slot = CatalogOwnerSlot(id - kSettingRow);
        if (slot < 0) return id;
        const auto& d = kConfigSettings[id - kSettingRow];
        return AnchoredId(slot, d.section, d.key, id, selectable);
    }
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->id == id) return AnchoredId(o->slot, o->section, o->key, id, selectable);
    return id;
}
// The catalog key / row id is owned by another mod (EngineFix must not read, write or show it as its own).
inline bool OwnedElsewhere(int id) {
    if (id >= kSettingRow && id < kSettingRow + kConfigN) return CatalogOwnerSlot(id - kSettingRow) >= 0;
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->id == id) return true;
    return false;
}

// The section's block rows (rows without an anchor) where the page code places the section.
template <class Add>
inline void AddRows(int slot, Add&& add, bool selectable) {
    if (slot < 0 || slot >= kSlotN) return;
    for (uint32_t i = 0; i < g_cache[slot].n; ++i) {
        const N3SectionRow& r = g_cache[slot].rows[i];
        if (!seccalc::InBlock(r) || (selectable && !seccalc::Selectable(r))) continue;
        const int rid = seccalc::RowId(kSectionRowFirst, slot, (int)i);
        if (rid < 0) continue;
        g_hostId[rid - kSectionRowFirst] = -1;
        add(rid);
    }
}

// The cached row behind a menu id, or NULL.
inline const N3SectionRow* RowOf(int id) {
    int slot = -1, idx = -1;
    if (!seccalc::Decode(kSectionRowFirst, id, slot, idx) || slot >= kSlotN) return nullptr;
    const seccalc::Cache& c = g_cache[slot];
    return (uint32_t)idx < c.n ? &c.rows[idx] : nullptr;
}
inline bool IsRow(int id) {
    int slot = -1, idx = -1;
    return seccalc::Decode(kSectionRowFirst, id, slot, idx);
}
// The EngineFix row an anchored section row stands in for (the draw keeps that row's group header), else -1.
inline int HostId(int id) {
    const N3SectionRow* r = RowOf(id);
    return r && !seccalc::InBlock(*r) ? g_hostId[id - kSectionRowFirst] : -1;
}
inline bool Stepper(int id) {
    const N3SectionRow* r = RowOf(id);
    return r && (r->flags & N3SEC_ROW_STEPPER);
}
inline bool Resettable(int id) {
    const N3SectionRow* r = RowOf(id);
    return r && (r->flags & N3SEC_ROW_RESET);
}

// A press on a section row: by key. Returns true when the id was a section row (handled or not).
inline bool Change(int id, int dir) {
    int slot = -1, idx = -1;
    if (!seccalc::Decode(kSectionRowFirst, id, slot, idx)) return false;
    const N3SectionRow* r = RowOf(id);
    if (!r || !seccalc::Selectable(*r)) return true;
    const uint32_t key = r->key;
    char note[sizeof g_note];
    const int res = seccalc::Press(Table(slot), key, dir, note, sizeof note);
    if (res == N3SEC_OK && note[0]) {
        snprintf(g_note, sizeof g_note, "%s", note);
        g_noteId = id;
    }
    seccalc::Refresh(Table(slot), On(slot), g_cache[slot]);  // the new value shows this frame
    return true;
}

// "Reset this page": each resettable section row on the page goes back to its owner's shipped default (by key). Returns how many.
template <class Ids>
inline int ResetOnPage(const Ids& ids, int n) {
    int count = 0;
    for (int i = 0; i < n; ++i) {
        int slot = -1, idx = -1;
        if (!seccalc::Decode(kSectionRowFirst, ids[i], slot, idx) || slot >= kSlotN) continue;
        const N3SectionRow* r = RowOf(ids[i]);
        if (!r || !(r->flags & N3SEC_ROW_RESET) || !On(slot)) continue;
        char note[sizeof g_note];
        if (seccalc::Press(Table(slot), r->key, N3SEC_DIR_RESET, note, sizeof note) == N3SEC_OK) ++count;
    }
    for (int s = 0; s < kSlotN && count; ++s)
        if (kSecSlots[s].svc) seccalc::Refresh(Table(s), On(s), g_cache[s]);
    return count;
}

// Help lines for the selected section row. false = not a section row.
inline bool Explain(int sel, char* what, size_t wn, char* effect, size_t en) {
    const N3SectionRow* r = RowOf(sel);
    if (!IsRow(sel)) return false;
    snprintf(what, wn, "%s", r ? r->what : "");
    snprintf(effect, en, "%s", r && g_noteId == sel && g_note[0] ? g_note : r ? r->effect : "");
    return true;
}

}  // namespace secs
