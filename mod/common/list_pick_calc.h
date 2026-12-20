// list_pick_calc.h (was boss_rematch/arena_pick_calc.h) - the arena pick list shared by 'Training - Choose an arena' (rematch.cpp ItemsPageTraining) and 'Boss Rush - Choose
// the run's arena' (menu/boss_rush_menu.h): the list filter's current stop (rcore::ListCycle: All / Multi / each era / Dojos / Scrolls /
// Favorites), one case-insensitive A-Z run by name, favorites first. Each page keeps its own membership rule (listed). Pure, no game
// access: bossrush/tests/boss_rush_test.cpp.
#pragma once
#include <cstddef>
#include <set>
#include <string>
#include <vector>
#include "boss_catalog.h"  // the boss catalogue rows (T-static Boss Catalogue)
namespace rcore { using namespace n3cat; }

namespace rcore {

// Multi is a catalogue row whose generated roster has more than one member (members(id): its roster size, 0 = none). isFavorite belongs
// to the list being drawn (Boss Matches, Training and Boss Rush keep separate favorites, #79069). Moved from rematch_core.h RowInListStop.
template <class Members>
inline bool ListRowInStop(const Row& r, const ListCycle& c, int stop, bool isFavorite, Members members) {
    const int k = c.Kind(stop);
    if (k == 0) return true;
    if (k == 4) return isFavorite;
    if (k == 5) return r.dojo;
    if (k == 6) return !r.confirmed;
    if (k == 3) return r.route == kE;
    if (k == 2) {
        const int ei = stop - 2;
        if (ei < 0 || ei >= c.nEra || !r.region[0]) return false;
        char key[40];
        EraKey(r.region, key, (int)sizeof key);
        return key[0] && strcmp(key, c.era[ei]) == 0;
    }
    if (!r.missionId || r.route == kE || r.route == kX) return false;
    return members(r.id) > 1;
}

// #79069 favorites file, one row a line: "B <row id>" Boss Matches, "T <row id>" Training. Row ids, never list positions: the
// catalogue can reorder. A line this build cannot read is dropped, so a damaged file loses that line and nothing else.
inline bool FavIdOk(const char* id) {
    if (!id || !id[0]) return false;
    int n = 0;
    for (; id[n]; ++n) {
        const char c = id[n];
        if (n >= 31 || !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return false;
    }
    return true;
}
inline std::string FavKey(char list, const char* id) { return std::string(1, list) + " " + id; }
inline void FavParse(const std::string& text, std::set<std::string>& out) {
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() > 2 && (line[0] == 'B' || line[0] == 'T') && line[1] == ' ' && FavIdOk(line.c_str() + 2)) out.insert(line);
    }
}
inline std::string FavText(const std::set<std::string>& favs) {
    std::string text;
    for (const auto& f : favs) { text += f; text += "\r\n"; }
    return text;
}

// #83427: partition the existing display order, never catalogue rows/IDs or menu controls.
template <class IsFavorite>
inline void FavoritesFirst(std::vector<int>& items, IsFavorite isFavorite) {
    std::stable_partition(items.begin(), items.end(), isFavorite);
}


// Training's arena list: every boss with a Fight now start point (no open-world X rows, no Picture Scroll fights) and the Picture Scroll
// arenas (Waves rows: no waves, summon bosses there)
inline bool TrainingArenaRow(const Row& r) { return WavesRow(r) || (r.route != kX && r.route != kE && r.fightStart); }

// The page's items (base + catalogue row) in list order. listed(row): the page's membership rule; isFav(row index): this list's favorite;
// members(id): the row's roster size (the Multi stop).
template <class Listed, class IsFav, class Members>
inline std::vector<int> ArenaPickItems(const std::vector<Row>& rows, const ListCycle& c, int stop, int base, Listed listed, IsFav isFav, Members members) {
    std::vector<int> items;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        if (!listed(r)) continue;
        if (!ListRowInStop(r, c, stop, c.Kind(stop) == 4 && isFav(i), members)) continue;
        items.push_back(base + (int)i);
    }
    SortItemsByName(items, 0, base, rows);
    FavoritesFirst(items, [&](int item) { const int row = item - base; return row >= 0 && (size_t)row < rows.size() && isFav((size_t)row); });
    return items;
}

}  // namespace rcore
