// of_pages.h - the mod's two menu pages on the pages service: "page.Outfits" (tab Outfits) and "page.Outfits.Body" (tab Outfit
// Body). Rows, texts and actions: outfits_page.h / outfits_help.h. The menu host calls these callbacks from its render thread.
//
// How many lines one screen shows is the pages service's business and lives in one place, shared/page_kit.h: the kit sends as many
// lines as the host asked for and scrolls a longer page around the selected row. Nothing here counts lines.
#pragma once
#include "../shared/page_kit.h"
#include "outfits_help.h"

namespace ofpages {

static_assert(ofpage::Rows::kCap + 1 <= N3PK_MAXROWS, "a full page fits the kit");

inline SRWLOCK g_ui = SRWLOCK_INIT;            // the page side (outfits.h): page callbacks and the worker, one at a time
inline N3Pk g_kit[2];                          // ofpage::PageId
inline bool (*g_on)() = nullptr;               // the mod's switch ([Mods] Outfits)
inline void (*g_wake)() = nullptr;             // the worker has something to do
inline volatile LONG g_opened = 0;             // a page was opened this session: find the game's code
inline const char* (*g_notReady)() = nullptr;  // why a pick can't be checked yet, or null (of_run.h)

// label / state / value -> "label<TAB>value" of a page row. The value always stays whole; a long name is cut.
inline void Cells(const ofpage::Row& r, char* label, size_t lcap, char* value, size_t vcap) {
    const size_t vl = strlen(r.value);
    const bool step = vl > 4 && r.value[0] == '<' && r.value[vl - 1] == '>';  // "< Hide >": the host draws the arrows itself
    if (step) snprintf(value, vcap, "%.*s  Left / Right", (int)vl - 4, r.value + 2);
    else snprintf(value, vcap, "%s", r.value);
    snprintf(label, lcap, "%s%s%s", r.label, r.state[0] && step ? "  " : "", r.state[0] && step ? r.state : "");
    constexpr size_t kText = sizeof(N3PkLine::text) - 2;  // the tab and the NUL
    size_t keep = kText > strlen(value) ? kText - strlen(value) : 0;
    if (strlen(label) <= keep) return;
    while (keep && ((unsigned char)label[keep] & 0xC0) == 0x80) --keep;  // never half a UTF-8 character
    label[keep] = 0;
}
inline void KitRows(N3Pk* k, int page, N3PkSink* s) {
    static ofpage::Rows rows;  // under g_ui
    ofpage::Build(page, k->depth > 0 ? k->sel[k->depth - 1] : -1, rows);
    n3pk_title(s, "%s", page == ofpage::kPageBody ? "Outfit Body" : "Outfits");
    for (int i = 0; i < rows.n; ++i) {
        const ofpage::Row& r = rows.r[i];
        char label[160], value[128];
        if (r.id < 0) { n3pk_section(s, r.label); continue; }
        Cells(r, label, sizeof label, value, sizeof value);
        n3pk_row_vc(s, r.id, r.lc, label, value, r.vc);
    }
}
inline bool NeedsGame(int id) {  // a pick that is checked against the game's own tables before it is queued
    return ofpage::In(id, ofpage::kIdSet, ofpage::kRowMax) || ofpage::In(id, ofpage::kIdPiece, ofpage::kPieceGroups * ofpage::kRowMax);
}
inline void KitAct(N3Pk*, int, int id, uint32_t a) {
    const int dir = a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0;
    const char* why = dir >= 0 && NeedsGame(id) && g_notReady ? g_notReady() : nullptr;
    if (why && ofpage::IsOn(id, outfits::PlanNow())) why = nullptr;  // turning one off needs no check
    if (why) {
        snprintf(outfits::g_status, sizeof outfits::g_status, "%s", why);
        return;
    }
    ofpage::Act(id, dir);
}
inline ofpage::Lines g_lines;  // under g_ui: the selected row's texts, made by KitHelp for the snapshot being filled
inline bool g_isStatus = false;
inline const char* KitHelp(N3Pk*, int, int id) {
    // the game thread writes g_status while a change runs: take one copy
    char st[sizeof outfits::g_status], bst[sizeof outfitbody::g_status];
    AcquireSRWLockShared(&outfits::g_lock);
    memcpy(st, outfits::g_status, sizeof st);
    ReleaseSRWLockShared(&outfits::g_lock);
    memcpy(bst, outfitbody::g_status, sizeof bst);
    st[sizeof st - 1] = bst[sizeof bst - 1] = 0;
    g_lines = ofpage::Compose(id, st, bst);
    g_isStatus = st[0] || bst[0];
    return g_lines.footer.c_str();
}

inline const N3PkDef kDef[2] = {{KitRows, KitAct, KitHelp, ofpage::kPageOutfits}, {KitRows, KitAct, KitHelp, ofpage::kPageBody}};

struct UiTry {  // the host never waits: a page the worker is busy with answers BUSY
    bool ok = TryAcquireSRWLockExclusive(&g_ui) != 0;
    ~UiTry() { if (ok) ReleaseSRWLockExclusive(&g_ui); }
};
inline int Post(int page, uint64_t session, uint64_t gen, uint32_t action) {
    if (action != N3PG_CLOSE && g_on && !g_on()) return N3PG_UNAVAILABLE;
    UiTry ui;
    if (!ui.ok) return N3PG_BUSY;
    N3Pk* k = &g_kit[page];
    if (session && session == k->session && gen == k->gen && (action == N3PG_OPEN || action == N3PG_RESUME)) {
        InterlockedExchange(&g_opened, 1);
        if (page == ofpage::kPageBody) outfitbody::Refresh();  // the lists are read again whenever the tab opens
        else outfits::Refresh();
    }
    const int r = n3pk_post(k, session, gen, action);
    // a page step is 10 rows here, as on the menu's own pages (the kit's own step is 8); it stops at both ends
    if (r == N3PG_OK && k->open && (action == N3PG_PAGE_UP || action == N3PG_PAGE_DOWN)) n3pk__move(k, action == N3PG_PAGE_UP ? -2 : 2);
    if (r == N3PG_OK && g_wake) g_wake();
    return r;
}
inline int Copy(int page, uint64_t session, N3PageSnapshot* out, uint32_t bytes) {
    UiTry ui;
    if (!ui.ok) return N3PG_BUSY;
    g_lines = ofpage::Lines{};
    const int r = n3pk_copy(&g_kit[page], session, out, bytes);
    if (r == N3PG_OK && !out->toast[0] && !g_lines.message.empty()) {
        snprintf(out->toast, sizeof out->toast, "%s", g_lines.message.c_str());
        out->toast_color = g_isStatus ? ofpage::kCyan : ofpage::kGray;
    }
    return r;
}
// Pages v4, the whole list at once: the kit's own copy_lines under this mod's page lock (its rows read the lists the worker writes).
// NULL while the kit has none: the host then scrolls the snapshot. Nothing here changes when the kit gets it.
inline int (*g_kitLines[2])(uint64_t, uint64_t, uint32_t, uint32_t, N3PageLine*, uint32_t, uint32_t*);
template <int P> int LinesP(uint64_t s, uint64_t g, uint32_t first, uint32_t n, N3PageLine* o, uint32_t bytes, uint32_t* total) {
    UiTry ui;
    return ui.ok ? g_kitLines[P](s, g, first, n, o, bytes, total) : N3PG_BUSY;
}
template <int P> int PostP(uint64_t s, uint64_t g, uint32_t a) { return Post(P, s, g, a); }
template <int P> int CopyP(uint64_t s, N3PageSnapshot* o, uint32_t b) { return Copy(P, s, o, b); }

N3PK_PROVIDER(OfKitOutfits, g_kit[0], "Outfits", "Outfits")
N3PK_PROVIDER(OfKitBody, g_kit[1], "Outfits", "Outfit Body")
inline N3PageProvider g_provider[2];
// The kit's own tables (they say what the kit can do), with this mod's post / copy around them.
template <int P> void Wrap(const N3PageProvider& kit) {
    N3PageProvider& p = g_provider[P];
    p = kit;
    p.post = PostP<P>;
    p.copy_snapshot = CopyP<P>;
    g_kitLines[P] = kit.copy_lines;
    p.copy_lines = kit.copy_lines ? LinesP<P> : nullptr;
}
// Reset to defaults. Page 0, "Reset all mods" of the menu: the one setting, "Show on any armor". What you wear, your outfits and their body parts are no
// settings and stay. It comes from the menu's thread with no page lock held (this mod has no "Reset this mod" row of its own).
inline int32_t ResetDiffer(int32_t page) { return page ? ofpage::OutfitsDiffer(page) : outfitany::On() ? 1 : 0; }
inline int32_t ResetTo(int32_t page) {
    if (page) return ofpage::OutfitsReset(page);
    bool ok = false;
    for (int i = 0; i < 20 && !(ok = TryAcquireSRWLockExclusive(&g_ui) != 0); ++i) Sleep(5);  // the worker has the page side
    if (!ok) return 1;
    outfitany::Switch(false);
    ReleaseSRWLockExclusive(&g_ui);
    if (g_wake) g_wake();
    return outfitany::On() ? 1 : 0;
}
inline const N3ResetOwner kReset = {sizeof kReset, N3RESET_F_HARMLESS, "Outfits", "Outfits", "What you wear stays.", ResetDiffer, ResetTo, nullptr};
inline void Init() {
    Wrap<0>(OfKitOutfits_provider);
    Wrap<1>(OfKitBody_provider);
    for (int i = 0; i < 2; ++i) n3pk_init(&g_kit[i], &kDef[i]);
}

}  // namespace ofpages
