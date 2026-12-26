// sections.h - EngineFix hosts other mods' page sections in place (shared/abi/sections_abi.h; audit #1, user rules 2 / 13).
// Included by menu/items.h after menu_pages.h (needs CoreApi / CoreFlag from menu_rematch_host.h). Pure rules: sections_calc.h.
//
// A section holds the rows another mod owns (its ini, its texts, its live apply), drawn on EngineFix's pages exactly where those
// rows always were. kSecSlots is the fixed list of section services this host knows, so their order never depends on load order;
// any other mod's section for one of the pages in kPages is found by its name (Discover) and shown after them. Placement:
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
    const char* svc;  // "section.EngineFix.<Page>.<Mod>"
    const char* mod;  // owner (Core flag)
};
// Fixed slot indices (a slot's index is part of its row ids, so an index never moves; append-only).
enum : int { kSlotStreaming = 0, kSlotFramePacing = 1, kSlotFpsShaders = 2, kSlotDiagnostics = 3, kSlotGameState = 4, kSlotSkipLoadPrompt = 5, kSlotEngineFix = 6 };
inline const Slot kSecSlots[seccalc::kSlotMax] = {
    /* 0 */ {"section.EngineFix.Cpu.Streaming", "Streaming"},
    /* 1 */ {"section.EngineFix.Game.FramePacing", "FramePacing"},
    /* 2 */ {"section.EngineFix.Gpu.FpsShaders", "FpsShaders"},
    /* 3 */ {"section.EngineFix.Cpu.Diagnostics", "Diagnostics"},
    /* 4 */ {"section.EngineFix.Game.GameState", "GameState"},
    /* 5 */ {"section.EngineFix.Game.SkipLoadPrompt", "SkipLoadPrompt"},
    /* 6 */ {"section.EngineFix.Game.EngineFix", "EngineFix"},
    /* 7 free */ {},
};
constexpr int kSlotN = seccalc::kSlotCap;
static_assert(kMenuRowCap < seccalc::kBigFirst, "section row ids must stay above every other menu id");
// Block rows of one page at most: PageRows writes into int[kMenuRowCap], next to the host's own rows.
constexpr int kBlockRowsMax = 512;
static_assert(kMenuRowCap >= kBlockRowsMax + kCount + kPlaceN + 64, "a page's section rows must fit PageRows' buffer");

// The pages that take sections, and the slot whose block ends the page's sections (the found ones come after it).
struct HostPage {
    const char* host;
    int last;
};
inline const HostPage kPages[] = {{"EngineFix.Cpu", kSlotDiagnostics}, {"EngineFix.Gpu", kSlotFpsShaders}, {"EngineFix.Game", kSlotEngineFix}};
struct Found {
    std::string svc, mod;
    int page = -1;  // kPages
};
inline Found g_found[kSlotN];  // the free slots and those after them: sections found by name; a slot never changes its service again
inline const char* SvcOf(int s) { return s < seccalc::kSlotMax && kSecSlots[s].svc ? kSecSlots[s].svc : g_found[s].page >= 0 ? g_found[s].svc.c_str() : nullptr; }
inline const char* ModOf(int s) { return s < seccalc::kSlotMax && kSecSlots[s].mod ? kSecSlots[s].mod : g_found[s].page >= 0 ? g_found[s].mod.c_str() : nullptr; }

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
// EngineFix row ids (kOrder rows, e.g. an Experimental switch) another mod owns now; same rule with the anchor given here.
struct OwnedId {
    int id;
    const char* section;
    const char* key;
    int slot;
};
inline const OwnedId kOwnedIds[] = {
    {kXTR, "Patches", "TR", kSlotFramePacing},
    {kXRTP, "Patches", "RTP", kSlotFramePacing},
    {kAutoCont, "General", "AutoContinueLoad", kSlotSkipLoadPrompt},
    {-1, nullptr, nullptr, -1},  // end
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

// The slot of the mod that owns the setting at place i, -1 = the menu's own row.
inline int CatalogOwnerSlot(int i) {
    const char* own = catplace::kRows[i].owner;
    if (!strcmp(own, "Menu")) own = "";
    if (own[0])
        for (int s = 0; s < kSlotN; ++s)
            if (ModOf(s) && !strcmp(ModOf(s), own)) return s;
    const auto& d = catplace::kRows[i];
    for (const OwnedKey* o = kOwnedKeys; o->section; ++o)
        if (!strcmp(o->section, d.section) && !strcmp(o->key, d.key)) return o->slot;
    return own[0] ? kSlotN : -1;  // an owner this host has no slot for: still not the menu's (no row)
}

inline seccalc::Commit g_commit[kSlotN];
inline std::vector<int> g_hostId[kSlotN];  // by seat: the EngineFix row an anchored row stands for (its group header), -1 = a block row
inline char g_note[256] = "";              // last provider note (shown under the list while its row is selected)
inline int g_noteId = -1;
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

// Find the sections of mods this host has no fixed slot for. names = the mods the menu knows ([Mods]); at most one look a second.
template <class Names>
inline void Discover(const Names& names) {
    static ULONGLONG next = 0;
    const ULONGLONG now = GetTickCount64();
    const Nioh3CoreApi* c = CoreApi();
    if (now < next || !NIOH3_CORE_HAS_V4(c)) return;
    next = now + 1000;
    for (const auto& name : names)
        for (int pg = 0; pg < (int)(sizeof kPages / sizeof kPages[0]); ++pg) {
            const std::string svc = std::string(N3SECTIONS_SVC_PREFIX) + kPages[pg].host + "." + std::string(name);
            int slot = -1;
            bool known = false;
            for (int s = 0; s < kSlotN && !known; ++s) {
                if (SvcOf(s)) known = svc == SvcOf(s);
                else if (slot < 0) slot = s;
            }
            if (known || slot < 0) continue;
            const auto* p = static_cast<const N3SectionProvider*>(N3SvcGet(c, svc.c_str(), N3_SECTIONS_TABLE_MIN));
            if (seccalc::ValidTable(p) && !strcmp(p->host, kPages[pg].host)) g_found[slot] = {svc, p->mod, pg};
        }
}

// This host has a place for the anchor and gives it to this slot (the catalog row / row id belongs to the slot's mod).
inline bool HasPlace(int slot, const char* anchor) {
    for (int i = 0; i < kPlaceN; ++i)
        if (seccalc::AnchorIs(anchor, catplace::kRows[i].section, catplace::kRows[i].key)) return CatalogOwnerSlot(i) == slot;
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->slot == slot && seccalc::AnchorIs(anchor, o->section, o->key)) return true;
    for (const PlaceName& p : kPlaces)
        if (seccalc::AnchorIs(anchor, "item", p.name)) return SlotWith("item", p.name) == slot;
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
inline bool g_bypass = false;  // menu tests only: compose the page as EngineFix did before any row moved (the golden order)
inline int MapId(int id, bool selectable) {
    if (g_bypass) return id;
    if (id >= kSettingRow && id < kSettingRow + kPlaceN) {
        const int slot = CatalogOwnerSlot(id - kSettingRow);
        if (slot < 0) return id;
        const auto& d = catplace::kRows[id - kSettingRow];
        return AnchoredId(slot, d.section, d.key, id, selectable);
    }
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->id == id) return AnchoredId(o->slot, o->section, o->key, id, selectable);
    if (const char* place = PlaceOf(id)) return AnchoredId(SlotWith("item", place), "item", place, id, selectable);
    return id;
}
// The catalog key / row id is owned by another mod (EngineFix must not read, write or show it as its own).
inline bool OwnedElsewhere(int id) {
    if (id >= kSettingRow && id < kSettingRow + kPlaceN) return CatalogOwnerSlot(id - kSettingRow) >= 0;
    for (const OwnedId* o = kOwnedIds; o->section; ++o)
        if (o->id == id) return true;
    return PlaceOf(id) != nullptr;
}

inline const HostPage* PageEndingWith(int slot) {
    for (const HostPage& p : kPages)
        if (p.last == slot) return &p;
    return nullptr;
}
// The section's block rows where the page code places the section; after the page's last fixed section also the found ones.
template <class Add>
inline void AddRows(int slot, Add&& add, bool selectable) {
    if (slot < 0 || slot >= kSlotN) return;
    for (const seccalc::Item& it : g_cache[slot].rows) {
        if (it.placed || (selectable && !seccalc::Selectable(it.r.v2))) continue;
        if (g_blockRows >= kBlockRowsMax) break;
        ++g_blockRows;
        g_hostId[slot][(size_t)it.seat] = -1;
        add(seccalc::RowId(kSectionRowFirst, slot, it.seat));
    }
    if (const HostPage* pg = PageEndingWith(slot))
        for (int s = 0; s < kSlotN; ++s)
            if (g_found[s].page >= 0 && &kPages[g_found[s].page] == pg) AddRows(s, add, selectable);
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
