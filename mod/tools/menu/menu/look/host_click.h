// host_click.h - a click (or drag) on a row of another mod's page. The page only knows Up / Down / Left / Right / Accept, so its cursor
// walks to the row, one step per snapshot; the row is followed by what it is (rowmark_calc.h), never by its place, and the walk ends
// without doing anything when the row cannot be found for sure. Both looks use it. Included by draw.h.
#pragma once
#include "look_rows.h"

namespace hostclick {
struct Walk {
    bool on = false;
    int act = 0;               // at the row: 0 nothing, 1 Accept, 2 Left, 3 Right
    uint32_t page = 0;
    rowmark::List rows;        // the last list the row was seen in, and where
    int at = -1, steps = 0;
    ULONGLONG until = 0;       // the mod does not answer: give up
};
Walk g_walk;

// the page as it is now; returns the index of the selected row, -1 = none
int Rows(rowmark::List& out) {
    out.clear();
    int id = 0, sel = -1;
    const uint32_t n = HostListEnd();
    for (uint32_t i = n && !HostRow(0).selected ? 1u : 0u; i < n; ++i) {
        hostui::Item it;
        hostui::Parse(HostRow(i).text, 0, HostRow(i).selected != 0, it);
        for (char* s : {it.label, it.value}) lookview::CutTail(s);
        rowmark::Mark m;
        m.name = rowmark::Hash(it.label);
        m.value = rowmark::Hash(it.value);
        if (!it.section) m.id = id++;
        if (it.sel && !it.section) sel = (int)out.size();
        m.step = it.adj || it.slider >= 0;
        m.frac = std::clamp(it.slider, 0.f, 1.f);
        out.push_back(m);
    }
    return sel;
}
void Stop() { g_walk.on = false; }
bool Walking() { return g_walk.on; }

// one frame of the walk; true = this frame belongs to it
bool Step() {
    Walk& w = g_walk;
    if (!w.on) return false;
    if (!g_rematchPage || !(g_rematchView.flags & rmb::Open) || look::PageKey() != w.page || Now() >= w.until || w.steps > 300) { Stop(); return false; }
    if (g_rematchAwait) return false;
    static rowmark::List now;
    const int sel = Rows(now), at = rowmark::Follow(w.rows, w.at, now);
    if (at < 0) { Stop(); return false; }
    w.rows = now;
    w.at = at;
    const int cur = sel >= 0 ? now[(size_t)sel].id : 0, to = now[(size_t)at].id;
    if (cur == to) {
        if (!w.act) { Stop(); return false; }
        if (w.act == 1) CaptureRematchAction();
        if (PostRematchAction(w.act == 2 ? rmb::Left : w.act == 3 ? rmb::Right : rmb::Accept)) Stop();  // refused = the page changed: looked at again next frame
        return true;
    }
    if (PostRematchAction(to > cur ? rmb::Down : rmb::Up)) { ++w.steps; w.until = Now() + 1500; }
    return true;
}
// `rows` / `at`: the list the player saw and the row in it
void Go(const rowmark::List& rows, int at, uint32_t page, int act) {
    g_rematchRetryAction = 0;
    g_mouseHostSteps = 0;
    g_walk = Walk{true, act, page, rows, at, 0, Now() + 600};
    Step();
}
// a click on a hit box. step: 0 = not on a value, 2 / 3 = its left / right part, 1 = a row that is pressed
bool Click(int id, int act) {
    const int was = rowmark::IndexOf(g_hitRows, id);
    if (was < 0 || g_hitPage != look::PageKey()) return false;
    static rowmark::List now;
    const int sel = Rows(now), at = rowmark::Follow(g_hitRows, was, now);
    if (at < 0) return false;
    if (!act && at == sel) act = 1;  // the name of the selected row: press it
    Go(now, at, g_hitPage, act);
    return true;
}
}  // namespace hostclick
