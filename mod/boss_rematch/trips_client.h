// trips_client.h - Boss Matches' arena trips through the Arena Trip tool ("trips", Nioh3Trips.dll, ../shared/abi/trips_abi.h).
// Layers audit (rule 13: a mod talks to tools, never to another mod): the in-place swap, Return to where I was, Leave arena, the
// return / swap state, the menu's preload and the native entry's destination owner were Nioh3Training_* exports; they are the tool's
// service now (the tool asks Training itself when Training is loaded). Bound through Core's service registry. No tool (not installed): every call answers "nothing" and Boss Matches keeps its own native Fight now.
// Included by rematch.cpp inside its namespace, before the first user.
#pragma once
#include "../shared/abi/trips_abi.h"
#include "../common/gear_gate.h"

inline const N3TripsApi* BrTrips() {
    static const N3TripsApi* api;
    if (api) return api;
    const auto* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 1, nullptr);
    if (t && N3_SVC_HAS(t, N3TripsApi, preload_cancel)) api = t;
    return api;
}
inline uint32_t BrTripsCaps() { const N3TripsApi* t = BrTrips(); return t ? t->caps : 0u; }
// The in-place swap of a Boss Match (Training's arena session through the tool): 1 = swapped / switching, no mission load; 0 = refused
// (the caller makes its native request). arenaOnly = 'Train in this arena' (no boss); practice = a Training page pick (mode Training:
// Training's Practice session, was Nioh3Training_SetPracticeNext).
inline int BrTripsSwap(uint32_t mission, bool arenaOnly, bool practice) {
    const N3TripsApi* t = BrTrips();
    if (!t) return 0;
    N3TripReq r;
    memset(&r, 0, sizeof r);
    r.size = sizeof r;
    r.flags = N3TRIP_F_SWAP_ONLY | (arenaOnly ? N3TRIP_F_ARENA_ONLY : 0u);
    r.mode = arenaOnly || practice ? N3TRIP_TRAINING : N3TRIP_BOSS_MATCH;
    r.boss_mission = r.arena_mission = mission;
    snprintf(r.owner, sizeof r.owner, "BossMatches");
    return t->fight_now(&r);
}
inline bool BrTripsSwapAvailable() { return (BrTripsCaps() & N3TRIPS_CAP_MATCH_SWAP) != 0; }
// Nioh3Training_ReturnInfo's bits (1 spot stored, 2 boss defeated, 4 no boss, 8 swap running, 16 returning); -1 = no tool
inline int BrTripsReturnInfo() { const N3TripsApi* t = BrTrips(); return t ? (t->state() & 0x1F) : -1; }
inline bool BrTripsReturnOffered() { return (BrTripsCaps() & N3TRIPS_CAP_RETURN) != 0; }
inline int BrTripsReturnHome() { const N3TripsApi* t = BrTrips(); return t ? t->return_home() : 0; }   // 1 queued, 2 no spot, 0 nothing, -1 running
inline int BrTripsLeaveArena() { const N3TripsApi* t = BrTrips(); return t ? t->leave_arena() : 0; }   // 1 queued, -1 already queued, 0 no tool
inline void BrTripsPreload() { if (const N3TripsApi* t = BrTrips()) t->preload(0); }
inline void BrTripsPreloadCancel() { if (const N3TripsApi* t = BrTrips()) t->preload_cancel(); }
// version 2: the native entry's destination owner (0 = Boss Matches places the player), the admission, the unclaimed prewarm
inline int BrTripsNativeRoute(uint32_t mission) { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, native_route) ? t->native_route(mission) : 0; }
inline void BrTripsNativeResult(uint32_t mission, int ok) { const N3TripsApi* t = BrTrips(); if (N3_SVC_HAS(t, N3TripsApi, native_result)) t->native_result(mission, ok); }
// version 3: our own native request for an arena trip was admitted: the tool runs the trip state from here. shrine = the player starts at the
// mission's own shrine (gear protection in a gear-stripping world, no trip anywhere else)
inline void BrTripsTripBegan(uint32_t mission, bool shrine) {
    const N3TripsApi* t = BrTrips();
    if (!N3_SVC_HAS(t, N3TripsApi, trip_began)) return;
    N3TripReq r;
    memset(&r, 0, sizeof r);
    r.size = sizeof r;
    r.flags = shrine ? N3TRIP_F_SHRINE : 0u;
    r.mode = N3TRIP_BOSS_MATCH;
    r.boss_mission = r.arena_mission = mission;
    snprintf(r.owner, sizeof r.owner, "BossMatches");
    t->trip_began(&r);
}
// version 8: the tool guards the player's items and gear during a trip. Fail closed: an arena whose mission script takes them is refused when
// the guards do not work, or with no tool / an older one (common/gear_gate.h). nullptr = the start is fine.
inline bool BrTripsKeepsGear() { return N3_SVC_HAS(BrTrips(), N3TripsApi, gear_refusal); }
inline const char* GearGate(uint32_t mission, int world) { return N3GearGate(BrTrips(), mission, world); }
// version 5: the tool's fast load setting (N3TRIPS_SET_*; -1 = not set, also without the tool) and its arena list (empty without it)
inline int BrTripsSetting(int id) { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, setting) ? t->setting(id) : -1; }
// version 9: the tool's own switch on Boss Matches' settings page ([Rematch] KeepGearInArenas, in the tool's file). -1 = no tool or an older
// one: the row is not listed
inline int BrTripsKeepGear() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, set_setting) ? t->setting(N3TRIPS_SET_KEEP_GEAR) : -1; }
inline bool BrTripsKeepGearSet(int on) { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, set_setting) && t->set_setting(N3TRIPS_SET_KEEP_GEAR, on) != 0; }
inline std::vector<N3TripArenaPoint> BrTripsArenaPoints() {
    const N3TripsApi* t = BrTrips();
    std::vector<N3TripArenaPoint> v;
    if (!N3_SVC_HAS(t, N3TripsApi, arena_points)) return v;
    v.resize(1024);
    const int n = t->arena_points(v.data(), (int)v.size());
    v.resize(n < 0 ? 0 : n < (int)v.size() ? (size_t)n : v.size());
    return v;
}
// version 6: a Picture Scroll trip's loading screen (none without the tool: the game's own)
inline void BrTripsScrollCover(const char* name, int on) { const N3TripsApi* t = BrTrips(); if (N3_SVC_HAS(t, N3TripsApi, scroll_cover)) t->scroll_cover(name, on); }
inline bool BrTripsPrewarmPending() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, prewarm_pending) && t->prewarm_pending(); }
