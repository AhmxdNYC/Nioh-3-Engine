// bossrush_page_calc.h - Boss Rush tab: the page layout rules, the same as Boss Matches' UiFill / UiMove (bossrush/one/rematch.cpp), so the
// Boss Rush tab looks and moves exactly as it did while Boss Rematch drew it (pure; tests: tests/boss_rush_test.cpp).
//   rows: title, then a window of the page's items with "-- group --" headers, and the
//   page's last row (Back) pinned below the window when the list is longer than the panel.
#pragma once
#include "../../menu_navigation.h"
#include "../page_kit_calc.h"

namespace brush {

struct PageWindow {
    bool pinBack = false;  // Back is drawn below the window (not in it)
    int nList = 0;         // items in the scrolled window (n, or n - 1 with Back pinned)
    int vis = 0;           // rows the window shows
    int first = 0;         // the window's first item
};
// n items, cap rows on the panel, grouped = the page has section headers, lastIsBack = its last item is Back, sel = the cursor (0 .. n-1)
// headers = the "-- group --" lines the whole page has. The rule itself is common/page_kit_calc.h, as on every page of ours.
inline PageWindow PageLayout(int n, int cap, bool grouped, bool lastIsBack, int sel, int headers) {
    const PkWindow k = pk_window(n, sel, cap, grouped, lastIsBack, headers);
    PageWindow w;
    w.pinBack = k.pin_back != 0; w.nList = k.n_list; w.vis = k.vis; w.first = k.first;
    return w;
}
// Up / Down (+-1) go round; PgUp / PgDn (+-10) stop at the first and the last row. Returns the new cursor.
inline int PageMove(int sel, int dir, int n) {
    return pk_move(sel, dir, n);  // the same rule as on every page of ours
}
// the cursor kept inside [0, n - 1] (an empty page: 0)
inline int PageClampSel(int sel, int n) { return pk_clamp_sel(sel, n); }

}  // namespace brush
