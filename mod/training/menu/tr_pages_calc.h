// tr_pages_calc.h - pure rules of Training's own menu tabs (menu/training_pages.cpp): the boss / arena / summon list order, the list
// filter's stop rule, the title line. C++17, no game access, no Windows. Tests: mod/Nioh3Training/tests/tr_pages_calc_test.cpp. The catalogue rows themselves: common/boss_catalog.h (n3cat).
// These rules were Boss Rematch's (rematch.cpp ItemsPage*, rematch_core.h RowInListStop / Fav*, arena_pick_calc.h) while it drew the
// Training tab; Training keeps its own copy so it needs no other mod (user rules 2, 12, 13).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "../../common/boss_catalog.h"
#include "../../common/boss_rosters.h"  // n3cat::RosterMembers (the generated roster table)

namespace trp {
using n3cat::Row;

// The list filter (n3cat::ListCycle) at `stop`: All / Multi / one era / Dojos / Scrolls / Favorites. isFavorite: the player's one list (common/boss_favs.h).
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

// 'Training - Choose a boss': every boss with a mission id. A Picture Scroll has no boss: its arena is in the arena list.
inline bool TrainHereRow(const Row& r) { return !n3cat::WavesRow(r) && r.missionId && r.route != n3cat::kE; }
// A Picture Scroll's arena: always empty (the Trips tool's scroll_arena starts it with no waves).
inline bool ScrollArenaRow(const Row& r) { return r.route == n3cat::kE && r.emakiIndex >= 0 && r.storyMission; }
// 'Training - Choose an arena': every boss with a Fight now start point (no open-world X rows), and the Picture Scroll arenas.
inline bool TrainingArenaRow(const Row& r) { return ScrollArenaRow(r) || (!n3cat::WavesRow(r) && r.route != n3cat::kX && r.route != n3cat::kE && r.fightStart); }
// The same list on 'No boss': the arenas where the boss waits for its gate, so nobody comes (scriptGate(row): its script waits on one).
template <class Gate> inline bool EmptyArenaRow(const Row& r, Gate scriptGate) { return ScrollArenaRow(r) || (TrainingArenaRow(r) && n3cat::ArenaTrainRouteFor(r, scriptGate(r)) == n3cat::kAtNative); }
// The arena's name: a scroll row says which waves come there ("Picture Scroll - Mibu: 5 waves, Ippon-Datara"), and here none do.
inline std::string ArenaName(const Row& r) {
    const std::string s = r.name;
    return ScrollArenaRow(r) ? s.substr(0, s.find(':')) : s;
}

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

// The cyan first line of every page: "<page title> (<version>) - <status>" (the same line Boss Rematch drew for this tab).
inline void TitleLine(char* buf, size_t n, const char* page, const char* version, const char* status) {
    snprintf(buf, n, "%s (%s) - %s", page ? page : "", version ? version : "", status && status[0] ? status : "ready");
}
}  // namespace trp
