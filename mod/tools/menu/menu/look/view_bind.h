// view_bind.h - an owned view (view_calc.h) as the struct the painter takes (menuui_abi.h). Paint thread only.
#pragma once
#include "view_calc.h"

namespace lookview {
class Bound {
public:
    const N3MenuView* Set(const View& s, float scroll) {
        Rows(s.rows, rows_);
        Rows(s.buttons, buttons_);
        tabs_.clear();
        tabIcons_.clear();
        for (const Tab& t : s.tabs) { tabs_.push_back({t.id, t.flags, t.gap, t.label.c_str(), Opt(t.badge)}); tabIcons_.push_back(t.icon); }
        rowIcons_.clear();
        for (const Row& r : s.rows) rowIcons_.push_back(r.icon);
        hints_.clear();
        for (const Hint& h : s.hints) hints_.push_back({h.keys.c_str(), h.text.c_str()});
        v_ = N3MenuView{};
        v_.size = (uint32_t)sizeof v_;
        v_.screen_w = s.screenW; v_.screen_h = s.screenH;
        v_.x = s.x; v_.y = s.y; v_.w = s.w; v_.h = s.h;
        v_.scale = s.scale;
        v_.scroll = scroll;
        v_.mouse_x = s.mouseX; v_.mouse_y = s.mouseY;
        v_.title = s.title.c_str();
        v_.status = Opt(s.status);
        v_.page_title = s.pageTitle.c_str();
        v_.page_note = Opt(s.pageNote);
        v_.tabs = tabs_.data(); v_.tab_count = (int32_t)tabs_.size();
        v_.rows = rows_.data(); v_.row_count = (int32_t)rows_.size();
        v_.help_title = Opt(s.helpTitle);
        v_.help_text = Opt(s.helpText);
        v_.hints = hints_.data(); v_.hint_count = (int32_t)hints_.size();
        v_.toast = Opt(s.toast);
        v_.layout_flags = s.layoutFlags;
        if (s.layoutFlags & N3MU_LAY_TOPBAR) {
            bar_ = N3MenuBar{};
            bar_.search = Opt(s.search);
            bar_.placeholder = Opt(s.placeholder);
            bar_.search_caret = s.searchCaret;
            bar_.filter = s.filter;
            bar_.sort_mode = s.sortMode;
            bar_.flags = s.barFlags;
            bar_.help_sub = Opt(s.helpSub);
            bar_.active_text = Opt(s.activeText);
            v_.bar = &bar_;
            v_.tab_icons = tabIcons_.empty() ? nullptr : tabIcons_.data();
            v_.row_icons = rowIcons_.empty() ? nullptr : rowIcons_.data();
            v_.tab_prev_hint = Opt(s.tabPrevHint);
            v_.tab_next_hint = Opt(s.tabNextHint);
            v_.sub_prev_hint = Opt(s.subPrevHint);
            v_.sub_next_hint = Opt(s.subNextHint);
        }
        if (s.dialog) {
            d_ = N3MenuDialog{};
            d_.title = s.dlgTitle.c_str();
            d_.text = s.dlgText.c_str();
            d_.input = s.dlgHasInput ? s.dlgInput.c_str() : nullptr;
            d_.caret = s.dlgCaret;
            d_.buttons = buttons_.data(); d_.button_count = (int32_t)buttons_.size();
            keys_.clear();
            for (const Key& k : s.keys) keys_.push_back({k.id, k.flags, k.span, k.label.c_str()});
            if (!keys_.empty()) { d_.keys = keys_.data(); d_.key_count = (int32_t)keys_.size(); d_.key_cols = s.keyCols; }
            v_.dialog = &d_;
        }
        return &v_;
    }

private:
    static const char* Opt(const std::string& s) { return s.empty() ? nullptr : s.c_str(); }
    static void Rows(const std::vector<Row>& in, std::vector<N3MenuRow>& out) {
        out.clear();
        for (const Row& r : in)
            out.push_back({r.id, r.kind, r.flags, r.on, r.frac, r.origin, r.label.c_str(), Opt(r.value), Opt(r.warn), Opt(r.note)});
    }
    N3MenuView v_{};
    N3MenuDialog d_{};
    N3MenuBar bar_{};
    std::vector<N3MenuRow> rows_, buttons_;
    std::vector<N3MenuTab> tabs_;
    std::vector<N3MenuKey> keys_;
    std::vector<N3MenuHint> hints_;
    std::vector<uint8_t> tabIcons_, rowIcons_;
};
}  // namespace lookview
