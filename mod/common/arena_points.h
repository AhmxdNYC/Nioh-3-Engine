// arena_points.h - where the player stands in an arena, for catalogue rows without a point of their own: the Trips tool's arena list (the one its
// trips use; shared/abi/trips_abi.h v5). For Boss Match, Boss Rush and Boss Practice, so none of them ships a copy of that table.
// Tests: tools/bosses/tests/boss_catalog_test.cpp.
#pragma once
#include <vector>
#include "boss_catalog.h"
#include "../shared/abi/trips_abi.h"

namespace n3cat {
// Returns the rows filled; 0 also without the tool or with one older than v5. Reads the tool's file: not every frame.
inline int FillArenaPoints(const N3TripsApi* t, std::vector<Row>& rows) {
    if (!N3_SVC_HAS(t, N3TripsApi, arena_points) || !t->arena_points) return 0;
    const int have = t->arena_points(nullptr, 0);
    if (have <= 0) return 0;
    std::vector<N3TripArenaPoint> v((size_t)have);
    const int n = t->arena_points(v.data(), have);
    int filled = 0;
    for (int i = 0; i < n && i < have; ++i) filled += ApplyTrainingArena(v[(size_t)i].mission, v[(size_t)i].pos, v[(size_t)i].kind, rows);
    return filled;
}
}  // namespace n3cat
