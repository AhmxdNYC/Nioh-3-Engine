// enemy_page_calc.h - pure rules of the 'Add an enemy' page: which enemies a filter shows, their order, the letters, the pages of a long
// list and the row texts. C++17, no game access. Tests: mod/Nioh3Training/tests/enemy_page_test.cpp. The rows: training/enemies.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include "../../common/boss_catalog.h"  // n3cat::CaseLess
#include "../enemies/enemy_list.h"      // EN_F_*

namespace trp {
constexpr char kFavEnemy = 'E';  // Nioh3Training_favorites.txt: "E <character id>" beside Training's "T <row id>" lines
struct Enemy { uint32_t chr = 0; int flags = 0; std::string name; bool fav = false, twin = false; };  // twin = another row has this name
enum { EN_SHOW_ALL, EN_SHOW_FAV, EN_SHOW_BOSS, EN_SHOW_NOTBOSS, EN_SHOW_N };
constexpr int kEnemyPageRows = 20;  // the page kit takes 28 rows of a page at most

inline const char* EnemyShowName(int s) { return s == EN_SHOW_FAV ? "Favorites" : s == EN_SHOW_BOSS ? "Bosses" : s == EN_SHOW_NOTBOSS ? "Not bosses" : "All"; }
inline char EnemyLetter(const std::string& n) { const char c = n.empty() ? '#' : n[0]; return c >= 'a' && c <= 'z' ? (char)(c - 32) : c >= 'A' && c <= 'Z' ? c : '#'; }
inline bool EnemyShown(const Enemy& e, int show) { return show == EN_SHOW_FAV ? e.fav : show == EN_SHOW_BOSS ? (e.flags & EN_F_BOSS) != 0 : show == EN_SHOW_NOTBOSS ? !(e.flags & EN_F_BOSS) : true; }
inline void EnemyTwins(std::vector<Enemy>& v) {
    const auto less = [](const std::string& a, const std::string& b) { return n3cat::CaseLess(a.c_str(), b.c_str()); };
    std::map<std::string, int, decltype(less)> k(less);
    for (const Enemy& e : v) ++k[e.name];
    for (Enemy& e : v) e.twin = k[e.name] > 1;
}
inline std::string EnemyLetters(const std::vector<Enemy>& v, int show) {  // the first letters this filter has, A-Z, '#' = anything else (first)
    std::string s;
    for (const Enemy& e : v) if (EnemyShown(e, show) && s.find(EnemyLetter(e.name)) == std::string::npos) s += EnemyLetter(e.name);
    std::sort(s.begin(), s.end());
    return s;
}
inline char EnemyLetterStep(const std::string& letters, char now, int dir) {  // 0 = every letter, then the letters, then 0 again
    const int n = (int)letters.size() + 1; const size_t at = now ? letters.find(now) : std::string::npos;
    const int i = ((at == std::string::npos ? 0 : (int)at + 1) + (dir < 0 ? n - 1 : 1)) % n;
    return i ? letters[(size_t)i - 1] : 0;
}
// Indexes into v: favorites first, then A-Z; equal names by character id.
inline std::vector<int> EnemyOrder(const std::vector<Enemy>& v, int show, char letter) {
    std::vector<int> o;
    for (size_t i = 0; i < v.size(); ++i) if (EnemyShown(v[i], show) && (!letter || EnemyLetter(v[i].name) == letter)) o.push_back((int)i);
    std::sort(o.begin(), o.end(), [&](int a, int b) {
        const Enemy &x = v[(size_t)a], &y = v[(size_t)b];
        if (x.fav != y.fav) return x.fav;
        if (n3cat::CaseLess(x.name.c_str(), y.name.c_str())) return true;
        if (n3cat::CaseLess(y.name.c_str(), x.name.c_str())) return false;
        return x.chr < y.chr;
    });
    return o;
}
inline int EnemyPages(int rows) { return rows <= 0 ? 1 : (rows + kEnemyPageRows - 1) / kEnemyPageRows; }
inline int EnemyPageStep(int page, int pages, int dir) { return ((page + (dir < 0 ? -1 : 1)) % pages + pages) % pages; }
inline void EnemyLabel(const Enemy& e, char* out, size_t n) { if (e.twin) snprintf(out, n, "%s (%u)", e.name.c_str(), (unsigned)e.chr); else snprintf(out, n, "%s", e.name.c_str()); }
inline const char* EnemyMark(const Enemy& e, bool regularOn) {  // text behind the name
    if (e.flags & EN_F_NOLOAD) return "   cannot be added";
    if (e.flags & EN_F_BOSS) return "   boss";
    if (!regularOn) return e.flags & EN_F_WORKS ? "   worked before, adding is OFF" : "   not tested, adding is OFF";
    return e.flags & EN_F_WORKS ? "   worked before" : e.flags & EN_F_FAILED ? "   did not work" : "   not tested";
}
}  // namespace trp
