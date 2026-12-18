// bossrush_game.h - Boss Rush, game-thread parts. Included by rematch.cpp just before TickRequests (it dispatches kReqHere).
//   ExecHere        : arena "Where I'm standing" = Training's own summon-here session (Nioh3Training_Summon = TrainStart, the path
//                     'Training here' uses) started as a Boss Match session (SetPracticeNext 0: no Practice dummy rules). Its win is
//                     Training's "boss defeated" (ReturnInfo bit 2), which the driver already reads. The driver checks CanSummon first
//                     and falls back to the boss's own arena; a refusal here does the same (bossrush_driver.h).
//   RushObserveTick : the death observer (passive player status read, the hosted transition cover's read; only when its anchors matched).
void SetPracticeNext(int on);  // rematch.cpp (Nioh3Training_SetPracticeNext)
void ExecHere(int row, const Snap& s) {
    (void)s;
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == rcore::kE) { Refuse("no boss to summon here"); return; }
    using SumFn = int (*)(uint32_t);
    using CanFn = int (*)(uint32_t);
    const auto sum = (SumFn)TrainingExport("Nioh3Training_Summon");
    const auto can = (CanFn)TrainingExport("Nioh3Training_CanSummon");
    const uint32_t m = g_rows[(size_t)row].missionId;
    if (!sum || !can) { Refuse("Training summon-here is missing"); return; }
    if (!can(m)) { Refuse("Training cannot summon this boss here"); return; }
    SetPracticeNext(0);
    const int rc = sum(m);
    Log("Rematch: Boss Rush summon here %s (0x%X) -> %d", g_rows[(size_t)row].name, m, rc);
    if (!rc) { Refuse("Training refused the summon here"); return; }
    g_fightStarts.fetch_add(1);
    Result("boss summoned where you stand");
}

// Boss Rush death observer (game thread, passive): while a run's boss is starting / fighting, the player's native DEAD status (the read the
// hosted transition cover uses, only when its code anchors matched this build) is sampled every 100 ms; each alive -> dead edge is one death.
std::atomic<bool> g_rushWatch{false};
std::atomic<uint32_t> g_rushDeathCount{0};
void RushObserveTick(ULONGLONG t) {
    static brush::DeathEdge edge;
    static ULONGLONG next = 0;
    if (!g_rushWatch.load() || !g_coverReadOk) { edge.Reset(); return; }
    if (t < next) return;
    next = t + 100;
    const auto p = transition_native_read::ReadPlayer(g_img.base, &CoverRead, nullptr);
    if (edge.Step(p.known && p.live, p.notDead)) g_rushDeathCount.fetch_add(1);
}
