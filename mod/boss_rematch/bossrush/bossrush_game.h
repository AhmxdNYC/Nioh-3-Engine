// bossrush_game.h - Boss Rush, game-thread parts. Included by rematch.cpp just before TickRequests (it dispatches kReqHere).
//   ExecHere        : arena "One arena for the whole run" = Training's own summon (Nioh3Training_Summon = TrainStart, the path
//                     'Training here' uses) started as a Boss Match session (SetPracticeNext 0: no Practice dummy rules), only with the
//                     player verified in the run's arena again right here (brush::InRunArena). Its win is Training's "boss defeated"
//                     (ReturnInfo bit 2), which the driver already reads. The driver checks CanSummon and the location first and
//                     falls back to the boss's own arena; a refusal here does the same (bossrush_driver.h).
//   RushArenaTick   : samples "the player is in the run's arena" (running mission + position) every 250 ms for the driver.
//   RushObserveTick : the death observer (passive player status read, the hosted transition cover's read; only when its anchors matched).
void SetPracticeNext(int on);  // rematch.cpp (Nioh3Training_SetPracticeNext)
std::atomic<int> g_rushArenaRow{-1};  // the run's arena (One arena mode, set by the driver); -1 = none
std::atomic<int> g_rushInArena{0};    // 1 = the player is in it (game thread, 250 ms)
bool RushInArenaNow(int arenaRow, const Snap& s) {
    if (arenaRow < 0 || (size_t)arenaRow >= g_rows.size()) return false;
    float p[4] = {};
    const bool pos = s.player && !s.st[2] && PlayerPos(p);
    return brush::InRunArena(g_rows[(size_t)arenaRow], s.msOk, s.ms28, pos, p);
}
void RushArenaTick(ULONGLONG t) {
    static ULONGLONG next = 0;
    const int ar = g_rushArenaRow.load();
    if (ar < 0) { g_rushInArena.store(0); return; }
    if (t < next) return;
    next = t + 250;
    g_rushInArena.store(RushInArenaNow(ar, ReadSnap()) ? 1 : 0);
}
void ExecHere(int row, const Snap& s) {
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == rcore::kE) { Refuse("no boss to summon here"); return; }
    using SumFn = int (*)(uint32_t);
    using CanFn = int (*)(uint32_t);
    const auto sum = (SumFn)TrainingExport("Nioh3Training_Summon");
    const auto can = (CanFn)TrainingExport("Nioh3Training_CanSummon");
    const uint32_t m = g_rows[(size_t)row].missionId;
    if (!sum || !can) { Refuse("Training summon-here is missing"); return; }
    if (!can(m)) { Refuse("Training cannot summon this boss here"); return; }
    const int ar = g_rushArenaRow.load();
    if (!RushInArenaNow(ar, s)) { Refuse("the player is not in the run's arena"); return; }  // never summon elsewhere
    SetPracticeNext(0);
    const int rc = sum(m);
    Log("Rematch: Boss Rush summon %s (0x%X) in the run's arena %s -> %d", g_rows[(size_t)row].name, m, g_rows[(size_t)ar].id, rc);
    if (!rc) { Refuse("Training refused the summon"); return; }
    g_fightStarts.fetch_add(1);
    Result("boss summoned in the run's arena");
}

// Boss Rush death observer (game thread, passive): while a run's boss is starting / fighting, the player's native DEAD status (the read the
// hosted transition cover uses, only when its code anchors matched this build) is sampled every 100 ms; each alive -> dead edge is one death.
std::atomic<bool> g_rushWatch{false};
std::atomic<uint32_t> g_rushDeathCount{0};
void RushObserveTick(ULONGLONG t) {
    RushArenaTick(t);
    static brush::DeathEdge edge;
    static ULONGLONG next = 0;
    if (!g_rushWatch.load() || !g_coverReadOk) { edge.Reset(); return; }
    if (t < next) return;
    next = t + 100;
    const auto p = transition_native_read::ReadPlayer(g_img.base, &CoverRead, nullptr);
    if (edge.Step(p.known && p.live, p.notDead)) g_rushDeathCount.fetch_add(1);
}
