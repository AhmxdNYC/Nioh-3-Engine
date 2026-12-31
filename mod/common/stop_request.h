// stop_request.h - one mod's stop request on the game's own pause counter (C and C++, no game address in here).
// The engine counts who wants the game to stand still: any count above 0 = game time scale 0, while drawing and the per-frame code go on. Every request is
// added once and taken back once. The game never lets the count go below 0, so neither does this. Used by the mod menu, Training and Combo Trials.
// The caller finds the counter, remembers that it holds one, and guards both calls (__try): the counter is game memory.
#ifndef N3_STOP_REQUEST_H
#define N3_STOP_REQUEST_H
#include <windows.h>
static __inline void N3StopAdd(volatile LONG* c) { InterlockedIncrement(c); }
static __inline void N3StopTake(volatile LONG* c) {
    LONG v = *c;
    while (v > 0) { const LONG seen = InterlockedCompareExchange(c, v - 1, v); if (seen == v) return; v = seen; }
}
#endif
