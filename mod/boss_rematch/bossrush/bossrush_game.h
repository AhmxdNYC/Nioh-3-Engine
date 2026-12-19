// bossrush_game.h - Boss Rush, game-thread parts. Included by rematch.cpp just before TickRequests (it dispatches kReqHere).
//   ExecHere        : the next boss in the run's arena with Fight now's own same-world transition (Nioh3Training_RushFight: entry
//                     loading screen, fade, in-place arena swap at the arena's poses, settle, fade in; older Training: Nioh3Training_Summon)
//                     started as a Boss Match session (SetPracticeNext 0: no Practice dummy rules), only with the player verified in
//                     the run's arena again right here (brush::InRunArena). Its win is Training's "boss defeated" (ReturnInfo bit 2),
//                     which the driver already reads. A refusal is retried once by the driver, then the run ends (bossrush_driver.h).
//   RushArenaTick   : samples "the player is in the run's arena" (running mission + position) every 250 ms for the driver.
//   RushObserveTick : the death observer (passive player status read, the hosted transition cover's read; only when its anchors matched).
void SetPracticeNext(int on);  // rematch.cpp (Nioh3Training_SetPracticeNext)
std::atomic<int> g_rushArenaRow{-1};  // the run's arena (set by the driver while a run is on); -1 = none
std::atomic<int> g_rushInArena{0};    // 1 = the player is in it (game thread, 250 ms)
std::atomic<bool> g_rushArenaAnyMission{false};  // the run went there with Training's trip (in-place swap: the running mission stays the old one)
bool RushInArenaNow(int arenaRow, const Snap& s) {
    if (arenaRow < 0 || (size_t)arenaRow >= g_rows.size()) return false;
    float p[4] = {};
    const bool pos = s.player && !s.st[2] && PlayerPos(p);
    return brush::InRunArena(g_rows[(size_t)arenaRow], s.msOk, s.ms28, pos, p, g_rushArenaAnyMission.load());
}
int RushTrainingSessionMode() {  // Nioh3Training_SessionMode: 0 none, 1 a Boss Match / summon session, 2 Practice (Training's arena trip boss)
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_SessionMode");
    return f ? f() : 0;
}
// The gate of a Boss Rush summon (kReqHere). Training's summon is in place: no native mission request, so the native replay gates
// (an attempt still active, 'rematch active' while inside a Boss Matches replay mission, which is where the 'Train in this arena' trip
// leaves the player) do not apply. Training's idle arena boss (its arena trip, Practice) is no fight: the summon replaces it.
// Everything else as Gates: not while loading, paused, online, in a Picture Scroll, a real boss fight, a pending roster, a native request
// not settled yet, or a won fight Boss Matches is still closing.
const char* RushHereGate(const Snap& s) {
    if (!g_live) return "not installed";
    const int phase = g_attemptPhase.load();
    if (phase == aQuarantined) return "native request uncertain; restart game before another replay";
    if (phase == aAwaitLoad || phase == aReturning) return "native replay/return still pending";
    if (phase == aActive && g_attempt.sequence && g_attemptWonSeq.load() == g_attempt.sequence) return "the won fight is still closing";
    if (const char* why = NativeGate(s)) return why;
    if (!s.queueOk) return "mission queue unreadable";
    if (s.st[2] && !XwPending()) return "loading";
    if (s.st[3] | s.st[4]) return "game paused";
    if (!s.player) return "no save loaded";
    if (s.queueBusy) return "mission queue busy";
    if (s.emaki) return "in a Picture Scroll";
    if (fight::g_active && RushTrainingSessionMode() != 2) return "in a boss fight";
    if (RosterStillPending()) return "Training's roster is still pending";
    const int st = g_state.load();
    if (st == kMenuOpen || st == kEmaki) return "rematch active";
    return nullptr;
}
void RushArenaTick(ULONGLONG t) {
    static ULONGLONG next = 0;
    const int ar = g_rushArenaRow.load();
    if (ar < 0) { g_rushInArena.store(0); return; }
    if (t < next) return;
    next = t + 250;
    g_rushInArena.store(RushInArenaNow(ar, ReadSnap()) ? 1 : 0);
}
void ExecHere(int row, const Snap& s, ULONGLONG t) {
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
    // Fight now's own same-world transition (Nioh3Training_RushFight: entry loading screen, fade, the in-place arena swap at the run
    // arena's poses, settle, fade in) and Boss Matches' in-place swap bookkeeping (ExecDirect's swap branch). An older Training: the
    // plain summon where the player stands.
    using RushFightFn = int (*)(uint32_t, uint32_t);
    const auto rf = (RushFightFn)TrainingExport("Nioh3Training_RushFight");
    const int rc = rf ? rf(m, g_rows[(size_t)ar].missionId) : sum(m);
    Log("Rematch: Boss Rush %s %s (0x%X) in the run's arena %s -> %d", rf ? "arena swap (Fight now transition)" : "summon", g_rows[(size_t)row].name, m, g_rows[(size_t)ar].id, rc);
    if (!rc) { Refuse("Training refused the summon"); return; }
    if (rf) {  // as ExecDirect after Nioh3Training_FightNow swapped in place
        if (LvSyncNeedsLoad()) LvSyncWriteLive(LvSyncWant(), "arena swap, applied live");
        ResumeArm(s.ms28, s.ms28, t, true);
        g_swappedInPlace.store(true);
    }
    g_fightStarts.fetch_add(1);
    Result("boss summoned in the run's arena");
}

// The run's arena trip (kReqRushTravel): Training's rush travel (Nioh3Training_RushTravel): Fight now's loading screen, fade, same-world
// warp or cross-world switch, the arena hold and settle, with no boss and no Training session (no Practice / arena boss / retry). The
// driver sees it end through ReturnInfo (no swap running) and the arena check.
std::atomic<uint32_t> g_rushTravelPosted{0};
std::atomic<int> g_rushTravelBossRow{-1};  // the run's boss the next trip places on arrival (Nioh3Training_RushTravelFight); -1 = arena only
bool RushTravelSupported() { return TrainingExport("Nioh3Training_RushTravel") != nullptr; }
bool RushTravelFightSupported() { return TrainingExport("Nioh3Training_RushTravelFight") != nullptr && TrainingExport("Nioh3Training_RushSessions") != nullptr; }
void ExecRushTravel(int row, const Snap& s, ULONGLONG t) {
    const int boss = g_rushTravelBossRow.exchange(-1);
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId) { Refuse("no arena row"); return; }
    using Fn = int (*)(uint32_t);
    using Fn2 = int (*)(uint32_t, uint32_t);
    const auto f = (Fn)TrainingExport("Nioh3Training_RushTravel");
    const auto f2 = (Fn2)TrainingExport("Nioh3Training_RushTravelFight");
    const bool withBoss = boss >= 0 && (size_t)boss < g_rows.size() && f2;
    if (!f && !withBoss) { Refuse("Training's rush travel is missing"); return; }
    SetPracticeNext(0);
    const uint32_t bm = withBoss ? g_rows[(size_t)boss].missionId : 0;
    const int rc = withBoss ? f2(g_rows[(size_t)row].missionId, bm) : f(g_rows[(size_t)row].missionId);
    Log("Rematch: Boss Rush travel to %s (0x%X)%s%s -> %d", g_rows[(size_t)row].id, g_rows[(size_t)row].missionId, withBoss ? " with its first boss " : " (arena only)",
        withBoss ? g_rows[(size_t)boss].name : "", rc);
    if (!rc) { Refuse("Training refused the trip"); return; }
    if (withBoss) {  // as ExecDirect after Nioh3Training_FightNow (Boss Matches' Fight now): level sync live, resume hold, in-place session
        if (LvSyncNeedsLoad()) LvSyncWriteLive(LvSyncWant(), "Boss Rush travel with its boss, applied live");
        ResumeArm(s.ms28, s.ms28, t, true);
        g_swappedInPlace.store(true);
    }
    g_rushTravelPosted.fetch_add(1);
    Result(withBoss ? "travelling to the run's arena with its boss" : "travelling to the run's arena");
}
// Training's rush sessions started / first bosses refused on arrival (the driver follows a trip-with-boss with them)
int RushTrainingSessions() {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_RushSessions");
    return f ? f() : 0;
}
int RushTrainingTravelRefused() {
    using Fn = int (*)();
    const auto f = (Fn)TrainingExport("Nioh3Training_RushTravelRefused");
    return f ? f() : 0;
}
// Training's rush-fight losses (a beaten player in a rush session: no retry, the fight ends): one more = one death of the run
int RushTrainingLosses() {
    using Fn = int (*)();
    static Fn f = nullptr; static int tries = 0;
    if (!f && tries < 50) { ++tries; f = (Fn)TrainingExport("Nioh3Training_RushLosses"); }
    return f ? f() : 0;
}
void RushTrainingFlowEnd(const char* why) {
    using Fn = void (*)(const char*);
    if (const auto f = (Fn)TrainingExport("Nioh3Training_RushFlowEnd")) f(why);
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
