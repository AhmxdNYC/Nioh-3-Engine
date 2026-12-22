// outfits_page.h - the two pages' rows, help texts and actions: Outfits (full sets, then a section per armor slot) and
// Outfits > Body (outfit picker, body regions, Advanced, Reset all). Moved unchanged from Engine Fix's menu (2.0.28); the
// recording tests/fixtures/rows_before_move.txt holds what they showed there and tests/rows_golden_test.cpp compares every row.
// Page side only (outfits.h). No game access, no window: of_pages.h turns the rows into the menu host's page.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "outfits.h"
#include "outfitbody.h"

namespace ofpage {

constexpr uint32_t kWhite = 0x00DEE9EF, kGray = 0x0098A3AA, kDim = 0x007A848A, kGreen = 0x00B0D98A;  // the menu's own row colors
constexpr uint32_t kCyan = 0x00B8C4CE, kOrange = 0x009491F2;

enum PageId { kPageOutfits = 0, kPageBody = 1 };
// row ids (one number space for both pages)
constexpr int kRowMax = outfits::kMaxOutfits, kPieceGroups = 6;  // 5 armor slots + Other
constexpr int kIdEmpty = 1, kIdOriginal = 2, kIdSec = 10, kIdSlotOrig = 20, kIdSet = 100, kIdPiece = 200;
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
        case kEntAllOriginal: return kIdOriginal;
        case kEntPiece: return kIdPiece + (e.sec - 1) * kRowMax + e.outfit;
        case kEntSlotOriginal: return kIdSlotOrig + e.sec - 1;
        case kEntOther: return kIdPiece + 5 * kRowMax + e.outfit;
    }
    return kIdEmpty;
}
inline int SectionOf(int id) {  // the section a row is in (-1 = not one)
    if (In(id, kIdSec, outfits::kSections)) return id - kIdSec;
    if (id == kIdOriginal || In(id, kIdSet, kRowMax)) return outfits::kSecSets;
    if (In(id, kIdSlotOrig, 5)) return 1 + id - kIdSlotOrig;
    if (In(id, kIdPiece, kPieceGroups * kRowMax)) return 1 + (id - kIdPiece) / kRowMax;
    return -1;
}

// ---- Outfits ----------------------------------------------------------------------------------------------------------------
inline void SectionRow(int sec, Row& r) {
    using namespace outfits;
    int cnt = 0;
    for (int i = 0; i < g_count && i < kRowMax; ++i) {
        const unsigned m = PieceMask(g_list[i]);
        cnt += sec == kSecSets ? m != 0 : sec == kSecOther ? m == 0 : (int)(m >> (sec - 1) & 1);
    }
    const char* wearing = sec >= 1 && sec <= 5 ? g_saved.piece[sec - 1] : "";
    const char* wname = wearing;
    for (int i = 0; i < g_count; ++i)
        if (wearing[0] && !strcmp(g_list[i].slug, wearing)) wname = g_list[i].name;
    snprintf(r.label, sizeof r.label, "%s %s (%d)%s%s", g_collapsed[sec] ? "+" : "-", SectionName(sec), cnt, wname[0] ? ": " : "", wname);
    snprintf(r.value, sizeof r.value, "%s", g_collapsed[sec] ? "A: open" : "A: fold");
    r.lc = kCyan;
}
inline void SetRow(const outfits::Outfit& o, bool anyPiece, Row& r) {
    using namespace outfits;
    const unsigned m = PieceMask(o);
    bool all = m != 0;
    for (int g = 0; g < 5; ++g)
        if (m >> g & 1) all &= !strcmp(g_saved.piece[g], o.slug);
    if (!anyPiece) all = g_saved.worn[0] && !strcmp(g_saved.worn, o.slug);  // record from 2.0.11-test8: one outfit, no pieces
    int pieces = 0;
    for (int g = 0; g < 5; ++g) pieces += m >> g & 1;
    snprintf(r.label, sizeof r.label, "%s (%d piece%s)", o.name, pieces, pieces == 1 ? "" : "s");
    snprintf(r.state, sizeof r.state, "%s", all ? "Wearing" : "");
    snprintf(r.value, sizeof r.value, "%s", o.checked && o.nl > 0 ? "A: wear all" : "not available");
}
inline void OutfitRow(int id, Row& r) {
    using namespace outfits;
    const Saved& sv = g_saved;
    if (In(id, kIdSec, kSections)) return SectionRow(id - kIdSec, r);
    bool anyPiece = false;
    for (const auto& p : sv.piece) anyPiece |= p[0] != 0;
    bool worn = false;
    if (id == kIdOriginal) {
        snprintf(r.label, sizeof r.label, "Original look (every piece)");
        worn = !anyPiece && !sv.worn[0];
        snprintf(r.value, sizeof r.value, "A: wear");
    } else if (In(id, kIdSlotOrig, 5)) {
        const int g = id - kIdSlotOrig;
        snprintf(r.label, sizeof r.label, "Original %s", SectionName(1 + g));
        worn = !sv.piece[g][0] && !(sv.worn[0] && !anyPiece);
        snprintf(r.value, sizeof r.value, "A: wear");
    } else if (In(id, kIdSet, kRowMax)) {
        SetRow(g_list[id - kIdSet], anyPiece, r);
        worn = r.state[0] != 0;
    } else {  // a piece (group 0..4) or an Other row (group 5)
        const int rel = id - kIdPiece, g = rel / kRowMax;
        const Outfit& o = g_list[rel % kRowMax];
        if (g < 5) {
            snprintf(r.label, sizeof r.label, "%s - %s", o.name, SectionName(1 + g));
            worn = !strcmp(sv.piece[g], o.slug) || (!anyPiece && !strcmp(sv.worn, o.slug));
        } else {
            snprintf(r.label, sizeof r.label, "%s", o.name);
        }
        snprintf(r.value, sizeof r.value, "%s", g < 5 && PieceWearable(o, g) ? "A: wear" : "not available");
    }
    snprintf(r.state, sizeof r.state, "%s", worn ? "Wearing" : "");
    r.vc = worn ? kGreen : kDim;
}
inline void OutfitsRows(int sel, Rows& out) {  // sel = the selected row's id (-1 = the first row)
    using namespace outfits;
    if (!g_count) {
        Row& r = out.Add(kIdEmpty);
        snprintf(r.label, sizeof r.label, "%s", g_hidden[0] ? kNotShown : "No outfits - turn one on in Mod Forge");
        snprintf(r.value, sizeof r.value, "A: refresh");
        if (!g_hidden[0]) return;
        r.lc = kOrange;
        if (WearsAny()) OutfitRow(kIdOriginal, out.Add(kIdOriginal));  // the way back stays
        return;
    }
    static Entry e[kSections + (kPieceGroups + 1) * kRowMax + 8];
    const int ecap = (int)(sizeof e / sizeof e[0]), oc = g_count < kRowMax ? g_count : kRowMax;
    int k = BuildLayout(g_list, oc, g_collapsed, e, ecap);
    if (k > Rows::kBudget) {
        const int keep = sel < 0 ? kSecSets : SectionOf(sel);
        bool fold[kSections];
        for (int i = 0; i < kSections; ++i) fold[i] = g_collapsed[i] || i != keep;
        k = BuildLayout(g_list, oc, fold, e, ecap);
    }
    for (int i = 0; i < k; ++i) {
        const int id = EntryId(e[i]);
        OutfitRow(id, out.Add(id));
    }
}

// ---- Outfits > Body ---------------------------------------------------------------------------------------------------------
inline void BodyRegionRow(const outfitbody::Skin& k, int i, Rows& out) {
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
    const Mode m = ModeOf(rg, k.hide, k.show);
    snprintf(r.label, sizeof r.label, "%s", rg.name);
    if (m == kAuto) snprintf(r.value, sizeof r.value, "< Auto: %s >", ModAction(rg, k.modHide, k.modShow));
    else snprintf(r.value, sizeof r.value, "< %s >", ModeName(m));
    r.vc = m == kAuto ? kGray : m == kHide ? kOrange : kGreen;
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
    int reg[kMaxRegions];
    const int rc = VisibleRegions(reg, kMaxRegions);
    for (int i = 0; i < rc; ++i)
        if (!g_plan.region[reg[i]].Advanced()) BodyRegionRow(*k, reg[i], out);
    if (AnyAdvanced()) {
        Row& a = out.Add(kIdBodyAdv);
        snprintf(a.label, sizeof a.label, "%s Advanced (other bits)", g_adv ? "-" : "+");
        snprintf(a.value, sizeof a.value, "%s", g_adv ? "A: fold" : "A: open");
    }
    for (int i = 0; i < rc; ++i)
        if (g_plan.region[reg[i]].Advanced()) BodyRegionRow(*k, reg[i], out);
    Row& z = out.Add(kIdBodyReset);
    snprintf(z.label, sizeof z.label, "Reset all to mod default");
    snprintf(z.value, sizeof z.value, "A: reset");
    z.vc = kCyan;
}
inline void Build(int page, int sel, Rows& out) {
    out.n = 0;
    if (page == kPageBody) BodyRows(out);
    else OutfitsRows(sel, out);
}

// ---- actions: dir 0 = A / Enter, -1 = Left, +1 = Right ------------------------------------------------------------------------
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
        if (dir == 0) ResetAll();
    } else if (In(id, kIdRegion, kMaxRegions)) {  // A / Right: Auto -> Hide -> Show, Left: back
        const int r = id - kIdRegion;
        const Skin* k = Current();
        if (k && r < g_plan.nRegions) SetRegion(r, Step(ModeOf(g_plan.region[r], k->hide, k->show), dir < 0 ? -1 : 1));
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
    } else if (dir != 0) {
        return;
    } else if (id == kIdOriginal) {
        RequestOriginal(-1);
    } else if (In(id, kIdSlotOrig, 5)) {
        RequestOriginal(id - kIdSlotOrig);
    } else if (In(id, kIdSet, kRowMax)) {
        if (id - kIdSet < g_count) RequestSet(id - kIdSet);
    } else if (In(id, kIdPiece, kPieceGroups * kRowMax)) {
        const int g = (id - kIdPiece) / kRowMax, i = (id - kIdPiece) % kRowMax;
        if (i >= g_count) return;
        if (g < 5) RequestPiece(i, g);
        else RequestSet(i);  // Other: no pieces listed; says why nothing can be shown
    }
}

}  // namespace ofpage
