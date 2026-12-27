// trips_client.h - Boss Matches' arena trips through the Arena Trip tool ("trips", Nioh3Trips.dll, ../shared/abi/trips_abi.h).
// Rule 13, a mod talks to tools, never to another mod: Return to where I was, Leave arena, the trip state, the menu's preload, the label
// and the gear guard. Bound through Core's service registry. Boss Matches always starts a fight with its own mission request. No tool (not installed): every call answers "nothing" and Boss Matches keeps its own native Fight now.
// Included by rm_base.h inside the rematch namespace.
#pragma once
#include "../../shared/abi/trips_abi.h"
#include "../../common/gear_gate.h"

inline const N3TripsApi* BrTrips() {
    static const N3TripsApi* api;
    if (api) return api;
    const auto* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 1, nullptr);
    if (t && N3_SVC_HAS(t, N3TripsApi, preload_cancel)) api = t;
    return api;
}
inline uint32_t BrTripsCaps() { const N3TripsApi* t = BrTrips(); return t ? t->caps : 0u; }
// The trip state's low bits (1 spot stored, 2 boss defeated, 4 no boss, 8 swap running, 16 returning); -1 = no tool
inline int BrTripsReturnInfo() { const N3TripsApi* t = BrTrips(); return t ? (t->state() & 0x1F) : -1; }
inline bool BrTripsReturnOffered() { return (BrTripsCaps() & N3TRIPS_CAP_RETURN) != 0; }
inline int BrTripsReturnHome() { const N3TripsApi* t = BrTrips(); return t ? t->return_home() : 0; }   // 1 queued, 2 no spot, 0 nothing, -1 running
inline int BrTripsLeaveArena() { const N3TripsApi* t = BrTrips(); return t ? t->leave_arena() : 0; }   // 1 queued, -1 already queued, 0 no tool
inline void BrTripsPreload() { if (const N3TripsApi* t = BrTrips()) t->preload(0); }
inline void BrTripsPreloadCancel() { if (const N3TripsApi* t = BrTrips()) t->preload_cancel(); }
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
// version 17: a run of another mode of ours holds the saves (a Boss Match started from inside a Boss Rush or a Training arena): it saved before and saves at home
inline bool BrTripsHoldsSaves() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, saves_state) && t->saves_state && t->saves_state() == N3SAVES_ST_HELD; }
// version 5: the tool's fast load setting (N3TRIPS_SET_*; -1 = not set, also without the tool)
inline int BrTripsSetting(int id) { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, setting) ? t->setting(id) : -1; }
// version 9: the tool's own switch on Boss Matches' settings page ([Rematch] KeepGearInArenas, in the tool's file). -1 = no tool or an older
// one: the row is not listed
inline int BrTripsKeepGear() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, set_setting) ? t->setting(N3TRIPS_SET_KEEP_GEAR) : -1; }
inline bool BrTripsKeepGearSet(int on) { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, set_setting) && t->set_setting(N3TRIPS_SET_KEEP_GEAR, on) != 0; }
// version 6: a Picture Scroll trip's loading screen (none without the tool: the game's own)
inline void BrTripsScrollCover(const char* name, int on) { const N3TripsApi* t = BrTrips(); if (N3_SVC_HAS(t, N3TripsApi, scroll_cover)) t->scroll_cover(name, on); }
// version 12: starting a Picture Scroll is the tool's (its scroll table, the seed of the picked record, the temporary scroll map, the game's request).
// No tool or an older one: no scroll starts (EmakiOk), and no map was changed. restore: true = the game's own scroll map stands.
inline bool BrTripsScrolls() { return N3_SVC_HAS(BrTrips(), N3TripsApi, scroll_record); }
inline bool BrTripsScrollPrepare(N3ScrollKey& k, char* why, int n) {
    if (BrTripsScrolls()) return BrTrips()->scroll_prepare(&k, why, n) != 0;
    snprintf(why, (size_t)n, "Picture Scrolls need the Trips tool");
    return false;
}
inline int BrTripsScrollRequest(const N3ScrollKey& k) { return BrTripsScrolls() ? BrTrips()->scroll_request(&k) : 1; }
inline bool BrTripsScrollRestore(const char* why) { return !BrTripsScrolls() || BrTrips()->scroll_restore(why) != 0; }
inline bool BrTripsScrollRedirected() { return BrTripsScrolls() && BrTrips()->scroll_map() != N3SCROLL_MAP_OWN; }
inline bool BrTripsScrollRecord(uint8_t keyByte, N3ScrollRecord& r) { r.size = sizeof r; return BrTripsScrolls() && BrTrips()->scroll_record(keyByte, &r) != 0; }
// Training's empty scroll arena: nothing else starts from inside it
inline bool BrTripsScrollArena() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, scroll_arena_state) && t->scroll_arena_state() != N3SCROLL_ARENA_NONE; }
inline bool BrTripsPrewarmPending() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, prewarm_pending) && t->prewarm_pending(); }
// version 14: the end of our mission (the Return object of the tool, N3GATE_F_MISSION): while held, the game's own "This will end the mission" box is
// ours to answer with our page. No tool or an older one: false, the game's box opens as always.
inline bool BrTripsGate() { return N3_SVC_HAS(BrTrips(), N3TripsApi, gate_used); }
inline bool BrTripsGateHold(uint32_t mission) {
    if (!BrTripsGate()) return false;
    N3GateReq r;
    memset(&r, 0, sizeof r);
    r.size = sizeof r;
    r.flags = N3GATE_F_MISSION | N3GATE_F_OWN_MENU;
    r.mission = mission;
    snprintf(r.owner, sizeof r.owner, "BossMatches");
    snprintf(r.page, sizeof r.page, "page.BossRush.Match");
    return BrTrips()->gate_hold(&r) != 0;
}
// ... and of an arena fight of ours with no mission (rm_reach.h): the Return object stands where the trip put the player, once its end was shown
inline bool BrTripsGateHoldArena(bool ownMenu) {
    if (!BrTripsGate()) return false;
    N3GateReq r;
    memset(&r, 0, sizeof r);
    r.size = sizeof r;
    r.flags = N3GATE_F_OBJECT | N3GATE_F_PLACE | N3GATE_F_LAST_ARENA | N3GATE_F_CLOSE | (ownMenu ? N3GATE_F_OWN_MENU : 0u);
    snprintf(r.owner, sizeof r.owner, "BossMatches");
    snprintf(r.page, sizeof r.page, "page.BossRush.Match");
    return BrTrips()->gate_hold(&r) != 0;
}
inline void BrTripsGateDrop() { if (BrTripsGate()) BrTrips()->gate_drop("BossMatches"); }
inline bool BrTripsGateUsed() { return BrTripsGate() && BrTrips()->gate_used("BossMatches") != 0; }
// version 14: Fight again goes through the tool (it lets go of the Return object and remembers that the next fight is the same one, so that everything
// comes back); it says "now" once. No tool or an older one: false, and we start it directly.
inline bool BrTripsFightAgain(const char* why) { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, fight_again) && t->fight_again && t->fight_again("BossMatches", why) != 0; }
// version 13: everything back, as Fight again gives it (never Arts Proficiency). Game thread. false = not now (no player who can take it, a load, online)
inline bool BrTripsRefillNow() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, refill_now) && t->refill_now && t->refill_now("BossMatches") != 0; }
inline bool BrTripsAgainTake() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, again_take) && t->again_take("BossMatches") != 0; }
// version 20: a boss by his character, at his own place (arena 0) or in a named arena, and the game's own Battlefield of Carnage. No tool or an older
// one: false, nothing starts.
inline bool BrTripsBossTrips() { const N3TripsApi* t = BrTrips(); return N3_SVC_HAS(t, N3TripsApi, carnage_start) && t->boss_trip && t->carnage_start; }
inline bool BrTripsBossTrip(uint32_t chr, uint32_t arena) {
    if (!BrTripsBossTrips()) return false;
    N3TripReq r;
    memset(&r, 0, sizeof r);
    r.size = sizeof r;
    r.mode = N3TRIP_BOSS_MATCH;
    r.arena_mission = arena;
    snprintf(r.owner, sizeof r.owner, "BossMatches");
    return BrTrips()->boss_trip(&r, chr) == 1;
}
inline bool BrTripsCarnage(N3CarnageReq& r) { return BrTripsBossTrips() && BrTrips()->carnage_start(&r) == 1; }
inline void BrTripsFlowEnd(const char* why) { const N3TripsApi* t = BrTrips(); if (t && t->flow_end) t->flow_end(why); }
inline void BrTripsLastRefusal(char* out, int n) { const N3TripsApi* t = BrTrips(); if (t && t->last_refusal) t->last_refusal(out, n); else snprintf(out, (size_t)n, "no Arena Trip tool"); }
// "Fight again" asked for anywhere else (a key, another menu) is this fight of ours: said every tick while its end stands
inline void BrTripsAgainOffer() { const N3TripsApi* t = BrTrips(); if (N3_SVC_HAS(t, N3TripsApi, again_offer) && t->again_offer) t->again_offer("BossMatches", 1); }
