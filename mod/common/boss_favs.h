// boss_favs.h - the player's favourite bosses, arenas and enemies: one list for Boss Match, Boss Rush and Boss Practice, kept by the Bosses tool
// (shared/abi/bosses_abi.h v5). Ids, never list positions: the catalogue can reorder. No tool, or one older than v5: nothing is marked and a
// new mark is refused. Tests: tools/bosses/tests/boss_catalog_test.cpp (this file), bosses_calc_test.c (the list).
#pragma once
#include <string>
#include "../shared/abi/bosses_abi.h"

namespace n3cat {
inline bool BossFavHas(const N3BossesApi* b, const char* id) { return N3_SVC_HAS(b, N3BossesApi, fav_set) && b->fav_has && b->fav_has(id) == 1; }
// The favourites row of every list: Right (dir > 0) marks, Left unmarks. The line for the player; "" = it was like that already.
inline std::string BossFavSet(const N3BossesApi* b, const char* id, const char* name, int dir) {
    const bool on = dir > 0;
    if (!id || !id[0]) return "This row has no id, so it cannot be a favorite.";
    if (BossFavHas(b, id) == on) return "";
    const int done = N3_SVC_HAS(b, N3BossesApi, fav_set) && b->fav_set ? b->fav_set(id, on ? 1 : 0) : -1;
    if (done < 0) return "This cannot be a favorite now: the Bosses tool is missing or too old, or the list is full.";
    if (!done) return "Favorite changed for now, but the file could not be saved.";
    return std::string(name) + (on ? " is a favorite." : " removed from favorites.");
}
inline std::string BossFavEnemyId(unsigned chr) { return "E-" + std::to_string(chr); }
}  // namespace n3cat
