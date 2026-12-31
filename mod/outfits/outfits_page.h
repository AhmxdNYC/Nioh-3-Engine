// outfits_page.h - the two pages' rows, help texts and actions: Outfits (full sets, then a section per armor slot) and
// Outfits > Body (outfit picker, body regions, Advanced, Reset this page). Every outfit, piece and body part is a plain On / Off row.
// The recording tests/fixtures/rows_recorded.txt holds what the pages show and tests/rows_golden_test.cpp compares every row.
// Page side only (outfits.h). No game access, no window: of_pages.h turns the rows into the menu host's page.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../common/reset_client.h"
#include "outfits.h"
#include "outfitany.h"
#include "outfitbody.h"

namespace ofpage {

constexpr uint32_t kWhite = 0x00DEE9EF, kGray = 0x0098A3AA, kDim = 0x007A848A, kGreen = 0x00B0D98A;  // the menu's own row colors
constexpr uint32_t kCyan = 0x00B8C4CE, kOrange = 0x009491F2;

enum PageId { kPageOutfits = 0, kPageBody = 1 };
// row ids (one number space for both pages)
constexpr int kRowMax = outfits::kMaxOutfits, kPieceGroups = 6;  // 5 armor slots + Other
constexpr int kIdEmpty = 1, kIdReset = 2, kIdAny = 3, kIdSec = 10, kIdSet = 100, kIdPiece = 200;
constexpr int kIdBodyEmpty = 1001, kIdBodySkin = 1002, kIdBodyAdv = 1003, kIdBodyReset = 1004, kIdRegion = 1100;
static_assert(kIdSet + kRowMax <= kIdPiece && kIdPiece + kPieceGroups * kRowMax <= kIdBodyEmpty, "row ids do not overlap");

inline const char* const kNotShown = "Not shown in the game, open Mod Forge once";

struct Row {
    int id = -1;  // -1 = a group header, not selectable
    char label[128] = "", state[24] = "", value[64] = "";
    uint32_t lc = kGray, vc = kDim;
};
struct Rows {
    // When every section open would be longer than this, only the section holding the selection stays open (the others show their
    // header), so a long list never loses the selected row. The page service then scrolls what one screen cannot show.
    static constexpr int kBudget = 110;
    static constexpr int kCap = 128;
    Row r[kCap];
    int n = 0;
    Row& Add(int id) {
        Row& x = r[n < kCap ? n : kCap - 1];
        if (n < kCap) ++n;
        x = Row{};
        x.id = id;
        return x;
    }
};

inline bool In(int id, int first, int count) { return id >= first && id < first + count; }
inline int EntryId(const outfits::Entry& e) {
    using namespace outfits;
    switch (e.kind) {
        case kEntHeader: return kIdSec + e.sec;
        case kEntSet: return kIdSet + e.outfit;
        case kEntPiece: return kIdPiece + (e.sec - 1) * kRowMax + e.outfit;
        case kEntOther: return kIdPiece + 5 * kRowMax + e.outfit;
    }
    return kIdEmpty;
}
inline int SectionOf(int id) {  // the section a row is in (-1 = not one)
    if (In(id, kIdSec, outfits::kSections)) return id - kIdSec;
    if (In(id, kIdSet, kRowMax)) return outfits::kSecSets;
    if (id == kIdAny) return outfits::kSecSets;  // stands above the first one
    if (id == kIdReset) return outfits::kSecOther - 1;  // stands below the last one
    if (In(id, kIdPiece, kPieceGroups * kRowMax)) return 1 + (id - kIdPiece) / kRowMax;
    return -1;
}

// ---- Outfits ----------------------------------------------------------------------------------------------------------------
inline void SectionRow(int sec, const outfits::Plan& p, Row& r) {
    using namespace outfits;
    int cnt = 0;
    for (int i = 0; i < g_count && i < kRowMax; ++i) {
        const unsigned m = PieceMask(g_list[i]);
        cnt += sec == kSecSets ? m != 0 : sec == kSecOther ? m == 0 : (int)(m >> (sec - 1) & 1);
    }
    const char* wearing = sec >= 1 && sec <= 5 ? p.piece[sec - 1] : "";
    const char* wname = wearing;
    for (int i = 0; i < g_count; ++i)
        if (wearing[0] && !strcmp(g_list[i].slug, wearing)) wname = g_list[i].name;
    snprintf(r.label, sizeof r.label, "%s %s (%d)%s%s", g_collapsed[sec] ? "+" : "-", SectionName(sec), cnt, wname[0] ? ": " : "", wname);
    snprintf(r.value, sizeof r.value, "%s", g_collapsed[sec] ? "A: open" : "A: fold");
    r.lc = kCyan;
}
inline void Toggle(bool on, bool can, Row& r) {
    snprintf(r.value, sizeof r.value, "%s", on ? "On" : can ? "Off" : "not available");
    r.vc = on ? kGreen : kDim;
}
inline bool IsOn(int id, const outfits::Plan& p) {  // an outfit's row or a piece's row
    using namespace outfits;
    if (In(id, kIdSet, g_count)) return SetOn(id - kIdSet, p);
    const int g = (id - kIdPiece) / kRowMax, i = (id - kIdPiece) % kRowMax;
    return In(id, kIdPiece, 5 * kRowMax) && i < g_count && (p.Mask(g_list[i].slug) >> g & 1);
}
// "Reset this page": the menu's row for every mod (shared/abi/reset_abi.h); what it does here is OutfitsReset below. No Menu tool: no row.
enum { kResetOutfits = 1, kResetBody = 2 };  // the reset service's numbers of the two pages
inline N3Reset g_reset;
inline void ResetRow(int id, int page, Rows& out) {
    if (!N3ResetHas(&g_reset, page)) return;
    Row& r = out.Add(id);
    snprintf(r.label, sizeof r.label, "%s", N3ResetLabel(&g_reset, page));
    snprintf(r.value, sizeof r.value, "%s", N3ResetValue(&g_reset, page));
    r.vc = kCyan;
}
inline void AnyRow(Row& r) {
    snprintf(r.label, sizeof r.label, "Show on any armor");
    Toggle(outfitany::On(), outfitany::g_installed >= 0, r);
}
inline void OutfitRow(int id, const outfits::Plan& p, Row& r) {
    using namespace outfits;
    if (In(id, kIdSec, kSections)) return SectionRow(id - kIdSec, p, r);
    if (In(id, kIdSet, kRowMax)) {
        const Outfit& o = g_list[id - kIdSet];
        int pieces = 0;
        for (int g = 0; g < 5; ++g) pieces += PieceMask(o) >> g & 1;
        snprintf(r.label, sizeof r.label, "%s (%d piece%s)", o.name, pieces, pieces == 1 ? "" : "s");
        return Toggle(IsOn(id, p), o.checked && o.nl > 0, r);
    }
    const int rel = id - kIdPiece, g = rel / kRowMax;  // a piece (group 0..4) or an Other row (group 5)
    const Outfit& o = g_list[rel % kRowMax];
    if (g < 5) snprintf(r.label, sizeof r.label, "%s - %s", o.name, SectionName(1 + g));
    else snprintf(r.label, sizeof r.label, "%s", o.name);
    Toggle(IsOn(id, p), g < 5 && PieceWearable(o, g), r);
}
inline void OutfitsRows(int sel, Rows& out) {  // sel = the selected row's id (-1 = the first row)
    using namespace outfits;
    if (!g_count) {
        Row& r = out.Add(kIdEmpty);
        snprintf(r.label, sizeof r.label, "%s", g_hidden[0] ? kNotShown : "No outfits - turn one on in Mod Forge");
        snprintf(r.value, sizeof r.value, "A: refresh");
        if (!g_hidden[0]) return;
        r.lc = kOrange;
        if (WearsAny()) ResetRow(kIdReset, kResetOutfits, out);  // the way back stays
        return;
    }
    AnyRow(out.Add(kIdAny));
    static Entry e[kSections + (kPieceGroups + 1) * kRowMax + 8];
    const int ecap = (int)(sizeof e / sizeof e[0]), oc = g_count < kRowMax ? g_count : kRowMax;
    const Plan p = PlanNow();
    int k = BuildLayout(g_list, oc, g_collapsed, e, ecap);
    if (k > Rows::kBudget) {
        const int keep = sel < 0 ? kSecSets : SectionOf(sel);
        bool fold[kSections];
        for (int i = 0; i < kSections; ++i) fold[i] = g_collapsed[i] || i != keep;
        k = BuildLayout(g_list, oc, fold, e, ecap);
    }
    for (int i = 0; i < k; ++i) {
        const int id = EntryId(e[i]);
        OutfitRow(id, p, out.Add(id));
    }
    ResetRow(kIdReset, kResetOutfits, out);
}

// ---- Outfits > Body ---------------------------------------------------------------------------------------------------------
inline void BodyRegionRow(const outfitbody::Skin& k, const outfitbody::Auto& a, int i, Rows& out) {
    using namespace outfitbody;
    const Region& rg = g_plan.region[i];
    // group header above the first region of each group (Torso / Arms / Legs; Advanced has its own row)
    if (!rg.Advanced() && (i == 0 || strcmp(g_plan.region[i - 1].group, rg.group))) {
        Row& h = out.Add(-1);
        snprintf(h.label, sizeof h.label, "%s", rg.group);
        h.lc = kCyan;
        h.vc = kWhite;
    }
    Row& r = out.Add(kIdRegion + i);
    snprintf(r.label, sizeof r.label, "%s", rg.name);
    Toggle(RegionOn(rg, k, a), HasRows(k), r);
}
inline void BodyRows(Rows& out) {
    using namespace outfitbody;
    const Skin* k = Current();
    if (!k) {
        Row& r = out.Add(kIdBodyEmpty);
        snprintf(r.label, sizeof r.label, "%s", g_hidden[0] ? kNotShown : "No outfit body parts - turn an outfit on in Mod Forge");
        if (g_hidden[0]) r.lc = kOrange;
        snprintf(r.value, sizeof r.value, "A: refresh");
        return;
    }
    Row& s = out.Add(kIdBodySkin);
    snprintf(s.label, sizeof s.label, "Outfit");
    snprintf(s.state, sizeof s.state, "%s", !HasRows(*k) ? "no body rows" : (k->hide | k->show) ? "changed" : "");
    snprintf(s.value, sizeof s.value, "< %s >", k->name);
    s.vc = kCyan;
    const Auto a = AutoOf(g_plan, g_cur);
    int reg[kMaxRegions];
    const int rc = VisibleRegions(reg, kMaxRegions);
    for (int i = 0; i < rc; ++i)
        if (!g_plan.region[reg[i]].Advanced()) BodyRegionRow(*k, a, reg[i], out);
    if (AnyAdvanced()) {
        Row& adv = out.Add(kIdBodyAdv);
        snprintf(adv.label, sizeof adv.label, "%s Advanced (other bits)", g_adv ? "-" : "+");
        snprintf(adv.value, sizeof adv.value, "%s", g_adv ? "A: fold" : "A: open");
    }
    for (int i = 0; i < rc; ++i)
        if (g_plan.region[reg[i]].Advanced()) BodyRegionRow(*k, a, reg[i], out);
    ResetRow(kIdBodyReset, kResetBody, out);
}
inline void Build(int page, int sel, Rows& out) {
    out.n = 0;
    if (page == kPageBody) BodyRows(out);
    else OutfitsRows(sel, out);
}

// ---- actions: dir 0 = A / Enter, -1 = Left, +1 = Right ------------------------------------------------------------------------
// The two pages' resets, through the service: under the page lock, with this mod's own words when it did something.
inline int32_t OutfitsDiffer(int32_t page) {  // what the save shows is not known here, so the outfits always count: the reset is also the way back for those
    if (page == kResetBody) { const outfitbody::Skin* k = outfitbody::Current(); return k && (k->hide | k->show) ? 1 : 0; }
    return page == kResetOutfits ? 1 : -1;
}
inline int32_t OutfitsReset(int32_t page) {
    if (page == kResetBody) outfitbody::ResetAll();
    else outfitany::On() ? outfitany::PressAllOff() : outfits::RequestAllOff();
    return 0;
}
inline void PressReset(int page, char* status, size_t cap) {
    char say[160];
    const int r = N3ResetPress(&g_reset, page, say, (int32_t)sizeof say);
    if (r != N3RESET_DONE && r != N3RESET_PART) snprintf(status, cap, "%s", say);
}
inline void ActBody(int id, int dir) {
    using namespace outfitbody;
    if (id == kIdBodyEmpty) {
        if (dir >= 0) Refresh();
    } else if (id == kIdBodySkin) {
        Cycle(dir < 0 ? -1 : 1);
        g_status[0] = 0;
    } else if (id == kIdBodyAdv) {
        g_adv = dir == 0 ? !g_adv : dir > 0;
    } else if (id == kIdBodyReset) {
        if (dir == 0) PressReset(kResetBody, g_status, sizeof g_status);
    } else if (In(id, kIdRegion, kMaxRegions)) {
        const int r = id - kIdRegion;
        const Skin* k = Current();
        if (k && r < g_plan.nRegions) SetRegion(r, dir ? dir > 0 : !RegionOn(g_plan.region[r], *k, AutoOf(g_plan, g_cur)));
    }
}
inline void Act(int id, int dir) {
    using namespace outfits;
    if (id >= kIdBodyEmpty) return ActBody(id, dir);
    if (id == kIdEmpty) {
        if (dir >= 0) Refresh();
    } else if (In(id, kIdSec, kSections)) {  // fold / open a section: A toggles, Left folds, Right opens
        bool& c = g_collapsed[id - kIdSec];
        c = dir == 0 ? !c : dir < 0;
    } else if (id == kIdAny) {
        outfitany::Switch(dir ? dir > 0 : !outfitany::On());
    } else if (id == kIdReset) {
        if (dir == 0) PressReset(kResetOutfits, g_status, sizeof g_status);
    } else if (In(id, kIdSet, kRowMax) || In(id, kIdPiece, kPieceGroups * kRowMax)) {  // A switches, Left = off, Right = on
        const Plan p = PlanNow();
        const bool on = IsOn(id, p), want = dir ? dir > 0 : !on;
        const bool set = id < kIdPiece;
        const int g = set ? 5 : (id - kIdPiece) / kRowMax, i = set ? id - kIdSet : (id - kIdPiece) % kRowMax;
        if (i >= g_count || want == on) return;
        if (outfitany::On()) outfitany::Press(i, g, want);
        else if (!want) RequestOff(g_list[i].name, set ? p.Mask(g_list[i].slug) : 1u << g);
        else if (g < 5) RequestPiece(i, g);
        else RequestSet(i);  // Other: no pieces listed; says why nothing can be shown
    }
}

}  // namespace ofpage
