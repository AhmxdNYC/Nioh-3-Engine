// gear_gate.h - "may a native mission load into this arena start?", asked by every mod that starts one (Boss Matches, Boss Rush, Training).
// The mission scripts of some arenas (tutorial, dojo) take the player's items and gear. The Arena Trip tool's script guards
// (tools/trips/trips_guard.h) skip those calls during a trip, and the tool says itself when they do not work (gear_refusal, trips version 8).
// This header is for the tool being gone or older: fail closed. The scan of the game's data that finds such worlds is the tool's, so a caller
// needs its own answer here: of every world the scan flags only 0xDF has bosses (Nioh3Training/tests/kg_world_test.c checks that on the
// game's archives). A row with no known world counts as one. C and C++; include after shared/abi/trips_abi.h.
#pragma once
#include "../shared/abi/trips_abi.h"
#define N3_GEAR_WORLD 0xDF
static inline int N3GearWorld(int world) { return world <= 0 || world == N3_GEAR_WORLD; }
// 0 = the start is fine, else the reason (static text). mission / world: the row's (world 0 or less = not known).
static inline const char* N3GearGate(const N3TripsApi* t, uint32_t mission, int world) {
    if (N3_SVC_HAS(t, N3TripsApi, gear_refusal)) return t->gear_refusal(mission, world);
    return N3GearWorld(world) ? "this arena takes your items and gear, and the Arena Trip tool that protects them is missing or too old. Install the mods again" : 0;
}
