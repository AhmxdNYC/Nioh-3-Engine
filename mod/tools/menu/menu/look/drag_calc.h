// drag_calc.h - pure rules of dragging with the mouse in the new menu look: a slider that can only be stepped left / right follows the
// mouse, the scroll bar's thumb, and which row is selected after the list was scrolled. Tests: tests/view_calc_test.cpp.
#pragma once
#include <cmath>
#include <cstdio>
#include "view_calc.h"

namespace lookdrag {

// Where along a track the mouse is, 0..1.
inline float Along(float mouse, float start, float length) {
    const float f = length > 0 ? (mouse - start) / length : 0.f;
    return f >= 0 ? (f <= 1 ? f : 1.f) : 0.f;
}
// Steps a value to the place the mouse asks for. Next = the step to make now (-1 / +1), 0 = as near as the steps allow.
// The size of a step is learned from what the last one did, so it works for any row, also another mod's.
struct Stepper {
    float target = 0, prev = 0, unit = 0;
    int dir = 0;           // the step made last, 0 = none since the target moved
    bool stuck = false;    // that step changed nothing: the end of the range
    void Aim(float t) {
        if (t == target) return;
        target = t;
        dir = 0;
        stuck = false;
    }
    int Next(float cur) {
        if (dir) {
            if (cur == prev) stuck = true;
            else unit = std::fabs(cur - prev);
        }
        dir = 0;
        const float gap = target - cur;
        if (stuck || std::fabs(gap) < 1e-4f || (unit > 0 && std::fabs(gap) <= unit * 0.5f + 1e-5f)) return 0;
        prev = cur;
        return dir = gap > 0 ? 1 : -1;
    }
};
// The value at that place of a row with known ends and step, as text: the nearest whole step from lo, never past hi.
inline void RawAt(double lo, double hi, double step, float at, char* out, size_t cap) {
    double v = lo + (hi - lo) * at;
    int digits = 3;
    if (step > 0) {
        v = lo + std::floor((v - lo) / step + 0.5) * step;
        if (v > hi) v = hi;
        digits = 0;
        for (double s = step; digits < 6 && std::fabs(s - std::floor(s + 0.5)) > 1e-6; s *= 10) ++digits;
        for (double s = lo * std::pow(10.0, digits); digits < 6 && std::fabs(s - std::floor(s + 0.5)) > 1e-6; s *= 10) ++digits;
    }
    if (std::fabs(v) < 1e-9) v = 0;  // no "-0"
    snprintf(out, cap, "%.*f", digits, v);
}
// The scroll while the thumb is dragged: it moves over (bar - thumb) pixels for the whole list.
inline float ThumbScroll(float scroll0, float moved, float bar, float thumb, float scrollMax) {
    if (bar - thumb < 1.f || scrollMax <= 0) return scroll0;
    const float s = scroll0 + moved / (bar - thumb) * scrollMax;
    return s >= 0 ? (s <= scrollMax ? s : scrollMax) : 0.f;
}
// After a drag the selection must be on the picture, or the list would jump back to it: the id of the nearest row that is, with one
// row of context like ScrollFix wants. -1 = keep the selection.
inline int Reselect(const std::vector<lookview::Row>& rows, const N3MenuHit* hits, int hitCount) {
    std::vector<int> pick;  // rows that can be selected
    int sel = -1, lo = -1, hi = -1;
    for (int i = 0; i < (int)rows.size(); ++i) {
        if (rows[i].id < 0) continue;
        const int k = (int)pick.size();
        pick.push_back(rows[i].id);
        if (rows[i].flags & N3MU_F_SELECTED) sel = k;
        for (int h = 0; h < hitCount; ++h)
            if (hits[h].what == N3MU_HIT_ROW && hits[h].id == rows[i].id) {
                if (lo < 0) lo = k;
                hi = k;
                break;
            }
    }
    if (lo < 0) return -1;
    if (lo > 0) ++lo;
    if (hi + 1 < (int)pick.size()) --hi;
    if (lo > hi) lo = hi = (lo + hi) / 2;
    if (sel >= lo && sel <= hi) return -1;
    return pick[sel < lo ? lo : hi];
}
}  // namespace lookdrag
