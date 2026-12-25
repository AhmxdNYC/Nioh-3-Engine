// trips_state.h - why the Trips tool cannot do something now, in the same short words everywhere: the tool is missing, it still loads, or the game
// version does not have it. Boss Rush and Boss Practice ask here, so a page never says "ready" or "needs the tool" for another reason.
// The tool's caps (shared/abi/trips_abi.h) are 0 while it searches the game's code; "can swap" without an arena table = the table is read once the player
// is in the world. In both cases a clear bit is no answer yet; after that a clear bit = not on this game version. C and C++.
#pragma once
#include "../shared/abi/trips_abi.h"
#define N3_WHY_LOADING "still loading"
#define N3_WHY_VERSION "not on this game version"
enum { N3TRIPS_READY, N3TRIPS_LOADING, N3TRIPS_NONE };
static inline int N3TripsStateOf(uint32_t caps, uint32_t need) {  // need = one N3TRIPS_CAP_* bit
    if (caps & need) return N3TRIPS_READY;
    return !caps || ((caps & N3TRIPS_CAP_SWAP) && !(caps & N3TRIPS_CAP_TABLE)) ? N3TRIPS_LOADING : N3TRIPS_NONE;
}
static inline const char* N3TripsWhy(const N3TripsApi* t, uint32_t need) {  // 0 = it can
    if (!t) return "needs the Trips tool";
    const int s = N3TripsStateOf(t->caps, need);
    return s == N3TRIPS_READY ? 0 : s == N3TRIPS_LOADING ? N3_WHY_LOADING : N3_WHY_VERSION;
}
