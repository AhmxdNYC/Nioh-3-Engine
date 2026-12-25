// page_kit_calc.h - pure menu-page logic for a mod that draws its own tab (tools plan 3.3 Page Provider, batch F). C and C++.
// No game calls, no Windows, no state. page_kit.h (the provider runtime) uses it; tests: common/tests/page_kit_test.c.
// The rules are Boss Rematch's hosted-menu rules (rematch.cpp UiMove / UiFill, #13529 / #13279), moved here so every
// provider (Training, Soul Cores, Boss Rematch, Boss Rush, Extra Weapons) draws the same layout.
#ifndef N3_PAGE_KIT_CALC_H
#define N3_PAGE_KIT_CALC_H

// The cursor runs over the page's own rows, 0..n-1. A page shows its title above them; a grouped page keeps 5 more rows for "-- Name --".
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
// Up / Down (dir +-1) go round; PageUp / PageDown (dir +-10) stop at the first and the last row.
static inline int pk_move(int sel, int dir, int n) { return dir == 10 || dir == -10 ? pk_page_step(sel, dir, n) : pk_wrap(sel, dir, n); }
// A page that lost rows keeps the cursor on its last row.
static inline int pk_clamp_sel(int sel, int n) {
    if (sel >= n) sel = n - 1;
    return sel < 0 ? 0 : sel;
}

// The visible window of a page with n rows and `headers` "-- Name --" lines in a panel of cap rows (#13529: a long list pins its Back row
// below the window). One line stays free, so a page fits while title, headers and rows are at most cap - 1 lines.
typedef struct PkWindow {
    int first;     // first page row shown
    int n_list;    // rows in the scrolled part (n, or n - 1 when Back is pinned)
    int vis;       // rows the scrolled part may show
    int pin_back;  // 1 = the last row (Back) is drawn below the window
} PkWindow;
static inline PkWindow pk_window(int n, int sel, int cap, int grouped, int last_is_back, int headers) {
    PkWindow w;
    int sel_list;
    w.pin_back = (n > 1 && last_is_back && (n > cap - (grouped ? PK_GROUP_ROOM : 0) || 1 + headers + n > cap - 1)) ? 1 : 0;
    w.n_list = w.pin_back ? n - 1 : n;
    w.vis = cap - 2 - (grouped ? PK_GROUP_ROOM : 0) - (w.pin_back ? 1 : 0);
    sel_list = sel < w.n_list ? sel : w.n_list - 1;
    w.first = sel_list - w.vis / 2;
    if (w.first > w.n_list - w.vis) w.first = w.n_list - w.vis;
    if (w.first < 0) w.first = 0;
    return w;
}

// Snapshot generation: bump when what the host shows changed (rows, footer), so a stale action is refused (STALE_GEN).
static inline unsigned long long pk_next_gen(unsigned long long gen, int changed) { return changed ? gen + 1 : gen; }

// Session handshake (rematch_menu_bridge v2 rules): the same host token gets the same session, another token is BUSY.
enum { PK_ATTACH_NEW = 0, PK_ATTACH_SAME = 1, PK_ATTACH_BUSY = 2 };
static inline int pk_attach_kind(unsigned long long cur_host, unsigned long long host) {
    return !cur_host ? PK_ATTACH_NEW : cur_host == host ? PK_ATTACH_SAME : PK_ATTACH_BUSY;
}
#ifdef __cplusplus
// the header lines a whole page has: group(item) = its header or nullptr, drawn where it changes
template <class F> inline int pk_headers(const int* it, int n, F&& group) {
    const char* last = nullptr;
    int h = 0;
    for (int i = 0; i < n; ++i)
        if (const char* g = group(it[i])) { h += g != last; last = g; }
    return h;
}
#endif
#endif
