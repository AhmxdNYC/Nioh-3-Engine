// look_model.h - the menu page that is open now as a lookview::View (view_calc.h). Flat pages come from FillBody, hosted pages from
// hostui::Parse, the same two sources the text menu draws, so a page added there shows up here by itself. Included by look_draw.h.
#pragma once

namespace look {
using lookview::View;
constexpr int kSubTabId = 1000;  // sidebar ids: pack index, or kSubTabId + page index inside the open pack

// where a number row stands between its ends (a row without known ends is a < value > list)
inline lookview::Range RowRange(int id) {
    auto r = [](double v, double lo, double hi) { return lookview::Range{hi > lo, (float)v, (float)lo, (float)hi}; };
    if (const int index = ConfigIndex(id); index >= 0) {
        const auto& d = kConfigSettings[index];
        double v = 0;
        if (d.kind == setting_ui::Kind::Number && setting_ui::Number(g_configValues.values[(size_t)index].text, v)) return r(v, d.lo, d.hi);
        return {};
    }
    if (id == kMenuWidthRow) return r(g_cfg.panelCols, 58, 104);
    if (id == kMenuHeightRow) { const Place p = HeightPlace(); return r(*p.v, p.lo, p.hi); }
    if (id == kMenuPosXRow) return r(g_cfg.panelPosX, -100, 100);
    if (id == kMenuPosYRow) { const Place p = PosYPlace(); return r(*p.v, p.lo, p.hi); }
    if (id >= kModItemFirst && id < kModItemFirst + kModItemMax && g_modTab >= 0 && g_modTab < (int)modtabs::g_tabs.size()) {
        const auto& t = modtabs::g_tabs[g_modTab];
        const int k = id - kModItemFirst;
        if (t.chartTab) return k == 2 ? r(modcharts::g_st.scrollPct, 0, 100) : lookview::Range{};
        if (!t.autoTab && k < (int)t.m.rows.size() && k < (int)modtabs::g_vals.size() && t.m.rows[k].type == n3m::kSlider)
            return r(modtabs::RowOff(g_modTab, k) ? t.m.rows[k].def : modtabs::g_vals[k], t.m.rows[k].lo, t.m.rows[k].hi);
    }
    if (const N3SectionRowV3* s = secs::DataOf(id)) {
        double v = 0;
        if (s->kind == N3SEC_KIND_NUMBER && setting_ui::Number(s->raw, v)) return r(v, s->lo, s->hi);
    }
    return {};
}
inline bool IsKeyRow(int id) {
    if (id >= kHotkeyRowFirst && id < kHotkeyRowFirst + kHotkeyRowMax) return true;
    if (id < kModItemFirst || id >= kModItemFirst + kModItemMax || g_modTab < 0 || g_modTab >= (int)modtabs::g_tabs.size()) return false;
    const auto& t = modtabs::g_tabs[g_modTab];
    const int k = id - kModItemFirst;
    return !t.autoTab && !t.chartTab && k < (int)t.m.rows.size() && t.m.rows[k].type == n3m::kKey;
}
inline bool IsTabOrderRow(int id) { return id >= kTabOrderRowFirst && id < kTabOrderRowFirst + kTabOrderRowMax; }
inline bool InCard(int i) { return !modtabs::CardOf(i).empty(); }
inline bool IsModSwitch(int id) { return id >= kModsOnFirst && id < kModsOnFirst + kModsOnMax; }

inline lookview::Row FromBody(const ::menu::Row& b) {
    const int id = b.id;
    lookview::In in;
    in.id = id;
    in.label = b.label;
    in.tech = b.tech;
    in.value = b.value;
    in.selected = b.sel;
    in.heading = id < 0 && !b.value[0] && !b.tech[0] && b.lc == cCyan;
    if (id >= 0) {
        const bool own = id < kCount;
        in.techIsTag = own || secs::IsRow(id) || IsModSwitch(id);
        in.readOnly = own && ReadOnly(id);
        in.disabled = own && !Available(id) && id < kSave && !in.readOnly;
        if (const N3SectionRow* sr = secs::RowOf(id)) {
            in.disabled = (sr->flags & N3SEC_ROW_DISABLED) != 0;
            in.readOnly = !seccalc::Selectable(*sr);
        }
        if (id >= kModItemFirst && id < kModItemFirst + kModItemMax && modtabs::RowOff(g_modTab, id - kModItemFirst)) in.disabled = in.dim = true;
        in.key = IsKeyRow(id);
        in.step = !in.readOnly && !in.disabled && (IsFlatStepper(id) || IsTabOrderRow(id));
        in.range = RowRange(id);
        if (in.range.ok && secs::IsRow(id)) in.step = !in.readOnly && !in.disabled;
        in.dim = b.lc == cDim || !strcmp(b.tech, "(not loaded)");
        if (!strcmp(b.tech, "(not loaded)")) in.tech = "";  // the page says it once, on top
    }
    lookview::Row r = lookview::FromText(in);
    if (IsModSwitch(id)) {
        const int i = id - kModsOnFirst;
        r.kind = N3MU_ROW_SWITCH;
        r.on = i >= (int)modtabs::g_on.size() || modtabs::g_on[i];
        r.flags |= (r.on ? 0u : (uint32_t)N3MU_F_DIM);
        r.value.clear();
        r.note.clear();
        r.warn.clear();
        const pagedata::Page* guest = g_pages.page == pModPage ? modtabs::GuestOn(g_modTab, i) : nullptr;
        if (!ModWarns(i, &r.warn) && LiveNotLoaded(i)) r.note = "Not loaded";
        else if (guest) r.note = guest->p.note;
        if (InCard(i) && r.label.rfind("  ", 0) == 0) r.label.erase(0, 2);
    } else if (IsCardRow(id)) {
        r.flags |= N3MU_F_CHILD | (r.on ? 0u : (uint32_t)N3MU_F_DIM);
    } else if (const int fold = modehome::FoldIndex(id); fold >= 0) {
        r.kind = N3MU_ROW_GROUP;
        r.on = modehome::g_foldOpen[fold];
        r.value.clear();
    } else if (const int m = modehome::IndexIn(id, kModeFirst); m >= 0) {
        r.note = modehome::At(m).note;
        r.label = lookview::Trim(r.label);  // the fold says it, not the indent
    } else if (id == kModsAllRow) {
        int on = 0, total = 0;
        for (const Group& x : Groups()) if (!x.settings) { on += x.on; total += x.mods; }
        r.kind = N3MU_ROW_SWITCH;
        r.on = on > 0;
        if (!r.on) r.flags |= N3MU_F_DIM;
        r.value = std::to_string(on) + "/" + std::to_string(total) + " active";
        r.note = r.on ? "Turn every mod off at once" : "Turn every mod back on at once";
    } else if (IsGroupToggleRow(id)) {
        const std::vector<Group> g = Groups();
        const int i = id - kModsGroupToggleFirst;
        r.kind = N3MU_ROW_SWITCH;
        if (i < (int)g.size()) {
            r.on = g[i].on > 0;
            r.flags |= N3MU_F_CHILD | (r.on ? 0u : (uint32_t)N3MU_F_DIM);
            r.value.clear();
            r.note = "Turn all " + std::to_string(g[i].mods) + " mods in " + g[i].name + (r.on ? " off" : " on");
        }
    } else if (IsGroupRow(id)) {
        const std::vector<Group> g = Groups();
        const int i = id - kModsGroupFirst;
        r.kind = N3MU_ROW_GROUP;
        if (i < (int)g.size()) {
            r.on = g[i].open;
            if (!g[i].settings)
                r.flags |= N3MU_F_GROUP_SW | (g[i].on > 0 ? (uint32_t)N3MU_F_GROUP_ON : (uint32_t)N3MU_F_DIM);
            if (g[i].warn) r.warn = std::to_string(g[i].warn) + (g[i].warn == 1 ? " warning" : " warnings");
        }
    }
    if (colorrow::IsColor(id) && !(r.flags & N3MU_F_DISABLED)) {
        const int c = colorrow::Swatch(id);
        if (c != colorrow::kNone) { r.flags |= N3MU_F_SWATCH; r.on = c; }
    } else if (colorrow::IsSlider(id)) {
        r.flags |= N3MU_F_CHILD;
        r.label = lookview::Trim(r.label);
    }
    if (id == kMenuWidthRow) {  // no tab strip here: the width is the room for text
        r.label = "Menu width";
        r.value = std::to_string(g_cfg.panelCols) + " cols";
    }
    if (id >= kMenuDockRow && id <= kMenuPosYRow && b.vc == cYellow) r.flags |= N3MU_F_CHANGED;
    return r;
}

// the flat page: FillBody's rows, then the lines the text menu keeps under the list
inline void FlatRows(View& v, ULONGLONG t) {
    static ::menu::Row body[kBodyMax];  // render thread only
    int nb = 0, selRow = -1;
    auto put = [](::menu::Row* a, int& cnt, int cap, const char* label, const char* tech, const char* value, uint32_t lc, uint32_t vc, bool sel, bool rule) {
        if (cnt >= cap) return;
        ::menu::Row& r = a[cnt++];
        snprintf(r.label, sizeof r.label, "%s", label);
        snprintf(r.tech, sizeof r.tech, "%s", tech ? tech : "");
        snprintf(r.value, sizeof r.value, "%s", value);
        for (char* s : {r.label, r.tech, r.value}) lookview::CutTail(s);
        r.lc = lc; r.vc = vc; r.sel = sel; r.rule = rule; r.id = -1;
    };
    FillBody(put, body, nb, selRow);
    // notes: save progress, the controller card, the raw pad line.
    char none[2][320] = {"", ""};
    auto info = [&](const char* s, uint32_t, bool = false) {
        const std::string line = lookview::Trim(s);
        if (line.empty()) return;
        lookview::Row r;
        r.label = line;
        v.rows.push_back(r);
    };
    AddTailNotes(info, t, none[0], none[1], (size_t)200);
    bool inFold = false;
    std::string lastModSec;
    const std::vector<Group> modGroups = g_pages.page == pModsList ? Groups() : std::vector<Group>{};
    for (int i = 0; i < nb; ++i) {
        if (g_pages.page == pModsList && body[i].id < 0) continue;  // section headers come from Groups()
        lookview::Row r = FromBody(body[i]);
        if (g_pages.page == pModsList) {
            if (IsGroupRow(r.id)) {
                const int gi = r.id - kModsGroupFirst;
                if (gi >= 0 && gi < (int)modGroups.size()) lastModSec = modGroups[(size_t)gi].name;
                inFold = !(r.flags & N3MU_F_GROUP_SW);
            } else if (IsModSwitch(r.id)) {
                const int mi = r.id - kModsOnFirst;
                const char* raw = modtabs::GroupOf(mi);
                const std::string sec = (!raw[0] || !_stricmp(raw, "Installed Mods")) ? "Other mods" : raw;
                if (sec != lastModSec) {
                    lookview::Row h;
                    h.kind = N3MU_ROW_HEADER;
                    h.label = sec;
                    h.name = rowmark::Hash(h.label.c_str());
                    v.rows.push_back(std::move(h));
                    lastModSec = sec;
                }
                inFold = false;
            } else if (r.kind == N3MU_ROW_HEADER || r.id == kBackRow || r.id == kModsAllRow) {
                inFold = false;
            } else if (inFold) {
                r.flags |= N3MU_F_CHILD;
            }
        } else {
            if (r.kind == N3MU_ROW_GROUP) inFold = true;
            else if (r.kind == N3MU_ROW_HEADER || r.id == kBackRow || ResetRowOf(r.id) >= 0 || modehome::OutsideFold(r.id)) inFold = false;
            else if (inFold) r.flags |= N3MU_F_CHILD;
        }
        r.name = rowmark::Hash(r.label.c_str());
        v.rows.push_back(std::move(r));
    }
    if (g_pages.page == pReportTab) {  // the numbers the text menu shows under the Optimize pages
        lookview::Row h;
        h.kind = N3MU_ROW_HEADER;
        h.label = "Live numbers";
        v.rows.push_back(h);
        h.kind = N3MU_ROW_INFO;
        h.label = std::string("Nioh 3 mods v") + (g_host.version ? g_host.version : "?");
        v.rows.push_back(h);
        AddTailStats(info);
    }
    char what[320], effect[320];
    ExplainSelected(what, effect);
    v.helpText = lookview::WholeWords(lookview::Trim(what), sizeof what - 1);
    if (const setting_ui::Def* own = ConfigDef(g_sel)) {  // there is room for the whole text here
        const auto& d = *own;
        v.helpText = std::string("[") + d.section + "] " + d.key + ": " + d.help;
    }
    N3SectionHelp own;
    if (secs::HelpOf(g_sel, own) && own.what[0]) v.helpText = lookview::Trim(own.what);
    const std::string more = lookview::WholeWords(lookview::Trim(effect), sizeof effect - 1);
    if (!more.empty()) v.helpText += (v.helpText.empty() ? "" : "\n") + more;
    v.pageTitle = PageName(g_pages.page);
    if (g_pages.page == pModsList) {
        int on = 0, all = 0;
        for (const Group& g : Groups()) if (!g.settings) { on += g.on; all += g.mods; }
        v.pageNote = std::to_string(on) + " of " + std::to_string(all) + " active";
    }
}

// the provider's page (Boss Rematch, Training, ...). Returns false while its first snapshot is on the way.
inline bool HostedRows(View& v) {
    namespace ms = menu_style;
    v.pageTitle = g_hostTab ? TabName(g_hostTab) : "Mod menu";
    if (!g_rematchFreshAt || Now() - g_rematchFreshAt >= 1500 || !(g_rematchView.flags & rmb::Open)) {
        if (g_hostSwitchAt && Now() - g_hostSwitchAt < 300) return false;
        lookview::Row r;
        r.label = InputModality() == MOD_KEY ? "Waiting for the menu worker. Esc: back." : "Waiting for the menu worker. B: back.";
        v.rows.push_back(r);
        return true;
    }
    const bool keyText = InputModality() == MOD_KEY;
    auto keyed = [&](const char* s) {
        char b[320];
        return std::string(keyText && ms::KeyText(s, b, sizeof b, g_cfg.vk ? g_cfg.keyName : nullptr) ? b : s);
    };
    char title[112] = "Mod menu", status[112] = "";
    uint32_t first = 0;
    hostdraw::TitleStatus(title, status, first, 110);
    v.pageTitle = title;
    v.pageNote = status;
    int sel = 0;
    g_mouseHostCurSelIdx = 0;
    const uint32_t n = HostListEnd();
    for (uint32_t i = n + 1; i < HostRowCount(); ++i) {  // the page's notes: on top, like the notes of the menu's own pages
        lookview::Row r;
        r.label = std::string(HostRow(i).text, strcspn(HostRow(i).text, "\t"));
        if (!r.label.empty()) v.rows.push_back(r);
    }
    for (uint32_t i = first; i < n; ++i) {
        const auto& row = HostRow(i);
        hostui::Item it;
        hostui::Parse(row.text, row.color | 0xFF000000u, row.selected != 0, it);
        for (char* s : {it.label, it.value, it.note}) lookview::CutTail(s);
        lookview::Row r;
        r.label = keyed(it.label);
        r.name = rowmark::Hash(it.label);
        r.mark = rowmark::Hash(it.value);
        if (it.section) {
            r.kind = N3MU_ROW_HEADER;
            v.rows.push_back(r);
            continue;
        }
        r.id = sel++;
        r.note = keyed(it.note);
        r.value = it.value;
        r.step = it.adj || it.slider >= 0;
        if (it.sel) { r.flags |= N3MU_F_SELECTED; g_mouseHostCurSelIdx = r.id; }
        if (it.c == cDim || it.c == 0xFF7A7A7Au) r.flags |= N3MU_F_DIM;  // 7A7A7A = the dim the mods' own pages send (Boss Rush, Boss Rematch, Carnage)
        if (it.indent) r.flags |= N3MU_F_CHILD;
        if (it.slider >= 0) {
            r.kind = N3MU_ROW_SLIDER;
            r.frac = std::clamp(it.slider, 0.f, 1.f);
        } else {
            lookview::HostValue(r);
            if (it.sub && r.value.empty() && r.kind == N3MU_ROW_ACTION) r.value = "Open";
        }
        r.value = keyed(r.value.c_str());
        v.rows.push_back(r);
    }
    lookview::NestFolds(v.rows);
    v.helpText = keyed(g_rematchView.footer);
    v.toast = keyed(g_rematchView.toast);
    return true;
}

inline void Sidebar(View& v) {
    if (g_rematchPage && g_rematchFromAddon) return;  // that page is the whole menu
    static PackTab packs[kMaxPacks];
    const int n = BuildPackTabs(packs, kMaxPacks);
    if (n <= 0) return;
    int pi = 0, si = 0;
    ActivePackSub(packs, n, pi, si);
    for (int i = 0; i < n; ++i) {
        lookview::Tab t;
        t.id = i;
        t.label = packs[i].label;
        t.gap = i > 0 && modtabs::g_data.TabAtEnd(packs[i].label) && !modtabs::g_data.TabAtEnd(packs[i - 1].label);
        if (packs[i].subs[0] == kModsTabRow) {
            int warn = 0;
            for (const Group& g : Groups()) warn += g.warn;
            if (warn) t.badge = std::to_string(warn);
        }
        if (i == pi) t.flags = N3MU_F_SELECTED;
        v.tabs.push_back(t);
        if (i != pi || packs[i].subCount < 2) continue;
        for (int j = 0; j < packs[i].subCount; ++j) {
            lookview::Tab c;
            c.id = kSubTabId + j;
            c.flags = N3MU_F_CHILD | (j == si ? (uint32_t)N3MU_F_SELECTED : 0u);
            c.label = TabShort(packs[i].subs[j]);
            v.tabs.push_back(c);
        }
    }
}

inline void Hints(View& v) {
    const bool subs = HasSubTabs(), alone = g_rematchPage && g_rematchFromAddon;
    auto add = [&](const std::string& k, const char* s) { v.hints.push_back({k, s}); };
    if (rbox::g_on) {
        if (rbox::g_grid && rbox::g_focus == rbox::fGrid) {
            const int st = menu_style::g_btnStyle;
            add(lookview::PadName("A", st), "Type"); add(lookview::PadName("B", st), "Delete"); add(lookview::PadName("X", st), "Space");
            add(lookview::PadName("Y", st), "Caps"); add(lookview::PadName("RB", st), "Done");
        } else if (InputModality() == MOD_KEY && rbox::g_line) { add("Enter", rbox::g_focus == rbox::fText ? "Save" : "Select"); add("Ctrl+V", "Paste"); add("Up / Down", "Rows"); add("Esc", "Cancel"); }
        else if (InputModality() == MOD_KEY) { add("Enter", rbox::g_focus == rbox::fText ? "New line" : "Select"); add("Ctrl+Enter", "Send"); add("Up / Down", "Rows"); add("Esc", "Cancel"); }
        else {
            const int st = menu_style::g_btnStyle;
            add(lookview::PadName("A", st), "Select"); add(lookview::PadName("B", st), "Cancel"); add("Up / Down", "Move");
        }
        return;
    }
    const char* back = g_pages.depth > 1 || g_rematchPage ? "Back" : "Close";
    if (InputModality() == MOD_KEY) {
        const bool one = !strcmp(back, "Close") && g_cfg.vk;  // both keys close: one hint
        add("Enter", "Select"); add(one ? std::string("Esc / ") + g_cfg.keyName : "Esc", back);
        if (!alone) add("Q / E", "Switch tab");
        if (!alone && subs) add("[ / ]", "Page of the tab");
        add("Left / Right", "Change");
        if (g_cfg.vk && !one) add(g_cfg.keyName, "Close");
        add("PgUp / PgDn", "Scroll");
        return;
    }
    const int st = menu_style::g_btnStyle;
    const bool one = !strcmp(back, "Close");
    const std::string y = lookview::PadName("Y", st), b = lookview::PadName("B", st);
    add(lookview::PadName("A", st), "Select"); add(one ? b + " / " + y : b, back);
    if (!alone) add(lookview::PadName("LB / RB", st), "Switch tab");
    if (!alone && subs) add(lookview::PadName("LT / RT", st), "Page of the tab");
    add("Left / Right", "Change");
    if (!one) add(y, "Close");
    if (!alone) add(lookview::PadName("View", st), "First page");
}

// the Report box as a dialog over the page with the controller's key grid
inline void ReportDialog(View& v, ULONGLONG t) {
    char copy[rbox::kMax + 1];
    AcquireSRWLockShared(&rbox::g_lock);
    memcpy(copy, rbox::g_text, sizeof copy);
    const int len = rbox::g_len;
    ReleaseSRWLockShared(&rbox::g_lock);
    char st[300] = "";
    const reports::State ss = rbox::g_line ? reports::State{} : reports::Status(st, sizeof st);
    const bool text = rbox::g_focus == rbox::fText || rbox::g_focus == rbox::fGrid;
    v.dialog = v.dlgHasInput = true;
    v.dlgTitle = rbox::g_line ? rbox::g_lineTitle : "Report a problem";
    v.dlgInput = copy;
    v.dlgCaret = text && !rbox::g_steam && (t / 500) % 2 == 0 ? len : -1;
    const char* how = len || rbox::g_grid ? "" : rbox::g_steam ? "  (Steam keyboard is open)" : rbox::g_via[0] == 'p' ? "  Press the select button to type with the controller." : "  Type here.";
    char cnt[64];
    snprintf(cnt, sizeof cnt, "%d / %d characters", len, rbox::MaxChars());
    v.dlgText = std::string(rbox::g_line ? "Type or paste, then Save." : "What just went wrong?") + how + "\n" + cnt + "\n" +
                (rbox::g_hint[0] ? rbox::g_hint : rbox::g_line ? rbox::g_lineHelp.c_str() : st[0] ? st : "Sends your text, the mod report and the recent logs. No name or Steam id: user folders become <user>.");
    const char* names[3];
    rbox::ButtonNames(names, ss);
    for (int i = 0; i < 3; ++i) {
        lookview::Row b;
        b.id = rbox::fSend + i;
        b.kind = N3MU_ROW_ACTION;
        b.label = names[i];
        if (rbox::g_focus == b.id) b.flags = N3MU_F_SELECTED;
        v.buttons.push_back(b);
    }
    if (!rbox::g_grid) return;
    const bool here = rbox::g_focus == rbox::fGrid;
    v.keyCols = rbox::kGridCols;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < rbox::kGridCols; ++c)
            v.keys.push_back({r * rbox::kGridCols + c, here && rbox::g_gr == r && rbox::g_gc == c ? (uint32_t)N3MU_F_SELECTED : 0u, 1,
                              std::string(1, (rbox::g_caps ? rbox::kGridUpper : rbox::kGridLower)[r][c])});
    for (int k = 0; k < 4; ++k) {
        const int c0 = rbox::kSpecialStart[k], c1 = k < 3 ? rbox::kSpecialStart[k + 1] : rbox::kGridCols;
        uint32_t f = here && rbox::g_gr == 4 && rbox::SpecialCell(rbox::g_gc) == k ? (uint32_t)N3MU_F_SELECTED : 0u;
        if (k == 0 && rbox::g_caps) f |= N3MU_F_CHANGED;
        v.keys.push_back({4 * rbox::kGridCols + c0, f, c1 - c0, rbox::kSpecialName[k]});
    }
}

inline uint32_t PageKey() {
    const int k[] = {(int)g_rematchPage, g_rematchPage ? g_hostTab : 0, g_pages.page, g_modTab, g_pages.page == pPatchRelease ? g_patchRel : 0, rbox::g_on ? 1 : 0};
    uint32_t h = 2166136261u;
    for (int x : k) h = (h ^ (uint32_t)x) * 16777619u;
    if (g_rematchPage) {  // the provider's own sub-pages: its title, without the state behind it ("ready", "active: ...")
        char title[112] = "", status[112] = "";
        uint32_t first = 0;
        hostdraw::TitleStatus(title, status, first, 110);
        for (const char* p = title; *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
    }
    return h ? h : 1;
}

// false = nothing new to show yet (a hosted page before its first snapshot): keep the last picture
inline bool Build(View& v, unsigned W, unsigned H, ULONGLONG t, const char* holdNote) {
    v = View{};
    const PanelLayout lay = ComputePanelLayout(W, H);
    v.page = PageKey();
    v.screenW = (int)W; v.screenH = (int)H;
    v.x = (int)lay.x0; v.y = (int)lay.y0; v.w = (int)lay.w; v.h = (int)lay.h;
    v.scale = g_cfg.scale > 0 ? g_cfg.scale * 0.5f : std::max(0.5f, (float)H / 1080.f);  // [Menu] Scale 2 = the automatic size at 1080p
    if (g_mouseVisible) { v.mouseX = g_mouseX; v.mouseY = g_mouseY; }
    v.title = "Nioh 3 Mod Menu";
    const LONG ss = SaveState();
    if (ss >= 2 && !g_saveShownAt) g_saveShownAt = t;
    const bool recent = ss >= 2 && t - g_saveShownAt < 4000;
    v.status = ss == 1 ? "Saving..." : recent && ss == 2 ? "Saved" : recent ? "Not saved" : g_dirty ? "Changes save when the menu closes" : "Changes save by themselves";
    if (!(g_rematchPage ? HostedRows(v) : (FlatRows(v, t), true))) return false;
    if (holdNote[0]) v.toast = holdNote;
    else if (recent && ss == 3) v.toast = "Save FAILED (error " + std::to_string((long)g_saveErr) + ") - see the log";
    for (const lookview::Row& r : v.rows)
        if (r.flags & N3MU_F_SELECTED) v.helpTitle = r.tag.empty() ? r.label : r.label + "  (" + r.tag + ")";
    Sidebar(v);
    Hints(v);
    if (rbox::g_on) ReportDialog(v, t);
    return true;
}
}  // namespace look
