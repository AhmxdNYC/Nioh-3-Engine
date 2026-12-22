// rowmark_calc.h - which row is which. A page of another mod is a window that scrolls over a longer list and its rows have no ids, so a
// place in the window says nothing a moment later. A row is followed from one copy of the list to the next by lining both copies up by
// their names. Pure; tests: tests/view_calc_test.cpp.
#pragma once
#include <cstdint>
#include <vector>

namespace rowmark {
struct Mark {
    uint32_t name = 0, value = 0;   // hashes of the row's own texts (not of button names in them)
    int id = -1;                    // flat pages: the menu's row id. Pages of other mods: place among the rows that can be selected. -1 = title / note
    uint32_t flags = 0;             // N3MU_F_*
    int kind = 0;                   // N3MU_ROW_*
    bool step = false;
    float frac = 0;
};
using List = std::vector<Mark>;

inline uint32_t Hash(const char* s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}
inline int IndexOf(const List& l, int id) {
    if (id >= 0) for (int i = 0; i < (int)l.size(); ++i) if (l[(size_t)i].id == id) return i;
    return -1;
}
// Where row `at` of `was` is in `now`, -1 = not there or not sure (then nothing may be done to it).
// The list may have scrolled by any number of rows that leaves half of the window; up to a quarter of the names may have changed.
inline int Follow(const List& was, int at, const List& now) {
    const int n = (int)was.size(), m = (int)now.size();
    if (at < 0 || at >= n || was[(size_t)at].id < 0) return -1;
    const int least = ((n < m ? n : m) + 1) / 2;
    int perfect = 0, best = -1, bestAt = -1;
    bool tie = false;
    for (int d = -(n - 1); d < m; ++d) {  // row i of `was` is row i + d of `now`
        const int lo = d < 0 ? -d : 0, hi = n < m - d ? n : m - d, over = hi - lo;
        if (over < least || over < 1) continue;
        int same = 0;
        for (int i = lo; i < hi; ++i) same += was[(size_t)i].name == now[(size_t)(i + d)].name;
        if ((over - same) * 4 > over) continue;
        perfect += same == over;
        const int score = 2 * same - over;
        if (score == best) tie = true;
        if (score > best) { best = score; bestAt = at + d; tie = false; }
    }
    if (perfect > 1) {  // rows that repeat, like twenty times "Empty": only a list that did not change at all is sure
        if (n != m) return -1;
        for (int i = 0; i < n; ++i)
            if (was[(size_t)i].name != now[(size_t)i].name || was[(size_t)i].value != now[(size_t)i].value) return -1;
        return at;
    }
    if (tie || bestAt < 0 || bestAt >= m) return -1;
    const Mark& r = now[(size_t)bestAt];
    return r.id >= 0 && r.name == was[(size_t)at].name ? bestAt : -1;
}
}  // namespace rowmark
