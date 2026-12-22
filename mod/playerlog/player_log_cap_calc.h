// player_log_cap_calc.h - Player Log size cap and pad pick (pure, no game access; tests/player_log_cap_test.c).
// 2.0.28 (user): the Player Log is always-on logging, so Nioh3PlayerLog.txt must not grow without end. One session writes at most
// PL_CAP_BYTES to the .txt; then the .txt becomes .txt.old (the older .old is dropped) and a fresh .txt continues, so the two files
// together never pass about twice the cap. The game start rotates the same way (the previous session is the .old).
#pragma once
#include <stdint.h>
#define PL_CAP_BYTES (20u * 1024u * 1024u)
// 1 = the file reached the cap: roll it before the next line. cap 0 = no cap.
static inline int PlRollDue(uint64_t written, uint64_t cap) { return cap != 0 && written >= cap; }
// Bytes one fprintf / fputc call added (a negative return = a write error: counts as 0).
static inline uint64_t PlAddBytes(uint64_t written, int ret) { return ret > 0 ? written + (uint64_t)ret : written; }
// The pad the log follows: the first slot that answered this frame (-1 = none), as the old per-frame XInput loop picked it.
static inline int PlPadFirst(const int ok[4]) {
    for (int i = 0; i < 4; ++i) if (ok[i]) return i;
    return -1;
}
