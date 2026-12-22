// match_state_calc.h - the state behind the "match" service (shared/abi/match_abi.h) in one 64-bit value, so any thread reads mode and end
// time together: bits 0..1 = N3MATCH_MODE_*, the rest = the tick (GetTickCount64 ms) the last match ended, 0 = none ended yet. Only the
// game tick writes it (MatchNext); readers never change it, so two readers both see an end. Test: Nioh3BossRematch/tests/match_state_test.cpp.
#pragma once
#include <cstdint>
#include "../shared/abi/match_abi.h"

inline int MatchModeOf(bool replayIn, bool fight, bool practice) {
    return practice ? N3MATCH_MODE_PRACTICE : replayIn || fight ? N3MATCH_MODE_FIGHT : N3MATCH_MODE_NONE;
}
inline int MatchMode(uint64_t v) { return (int)(v & 3); }
inline uint64_t MatchNext(uint64_t prev, int mode, uint64_t now) {
    uint64_t ended = prev >> 2;
    if (mode) ended = 0;                  // a new match: the last end is over
    else if (MatchMode(prev)) ended = now;
    return ended << 2 | (uint64_t)mode;
}
inline int MatchPhase(uint64_t v, uint64_t now) {
    if (MatchMode(v)) return N3MATCH_RUNNING;
    const uint64_t ended = v >> 2;
    return ended && now - ended < N3MATCH_ENDED_MS ? N3MATCH_ENDED : N3MATCH_IDLE;
}
