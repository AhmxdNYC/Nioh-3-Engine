// trip_label_send.h - tell Nioh3Training what the next arena trip is, so its entry loading screen names the mode being loaded
// (Nioh3Training_TripLabel, ../shared/trip_label_abi.h; Training builds the lines with training/trip_label_calc.h). Sent right before the
// trip's Post (any thread; Training copies it). The label names the trip's missions, so a refused or replaced trip never labels another one.
// An older Training has no export: nothing is sent and its screen keeps the old text.
// Arena names: a Boss Rush names the run's arena as its menu does (the arena boss's row name, "Run arena: <name>"); a Boss Match or a
// Training fight names the mission the arena is in (the title already names the boss); an arena-only trip names the arena's boss row.
// Included by rematch.cpp inside its UI namespace (before bossrush/bossrush_driver.h).
N3TripLabelSetFn TripLabelExport() {
    static N3TripLabelSetFn f; static int tries;
    if (!f && tries < 50) { ++tries; f = (N3TripLabelSetFn)TrainingExport(N3TRIPLABEL_EXPORT); }
    return f;
}
void TripLabelSend(int mode, int bossRow, int arenaRow, bool missionArena, const char* run = nullptr, int index = 0, int total = 0) {
    const N3TripLabelSetFn f = TripLabelExport();
    if (!f) return;
    const auto ok = [](int r) { return r >= 0 && (size_t)r < g_rows.size(); };
    N3TripLabel l;
    memset(&l, 0, sizeof l);
    l.size = sizeof l;
    l.version = N3TRIPLABEL_VERSION;
    l.mode = mode;
    l.index = index;
    l.total = total;
    if (run) snprintf(l.run, sizeof l.run, "%s", run);
    if (ok(bossRow)) {
        l.bossMission = g_rows[(size_t)bossRow].missionId;
        snprintf(l.boss, sizeof l.boss, "%s", g_rows[(size_t)bossRow].name);
    }
    if (ok(arenaRow)) {
        const Row& a = g_rows[(size_t)arenaRow];
        l.arenaMission = a.missionId;
        snprintf(l.arena, sizeof l.arena, "%s", missionArena && a.mission[0] && strcmp(a.mission, "-") ? a.mission : a.name);
    }
    if (!f(&l)) Log("Rematch: trip label refused by Nioh3Training (mode %d)", mode);
}
// Boss Rush: boss index cur of the run (bossRow -1 = the arena trip with no boss)
void TripLabelRush(int bossRow, int arenaRow, const std::string& run, int cur, int total) {
    TripLabelSend(N3TRIP_BOSS_RUSH, bossRow, arenaRow, false, run.c_str(), cur + 1, total);
}
