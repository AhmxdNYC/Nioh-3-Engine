// arena_pick_calc.h - the arena pick list shared by 'Training - Choose an arena' (rematch.cpp ItemsPageTraining) and 'Boss Rush - Choose
// the run's arena' (menu/boss_rush_menu.h): the list filter's current stop (rcore::ListCycle: All / Multi / each era / Dojos / Scrolls /
// Favorites), one case-insensitive A-Z run by name, favorites first. Each page keeps its own membership rule (listed). Pure, no game
// access: Nioh3BossRematch/tests/boss_rush_test.cpp.
#pragma once
#include <cstddef>
#include <vector>
#include "rematch_core.h"

namespace rcore {

// Training's arena list: every boss with a Fight now start point (no open-world X rows, no Picture Scroll fights) and the Picture Scroll
// arenas (Waves rows: no waves, summon bosses there)
inline bool TrainingArenaRow(const Row& r) { return WavesRow(r) || (r.route != kX && r.route != kE && r.fightStart); }

// The page's items (base + catalogue row) in list order. listed(row): the page's membership rule; isFav(row index): this list's favorite.
template <class Listed, class IsFav>
inline std::vector<int> ArenaPickItems(const std::vector<Row>& rows, const ListCycle& c, int stop, int base, Listed listed, IsFav isFav) {
    std::vector<int> items;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        if (!listed(r)) continue;
        if (!RowInListStop(r, c, stop, c.Kind(stop) == 4 && isFav(i))) continue;
        items.push_back(base + (int)i);
    }
    SortItemsByName(items, 0, base, rows);
    FavoritesFirst(items, [&](int item) { const int row = item - base; return row >= 0 && (size_t)row < rows.size() && isFav((size_t)row); });
    return items;
}

}  // namespace rcore
