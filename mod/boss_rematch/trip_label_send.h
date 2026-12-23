// trip_label_send.h - tell the Arena Trip tool what the next arena trip is, so its entry loading screen names the mode being loaded
// (the service's label(), ../shared/abi/trips_abi.h; the tool builds the lines with tools/trips/trip_label_calc.h). Sent right before the
// trip's Post (any thread; the tool copies it). The label names the trip's missions, so a refused or replaced trip never labels another one.
// No Trips tool: nothing is sent and the screen keeps the old text.
// Arena names: a Boss Rush names the run's arena as its menu does (the arena boss's row name, "Run arena: <name>"); a Boss Match or a
// Training fight names the mission the arena is in (the title already names the boss); an arena-only trip names the arena's boss row.
// Included by rm_menu.cpp inside its unnamed namespace.
// The Arena Trip tool ("trips", ../shared/abi/trips_abi.h; BrTrips in trips_client.h) draws the entry loading screen. Layers audit:
// Training's Nioh3Training_TripLabel fallback is gone (a mod never calls another mod); no tool = no label (the screen keeps its text).
N3TripLabelSetFn TripLabelExport() {
    const N3TripsApi* t = BrTrips();
    return t ? t->label : nullptr;
}
void TripLabelSend(int mode, int bossRow, int arenaRow, bool missionArena, const char* run = nullptr, int index = 0, int total = 0) {
    const N3TripLabelSetFn f = TripLabelExport();
    if (!f) return;
    const auto ok = [](int r) { return r >= 0 && (size_t)r < Rows().size(); };
    N3TripLabel l;
    memset(&l, 0, sizeof l);
    l.size = sizeof l;
    l.version = N3TRIPLABEL_VERSION;
    l.mode = mode;
    l.index = index;
    l.total = total;
    if (run) snprintf(l.run, sizeof l.run, "%s", run);
    if (ok(bossRow)) {
        l.bossMission = Rows()[(size_t)bossRow].missionId;
        snprintf(l.boss, sizeof l.boss, "%s", Rows()[(size_t)bossRow].name);
    }
    if (ok(arenaRow)) {
        const Row& a = Rows()[(size_t)arenaRow];
        l.arenaMission = a.missionId;
        snprintf(l.arena, sizeof l.arena, "%s", missionArena && a.mission[0] && strcmp(a.mission, "-") ? a.mission : a.name);
    }
    if (!f(&l)) Log("Rematch: trip label refused by the Trips tool (mode %d)", mode);
}
