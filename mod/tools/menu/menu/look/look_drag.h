// look_drag.h - mouse drags on the new look's picture: sliders and the scroll bar's thumb (rules: drag_calc.h). Included by look_draw.h.
// The boxes are kept from the moment the button went down, so a drag stays steady while the picture (or the panel) changes under it.
// Present thread only.
#pragma once
#include "drag_calc.h"

namespace look {
struct Drag {
    enum What { None, Slider, Thumb } what = None;
    bool held = false;            // the button is still down
    uint32_t page = 0;
    int id = -1;                  // slider row
    rowmark::List rows;           // another mod's page: the list as last seen, and the slider's row in it
    int idx = -1, sel = -1, paged = 0;
    float x = 0, w = 0;           // slider track
    float y0 = 0, scroll0 = 0, bar = 0, thumb = 0, scrollMax = 0;
    lookdrag::Stepper step;
    float sent = -1;              // hosted: the value the last step was made from, -1 = none under way; a section's row: the last target
    ULONGLONG at = 0, freed = 0;  // last step; button released
    std::string old;              // the value before the drag (activity log)
};
Drag g_drag;
float g_scrollHold = -1;          // the list stands here while the thumb is dragged, -1 = it follows the selection

static std::string RowValue(int id) {
    char v[48] = "";
    uint32_t c = 0;
    Value(id, v, sizeof v, c);
    return v;
}
void DragEnd() {
    if (g_drag.what == Drag::Slider && !g_rematchPage && g_sel == g_drag.id) {
        const std::string now = RowValue(g_drag.id);
        char lab[64];
        RowLabel(g_drag.id, lab, (int)sizeof lab);
        if (now != g_drag.old) inputlog::NoteMenu("value", PageName(g_pages.page), lab, g_drag.old.c_str(), now.c_str());
    }
    g_drag = Drag{};
    g_scrollHold = -1;
}
static bool DragBegin(float mx, float my) {
    if (!Showing() || rbox::g_on || g_result.page != g_posted.page || g_posted.page != PageKey()) return false;
    const N3MenuHit *top = nullptr, *bar = nullptr;
    for (const N3MenuHit& h : g_result.hits) {
        if (h.what == N3MU_HIT_SCROLL) bar = &h;
        if (mx >= h.x && mx < h.x + h.w && my >= h.y && my < h.y + h.h) top = &h;
    }
    if (!top) return false;
    Drag d;
    d.held = true;
    d.page = g_posted.page;
    if (top->what == N3MU_HIT_THUMB && bar) {
        d.what = Drag::Thumb;
        d.y0 = my; d.scroll0 = g_result.scroll; d.scrollMax = g_result.scrollMax;
        d.bar = bar->h; d.thumb = top->h;
        g_scrollHold = d.scroll0;
    } else if (top->what == N3MU_HIT_SLIDER) {
        d.idx = rowmark::IndexOf(g_result.rows, top->id);
        if (d.idx < 0 || !g_result.rows[(size_t)d.idx].step || (g_result.rows[(size_t)d.idx].flags & N3MU_F_DISABLED)) return false;
        const lookview::Row* r = g_rematchPage ? nullptr : RowById(g_posted, top->id);
        if (!g_rematchPage && (!r || r->name != g_result.rows[(size_t)d.idx].name)) return false;
        d.what = Drag::Slider;
        d.id = top->id; d.x = top->x; d.w = top->w;
        d.step.target = -1;
        if (!g_rematchPage) { g_sel = d.id; d.old = RowValue(d.id); NoteSelection(); }
        else if (g_rematchAwait || !(g_rematchView.flags & rmb::Open)) return false;
        else { d.rows = g_result.rows; hostclick::Go(d.rows, d.idx, d.page, 0); }  // its cursor walks to the row first
    } else return false;
    if (InputTrusted(1, 0, true)) ModalityToKey(0, true);
    g_drag = d;
    return true;
}
// a flat row: as many steps as the drag needs, a few per frame. true = the value stands where the mouse is
static bool SlideFlat(ULONGLONG t) {
    Drag& d = g_drag;
    // rows that write a file or move the panel at every change: fewer changes per second
    const bool modItem = d.id >= kModItemFirst && d.id < kModItemFirst + kModItemMax && g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size();
    const bool manifest = modItem && modtabs::IsSliderRow(g_modTab, d.id - kModItemFirst);
    const bool autoItem = modItem && modtabs::g_tabs[g_modTab].autoTab;
    const bool panel = d.id >= kMenuDockRow && d.id <= kMenuPosYRow;
    if ((manifest || autoItem || panel) && d.held && t - d.at < 80) return false;
    d.at = t;
    if (manifest) { modtabs::SetSlider(g_modTab, d.id - kModItemFirst, d.step.target); return true; }
    if (const N3SectionRowV3* s = secs::DataOf(d.id)) {  // another mod's row that says what it holds: straight to the value
        if (d.sent == d.step.target) return true;  // taken already; the mod may round it its own way
        double cur = 0, want = 0;
        char raw[sizeof s->raw];
        lookdrag::RawAt(s->lo, s->hi, s->step, d.step.target, raw, sizeof raw);
        if (!RowRange(d.id).ok || !setting_ui::Number(s->raw, cur) || !setting_ui::Number(raw, want)) return true;
        if (std::fabs(cur - want) < 1e-6 || secs::SetValue(d.id, raw)) { d.sent = d.step.target; return true; }
    }  // it only steps, or it is busy
    for (int i = 0; i < (autoItem ? 4 : panel ? 64 : 8); ++i) {
        const lookview::Range r = RowRange(d.id);
        if (!r.ok) return true;
        const int dir = d.step.Next((r.v - r.lo) / (r.hi - r.lo));
        if (!dir) return true;
        ::menu::Change(d.id, dir);  // the menu's own, not look::Change
    }
    return false;
}
// another mod's row: one step at a time, the next one when its page shows what the last one did
static bool SlideHosted(ULONGLONG t) {
    Drag& d = g_drag;
    static rowmark::List now;
    const int sel = hostclick::Rows(now);
    d.idx = rowmark::Follow(d.rows, d.idx, now);
    if (d.idx < 0) { d.held = false; return true; }  // the row is gone: the drag ends
    d.rows = now;
    if (hostclick::Walking() || g_mouseHostSteps || g_rematchAwait || g_rematchRetryAction || sel != d.idx) return false;
    const float frac = now[(size_t)d.idx].frac;
    if (d.sent == frac && t - d.at < 300) return false;
    const int dir = d.step.Next(frac);
    d.sent = dir ? frac : -1.f;
    if (!dir) return true;
    d.at = t;
    PostRematchNav(dir > 0 ? rmb::Right : rmb::Left);
    return false;
}
// Another mod's page shows a part of a long list. The thumb held at the end of that part: the page goes on, a page at a time, until its
// own end (nothing moves any more).
static void PageOn(float moved, ULONGLONG t) {
    Drag& d = g_drag;
    const int dir = g_scrollHold >= d.scrollMax ? 1 : g_scrollHold <= 0 ? -1 : 0;
    if (!dir || moved * (float)dir < 3 || !HostWindowed() || g_rematchAwait || t - d.at < 150) return;
    static rowmark::List now;
    const int sel = hostclick::Rows(now);
    bool same = d.paged == dir && sel == d.sel && now.size() == d.rows.size();
    for (size_t i = 0; same && i < now.size(); ++i) same = now[i].name == d.rows[i].name;
    if (same) return;
    if (!PostRematchAction(dir > 0 ? rmb::PageDown : rmb::PageUp)) return;
    d.rows = now; d.sel = sel; d.paged = dir; d.at = t;
}
// Every frame of the open menu, before HandleMouse. true = the mouse belongs to a drag.
bool DragMouse(float mx, float my, bool click, bool down, ULONGLONG t) {
    Drag& d = g_drag;
    if (d.what == Drag::None && !(click && DragBegin(mx, my))) return false;
    if (!g_active || rbox::g_on || d.page != PageKey() || (d.what == Drag::Slider && !g_rematchPage && g_sel != d.id)) { DragEnd(); return false; }
    if (!down && d.held) { d.held = false; d.freed = t; }
    const bool late = !d.held && t - d.freed > 1500;
    if (click && !d.held) { DragEnd(); return false; }  // a new press while the last drag finishes
    if (d.what == Drag::Slider) {
        if (d.held) d.step.Aim(lookdrag::Along(mx, d.x, d.w));
        const bool there = g_rematchPage ? SlideHosted(t) : SlideFlat(t);
        if (!d.held && (there || late)) DragEnd();
        return true;
    }
    if (d.held) {
        g_scrollHold = lookdrag::ThumbScroll(d.scroll0, my - d.y0, d.bar, d.thumb, d.scrollMax);
        if (g_rematchPage) PageOn(my - d.y0, t);
        return true;
    }
    // released: wait for the picture of the last place, then the selection comes to it
    if (g_result.seq < g_postedSeq && !late) return true;
    if (d.id < 0) {
        d.id = lookdrag::Reselect(g_posted.rows, g_result.hits.data(), (int)g_result.hits.size());
        if (d.id < 0) { DragEnd(); return true; }
        if (!g_rematchPage) { g_sel = d.id; DragEnd(); NoteSelection(); return true; }
        const rowmark::List l = lookview::Marks(g_posted.rows);
        hostclick::Go(l, rowmark::IndexOf(l, d.id), d.page, 0);
        return true;
    }
    if (late || !hostclick::Walking()) DragEnd();
    return true;
}
}  // namespace look
