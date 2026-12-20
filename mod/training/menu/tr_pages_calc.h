// tr_pages_calc.h - pure rules of Training's own menu tabs (menu/training_pages.cpp): the boss / arena / summon list order, the list
// filter's stop rule, Training's favorites file and its one-time copy from Boss Rematch's file, the title line. C++17, no game access,
// no Windows. Tests: mod/Nioh3Training/tests/tr_pages_calc_test.cpp. The catalogue rows themselves: common/boss_catalog.h (n3cat).
// These rules were Boss Rematch's (rematch.cpp ItemsPage*, rematch_core.h RowInListStop / Fav*, arena_pick_calc.h) while it drew the
// Training tab; Training keeps its own copy so it needs no other mod (user rules 2, 12, 13).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "../../common/boss_catalog.h"
#include "../../common/boss_rosters.h"  // n3cat::RosterMembers (the generated roster table)

namespace trp {
using n3cat::Row;

// The list filter (n3cat::ListCycle) at `stop`: All / Multi / one era / Dojos / Scrolls / Favorites. isFavorite = Training's own list.
// Multi = a catalogue row whose roster has more than one member.
inline bool RowInListStop(const Row& r, const n3cat::ListCycle& c, int stop, bool isFavorite = false) {
    const int k = c.Kind(stop);
    if (k == 0) return true;
    if (k == 4) return isFavorite;
    if (k == 5) return r.dojo;
    if (k == 6) return !r.confirmed;
    if (k == 3) return r.route == n3cat::kE;
    if (k == 2) {
        const int ei = stop - 2;
        if (ei < 0 || ei >= c.nEra || !r.region[0]) return false;
        char key[40];
        n3cat::EraKey(r.region, key, (int)sizeof key);
        return key[0] && strcmp(key, c.era[ei]) == 0;
    }
    if (!r.missionId || r.route == n3cat::kE || r.route == n3cat::kX) return false;
    return n3cat::RosterMembers(r.id) > 1;
}

// #83427: favorites first, the display order kept inside each part.
template <class IsFav> inline void FavoritesFirst(std::vector<int>& items, IsFav isFav) { std::stable_partition(items.begin(), items.end(), isFav); }

// 'Training - Choose a boss': every boss with a mission id (no Picture Scroll fights). The Picture Scroll arenas (Waves rows) are
// not listed: the Trips tool has no scroll trip, and Training never offers another mod's trip (rules 3 / 13).
inline bool TrainHereRow(const Row& r) { return !n3cat::WavesRow(r) && r.missionId && r.route != n3cat::kE; }
// 'Training - Choose an arena': every boss with a Fight now start point (no open-world X rows, no Picture Scroll fights, no
// Picture Scroll arenas: see TrainHereRow).
inline bool TrainingArenaRow(const Row& r) { return !n3cat::WavesRow(r) && r.route != n3cat::kX && r.route != n3cat::kE && r.fightStart; }

// One page's list items (base + catalogue row) in list order: the filter's stop, one case-insensitive A-Z run by name, favorites first.
template <class Listed, class IsFav>
inline std::vector<int> ListItems(const std::vector<Row>& rows, const n3cat::ListCycle& c, int stop, int base, Listed listed, IsFav isFav) {
    std::vector<int> items;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        if (!listed(r)) continue;
        if (!RowInListStop(r, c, stop, c.Kind(stop) == 4 && isFav(i))) continue;
        items.push_back(base + (int)i);
    }
    n3cat::SortItemsByName(items, 0, base, rows);
    FavoritesFirst(items, [&](int item) { const int row = item - base; return row >= 0 && (size_t)row < rows.size() && isFav((size_t)row); });
    return items;
}

// 'Training - Add a boss': catalogue rows and roster-only bosses in one case-insensitive A-Z list by the shown name (human #95418);
// equal names keep their input order (catalogue rows first).
inline void SummonOrder(std::vector<std::pair<std::string, int>>& list) {
    std::stable_sort(list.begin(), list.end(), [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) { return n3cat::CaseLess(a.first.c_str(), b.first.c_str()); });
}

// ---- favorites (#79069): Training's own file Nioh3Training_favorites.txt, one "T <row id>" a line. Row ids, never list positions. ----
constexpr char kFavTrain = 'T';
inline bool FavIdOk(const char* id) {
    if (!id || !id[0]) return false;
    for (int n = 0; id[n]; ++n) {
        const char c = id[n];
        if (n >= 31 || !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return false;
    }
    return true;
}
inline std::string FavKey(char list, const char* id) { return std::string(1, list) + " " + id; }
// Lines of list `list` only ('T'); a line this build cannot read is dropped (a damaged file loses that line and nothing else).
inline void FavParse(const std::string& text, std::set<std::string>& out, char list = kFavTrain) {
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() > 2 && line[0] == list && line[1] == ' ' && FavIdOk(line.c_str() + 2)) out.insert(line);
    }
}
inline std::string FavText(const std::set<std::string>& favs) {
    std::string text;
    for (const auto& f : favs) { text += f; text += "\r\n"; }
    return text;
}
// One-time copy: Training has no favorites file yet and Boss Rematch's file (which held both lists while it drew this tab) has 'T'
// lines: Training's file starts with exactly those. Boss Matches' 'B' lines stay Boss Rematch's. Returns the text to write, "" = none.
inline std::string FavMigrate(bool trainingFileExists, const std::string& rematchText) {
    if (trainingFileExists) return "";
    std::set<std::string> t;
    FavParse(rematchText, t, kFavTrain);
    return t.empty() ? std::string() : FavText(t);
}

// The cyan first line of every page: "<page title> (<version>) - <status>" (the same line Boss Rematch drew for this tab).
inline void TitleLine(char* buf, size_t n, const char* page, const char* version, const char* status) {
    snprintf(buf, n, "%s (%s) - %s", page ? page : "", version ? version : "", status && status[0] ? status : "ready");
}
}  // namespace trp
