// player_log_cap_calc.h - Player Log size cap and pad pick (pure, no game access; tests/player_log_cap_test.c).
// 2.0.28 (user): the Player Log is always-on logging, so Nioh3PlayerLog.txt must not grow without end. One session writes at most
// PL_CAP_BYTES to the .txt; then the .txt becomes .txt.old (the older .old is dropped) and a fresh .txt continues, so the two files
// together never pass about twice the cap. The game start rotates the same way (the previous session is the .old).
#pragma once
#include <stdint.h>
#define PL_CAP_BYTES (20u * 1024u * 1024u)
// 1 = the file reached the cap: roll it before the next line. cap 0 = no cap.
static inline int PlRollDue(uint64_t written, uint64_t cap) { return cap != 0 && written >= cap; }
// Where the text in a buffer of cap bytes ends after a snprintf at n returned ret (longer than the room = cut, negative = nothing added).
static inline int PlTextEnd(int n, int cap, int ret) { return ret <= 0 ? n : ret < cap - n ? n + ret : cap - 1; }
// The pad the log follows: the first slot that answered this frame (-1 = none), as the old per-frame XInput loop picked it.
static inline int PlPadFirst(const int ok[4]) {
    for (int i = 0; i < 4; ++i) if (ok[i]) return i;
    return -1;
}
