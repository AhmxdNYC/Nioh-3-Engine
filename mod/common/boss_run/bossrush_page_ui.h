// bossrush_page_ui.h - Boss Rush tab: Items / UiFill / UiMove / UiChange / UiAct / UiBack over the Boss Rush pages (menu/boss_rush_menu.h).
// The same rows, keys and footers Boss Matches' engine drew for this tab (bossrush/one/rematch.cpp UiFill / UiMove / UiChange / UiAct /
// UiBack, layout rules in bossrush_page_calc.h). Worker only.
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after menu/boss_rush_menu.h).
int Items(int* out, int cap) {
    if (!IsRushPage(g_uiPages.page)) { g_uiPages.Reset(); g_uiPages.page = uRush; }
    ItemAdd add{out, cap, 0};
    RushItems(add);
    if (add.n > 0 && add.n < cap && out[add.n - 1] == kItBack && N3ResetHas(RushReset(), g_uiPages.page)) { out[add.n - 1] = N3_RESET_ROW + g_uiPages.page; out[add.n++] = kItBack; }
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
    Log(BR_LOG ": arena list filter -> %s", ListFilterLabel());
}
bool FavChange(int item, int dir) {  // true = this was an arena row. Right marks, Left unmarks.
    const int row = RushArenaRowOfItem(item);
    if (row < 0 || !dir) return false;
    const Row& r = g_rows[(size_t)row];
    g_confirm = -9;
    snprintf(g_msg, sizeof g_msg, "%s", n3cat::BossFavSet(FavTool(), r.id, r.name, dir).c_str());
    return true;
}

// ---- open / navigation (the provider's actions) ----
std::atomic<int> g_rushOpenAt{0};  // Boss Rush's first page asked for this page, not the run's own (home_page.h); 0 = none
int g_rushOpenedAt = 0;            // it is the open one: B leaves it, and it is not remembered
struct TabMemo { bool valid = false; menu_nav::Trail<> pages; int item = 0; };  // item: the row itself, a run that began or ended moves the rows
TabMemo g_tabMemo;
// The Return object was used: its page is the whole menu then, B closes it. Not remembered: the tab opened by hand is the tab as it was.
bool RushShowReturn() {
    if (!RushGateUsed()) return false;
    g_confirm = -9;
    g_msg[0] = 0;
    g_uiPages.Reset();
    g_uiPages.page = uRushReturn;
    g_sel = 0;
    Log(BR_LOG ": the tab opens on the Return page (Return object used)");
    return true;
}
void UiOpen(bool resume) {
    g_confirm = -9;
    g_msg[0] = 0;
    g_rushOpenedAt = g_rushOpenAt.exchange(0);
    if (RushShowReturn()) return;
    if (IsRushPage(g_rushOpenedAt)) { g_uiPages.Reset(); g_uiPages.page = g_rushOpenedAt; g_sel = 0; return; }
    if (resume && g_tabMemo.valid) { g_uiPages = g_tabMemo.pages; RushSelect(g_tabMemo.item); return; }
    g_uiPages.Reset();
    g_uiPages.page = uRush;
    g_sel = 0;
    PlayCursor();
}
void UiRemember() {
    if (g_uiPages.page == uRushReturn || g_rushOpenedAt) return;
    const int n = Items(g_itemsBuf, kItemsCap);
    g_tabMemo.valid = true; g_tabMemo.pages = g_uiPages; g_tabMemo.item = g_sel >= 0 && g_sel < n ? g_itemsBuf[g_sel] : 0;
}
void UiMove(int dir) {
    const int n = Items(g_itemsBuf, kItemsCap);
    g_sel = brush::PageMove(g_sel, dir, n);
    g_confirm = -9;
    g_msg[0] = 0;
}
bool UiBack() {  // true = close (B at the root)
    if (g_confirm != -9) { g_confirm = -9; g_msg[0] = 0; return false; }
    if (g_startWait.On() && g_uiPages.page == uRush) { g_startWait.Cancel(); snprintf(g_msg, sizeof g_msg, "Start cancelled."); return false; }
    g_msg[0] = 0;
    return !g_uiPages.Back(g_sel);
}
void UiChange(int dir) {
    const int n = Items(g_itemsBuf, kItemsCap);
    if (!n) return;
    if (g_sel >= n) g_sel = n - 1;
    const int item = g_itemsBuf[g_sel];
    static rcore::FavHoldGuard favHold;  // a held Left must not walk down the Favorites list removing each row
    const uint64_t now = Ms();
    if (dir && favHold.Swallow(now, item)) return;
    if (item == kItListFilter) { CycleListFilter(dir); return; }
    if (FavChange(item, dir)) {
        const int count = Items(g_itemsBuf, kItemsCap);
        g_sel = rcore::KeepVisibleSel(g_itemsBuf, count, g_sel, item);  // follow the same row after promotion / demotion
        if (g_sel >= count || g_itemsBuf[g_sel] != item) favHold.Lock(now, count > 0 ? g_itemsBuf[g_sel >= count ? count - 1 : g_sel] : 0);
        return;
    }
    RushChange(item, dir);
}
bool UiAct() {  // true = close the menu
    const int n = Items(g_itemsBuf, kItemsCap);
    if (!n) return false;
    if (g_sel >= n) g_sel = n - 1;
    const int item = g_itemsBuf[g_sel];
    if (item == kItBack) return UiBack();
    if (item >= N3_RESET_ROW) { g_confirm = -9; N3ResetPress(RushReset(), item - N3_RESET_ROW, g_msg, sizeof g_msg); return false; }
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
    const int item = n ? it[g_sel] : kItBack;
    if (const char* rf = RushFooter(item)) snprintf(footer, nf, "%s", rf);  // g_msg first
    else if (g_msg[0]) snprintf(footer, nf, "%s", g_msg);
    else if (item >= N3_RESET_ROW) snprintf(footer, nf, "%s", N3ResetHelp(RushReset(), item - N3_RESET_ROW));
    else if (item == kItBack) snprintf(footer, nf, "Return one level. B cancels a confirmation first; B at the root closes.");
}
int UiFill(N3PageRow* rows, int cap, char* footer, size_t nf) {
    UiAdd add{rows, cap, 0};
    int& k = add.k;
    const char* gate = g_rush.Active() ? nullptr : RushPageWhy(Gates(0));
    add(cCyan, false, "%s (" BRUSH_VERSION ") - %s", RushTitle(g_uiPages.page) ? RushTitle(g_uiPages.page) : BR_NAME, g_rush.Active() ? "active: " BR_LOW : gate ? gate : "ready");
    int* it = g_itemsBuf;
    const int n = Items(it, kItemsCap);
    g_sel = brush::PageClampSel(g_sel, n);
    const bool grouped = (n > 0 && RushGroup(it[0]) != nullptr) || (n > 1 && RushGroup(it[1]) != nullptr);
    const brush::PageWindow w = brush::PageLayout(n, cap, grouped, n > 0 && it[n - 1] == kItBack, g_sel, pk_headers(it, n, RushGroup));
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
        if (item >= N3_RESET_ROW) { add(sel ? cWhite : cGray, sel, "%s %s   %s", mk, N3ResetLabel(RushReset(), item - N3_RESET_ROW), N3ResetValue(RushReset(), item - N3_RESET_ROW)); continue; }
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
