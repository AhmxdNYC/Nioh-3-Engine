#pragma once
// [Menu] TabOrder / TabHidden: the player's order of the top tab strip and which top tabs are hidden.
// Pure logic (no Windows, no menu state) so menu_tabbar_test can drive it directly.
// Both keys hold tab labels separated by '|' (labels may contain '&', '/', spaces and commas).
#include <string>
#include <utility>
#include <vector>
#include <cstring>

namespace taborder {

constexpr char kSep = '|';

inline bool Same(const std::string& a, const std::string& b) { return _stricmp(a.c_str(), b.c_str()) == 0; }

inline std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find(kSep, i);
        if (j == std::string::npos) j = s.size();
        std::string t = s.substr(i, j - i);
        while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.erase(t.begin());
        while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r' || t.back() == '\n')) t.pop_back();
        bool dup = false;
        for (const auto& o : out) dup |= Same(o, t);
        if (!t.empty() && !dup) out.push_back(t);
        i = j + 1;
    }
    return out;
}

inline std::string Join(const std::vector<std::string>& v) {
    std::string s;
    for (const auto& t : v) {
        if (t.empty() || t.find(kSep) != std::string::npos) continue;
        if (!s.empty()) s += kSep;
        s += t;
    }
    return s;
}

inline int IndexOf(const std::vector<std::string>& v, const std::string& t) {
    for (size_t i = 0; i < v.size(); ++i)
        if (Same(v[i], t)) return (int)i;
    return -1;
}

// locked: the tab that holds these settings, so hiding it would lock the player out
inline bool Hidden(const std::string& hidden, const std::string& label, const std::string& locked) {
    return !Same(label, locked) && IndexOf(Split(hidden), label) >= 0;
}

// labels[0..n) in default order -> idx[0..ret) in the player's order. Saved labels that no longer exist are skipped;
// tabs missing from the saved order (a new mod, Saves on the title screen) keep their default place right after the
// tab that precedes them by default, so a saved order never hides or scrambles tabs it did not know about.
inline int Arrange(const std::string* labels, int n, const std::string& order, const std::string& hidden, const std::string& locked, bool keepHidden, int* idx) {
    std::vector<int> res;
    const std::vector<std::string> ord = Split(order);
    for (const auto& o : ord)
        for (int i = 0; i < n; ++i)
            if (Same(labels[i], o)) {
                bool dup = false;
                for (int r : res) dup |= r == i;
                if (!dup) res.push_back(i);
                break;
            }
    for (int i = 0; i < n; ++i) {
        bool placed = false;
        for (int r : res) placed |= r == i;
        if (placed) continue;
        size_t at = 0;  // after the nearest default predecessor already placed; else first
        for (int p = i - 1; p >= 0; --p) {
            bool found = false;
            for (size_t k = 0; k < res.size(); ++k)
                if (res[k] == p) { at = k + 1; found = true; break; }
            if (found) break;
        }
        res.insert(res.begin() + (ptrdiff_t)at, i);
    }
    int k = 0;
    for (int r : res)
        if (keepHidden || !Hidden(hidden, labels[r], locked)) idx[k++] = r;
    return k;
}

// Moves `label` one place earlier (dir < 0) or later (dir > 0) among `current` (all tabs, player order); returns the new
// order string. A tab at either end stays put.
inline std::string Move(const std::vector<std::string>& current, const std::string& label, int dir) {
    std::vector<std::string> v = current;
    const int i = IndexOf(v, label);
    const int j = i + (dir < 0 ? -1 : 1);
    if (i >= 0 && j >= 0 && j < (int)v.size()) std::swap(v[(size_t)i], v[(size_t)j]);
    return Join(v);
}

// Shows a hidden tab or hides a shown one (never the locked one); returns the new hidden string.
inline std::string Toggle(const std::string& hidden, const std::string& label, const std::string& locked) {
    std::vector<std::string> v = Split(hidden);
    const int i = IndexOf(v, label);
    if (i >= 0) v.erase(v.begin() + i);
    else if (!Same(label, locked)) v.push_back(label);
    return Join(v);
}

// A top tab that was renamed: swaps the old label for the new one in a saved TabOrder / TabHidden string,
// so the player's order and hidden tabs carry over.
inline std::string Rename(const std::string& saved, const std::string& from, const std::string& to) {
    std::vector<std::string> v = Split(saved);
    for (auto& s : v) if (Same(s, from)) s = to;
    return Join(Split(Join(v)));  // drops a duplicate if both names were saved
}

// Every top tab renamed so far (old name, new name: OldGroups= of the manifests), for a saved TabOrder (hidden = false) or TabHidden string. A tab made of several old ones takes the place of
// the first, and is hidden only when the player had hidden all of them.
inline std::string CarryOver(std::string saved, bool hidden, const std::vector<std::pair<std::string, std::string>>& k) {
    const std::vector<std::string> was = Split(saved);
    for (const auto& r : k) {
        bool all = true;
        for (const auto& o : k) if (Same(o.second, r.second)) all &= IndexOf(was, o.first) >= 0;
        const int i = IndexOf(was, r.first);
        if (i < 0) continue;
        if (!hidden || all) saved = Rename(saved, r.first, r.second);
        else { std::vector<std::string> v = Split(saved); v.erase(v.begin() + IndexOf(v, r.first)); saved = Join(v); }
    }
    return saved;
}

}  // namespace taborder
