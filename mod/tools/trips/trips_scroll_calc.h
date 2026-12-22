// trips_scroll_calc.h - when the tool's own Picture Scroll loading screen ends (trips_scroll.h). Pure C, no game access.
// Test: tests/trips_calc_test.c. Its user (Boss Matches) ends it when the waves start; these are the ways it ends without being told.
#pragma once
#include <stdint.h>
#define TS_MAX_MS 90000u  // as Training's entry cover: never a black screen for longer
enum { TS_KEEP = 0, TS_RETURN = 1, TS_HIT = 2, TS_TIMEOUT = 3 };
typedef struct { int active; uint32_t t0; uint64_t hp; } TsState;
static inline void TsBegin(TsState* s, uint32_t now) { s->active = 1; s->t0 = now; s->hp = 0; }
// hp: the player's, 0 = not readable (loading): the next reading starts afresh. The tool has no damage guard (Training's has), so the
// first hit shows the game again: nobody is beaten behind a loading screen.
static inline int TsStep(TsState* s, uint32_t now, int returning, uint64_t hp) {
    const int hit = hp && s->hp && hp < s->hp;
    s->hp = hp;
    return returning ? TS_RETURN : hit ? TS_HIT : now - s->t0 >= TS_MAX_MS ? TS_TIMEOUT : TS_KEEP;
}
