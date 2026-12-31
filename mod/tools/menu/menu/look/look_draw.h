// look_draw.h - shows the new menu look: the page as a view (look_model.h) goes to the paint thread (view_worker.h), the finished
// picture to the overlay's own slot, its hit boxes to the menu's mouse code. The Present thread builds the view and copies boxes,
// nothing else. No MenuUi tool, a failing or stuck paint, or [Menu] Look = Classic: the text menu in draw.h is drawn instead.
#pragma once
#include "view_worker.h"
#include "look_model.h"
#include "host_click.h"

namespace look {
constexpr ULONGLONG kStuckMs = 2000;   // no answer for this long: text menu
constexpr long kMaxFails = 3;
lookwork::Worker g_worker;
lookwork::Result g_result;
View g_posted;                // the view the paint thread has (or is about to paint)
uint64_t g_postedSeq = 0, g_openSeq = 0;
ULONGLONG g_waitSince = 0;    // the oldest view without an answer, 0 = all answered
bool g_shown = false, g_fresh = false;
bool g_hung = false;          // a paint never came back: not asked again until it does
const N3MenuUiApi* (*g_findTool)() = [] () -> const N3MenuUiApi* {
    const Nioh3CoreApi* c = CoreApi();
    if (!NIOH3_CORE_HAS_V4(c)) return nullptr;
    const auto* p = static_cast<const N3MenuUiApi*>(N3SvcGet(c, N3_MENUUI_SVC, N3_MENUUI_VERSION));
    if (!p || !N3_SVC_HAS(p, N3MenuUiApi, paint) || !p->paint) return nullptr;
    static bool held = false;
    if (!held) { held = true; c->svc_acquire(N3_MENUUI_SVC, "Menu"); }
    return p;
};

// Present thread: the menu opens, or the player picked a look.
void Refresh(const char* why) {
    const N3MenuUiApi* api = g_cfg.look ? nullptr : g_findTool();
    if (g_hung && !g_worker.Busy()) g_hung = false;  // it came back
    g_active = api && !g_hung && osd::MenuPictureWorks() && g_worker.Start(api, osd::MenuPictureSwap);
    g_worker.ForgetFails();
    g_fresh = false;
    g_openSeq = g_postedSeq + 1;
    g_waitSince = 0;
    DragEnd();
    ResetHits();
    static int logged = -1;
    const int state = g_active ? 1 : g_cfg.look ? 2 : 0;
    if (state != logged) MLOG("menu look (%s): %s", why, state == 1 ? "new" : state == 2 ? "classic text ([Menu] Look)" : "text menu (MenuUi tool not there or not working)");
    logged = state;
}
static void GiveUp(const char* why) {
    MLOG("menu look: %s - text menu until the menu is opened again", why);
    g_active = false;
}
// end of every Draw: a frame that did not show the picture takes it off the screen
void EndFrame() {
    if (g_shown && !g_fresh) {
        g_shown = !osd::MenuPictureHide();
        if (!g_shown && !g_open) g_worker.Rest();
    }
    g_fresh = false;
}
void Stop() { g_worker.Stop(); }

static const lookview::Row* RowById(const View& v, int id) {
    for (const auto& r : v.rows) if (r.id == id) return &r;
    return nullptr;
}
// the picture's hit boxes in the form HandleMouse (present.h) already knows. They belong to the rows of the picture (res.rows): a flat row
// that is another one by now gets no box, a row of another mod's page is looked up when it is clicked (host_click.h).
static void PublishHits(const View& v, const lookwork::Result& res) {
    ResetHits();
    if (res.page != v.page) return;  // the last page's picture is still up: nothing to click for a moment
    const HitKind rowKind = g_rematchPage ? kHitHostRow : kHitFlatRow;
    if (g_rematchPage) { hostclick::g_hitRows = res.rows; hostclick::g_hitPage = res.page; }
    for (const N3MenuHit& h : res.hits) {
        if (h.what == N3MU_HIT_TAB) {
            AddHit(h.id >= kSubTabId ? kHitSub : kHitPack, h.id >= kSubTabId ? h.id - kSubTabId : h.id, h.x, h.y, h.w, h.h);
            continue;
        }
        if (h.what == N3MU_HIT_TAB_PREV) { AddHit(kHitPackPrev, -1, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_TAB_NEXT) { AddHit(kHitPackNext, 1, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_SUB_PREV) { AddHit(kHitSubPrev, -1, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_SUB_NEXT) { AddHit(kHitSubNext, 1, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_SEARCH) { AddHit(kHitSearch, 0, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_FILTER) { AddHit(kHitFilter, h.id, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_SORT) { AddHit(kHitSort, h.id, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_CAT_FILTER) { AddHit(kHitCatFilter, h.id, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_SCROLL) { AddHit(kHitScroll, 0, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_BUTTON) { if (v.dialog) AddHit(kHitButton, h.id, h.x, h.y, h.w, h.h); continue; }
        if (h.what == N3MU_HIT_KEY) { if (v.dialog) AddHit(kHitKey, h.id, h.x, h.y, h.w, h.h); continue; }
        if (v.dialog || h.id < 0 || h.what == N3MU_HIT_THUMB) continue;
        const int i = rowmark::IndexOf(res.rows, h.id);
        if (i < 0) continue;
        const rowmark::Mark& r = res.rows[(size_t)i];
        if (!g_rematchPage) {
            const lookview::Row* cur = RowById(v, h.id);
            if (!cur || cur->name != r.name) continue;
        }
        const bool sel = (r.flags & N3MU_F_SELECTED) != 0;
        const float right = h.x + h.w;
        // HandleMouse: a click left of valX selects, left of valMidX steps back, right of it steps on
        if (h.what == N3MU_HIT_LESS) AddHit(rowKind, h.id, h.x, h.y, h.w, h.h, true, h.x, right, sel);
        else if (h.what == N3MU_HIT_MORE) AddHit(rowKind, h.id, h.x, h.y, h.w, h.h, true, h.x, h.x, sel);
        else if (h.what == N3MU_HIT_GROUP_SW) AddHit(kHitGroupSw, h.id, h.x, h.y, h.w, h.h);
        else if (h.what == N3MU_HIT_CARD_EXP) AddHit(kHitCardExp, h.id, h.x, h.y, h.w, h.h);
        else if (h.what == N3MU_HIT_SLIDER) AddHit(rowKind, h.id, h.x, h.y, h.w, h.h, true, h.x, h.x + h.w * r.frac, sel);
        else if (h.what == N3MU_HIT_ROW) {
            const bool keyStep = r.step && r.kind == N3MU_ROW_KEY;  // key caps have no arrows: the right part of the row steps
            AddHit(rowKind, h.id, h.x, h.y, h.w, h.h, r.step, keyStep ? h.x + h.w * 0.6f : right + 1.f, keyStep ? h.x + h.w * 0.8f : right + 1.f, sel);
        }
    }
}

// A press changes the selected row: only when the player can see it. Not before the first picture of this opening, not while the last
// page's picture is still up, not while the row is outside the painted part of the list.
bool RowSeen() {
    if (!g_active) return true;  // the text menu is drawn in the same frame
    if (!g_shown || g_result.seq < g_openSeq || g_result.page != PageKey()) return false;
    if (rbox::g_on) return true;
    int i = -1;
    if (g_rematchPage) {
        static rowmark::List now;
        const int sel = hostclick::Rows(now);
        if (sel < 0) return true;  // a page without a cursor
        i = rowmark::Follow(now, sel, g_result.rows);
    } else i = rowmark::IndexOf(g_result.rows, g_sel);
    if (i < 0) return false;
    for (const N3MenuHit& h : g_result.hits) if (h.what == N3MU_HIT_ROW && h.id == g_result.rows[(size_t)i].id) return true;
    return false;
}
bool Showing() { return g_active && g_shown; }
}  // namespace look
#include "look_drag.h"

namespace look {
// > 0 = the new look owns this frame (its text scale for the mouse pointer); 0 = draw the text menu
static float Draw(unsigned W, unsigned H, ULONGLONG t, const char* holdNote) {
    if (g_cfg.look) return 0;
    if (!osd::MenuPictureWorks()) { GiveUp("the overlay cannot show pictures"); return 0; }
    if (g_worker.Fails() >= kMaxFails) { GiveUp("the painter failed"); return 0; }
    static View v;
    const bool have = Build(v, W, H, t, holdNote);
    v.scroll = g_scrollHold;
    if (have && (g_postedSeq < g_openSeq || !(v == g_posted))) {
        uint64_t seq = 0;
        if (g_worker.Post(v, &seq)) {
            g_posted = v;
            g_postedSeq = seq;
            if (!g_waitSince) g_waitSince = t;
        }
    }
    if (g_worker.Take(g_result)) g_waitSince = g_result.seq >= g_postedSeq ? 0 : t;
    if (g_waitSince && t - g_waitSince > kStuckMs) { g_hung = true; GiveUp("the painter does not answer"); return 0; }
    const PanelLayout lay = ComputePanelLayout(W, H);
    const float fa = menu_style::OpenFade(t);
    g_panelX = lay.x0; g_panelY = lay.y0; g_panelW = lay.w; g_panelH = lay.h; g_panelRenderW = W; g_panelRenderH = H;
    if (!g_rematchPage && g_pages.page == pModPage && modtabs::IsChartTab(g_modTab))
        modcharts::TickPresent(modtabs::ActiveChartPath(g_modTab), lay.x0, lay.w, (float)W, (float)H, fa);
    else
        modcharts::Hide(false);
    if (g_result.seq < g_openSeq) { ResetHits(); return lay.sc; }  // the first picture of this opening is on its way
    PublishHits(have ? v : g_posted, g_result);
    osd::MenuPictureShow((int)lay.x0, (int)lay.y0, W, H, fa);
    g_shown = g_fresh = true;
    if (g_mouseVisible) DrawMouseCursor(g_mouseX, g_mouseY, lay.sc, fa);
    return lay.sc;
}
}  // namespace look
