// weather_hold_calc.h - the weather another mod borrowed through the service "weather" (shared/abi/weather_abi.h): one owner at a time, for
// N3WEATHER_LEASE_MS after its last request. Pure, no game access: tests/hold_test.c.
// Take / Drop run under the caller's lock; the game's thread only reads (WxHoldNow / WxHoldShown).
#ifndef N3_WEATHER_HOLD_CALC_H
#define N3_WEATHER_HOLD_CALC_H
#include <stdint.h>
#include <string.h>
#include "../shared/abi/weather_abi.h"

typedef struct WxHold {
    char owner[32];
    volatile int32_t weather;
    volatile uint64_t until;  // 0 = nobody has it
} WxHold;

// the borrowed weather, 0 = none
static inline int WxHoldNow(const WxHold* h, uint64_t now) { return now < h->until ? (int)h->weather : 0; }
// what is shown: the borrowed weather before the player's own
static inline int WxHoldShown(const WxHold* h, int own, uint64_t now) { const int w = WxHoldNow(h, now); return w ? w : own; }
// 0 = refused, 1 = the same weather goes on, 2 = another weather from now on
static inline int WxHoldTake(WxHold* h, const char* owner, int weather, uint64_t now) {
    const int was = WxHoldNow(h, now);
    if (!owner || !owner[0] || strlen(owner) >= sizeof h->owner || weather < N3WEATHER_CLEAR || weather > N3WEATHER_SNOW) return 0;
    if (was && strcmp(h->owner, owner)) return 0;
    strcpy(h->owner, owner);
    h->weather = weather;
    h->until = now + N3WEATHER_LEASE_MS;
    return was == weather ? 1 : 2;
}
// 1 = this owner had it
static inline int WxHoldDrop(WxHold* h, const char* owner, uint64_t now) {
    if (!owner || !WxHoldNow(h, now) || strcmp(h->owner, owner)) return 0;
    h->until = 0;
    return 1;
}
#endif
