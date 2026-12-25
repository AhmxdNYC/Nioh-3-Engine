// bossrush_gate.h - the Return object after a run: the Trips tool places it (trips_abi.h gate_*, tools/trips/trips_gate.h), its page is Boss Rush's own
// (menu/boss_rush_menu.h uRushReturn). Boss Rush asks for it only while the end of its run is on (EndScene); when it lets go, whoever is next in
// line has the object that stands, and with nobody in line it takes the player home.
// Worker only. Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (before bossrush_driver.h).
bool RushGateHas() { return N3_SVC_HAS(g_trips, N3TripsApi, gate_used) && g_trips->gate_hold && g_trips->gate_drop && g_trips->gate_used; }
int g_rushGateSaid = -1;  // what gate_hold said last (logged when it changes)
void RushGateHold() {     // every tick of the end scene
    if (!RushGateHas()) return;
    N3GateReq r{};
    r.size = sizeof r;
    r.flags = N3GATE_F_OBJECT | N3GATE_F_PLACE | N3GATE_F_LAST_ARENA | N3GATE_F_CLOSE;
    snprintf(r.owner, sizeof r.owner, BR_ID);
    snprintf(r.page, sizeof r.page, BR_PAGE);
    const int s = g_trips->gate_hold(&r);
    if (s != g_rushGateSaid) Log(BR_LOG ": Return object: %s", s & N3GATE_UP ? "it stands" : s ? "ours, not there yet" : "not ours (off, held by another mod, or not on this game version)");
    g_rushGateSaid = s;
}
void RushGateDrop() {
    if (g_rushGateSaid < 0) return;
    g_rushGateSaid = -1;
    if (RushGateHas()) g_trips->gate_drop(BR_ID);
}
bool RushGateUsed() { return g_rushGateSaid >= 0 && RushGateHas() && g_trips->gate_used(BR_ID) != 0; }  // told once: show the page now
