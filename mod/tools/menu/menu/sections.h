// sections.h - EngineFix hosts other mods' page sections in place (shared/abi/sections_abi.h; audit #1, user rules 2 / 13).
// Included by menu/items.h after menu_pages.h (needs CoreApi / CoreFlag from menu_rematch_host.h). Pure rules: sections_calc.h.
//
// A section holds the rows another mod owns (its ini, its texts, its live apply), drawn on the menu's pages exactly where those rows
// always were. Which ones there are, in which order and on which page their loose rows stand, the mods say in their manifests
// (Type=page, Key=section.X, In=, Order=; Know, from modtabs.h), so it never depends on load order; a section of a mod that does not say it
// is found by its name (Discover) and shown after the others of its kind. Placement:
//   - anchored rows: EngineFix keeps walking its own row lists (the catalog loops, kOrder) in their old order. Each catalog key
//     in kOwnedKeys / row id in kOwnedIds belongs to a section owner: in that spot the page shows the owner's row with the same
//     anchor ("Patches.RC"), or nothing when the owner is off (Core flag 0), not loaded or has no such row (rule 13). EngineFix's
//     own row for that key is never shown again. All of it happens in PageRowsBody's add() (MapId), so every page and layout
//     composes the same way.
//   - block rows: AddRows(slot) where the page code places the section. Rows without an anchor, and rows whose anchor is no place of
//     this host or a place somebody else owns: a row is never lost because of its anchor (row_order_calc.h rule 2).
// Row ids: seccalc::RowId(slot, seat). A seat belongs to the row's KEY for the session, so the cursor stays on its row when rows
// above it come or go; the provider refuses a key that is gone.
#pragma once
#include "sections_calc.h"
#include "reset_keeps.h"
#include <string>

namespace secs {

struct Slot {
    std::string svc;   // "section.<Host>.<Page>.<Mod>"
    std::string mod;   // owner (Core flag)
    std::string page;  // the menu's page its loose rows stand on (menu.Advanced); "" = it has only rows with a place
    bool known = false;  // its manifest says it
};
constexpr int kSlotN = seccalc::kSlotCap;
static_assert(kMenuRowCap < seccalc::kBigFirst, "section row ids must stay above every other menu id");
// Block rows of one page at most: PageRows writes into int[kMenuRowCap], next to the host's own rows.
constexpr int kBlockRowsMax = 512;
// Forward hooks resolved after modtabs.h & optimize_rows.h are included
inline bool HasCfgGroup(const char* sec);
inline bool OptPlaceAnchor(int id, const char*& sec, const char*& key);
inline bool HasOptAnchor(const char* anchor);

static_assert(kMenuRowCap >= kBlockRowsMax + kCount + kConfigN + 64, "a page's section rows must fit PageRows' buffer");

inline Slot g_secSlot[kSlotN];  // a slot's index is part of its row ids; a slot never changes its service again
inline int g_slots = 0;
inline const char* SvcOf(int s) { return s < g_slots ? g_secSlot[s].svc.c_str() : nullptr; }
inline const char* ModOf(int s) { return s < g_slots ? g_secSlot[s].mod.c_str() : nullptr; }
inline std::string KindOf(const std::string& svc) { return svc.substr(0, svc.rfind('.')); }  // "section.<Host>.<Page>"
inline void Forget();  // below
inline void Know(const std::string& svc, const std::string& mod, const std::string& page) {
    if (g_slots < kSlotN) g_secSlot[g_slots++] = {svc, mod, page, true};
}

// Catalog keys (catplace::kRows) another mod owns: its section row with anchor "<Section>.<Key>" stands in
// that catalog row's place on every page. Normally set in mod/settings/catalog.json ("owner": "<Mod>", generated into
// catplace::Place::owner); this list is for keys an owner takes without a catalog change (and the menu tests).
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
// Row ids (kOrder rows, e.g. an Experimental switch) whose row comes from whichever section has that anchor.
struct OwnedId {
    int id;
    const char* section;
    const char* key;
};
inline const OwnedId kOwnedIds[] = {
    {kXTR, "Patches", "TR"},
    {kXRTP, "Patches", "RTP"},
    {kAutoCont, "General", "AutoContinueLoad"},
    {-1, nullptr, nullptr},  // end
};

// Places in the menu's own lists (kOrder, their groups and pages) whose row comes from a section, whoever publishes it: the row
// with the anchor "item.<name>". The menu knows the place only; no such section = nothing there.
struct PlaceName {
    int id;
    const char* name;
};
inline const PlaceName kPlaces[] = {
    {kVrr, "VRR"}, {kHitStop, "HitStopFix"}, {kLat, "Latency"}, {kFrameWarp, "FrameWarp"}, {kWorkerCap, "WorkerCap"}, {kP12, "P12"},
    {kW3, "W3"}, {kW3Mode, "W3WineSleep"}, {kR1, "R1"}, {kL1, "L1"}, {kWk, "WK"}, {kL1Wine, "L1OnWine"},
    {kXW6, "W6"}, {kXB, "B"}, {kXPP, "PP"}, {kXFPC, "FPC"}, {kXAABB, "AABB"}, {kXM1, "M1"}, {kXX1, "X1"},
    {kXE1, "E1"}, {kXM2, "M2"}, {kXJ1, "J1"}, {kXS1, "S1"}, {kXIK, "IK"}, {kXTS, "TS"}, {kXWS, "WakeStats"},
    {kXED, "ED"}, {kXGF, "GF"}, {kXWL, "WL"}, {kXWG, "WG"}, {kXTG, "TG"}, {kXDS, "DS"}, {kXLK, "LK"},
    {kXCP, "CP"}, {kXSPF, "SPF"}, {kXMQ, "MQ"}, {kXPT1, "PT1"}, {kXDL, "DL"}, {kXDQ, "DQ"}, {kXP1E7, "P1E7"},
    {kXMA, "MA"}, {kXBPO, "BPO"}, {kXW1B, "W1B"}, {kXRPA, "RPA"}, {kXAS, "AS"}, {kXPJH, "PJH"}, {kXVSMA, "VSMA"},
    {kXLPVR, "LPVR"}, {kXSKYR, "SKYR"}, {kXFOGT, "FOGT"}, {kXCLDR, "CLDR"}, {kXPCM, "PCM"},
    {kFg, "FrameGen"}, {kFgState, "FrameGenState"}, {kUpscaler, "Upscaler"}, {kF1, "FG"}, {kFgWine, "FGOnWine"}, {kFgQueue, "FgQueue"}, {kFwp, "FWP"},
    {kEpPre, "XPRE"}, {kVrs, "VRS"}, {kEp0, "XCLD"}, {kEp1, "XFOG"}, {kEp2, "XGI"}, {kEp3, "XSHD"}, {kEp4, "XSHF"}, {kEp5, "XLOD"}, {kEp6, "XTER"},
    {kEp7, "XPRT"}, {kEp8, "XAO"}, {kEp10, "XFOGS"}, {kEp11, "XSSR"}, {kRd, "RenderDistance"}, {kPvis, "ParticleVisibility"}, {kPsize, "ParticleSize"},
    {kFgMulti, "FrameGenMulti"}, {kVsync, "VSync"}, {kFpsCap, "FpsCap"}, {kFpsNow, "FpsNow"}, {kLighter, "Lighter"},
    {kSharp, "XSHARP"}, {kGpu, "Barriers"}, {kGR2a, "R2a"}, {kGR2b, "R2b"}, {kGR1, "R1gpu"},
};
inline const char* PlaceOf(int id) {
    for (const PlaceName& p : kPlaces)
        if (p.id == id) return p.name;
    return nullptr;
}
inline seccalc::Cache g_cache[kSlotN];
// The first slot with a row for that place, kSlotN = none.
inline int SlotWith(const char* section, const char* key) {
    int s = 0;
    while (s < kSlotN && seccalc::FindAnchor(g_cache[s], section, key) < 0) ++s;
    return s;
}
// Any live section row whose anchor is "<Section>.<key>" (Section != "item"), for remote commands.
inline int FindKeyRow(const char* key) {
    if (!key || !*key) return -1;
    const size_t klen = strlen(key);
    for (int s = 0; s < g_slots; ++s) {
        for (const seccalc::Item& it : g_cache[s].rows) {
            const char* a = it.r.v2.anchor;
            const char* dot = strchr(a, '.');
            if (!dot || dot == a || !strncmp(a, "item.", 5)) continue;
            if (strlen(dot + 1) == klen && !_stricmp(dot + 1, key))
                return seccalc::RowId(kSectionRowFirst, s, it.seat);
        }
    }
    return -1;
}

inline seccalc::Commit g_commit[kSlotN];
inline std::vector<int> g_hostId[kSlotN];  // by seat: the EngineFix row an anchored row stands for (its group header), -1 = a block row
inline char g_note[256] = "";              // last provider note (shown under the list while its row is selected)
inline int g_noteId = -1;
inline void Forget() {
    for (int s = 0; s < g_slots; ++s) g_cache[s] = {};
    g_slots = 0;
}
inline int g_blockRows = 0;                // block rows given to the page being built

// The provider table, or NULL (not published / wrong size).
inline const N3SectionProvider* Table(int slot) {
    if (slot < 0 || slot >= kSlotN || !SvcOf(slot)) return nullptr;
    const Nioh3CoreApi* c = CoreApi();
    if (!NIOH3_CORE_HAS_V4(c)) return nullptr;
    const auto* p = static_cast<const N3SectionProvider*>(N3SvcGet(c, SvcOf(slot), N3_SECTIONS_TABLE_MIN));
    return seccalc::ValidTable(p) ? p : nullptr;
}
// Its rows show: the owner is on, or runs on until the next start of the game (N3SEC_CAP_STAYS).
inline bool On(int slot) {
    if (slot < 0 || slot >= kSlotN || !ModOf(slot)) return false;
    if (CoreFlag(ModOf(slot)) == 1) return true;
    const N3SectionProvider* p = Table(slot);
    return p && p->hdr.version >= 3 && (p->caps & N3SEC_CAP_STAYS);
}

// Find the sections of mods whose manifest does not say one, under the services of a kind that is known. names = the mods the menu knows
// ([Mods]); at most one look a second.
template <class Names>
inline void Discover(const Names& names) {
    static ULONGLONG next = 0;
    const ULONGLONG now = GetTickCount64();
    const Nioh3CoreApi* c = CoreApi();
    if (now < next || !NIOH3_CORE_HAS_V4(c)) return;
    next = now + 1000;
    std::vector<Slot> kinds;  // one of each, with the page where the last one of it stands
    for (int s = 0; s < g_slots; ++s) {
        if (!g_secSlot[s].known) continue;
        size_t k = 0;
        while (k < kinds.size() && kinds[k].svc != KindOf(g_secSlot[s].svc)) ++k;
        if (k == kinds.size()) kinds.push_back({KindOf(g_secSlot[s].svc), "", "", true});
        if (!g_secSlot[s].page.empty()) kinds[k].page = g_secSlot[s].page;
    }
    for (const auto& name : names)
        for (const Slot& kind : kinds) {
            const std::string svc = kind.svc + "." + std::string(name);
            bool known = false;
            for (int s = 0; s < g_slots; ++s) known = known || g_secSlot[s].svc == svc;
            if (known || g_slots >= kSlotN) continue;
            const auto* p = static_cast<const N3SectionProvider*>(N3SvcGet(c, svc.c_str(), N3_SECTIONS_TABLE_MIN));
            if (seccalc::ValidTable(p) && kind.svc == std::string(N3SECTIONS_SVC_PREFIX) + p->host) g_secSlot[g_slots++] = {svc, p->mod, kind.page, false};
        }
}

// This host has a place for the anchor and gives it to this slot (the ini section / curated place belongs to the slot's mod).
inline bool HasPlace(int slot, const char* anchor) {
    if (!anchor || !anchor[0]) return false;
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (seccalc::AnchorIs(anchor, o->section, o->key)) return SlotWith(o->section, o->key) == slot;
    for (const PlaceName& p : kPlaces)
        if (seccalc::AnchorIs(anchor, "item", p.name)) return SlotWith("item", p.name) == slot;
    const char* dot = strchr(anchor, '.');
    if (dot && dot > anchor && dot[1]) {
        const std::string sec(anchor, (size_t)(dot - anchor));
        const char* key = dot + 1;
        if (sec != "item" && OwnConfigIndex(sec.c_str(), key) < 0) {
            const bool inCfg = HasCfgGroup(sec.c_str());
            const bool inOpt = HasOptAnchor(anchor) || (sec == "Debug" && !strcmp(key, "AssetLog"));
            if (inCfg || inOpt) return SlotWith(sec.c_str(), key) == slot;
        }
    }
    return false;
}
inline void Refresh(int slot) {
    const N3SectionProvider* p = Table(slot);
    seccalc::Cache& c = g_cache[slot];
    if (seccalc::Refresh(p, p && On(slot), c) && c.n()) {
        // the same anchor in the same seat keeps its answer: a provider without a revision is read on every page build
        static std::vector<std::pair<uint32_t, bool>> known[kSlotN];
        auto& k = known[slot];
        if (k.size() < c.seatKey.size()) k.resize(c.seatKey.size(), {0u, false});
        size_t i = 0;
        seccalc::Place(c, seccalc::Title(p), [&](const char* anchor) {
            while (c.rows[i].r.v2.anchor != anchor) ++i;
            auto& e = k[(size_t)c.rows[i].seat];
            if (e.first != c.rows[i].anchor) e = {c.rows[i].anchor, HasPlace(slot, anchor)};
            return e.second;
        });
        g_hostId[slot].resize(c.seatKey.size(), -1);
    }
}
// Once per page build (PageRowsBody): every known section's rows as the owner has them now (BUSY keeps the last ones).
inline void RefreshAll() {
    g_blockRows = 0;
    for (int s = 0; s < kSlotN; ++s)
        if (SvcOf(s)) Refresh(s);
}
// Once per frame with the menu's state: a provider that saves late is asked when the menu closes (sections_abi.h commit()).
inline void Frame(bool open) {
    for (int s = 0; s < kSlotN; ++s)
        if (SvcOf(s) && (open || g_commit[s].wasOpen || g_commit[s].due)) g_commit[s].Frame(open && !g_commit[s].due ? nullptr : Table(s), open);
}

inline int AnchoredId(int slot, const char* section, const char* key, int hostId, bool selectable) {
    if (slot < 0 || slot >= kSlotN) return -1;
    const int idx = seccalc::FindAnchor(g_cache[slot], section, key);
    if (idx < 0 || (selectable && !seccalc::Selectable(g_cache[slot].rows[idx].r.v2))) return -1;
    const int seat = g_cache[slot].rows[idx].seat;
    g_hostId[slot][(size_t)seat] = hostId;
    return seccalc::RowId(kSectionRowFirst, slot, seat);
}

// add()'s filter: an id EngineFix still owns comes back unchanged; an owned catalog row / row id becomes its owner's anchored row
// id, or -1 (nothing in that spot).
inline bool g_bypass = false;  // menu tests only: keep place ids unmapped
inline int MapId(int id, bool selectable) {
    if (g_bypass) return id;
    if (id >= kSettingRow && id < kSettingRow + kConfigN) return id;
    if (id == kAssetLogRow) return AnchoredId(SlotWith("Debug", "AssetLog"), "Debug", "AssetLog", id, selectable);
    if (id >= kOptPlaceFirst && id < kOptPlaceFirst + kOptPlaceMax) {
        const char *sec = nullptr, *key = nullptr;
        if (OptPlaceAnchor(id, sec, key)) return AnchoredId(SlotWith(sec, key), sec, key, id, selectable);
        return -1;
    }
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->id == id) return AnchoredId(SlotWith(o->section, o->key), o->section, o->key, id, selectable);
    if (const char* place = PlaceOf(id)) return AnchoredId(SlotWith("item", place), "item", place, id, selectable);
    return id;
}
// The row id is a slot owned by another mod (Menu must not read, write or show it as its own).
inline bool OwnedElsewhere(int id) {
    if (id == kAssetLogRow || (id >= kOptPlaceFirst && id < kOptPlaceFirst + kOptPlaceMax)) return true;
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->id == id) return true;
    return PlaceOf(id) != nullptr;
}
// All live section rows whose anchor belongs to ini section `sec` ("<sec>.<Key>"), for pConfig pages.
template <class Add>
inline void AddConfigGroup(const char* sec, Add&& add, bool selectable) {
    if (!sec || !sec[0]) return;
    const size_t slen = strlen(sec);
    for (int s = 0; s < g_slots; ++s) {
        for (const seccalc::Item& it : g_cache[s].rows) {
            const char* a = it.r.v2.anchor;
            if (_strnicmp(a, sec, slen) != 0 || a[slen] != '.' || !a[slen + 1]) continue;
            const char* key = a + slen + 1;
            if (OwnConfigIndex(sec, key) >= 0) continue;
            if (SlotWith(sec, key) != s) continue;
            if (selectable && !seccalc::Selectable(it.r.v2)) continue;
            g_hostId[s][(size_t)it.seat] = -1;
            add(seccalc::RowId(kSectionRowFirst, s, it.seat));
        }
    }
}

// The loose rows of one section, where the page code places it.
template <class Add>
inline void AddRows(int slot, Add&& add, bool selectable) {
    for (const seccalc::Item& it : g_cache[slot].rows) {
        if (it.placed || (selectable && !seccalc::Selectable(it.r.v2))) continue;
        if (g_blockRows >= kBlockRowsMax) break;
        ++g_blockRows;
        g_hostId[slot][(size_t)it.seat] = -1;
        add(seccalc::RowId(kSectionRowFirst, slot, it.seat));
    }
}
// All loose rows of a page of the menu, in the order of the manifests; the found ones of a kind follow the last known one of it.
template <class Add>
inline void AddPage(const char* page, Add&& add, bool selectable) {
    for (int s = 0; s < g_slots; ++s) {
        if (!g_secSlot[s].known || g_secSlot[s].page != page) continue;
        AddRows(s, add, selectable);
        bool last = true;
        for (int k = s + 1; k < g_slots; ++k) last = last && !(g_secSlot[k].known && g_secSlot[k].page == page && KindOf(g_secSlot[k].svc) == KindOf(g_secSlot[s].svc));
        for (int k = 0; last && k < g_slots; ++k)
            if (!g_secSlot[k].known && g_secSlot[k].page == page && KindOf(g_secSlot[k].svc) == KindOf(g_secSlot[s].svc)) AddRows(k, add, selectable);
    }
}

// The cached row behind a menu id, or NULL.
inline const seccalc::Item* ItemOf(int id) {
    int slot = -1, seat = -1;
    return seccalc::Decode(kSectionRowFirst, id, slot, seat) ? seccalc::AtSeat(g_cache[slot], seat) : nullptr;
}
inline const N3SectionRow* RowOf(int id) {
    const seccalc::Item* it = ItemOf(id);
    return it ? &it->r.v2 : nullptr;
}
// The row with its value as data (kind 0 = the provider tells only the texts), or NULL.
inline const N3SectionRowV3* DataOf(int id) {
    const seccalc::Item* it = ItemOf(id);
    return it ? &it->r : nullptr;
}
inline bool IsRow(int id) {
    int slot = -1, seat = -1;
    return seccalc::Decode(kSectionRowFirst, id, slot, seat);
}
// The EngineFix row an anchored section row stands in for (the draw keeps that row's group header), else -1.
inline int HostId(int id) {
    int slot = -1, seat = -1;
    if (!seccalc::Decode(kSectionRowFirst, id, slot, seat)) return -1;
    const seccalc::Item* it = seccalc::AtSeat(g_cache[slot], seat);
    return it && it->placed && (size_t)seat < g_hostId[slot].size() ? g_hostId[slot][(size_t)seat] : -1;
}
// The row at a place of the menu (kPlaces) as last read, or NULL (no section has it).
inline const N3SectionRowV3* AtPlace(int id) {
    const char* place = PlaceOf(id);
    const int slot = place ? SlotWith("item", place) : kSlotN;
    return slot < kSlotN ? &g_cache[slot].rows[(size_t)seccalc::FindAnchor(g_cache[slot], "item", place)].r : nullptr;
}
// What the sections say about saving, together: unsaved presses, a save that runs, one that failed (*err = why).
inline uint32_t SaveNow(uint32_t* err = nullptr) {
    uint32_t worst = N3SEC_SAVE_IDLE;
    const auto rank = [](uint32_t s) { return s == N3SEC_SAVE_RUNNING ? 4 : s == N3SEC_SAVE_FAILED ? 3 : s == N3SEC_SAVE_UNSAVED ? 2 : s == N3SEC_SAVE_OK ? 1 : 0; };
    for (int s = 0; s < kSlotN; ++s) {
        if (!SvcOf(s) || rank(g_commit[s].Save(Table(s))) <= rank(worst)) continue;
        worst = g_commit[s].save;
        if (err) *err = g_commit[s].error;
    }
    return worst;
}
// The live numbers the sections send for under the list (N3SectionStatus.line).
template <class Add>
inline void StatusLines(Add&& add) {
    static N3SectionStatus last[kSlotN];  // a busy provider keeps the lines it had
    for (int s = 0; s < kSlotN; ++s) {
        if (!SvcOf(s) || !On(s)) continue;
        seccalc::Status(Table(s), last[s]);
        for (uint32_t i = 0; i < last[s].line_n; ++i) add(last[s].line[i]);
    }
}
// The Save row: ask every section now (closing the menu asks by itself, Frame).
inline void SaveAll() {
    for (int s = 0; s < kSlotN; ++s)
        if (SvcOf(s)) g_commit[s].due = true;
}
inline bool Stepper(int id) {
    const N3SectionRow* r = RowOf(id);
    return r && (r->flags & N3SEC_ROW_STEPPER);
}
inline bool Resettable(int id) {
    const N3SectionRow* r = RowOf(id);
    return r && (r->flags & N3SEC_ROW_RESET);
}

inline void Note(int id, int res, const char* note) {
    if (res != N3SEC_OK || !note[0]) return;
    snprintf(g_note, sizeof g_note, "%s", note);
    g_noteId = id;
}
// A press on a section row: by key. Returns true when the id was a section row (handled or not).
inline bool Change(int id, int dir) {
    int slot = -1, seat = -1;
    if (!seccalc::Decode(kSectionRowFirst, id, slot, seat)) return false;
    const N3SectionRow* r = RowOf(id);
    if (!r || !seccalc::Selectable(*r) || (r->flags & N3SEC_ROW_DISABLED)) return true;
    char note[sizeof g_note];
    Note(id, seccalc::Press(Table(slot), r->key, dir, note, sizeof note), note);
    Refresh(slot);  // the new value shows this frame
    return true;
}
// A section row to a raw value (a picked list entry, a dragged slider). false = not possible: step it with Change.
inline bool SetValue(int id, const char* raw) {
    int slot = -1, seat = -1;
    const N3SectionRow* r = RowOf(id);
    if (!r || !seccalc::Selectable(*r) || (r->flags & N3SEC_ROW_DISABLED) || !seccalc::Decode(kSectionRowFirst, id, slot, seat)) return false;
    char note[sizeof g_note];
    const int res = seccalc::SetRaw(Table(slot), r->key, raw, note, sizeof note);
    Note(id, res, note);
    Refresh(slot);
    return res == N3SEC_OK;
}

// One row back to its owner's shipped default. false = refused or not a section row.
inline bool Reset(int id) {
    int slot = -1, seat = -1;
    const N3SectionRow* r = RowOf(id);
    if (!r || !(r->flags & N3SEC_ROW_RESET) || !seccalc::Decode(kSectionRowFirst, id, slot, seat)) return false;
    char note[sizeof g_note];
    const bool ok = seccalc::Press(Table(slot), r->key, N3SEC_DIR_RESET, note, sizeof note) == N3SEC_OK;
    Refresh(slot);
    return ok;
}
// "Reset this page": each resettable section row on the page goes back to its owner's shipped default (by key). Returns how many.
template <class Ids>
inline int ResetOnPage(const Ids& ids, int n) {
    int count = 0;
    for (int i = 0; i < n; ++i) {
        int slot = -1, idx = -1;
        if (!seccalc::Decode(kSectionRowFirst, ids[i], slot, idx)) continue;
        const N3SectionRow* r = RowOf(ids[i]);
        if (!r || !(r->flags & N3SEC_ROW_RESET) || !On(slot)) continue;
        char note[sizeof g_note];
        if (seccalc::Press(Table(slot), r->key, N3SEC_DIR_RESET, note, sizeof note) == N3SEC_OK) ++count;
    }
    for (int s = 0; s < kSlotN && count; ++s)
        if (SvcOf(s)) Refresh(s);
    return count;
}

// "Reset all mods": every section's rows that are not at their default (its owner says so since v4), wherever they show.
template <class F>
inline void EachMoved(F&& f) {
    for (int s = 0; s < kSlotN; ++s)
        if (SvcOf(s) && On(s))
            for (const seccalc::Item& it : g_cache[s].rows)
                if ((it.r.v2.flags & (N3SEC_ROW_RESET | N3SEC_ROW_NOT_DEFAULT)) == (N3SEC_ROW_RESET | N3SEC_ROW_NOT_DEFAULT) && !resetrows::KeptAnchor(it.r.v2.anchor)) f(s, it.r.v2.key);
}
inline int Moved() {
    RefreshAll();
    int n = 0;
    EachMoved([&](int, uint32_t) { ++n; });
    return n;
}
inline int ResetMoved() {  // how many could not be
    std::vector<std::pair<int, uint32_t>> rows;
    EachMoved([&](int s, uint32_t key) { rows.push_back({s, key}); });
    int failed = 0;
    for (const auto& r : rows) {
        int res = N3SEC_BUSY;
        for (int i = 0; i < 5 && res == N3SEC_BUSY; ++i) { if (i) Sleep(1); res = seccalc::Press(Table(r.first), r.second, N3SEC_DIR_RESET, nullptr, 0); }
        failed += res != N3SEC_OK;
    }
    RefreshAll();
    return failed;
}

// The help of a section row: the provider's full texts, its answer to the last press instead of the second one. false = no such row.
inline bool HelpOf(int id, N3SectionHelp& h) {
    int slot = -1, seat = -1;
    const N3SectionRow* r = RowOf(id);
    if (!r || !seccalc::Decode(kSectionRowFirst, id, slot, seat)) return false;
    seccalc::Help(Table(slot), *r, h);
    if (g_noteId == id && g_note[0]) snprintf(h.effect, sizeof h.effect, "%s", g_note);
    return true;
}
// Help lines for the selected section row. false = not a section row.
inline bool Explain(int sel, char* what, size_t wn, char* effect, size_t en) {
    if (!IsRow(sel)) return false;
    static N3SectionHelp h;  // render thread only
    const bool ok = HelpOf(sel, h);
    snprintf(what, wn, "%s", ok ? h.what : "");
    snprintf(effect, en, "%s%s%s", ok ? h.effect : "", ok && h.effect[0] && h.note[0] ? " " : "", ok ? h.note : "");
    return true;
}

}  // namespace secs
