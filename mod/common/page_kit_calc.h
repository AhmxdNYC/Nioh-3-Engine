// page_kit_calc.h - pure menu-page logic for a mod that draws its own tab (tools plan 3.3 Page Provider, batch F). C and C++.
// No game calls, no Windows, no state. page_kit.h (the provider runtime) uses it; tests: common/tests/page_kit_test.c.
// The rules are Boss Rematch's hosted-menu rules (rematch.cpp UiMove / UiFill, #38077 / #13529 / #13279), moved here so every
// provider (Training, Soul Cores, Boss Rematch, Boss Rush, Extra Weapons) draws the same layout.
#ifndef N3_PAGE_KIT_CALC_H
#define N3_PAGE_KIT_CALC_H

// The cursor runs over [-2, n): -2 = the 'Mod menu' row, -1 = 'Close', 0..n-1 = the page's own rows (#38077).
#define PK_SEL_HOSTMENU (-2)
#define PK_SEL_CLOSE (-1)
// Header rows a page shows above its own rows: title, 'Mod menu', 'Close'. A grouped page keeps 5 more rows for "-- Name --".
#define PK_GROUP_ROOM 5

static inline int pk_wrap(int index, int delta, int count) {
    if (count <= 0) return 0;
    {
        const int next = (index + delta) % count;
        return next < 0 ? next + count : next;
    }
}
static inline int pk_page_step(int index, int delta, int count) {
    if (count <= 0) return 0;
    {
        const int next = index + delta;
        return next < 0 ? 0 : next >= count ? count - 1 : next;
    }
}
// Up / Down (dir +-1) wrap over the 'Mod menu' and 'Close' rows; PageUp / PageDown (dir +-10) stop at the ends.
static inline int pk_move(int sel, int dir, int n) {
    const int pos = (dir == 10 || dir == -10) ? pk_page_step(sel + 2, dir, n + 2) : pk_wrap(sel + 2, dir, n + 2);
    return pos - 2;
}
// A page that lost rows keeps the cursor on its last row; never above 'Mod menu'.
static inline int pk_clamp_sel(int sel, int n) {
    if (sel >= n) sel = n ? n - 1 : 0;
    if (sel < PK_SEL_HOSTMENU) sel = PK_SEL_HOSTMENU;
    return sel;
}

// The visible window of a page with n rows in a panel of cap rows (#13529: a long list pins its Back row below the window).
typedef struct PkWindow {
    int first;     // first page row shown
    int n_list;    // rows in the scrolled part (n, or n - 1 when Back is pinned)
    int vis;       // rows the scrolled part may show
    int pin_back;  // 1 = the last row (Back) is drawn below the window
} PkWindow;
static inline PkWindow pk_window(int n, int sel, int cap, int grouped, int last_is_back) {
    PkWindow w;
    int sel_list;
    w.pin_back = (n > 1 && last_is_back && n > cap - 2 - (grouped ? PK_GROUP_ROOM : 0)) ? 1 : 0;
    w.n_list = w.pin_back ? n - 1 : n;
    w.vis = cap - 4 - (grouped ? PK_GROUP_ROOM : 0) - (w.pin_back ? 1 : 0);
    sel_list = sel < 0 ? 0 : sel < w.n_list ? sel : w.n_list - 1;
    w.first = sel_list - w.vis / 2;
    if (w.first > w.n_list - w.vis) w.first = w.n_list - w.vis;
    if (w.first < 0) w.first = 0;
    return w;
}

// What Accept on the cursor row does before the page sees it.
enum { PK_ACCEPT_ROW = 0, PK_ACCEPT_HOSTMENU = 1, PK_ACCEPT_CLOSE = 2 };
static inline int pk_accept_kind(int sel) { return sel == PK_SEL_HOSTMENU ? PK_ACCEPT_HOSTMENU : sel == PK_SEL_CLOSE ? PK_ACCEPT_CLOSE : PK_ACCEPT_ROW; }

// Snapshot generation: bump when what the host shows changed (rows, footer), so a stale action is refused (STALE_GEN).
static inline unsigned long long pk_next_gen(unsigned long long gen, int changed) { return changed ? gen + 1 : gen; }

// Session handshake (rematch_menu_bridge v2 rules): the same host token gets the same session, another token is BUSY.
enum { PK_ATTACH_NEW = 0, PK_ATTACH_SAME = 1, PK_ATTACH_BUSY = 2 };
static inline int pk_attach_kind(unsigned long long cur_host, unsigned long long host) {
    return !cur_host ? PK_ATTACH_NEW : cur_host == host ? PK_ATTACH_SAME : PK_ATTACH_BUSY;
}
#endif
