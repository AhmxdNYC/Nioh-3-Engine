// bossrush_page_calc.h - Boss Rush tab: the page layout rules, the same as Boss Matches' UiFill / UiMove (boss_rematch/rematch.cpp), so the
// Boss Rush tab looks and moves exactly as it did while Boss Rematch drew it (pure; tests: tests/boss_rush_test.cpp).
//   rows: title, 'Mod menu' (cursor -2), 'Close' (cursor -1), then a window of the page's items with "-- group --" headers, and the
//   page's last row (Back) pinned below the window when the list is longer than the panel.
#pragma once
#include "../menu_navigation.h"

namespace brush {

struct PageWindow {
    bool pinBack = false;  // Back is drawn below the window (not in it)
    int nList = 0;         // items in the scrolled window (n, or n - 1 with Back pinned)
    int vis = 0;           // rows the window shows
    int first = 0;         // the window's first item
};
// n items, cap rows on the panel, grouped = the page has section headers, lastIsBack = its last item is Back, sel = the cursor (-2 .. n-1)
inline PageWindow PageLayout(int n, int cap, bool grouped, bool lastIsBack, int sel) {
    PageWindow w;
    w.pinBack = n > 1 && lastIsBack && n > cap - 2 - (grouped ? 5 : 0);
    w.nList = w.pinBack ? n - 1 : n;
    w.vis = cap - 4 - (grouped ? 5 : 0) - (w.pinBack ? 1 : 0);
    const int selList = sel < 0 ? 0 : sel < w.nList ? sel : w.nList - 1;
    int first = selList - w.vis / 2;
    if (first > w.nList - w.vis) first = w.nList - w.vis;
    if (first < 0) first = 0;
    w.first = first;
    return w;
}
// Up / Down (+-1) wrap over [-2, n); PgUp / PgDn (+-10) stop at the ends. Returns the new cursor.
inline int PageMove(int sel, int dir, int n) {
    const int pos = (dir == 10 || dir == -10) ? menu_nav::PageStep(sel + 2, dir, n + 2) : menu_nav::Wrap(sel + 2, dir, n + 2);
    return pos - 2;
}
// the cursor kept inside [-2, n - 1] (an empty page: 0)
inline int PageClampSel(int sel, int n) {
    if (sel >= n) sel = n ? n - 1 : 0;
    if (sel < -2) sel = -2;
    return sel;
}

}  // namespace brush
