// bossrush_page_ui.h - Boss Rush tab: Items / UiFill / UiMove / UiChange / UiAct / UiBack over the Boss Rush pages (menu/boss_rush_menu.h).
// The same rows, keys and footers Boss Matches' engine drew for this tab (boss_rematch/rematch.cpp UiFill / UiMove / UiChange / UiAct /
// UiBack, layout rules in bossrush_page_calc.h). Worker only.
// Included by bossrush.cpp inside namespace bossrush (after menu/boss_rush_menu.h).
int Items(int* out, int cap) {
    if (!IsRushPage(g_uiPages.page)) { g_uiPages.Reset(); g_uiPages.page = uRush; }
    ItemAdd add{out, cap, 0};
    RushItems(add);
    return add.n;
}
int g_itemsBuf[kMaxRows + 64];
constexpr int kItemsCap = kMaxRows + 64;

void CycleListFilter(int dir) {
    const int n0 = Items(g_itemsBuf, kItemsCap);
    int anchor = kItListFilter;
    if (g_sel >= 0 && g_sel < n0) anchor = g_itemsBuf[g_sel];
    EnsureListCycle();
    const int nstop = g_listCycle.Stops();
    if (nstop < 1) return;
    int& stop = ListStopRef();
    stop += dir < 0 ? -1 : 1;
    if (stop >= nstop) stop = 0;
    if (stop < 0) stop = nstop - 1;
    const int n1 = Items(g_itemsBuf, kItemsCap);
    g_sel = rcore::KeepVisibleSel(g_itemsBuf, n1, g_sel, anchor);
    g_confirm = -9;
    g_msg[0] = 0;
    Log("BossRush: arena list filter -> %s", ListFilterLabel());
}
bool FavChange(int item, int dir) {  // true = this was an arena row. Right marks, Left unmarks.
    const int row = RushArenaRowOfItem(item);
    if (row < 0 || !dir) return false;
    const Row& r = g_rows[(size_t)row];
    if (!rcore::FavIdOk(r.id)) { snprintf(g_msg, sizeof g_msg, "This row has no id, so it cannot be a favorite."); return true; }
    const bool on = dir > 0;
    g_confirm = -9;
    if (FavHas(kFavTrain, r.id) == on) { g_msg[0] = 0; return true; }
    if (!FavSet(kFavTrain, r.id, on)) snprintf(g_msg, sizeof g_msg, "Favorite changed for now, but the file could not be saved.");
    else snprintf(g_msg, sizeof g_msg, on ? "%s is a favorite." : "%s removed from favorites.", r.name);
    return true;
}

// ---- open / navigation (the provider's actions) ----
struct TabMemo { bool valid = false; menu_nav::Trail<> pages; int sel = 0; };
TabMemo g_tabMemo;
void UiOpen(bool resume) {
    g_hostMenuReq = false;
    g_confirm = -9;
    g_msg[0] = 0;
    if (resume && g_tabMemo.valid) { g_uiPages = g_tabMemo.pages; g_sel = g_tabMemo.sel; return; }
    g_uiPages.Reset();
    g_uiPages.page = uRush;
    g_sel = 0;
}
void UiRemember() { g_tabMemo.valid = true; g_tabMemo.pages = g_uiPages; g_tabMemo.sel = g_sel; }
void UiMove(int dir) {
    const int n = Items(g_itemsBuf, kItemsCap);
    g_sel = brush::PageMove(g_sel, dir, n);
    g_confirm = -9;
    g_msg[0] = 0;
}
bool UiBack() {  // true = close (B at the root)
    if (g_confirm != -9) { g_confirm = -9; g_msg[0] = 0; return false; }
    g_msg[0] = 0;
    return !g_uiPages.Back(g_sel);
}
void UiChange(int dir) {
    const int n = Items(g_itemsBuf, kItemsCap);
    if (!n || g_sel < 0) return;  // the two top rows (Mod menu / Close) have no Left / Right
    if (g_sel >= n) g_sel = n - 1;
    const int item = g_itemsBuf[g_sel];
    static rcore::FavHoldGuard favHold;  // a held Left must not walk down the Favorites list removing each row
    const uint64_t now = Ms();
    if (dir && favHold.Swallow(now, item)) return;
    if (item == kItListFilter) { CycleListFilter(dir); return; }
    if (FavChange(item, dir)) {
        const int count = Items(g_itemsBuf, kItemsCap);
        g_sel = rcore::KeepVisibleSel(g_itemsBuf, count, g_sel, item);  // follow the same row after promotion / demotion
        if (g_sel < 0 || g_sel >= count || g_itemsBuf[g_sel] != item)
            favHold.Lock(now, count > 0 ? g_itemsBuf[g_sel < 0 ? 0 : (g_sel >= count ? count - 1 : g_sel)] : 0);
        return;
    }
    RushChange(item, dir);
}
bool UiAct() {  // true = close the menu (g_hostMenuReq says where to)
    const int n = Items(g_itemsBuf, kItemsCap);
    if (g_sel == -1) return true;                              // 'Close'
    if (g_sel == -2) { g_hostMenuReq = true; return true; }    // 'Mod menu': the host's first page
    if (!n) return false;
    if (g_sel >= n) g_sel = n - 1;
    const int item = g_itemsBuf[g_sel];
    if (item == kItClose) return true;
    if (item == kItBack) return UiBack();
    if (item == kItListFilter) { CycleListFilter(1); return false; }
    if (const int ra = RushAct(item)) return ra == 2;  // Start closes the menu
    return false;
}

// ---- drawing ----
struct UiAdd {
    N3PageRow* rows;
    int cap;
    int k;
    void operator()(uint32_t c, bool sel, const char* fmt, ...) {
        if (k >= cap) return;
        va_list a;
        va_start(a, fmt);
        vsnprintf(rows[k].text, sizeof rows[k].text, fmt, a);
        va_end(a);
        rows[k].color = c;
        rows[k].selected = sel ? 1u : 0u;
        ++k;
    }
};
void UiFillFooter(char* footer, size_t nf, const int* it, int n) {
    footer[0] = 0;
    const int item = g_sel < 0 ? kItClose : n ? it[g_sel] : kItBack;
    if (const char* rf = RushFooter(item)) snprintf(footer, nf, "%s", rf);  // g_msg first
    else if (g_msg[0]) snprintf(footer, nf, "%s", g_msg);
    else if (item == kItBack) snprintf(footer, nf, "Return one level. B cancels a confirmation first; B at the root closes.");
    else if (item == kItClose) snprintf(footer, nf, "Close the mod menu and return to the game.");
    if (g_sel == -2) snprintf(footer, nf, "Jump to the mod menu's top-level page. B goes back one page; Close (next row) closes the menu.");
}
int UiFill(N3PageRow* rows, int cap, char* footer, size_t nf) {
    UiAdd add{rows, cap, 0};
    int& k = add.k;
    const char* gate = g_rush.Active() ? nullptr : Gates(0);
    add(cCyan, false, "%s (" BRUSH_VERSION ") - %s", RushTitle(g_uiPages.page) ? RushTitle(g_uiPages.page) : "Boss Rush", g_rush.Active() ? "active: boss rush" : gate ? gate : "ready");
    int* it = g_itemsBuf;
    const int n = Items(it, kItemsCap);
    g_sel = brush::PageClampSel(g_sel, n);
    add(g_sel == -2 ? cWhite : cGray, g_sel == -2, "%s Mod menu   A: open", g_sel == -2 ? ">" : " ");
    add(g_sel == -1 ? cWhite : cGray, g_sel == -1, "%s Close   A: close the mod menu", g_sel == -1 ? ">" : " ");
    const bool grouped = (n > 0 && RushGroup(it[0]) != nullptr) || (n > 1 && RushGroup(it[1]) != nullptr);
    const brush::PageWindow w = brush::PageLayout(n, cap, grouped, n > 0 && it[n - 1] == kItBack, g_sel);
    const char* lastGroup = nullptr;
    for (int i = w.first; i < w.nList && k < cap - 1 - (w.pinBack ? 1 : 0); ++i) {
        const bool sel = i == g_sel;
        const char* mk = sel ? ">" : " ";
        const int item = it[i];
        if (const char* grp = item == kItBack ? nullptr : RushGroup(item)) {  // section header (not selectable): "-- Name --"
            if (grp != lastGroup && k < cap - 2) add(cCyan, false, "-- %s --", grp);
            lastGroup = grp;
        }
        if (item == kItBack) { add(sel ? cWhite : cGray, sel, "%s Back   B / Esc / Backspace", mk); continue; }
        if (item == kItListFilter) { add(sel ? cWhite : cGray, sel, "%s List: %s   A / Left / Right", mk, ListFilterLabel()); continue; }
        char text[sizeof rows[0].text];
        uint32_t c = sel ? cWhite : cGray;
        if (!RushRowText(item, sel, mk, text, sizeof text, &c)) snprintf(text, sizeof text, "%s ?", mk);
        add(c, sel, "%s", text);
    }
    if (w.pinBack && k < cap) add(g_sel == n - 1 ? cWhite : cGray, g_sel == n - 1, "%s Back   B / Esc / Backspace", g_sel == n - 1 ? ">" : " ");
    if (footer && nf) UiFillFooter(footer, nf, it, n);
    return k;
}
