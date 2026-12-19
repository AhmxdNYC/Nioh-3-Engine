// training_rush_flow.h - Boss Rush flow (Boss Rematch): the run's own entries into Training's arena building blocks, without Training-mode
// behaviour. Reused: Fight now's entry loading screen and fade (FightNowEntry / FadeTick), the cross-world switch (DarkRealm), the arena
// warp + hold + settle (StartArenaEx), the boss placement in the arena (FightNowPlace) and the boss hold. Left out: the Training arena
// boss (the travel spawns none: StartArenaEx noBoss), Practice defaults, BYSTANDER removal, auto-retry and the round-1 warp (a beaten
// player ends the rush fight: RushLost), the Return gate and respawn-on-win. The arena's own native boss is deleted while the run uses it.
// Included by Nioh3Training/src/training.c after training_pipes.h.

// a session started while sessionNext is set is a rush fight (TrainAttachArena / TrainStart)
static void RushSessionTake(void) {
    g_rf.session = g_rf.sessionNext; g_rf.sessionNext = 0;
    if (g_rf.session) { g_tr.practice = 0; Log("RUSH session %s: Boss Rush fight (no Practice, no retry, no round-1 warp, no Return gate)", g_tr.tok); }
}
// the player was beaten in a rush fight: Boss Rematch ends the run (Nioh3Training_RushLosses); the fight stops where it is
static void RushLost(void) {
    const LONG n = InterlockedIncrement(&g_rf.losses);
    Log("RUSH: player beaten in %s (round %d): the Boss Rush fight ends here, no retry and no warp (loss #%ld)", g_tr.tok, g_tr.round, n);
    PlayerRecoverFull();
    TrainStop("Boss Rush: player beaten");
}
static void RushSuppressSet(const ArenaRow* ra) {
    if (!ra || (g_rf.suppressPl == ra->placement && g_rf.suppressWorld == ra->world)) return;
    g_rf.suppressPl = ra->placement; g_rf.suppressChr = ra->chr; g_rf.suppressWorld = ra->world;
    snprintf(g_rf.suppressId, sizeof g_rf.suppressId, "%s", ra->id);
    Log("RUSH arena %s (%s): its native boss (placement %u chr %u) stays deleted while the run uses this arena", ra->id, ra->name, ra->placement, ra->chr);
}
static void RushFlowClear(const char* why) {
    if (g_rf.suppressPl || g_rf.travel) Log("RUSH flow over (%s): arena %s released", why, g_rf.suppressId[0] ? g_rf.suppressId : "-");
    g_rf.travel = 0; g_rf.sessionNext = 0; g_rf.suppressPl = g_rf.suppressChr = 0; g_rf.suppressWorld = 0; g_rf.suppressId[0] = 0;
}
// game thread: the run's arena keeps its native boss deleted (the same exact-placement delete as the arena swap's dedupe)
static void RushFlowTick(void) {
    if (g_rf.suppressPl) ArenaNativeDuplicateOf(g_rf.suppressPl, g_rf.suppressChr, g_rf.suppressWorld, "RUSH arena boss");
}
// Boss Rush: the player to the run's arena with no boss: Fight now's entry (loading screen, fade, same-world warp or cross-world switch),
// then the arena warp + hold + settle with no boss (FightNowImpl -> RushTravelPlace). 1 = started / pending.
N3T_API int Nioh3Training_RushTravel(uint32_t arenaMission) {
    if (!FightResolved()) return 0;
    if (TrDlcBlockMission(arenaMission)) { Log("RUSH travel 0x%X: refused (Buy DLC support Team Ninja!)", arenaMission); return 0; }
    ArenaRow* ra = FindRow(arenaMission);
    if (!ra) { Log("RUSH travel 0x%X: no arena row", arenaMission); return 0; }
    if (CurWorld() == ra->world && SwapGate(ra)) { Log("RUSH travel %s: refused (%s)", ra->id, SwapGate(ra)); return 0; }
    if (g_fd.pend || g_xw.active) { Log("RUSH travel %s: a switch is already running", ra->id); return 0; }
    g_practice_next = 0; g_arena_only_next = 0; g_practice_arena_mission = 0;
    RushSuppressSet(ra);
    g_rf.travel = ra->mission;
    g_pick = ra;
    const int ok = FightNowEntry(ra->mission);
    if (!ok) g_rf.travel = 0;
    Log("RUSH travel %s (%s): %s -> %d", ra->id, ra->name, CurWorld() == ra->world ? "same world" : "cross-world switch", ok);
    return ok;
}
// Boss Rush: player losses in rush fights so far (Boss Rematch watches it change: the run ends with a death)
N3T_API int Nioh3Training_RushLosses(void) { return (int)g_rf.losses; }
// Boss Rush: the run ended: no pending travel, the arena's native boss is not held any more
N3T_API void Nioh3Training_RushFlowEnd(const char* why) {
    char b[80]; snprintf(b, sizeof b, "%s", why ? why : "run ended");
    RushFlowClear(b);
}
