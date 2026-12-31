// boss_rosters.h - the boss catalogue's multi-boss rosters (generated: common/fallback_rosters_gen.h, tools/gen_fallback_rosters.py).
// One reader for Training, Boss Rush / Boss Rematch and the Bosses tool. C and C++.
#pragma once
#include "fallback_rosters_gen.h"
// members of a catalogue row's roster (catalogue id, e.g. "R1CBC"); 0 = not a roster row (a count of 0 is not multi)
static inline int N3RosterMembers(const char* id) {
    const FallbackRoster* row = id ? FallbackRosterFind(id) : 0;
    return row ? (int)row->count : 0;
}
#ifdef __cplusplus
namespace n3cat {
inline int RosterMembers(const char* id) { return N3RosterMembers(id); }
}
#endif
