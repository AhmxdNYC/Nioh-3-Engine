// view_calc.h - pure rules of the new menu look (menuui_abi.h): one menu row as text -> one picture row, plus the owned copy of a
// whole view that goes to the paint thread. No Windows, no menu state. Tests: tests/view_calc_test.cpp.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "../../../../shared/abi/menuui_abi.h"
#include "rowmark_calc.h"

namespace lookview {

struct Row {
    int id = -1, kind = N3MU_ROW_INFO;
    uint32_t flags = 0;
    int on = 0;
    float frac = 0, origin = 0;
    bool step = false;  // Left / Right step it (owner's side: how a click on it acts)
    std::string label, value, warn, note;
    std::string tag;    // short technical name / version: shown in the help title while the row is selected
    uint32_t name = 0, mark = 0;  // hashes of its own name and value (rowmark_calc.h): what a click on it means
    uint8_t icon = 0;   // v4 topbar row/card icon (N3MU_IC_*)
    bool operator==(const Row& o) const {
        return id == o.id && kind == o.kind && flags == o.flags && on == o.on && frac == o.frac && origin == o.origin && step == o.step &&
               icon == o.icon && label == o.label && value == o.value && warn == o.warn && note == o.note && tag == o.tag;
    }
};
struct Tab {
    int id = 0;
    uint32_t flags = 0;
    int gap = 0;
    uint8_t icon = 0;   // v4 topbar tab icon (N3MU_IC_*)
    std::string label, badge;
    bool operator==(const Tab& o) const { return id == o.id && flags == o.flags && gap == o.gap && icon == o.icon && label == o.label && badge == o.badge; }
};
struct Hint {
    std::string keys, text;
    bool operator==(const Hint& o) const { return keys == o.keys && text == o.text; }
};
struct Key {  // one key of the on-screen keyboard
    int id = 0;
    uint32_t flags = 0;
    int span = 1;
    std::string label;
    bool operator==(const Key& o) const { return id == o.id && flags == o.flags && span == o.span && label == o.label; }
};
struct View {
    uint32_t page = 0;  // changes with the page: the scroll starts again and old hit boxes are not used
    int screenW = 0, screenH = 0, x = 0, y = 0, w = 0, h = 0;
    float scroll = -1;  // the list stands here (scroll bar drag), -1 = the paint thread keeps the selected row in view
    float scale = 1, mouseX = -1, mouseY = -1;
    std::string title, status, pageTitle, pageNote, helpTitle, helpText, toast;
    std::vector<Tab> tabs;
    std::vector<Row> rows;
    std::vector<Hint> hints;
    bool dialog = false, dlgHasInput = false;
    std::string dlgTitle, dlgText, dlgInput;
    int dlgCaret = -1;
    std::vector<Row> buttons;
    std::vector<Key> keys;
    int keyCols = 0;
    uint32_t layoutFlags = 0, barFlags = 0;
    int searchCaret = -1, filter = 0, sortMode = 0;
    std::string search, placeholder, helpSub, activeText, tabPrevHint, tabNextHint, subPrevHint, subNextHint;
    bool operator==(const View& o) const {
        return page == o.page && screenW == o.screenW && screenH == o.screenH && x == o.x && y == o.y && w == o.w && h == o.h &&
               scroll == o.scroll && keys == o.keys && keyCols == o.keyCols && scale == o.scale && mouseX == o.mouseX && mouseY == o.mouseY && title == o.title && status == o.status &&
               pageTitle == o.pageTitle && pageNote == o.pageNote && helpTitle == o.helpTitle && helpText == o.helpText && toast == o.toast &&
               tabs == o.tabs && rows == o.rows && hints == o.hints && dialog == o.dialog && dlgHasInput == o.dlgHasInput &&
               dlgTitle == o.dlgTitle && dlgText == o.dlgText && dlgInput == o.dlgInput && dlgCaret == o.dlgCaret && buttons == o.buttons &&
               layoutFlags == o.layoutFlags && barFlags == o.barFlags && searchCaret == o.searchCaret && filter == o.filter && sortMode == o.sortMode &&
               search == o.search && placeholder == o.placeholder && helpSub == o.helpSub && activeText == o.activeText && tabPrevHint == o.tabPrevHint && tabNextHint == o.tabNextHint &&
               subPrevHint == o.subPrevHint && subNextHint == o.subNextHint;
    }
};

inline rowmark::List Marks(const std::vector<Row>& rows) {
    rowmark::List l;
    l.reserve(rows.size());
    for (const Row& r : rows) l.push_back({r.name, r.mark, r.id, r.flags, r.kind, r.step, r.frac});
    return l;
}

// ---- text pieces -------------------------------------------------------------------------------------------------------------
inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && s[a] == ' ') ++a;
    while (b > a && s[b - 1] == ' ') --b;
    return s.substr(a, b - a);
}
inline std::string Cap(std::string s) {
    if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]);
    return s;
}
inline bool StartsWith(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }
// Fixed size buffers can cut a UTF-8 character in half: takes the half one off the end. Texts in an old code page stay as they are.
inline void CutTail(char* s) {
    const size_t n = std::strlen(s);
    size_t i = 0;
    bool wide = false;
    while (i < n) {
        const unsigned char c = (unsigned char)s[i];
        const size_t len = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        if (!len) return;
        for (size_t k = 1; k < len; ++k) {
            if (i + k == n) { if (wide || n >= 40) s[i] = 0; return; }
            if (((unsigned char)s[i + k] & 0xC0) != 0x80) return;
        }
        wide |= len > 1;
        i += len;
    }
}
// "ON", "[ON]", "off" ... at the start of a value: 1 on, 0 off, -1 neither. *len = its length.
inline int OnOff(const std::string& v, size_t* len) {
    static const struct { const char* t; int on; } k[] = {{"[ON]", 1}, {"[OFF]", 0}, {"ON", 1}, {"OFF", 0}, {"On", 1}, {"Off", 0}, {"off", 0}};
    for (const auto& e : k) {
        const size_t n = std::strlen(e.t);
        if (StartsWith(v, e.t) && (v.size() == n || v[n] == ' ')) { *len = n; return e.on; }
    }
    return -1;
}
// the part after a value: "  * restart to apply" -> "Restart to apply" (*changed = true), "  (ini)" -> "Ini"
inline std::string CleanRest(const std::string& rest, bool* changed) {
    std::string s = Trim(rest);
    if (!s.empty() && s[0] == '*') { *changed = true; s = Trim(s.substr(1)); }
    if (s.size() > 2 && s.front() == '(' && s.find(')') == s.size() - 1) s = Trim(s.substr(1, s.size() - 2));
    return Cap(s);
}

struct Range {
    bool ok = false;
    float v = 0, lo = 0, hi = 1;
};
struct In {
    int id = -1;
    const char *label = "", *tech = "", *value = "";
    bool selected = false, step = false, readOnly = false, key = false, techIsTag = false, disabled = false, dim = false;
    bool heading = false;  // a line without an id that is a section title (else: plain text)
    Range range;
};

// One text row of the menu ("> label", tech, value) -> the row the painter draws. Nothing is dropped: what has no place of its own
// goes to the note under the label.
inline Row FromText(const In& in) {
    Row r;
    r.id = in.id;
    r.label = in.label;
    if (in.id >= 0 && r.label.size() >= 2 && (r.label[0] == '>' || r.label[0] == ' ') && r.label[1] == ' ') r.label.erase(0, 2);
    if (in.selected) r.flags |= N3MU_F_SELECTED;
    if (in.disabled) r.flags |= N3MU_F_DISABLED;
    if (in.dim) r.flags |= N3MU_F_DIM;
    const std::string tech = Trim(in.tech);
    if (in.techIsTag) r.tag = tech.size() > 2 && tech.front() == '(' && tech.find(')') == tech.size() - 1 ? tech.substr(1, tech.size() - 2) : tech;
    else if (!tech.empty()) {
        bool c = false;
        const std::string t = CleanRest(tech, &c);
        if (t == "Conflict" || StartsWith(t, "OFF ")) r.warn = t;
        else r.note = t;
    }
    std::string v = Trim(in.value);
    if (in.id < 0) {
        r.kind = in.heading ? N3MU_ROW_HEADER : N3MU_ROW_INFO;
        r.value = v;
        return r;
    }
    auto addNote = [&](const std::string& n) {
        if (n.empty()) return;
        if (!r.note.empty()) r.note += " - ";
        r.note += n;
    };
    bool changed = false;
    if (in.readOnly) {
        r.kind = N3MU_ROW_ACTION;
        r.value = v;
        return r;
    }
    r.step = in.step;
    bool arrows = false;
    if (StartsWith(v, "< ")) {
        r.step = arrows = true;
        v = Trim(v.substr(2));
    }
    {   // "main > rest" / "main >"
        const size_t p = v.rfind(" >");
        if (p != std::string::npos && (arrows || p + 2 == v.size())) {
            const std::string rest = v.substr(p + 2);
            v = Trim(v.substr(0, p));
            addNote(CleanRest(rest, &changed));
        }
    }
    const size_t gap = v.find("  ");  // "value  * restart", "value  (ini only)"
    if (gap != std::string::npos) {
        addNote(CleanRest(v.substr(gap), &changed));
        v = v.substr(0, gap);
    }
    size_t n = 0;
    const int on = r.step ? -1 : OnOff(v, &n);
    if (in.key) r.kind = N3MU_ROW_KEY;
    else if (r.step && in.range.ok && in.range.hi > in.range.lo) {
        r.kind = N3MU_ROW_SLIDER;
        const float f = (in.range.v - in.range.lo) / (in.range.hi - in.range.lo);
        r.frac = f < 0 ? 0.f : f > 1 ? 1.f : f;
        r.origin = in.range.lo < 0 && in.range.hi > 0 ? -in.range.lo / (in.range.hi - in.range.lo) : 0.f;
    } else if (r.step) r.kind = N3MU_ROW_CHOICE;
    else if (on >= 0) {
        r.kind = N3MU_ROW_SWITCH;
        r.on = on;
        addNote(CleanRest(v.substr(n), &changed));
        v.clear();
    } else {
        r.kind = N3MU_ROW_ACTION;
        if (StartsWith(v, "A: ")) v = Cap(v.substr(3));
        else if (StartsWith(v, "A again: ")) v = "Press again to " + v.substr(9);
        else if (v.size() > 2 && v.front() == '[' && v.back() == ']') v = v.substr(1, v.size() - 2);
        else if (v == "B") v.clear();
        else if (!in.disabled) v = Cap(v);
    }
    r.value = v;
    if (changed) r.flags |= N3MU_F_CHANGED;
    return r;
}

// Strips redundant inline button prompt suffixes ("A / Left / Right", "B / Esc / Backspace", trailing "  A: open") from hosted rows.
inline bool StripPromptTail(std::string& s, bool* adj = nullptr) {
    static const struct { const char* t; bool a; } k[] = {
        {"A / Left / Right", true}, {"Left / Right", true}, {"B / Esc / Backspace", false}, {"A / Enter opens", false}};
    bool cut = false;
    for (const auto& e : k) {
        const size_t n = std::strlen(e.t);
        if (s.size() >= n && s.compare(s.size() - n, n, e.t) == 0 && (s.size() == n || s[s.size() - n - 1] == ' ')) {
            s = Trim(s.substr(0, s.size() - n));
            if (e.a && adj) *adj = true;
            cut = true;
        }
    }
    return cut;
}
// A value on another mod's page: r.value as the mod wrote it, r.step = it said left / right works. Sets the kind, value and note.
inline void HostValue(Row& r) {
    std::string& v = r.value;
    StripPromptTail(r.note, &r.step);
    StripPromptTail(v, &r.step);
    if (r.note == "A: open") r.note.clear();
    if (v.size() >= 4 && StartsWith(v, "< ") && v.compare(v.size() - 2, 2, " >") == 0) {
        v = Trim(v.substr(2, v.size() - 4));
        r.step = true;
        r.kind = N3MU_ROW_CHOICE;
        return;
    }
    size_t len = 0;
    const size_t mark = v.rfind(" [");  // "Attack  [ON]": text and a switch
    const size_t at = mark == std::string::npos ? 0 : mark + 1;
    const int on = OnOff(v.substr(at), &len);
    if (on >= 0 && at + len == v.size()) {
        const std::string head = Trim(v.substr(0, at));
        if (!head.empty()) r.note = r.note.empty() ? head : head + " - " + r.note;
        r.kind = N3MU_ROW_SWITCH;
        r.on = on;
        v.clear();
        return;
    }
    if (!r.step && (v == "A: open" || v == "A: fold") && (StartsWith(r.label, "+ ") || StartsWith(r.label, "- "))) {  // "+ Head (3)": a fold
        r.kind = N3MU_ROW_GROUP;
        r.on = r.label[0] == '-';
        r.label.erase(0, 2);
        v.clear();
        return;
    }
    r.kind = r.step ? N3MU_ROW_CHOICE : N3MU_ROW_ACTION;
    const size_t press = r.step ? std::string::npos : v.find("  A: ");  // "Wearing  A: wear": a state and what the button does
    if (press != std::string::npos) {
        const std::string state = Trim(v.substr(0, press));
        r.note = r.note.empty() ? state : state + " - " + r.note;
        v = Trim(v.substr(press));
    }
    if (StartsWith(v, "A: ")) v = Cap(v.substr(3));
}
// the rows of an open fold are drawn inside it: up to the next fold or title, or the page's own reset row
inline void NestFolds(std::vector<Row>& rows) {
    bool in = false;
    for (Row& r : rows) {
        if (r.kind == N3MU_ROW_GROUP) in = r.on;
        else if (r.kind == N3MU_ROW_HEADER || StartsWith(r.label, "Reset all") || StartsWith(r.label, "Reset this")) in = false;
        else if (in) r.flags |= N3MU_F_CHILD;
    }
}
// a text that filled its buffer (`full` characters) ends after a whole word
inline std::string WholeWords(std::string s, size_t full) {
    if (s.size() < full) return s;
    s.resize(full > 3 ? full - 3 : 0);
    const size_t p = s.rfind(' ');
    if (p != std::string::npos) s.resize(p + 1);
    return s + "...";
}

// ---- scrolling ------------------------------------------------------------------------------------------------------------------
// Row heights belong to the painter, so the owner checks the painted hit boxes: is the selected row on the picture, with one row of
// context on each side? Returns the scroll to paint with next, or a negative number when the picture is right.
inline float ScrollFix(const std::vector<Row>& rows, const N3MenuHit* hits, int hitCount, float used) {
    int sel = -1, first = -1, last = -1, lo = -1, hi = -1;
    for (int i = 0; i < (int)rows.size(); ++i) {
        if (rows[i].id < 0) continue;
        if (first < 0) first = i;
        last = i;
        if (rows[i].flags & N3MU_F_SELECTED) sel = i;
        for (int h = 0; h < hitCount; ++h)
            if (hits[h].what == N3MU_HIT_ROW && hits[h].id == rows[i].id) {
                if (lo < 0) lo = i;
                hi = i;
                break;
            }
    }
    if (sel < 0 || lo < 0) return -1.f;
    if (sel > first && sel <= lo) return used > 0 ? (sel >= 2 ? (float)(sel - 2) : 0.f) : -1.f;
    if (sel == first && lo > first) return 0.f;
    if (sel < last && sel >= hi) return used + (float)(sel + 1 - hi);
    if (sel == last && hi < last) return used + (float)(last - hi);
    return -1.f;
}

// ---- button names for the hints (style: 0 Xbox, 1 PlayStation, 2 Nintendo) ------------------------------------------------------
inline const char* PadName(const char* xbox, int style) {
    static const char* const k[][3] = {{"A", "Cross", "B"}, {"B", "Circle", "A"}, {"X", "Square", "Y"}, {"LB", "L1", "L"}, {"RB", "R1", "R"},
        {"LT", "L2", "ZL"}, {"RT", "R2", "ZR"}, {"Y", "Triangle", "X"},
        {"LB / RB", "L1 / R1", "L / R"}, {"LT / RT", "L2 / R2", "ZL / ZR"}, {"View", "Create", "Minus"}};
    if (style >= 1 && style <= 2)
        for (const auto& e : k)
            if (!std::strcmp(e[0], xbox)) return e[style];
    return xbox;
}
}  // namespace lookview
