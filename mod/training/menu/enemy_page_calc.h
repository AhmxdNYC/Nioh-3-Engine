// enemy_page_calc.h - pure rules of the pages 'Regular enemies' and 'Every boss by name': who is on which, which of them a filter shows, their order, the letters, the pages of a long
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
struct Enemy { uint32_t chr = 0; int flags = 0; unsigned hp = 0; std::string name; bool fav = false; int nr = 0; };  // nr = 1, 2, 3 ... when other rows have this name too
enum { EN_SHOW_ALL, EN_SHOW_FAV, EN_SHOW_PEOPLE, EN_SHOW_YOKAI, EN_SHOW_CORE, EN_SHOW_N };  // the bosses' page has the first two
inline int EnemyShows(bool boss) { return boss ? EN_SHOW_PEOPLE : EN_SHOW_N; }
constexpr int kEnemyPageRows = 20;  // the page kit takes 28 rows of a page at most

inline const char* EnemyShowName(int s) { return s == EN_SHOW_FAV ? "Favorites" : s == EN_SHOW_PEOPLE ? "Humans and skeletons" : s == EN_SHOW_YOKAI ? "Yokai and others" : s == EN_SHOW_CORE ? "Soul core yokai" : "All"; }
inline char EnemyLetter(const std::string& n) { const char c = n.empty() ? '#' : n[0]; return c >= 'a' && c <= 'z' ? (char)(c - 32) : c >= 'A' && c <= 'Z' ? c : '#'; }
inline int EnemyWeapon(const Enemy& e) { const int w = e.flags >> EN_F_WEAPON; return w > 0 && w < EN_WEAPONS ? w : 0; }
inline bool EnemyPerson(const Enemy& e) {  // moves with a human weapon, or a name that says so (archers and the like have other moves)
    if (EnemyWeapon(e)) return true;
    for (const char* w : {"Soldier", "Samurai", "Warrior", "Ronin", "Member", "Ninja", "Rogue", "Outlaw", "Mage", "Vassal", "Alchemist", "Knight", "Takamori"}) {
        const size_t at = e.name.rfind(w), len = std::char_traits<char>::length(w);
        if (at != std::string::npos && at + len == e.name.size() && (!at || e.name[at - 1] == ' ')) return true;
    }
    return false;
}
inline bool EnemyShown(const Enemy& e, int show, bool boss) {
    if (((e.flags & EN_F_BOSS) != 0) != boss) return false;
    const bool core = (e.flags & EN_F_CORE) != 0;
    return show == EN_SHOW_FAV ? e.fav : show == EN_SHOW_CORE ? core : show == EN_SHOW_PEOPLE ? !core && EnemyPerson(e) : show == EN_SHOW_YOKAI ? !core && !EnemyPerson(e) : true;
}
// Same names stand together: a soul core's yokai last, then by weapon, health and id. That order gives each one its number.
inline bool EnemyLess(const Enemy& x, const Enemy& y) {
    if (n3cat::CaseLess(x.name.c_str(), y.name.c_str())) return true;
    if (n3cat::CaseLess(y.name.c_str(), x.name.c_str())) return false;
    const int cx = x.flags & EN_F_CORE, cy = y.flags & EN_F_CORE, wx = EnemyWeapon(x), wy = EnemyWeapon(y);
    return cx != cy ? cx < cy : wx != wy ? wx < wy : x.hp != y.hp ? x.hp < y.hp : x.chr < y.chr;
}
inline void EnemyTwins(std::vector<Enemy>& v) {
    std::vector<Enemy*> o;
    for (Enemy& e : v) { e.nr = 0; o.push_back(&e); }
    std::sort(o.begin(), o.end(), [](const Enemy* a, const Enemy* b) { return EnemyLess(*a, *b); });
    for (size_t i = 1; i < o.size(); ++i) {
        if (n3cat::CaseLess(o[i - 1]->name.c_str(), o[i]->name.c_str())) continue;  // sorted: not less = the same name
        if (!o[i - 1]->nr) o[i - 1]->nr = 1;
        o[i]->nr = o[i - 1]->nr + 1;
    }
}
inline std::string EnemyLetters(const std::vector<Enemy>& v, int show, bool boss) {  // the first letters this filter has, A-Z, '#' = anything else (first)
    std::string s;
    for (const Enemy& e : v) if (EnemyShown(e, show, boss) && s.find(EnemyLetter(e.name)) == std::string::npos) s += EnemyLetter(e.name);
    std::sort(s.begin(), s.end());
    return s;
}
inline char EnemyLetterStep(const std::string& letters, char now, int dir) {  // 0 = every letter, then the letters, then 0 again
    const int n = (int)letters.size() + 1; const size_t at = now ? letters.find(now) : std::string::npos;
    const int i = ((at == std::string::npos ? 0 : (int)at + 1) + (dir < 0 ? n - 1 : 1)) % n;
    return i ? letters[(size_t)i - 1] : 0;
}
// Indexes into v: favorites first, then A-Z; equal names as in EnemyLess.
inline std::vector<int> EnemyOrder(const std::vector<Enemy>& v, int show, char letter, bool boss) {
    std::vector<int> o;
    for (size_t i = 0; i < v.size(); ++i) if (EnemyShown(v[i], show, boss) && (!letter || EnemyLetter(v[i].name) == letter)) o.push_back((int)i);
    std::sort(o.begin(), o.end(), [&](int a, int b) {
        const Enemy &x = v[(size_t)a], &y = v[(size_t)b];
        if (x.fav != y.fav) return x.fav;
        return EnemyLess(x, y);
    });
    return o;
}
inline int EnemyPages(int rows) { return rows <= 0 ? 1 : (rows + kEnemyPageRows - 1) / kEnemyPageRows; }
inline int EnemyPageStep(int page, int pages, int dir) { return ((page + (dir < 0 ? -1 : 1)) % pages + pages) % pages; }
// "Takeda Soldier 12 (spear, health 1900)": number and facts only where the name alone does not tell which one it is.
inline void EnemyLabel(const Enemy& e, char* out, size_t n) {
    if (!e.nr) { snprintf(out, n, "%s", e.name.c_str()); return; }
    const int w = EnemyWeapon(e);
    snprintf(out, n, "%s %d (%s%s%shealth %u)", e.name.c_str(), e.nr, e.flags & EN_F_CORE ? "soul core, " : "", kEnWeapon[w].name, w ? ", " : "", e.hp);
}
inline const char* EnemyMark(const Enemy& e, bool regularOn) {  // text behind the name
    if (e.flags & EN_F_NOLOAD) return "   cannot be added";
    if (e.flags & EN_F_NODLC) return "   " N3_WHY_BUY;
    if (!regularOn && !(e.flags & (EN_F_BOSS | EN_F_KNOWN))) return e.flags & EN_F_WORKS ? "   worked before, adding is OFF" : "   adding is OFF";
    return e.flags & EN_F_WORKS ? "   worked before" : e.flags & EN_F_FAILED ? "   did not work" : "";
}
}  // namespace trp
