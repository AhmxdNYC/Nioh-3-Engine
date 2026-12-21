// training_rush_flow.h - Boss Rush flow (Boss Rematch): the run's own entries into Training's arena building blocks, without Training-mode
// behaviour. Reused: Fight now's entry loading screen and fade (FightNowEntry / FadeTick), the cross-world switch (DarkRealm), the arena
// warp + hold + settle (StartArenaEx), the boss placement in the arena (FightNowPlace) and the boss hold. Left out: the Training arena
// boss (the travel spawns none: StartArenaEx noBoss), Practice defaults, BYSTANDER removal, auto-retry and the round-1 warp (a beaten
// player ends the rush fight: RushLost), the Return gate and respawn-on-win. The arena's own native boss is deleted while the run uses it.
// Included by Nioh3Training/src/training.c after training_pipes.h.

// RUSHTRACE: one line per Boss Rush state transition (travel, covers, world switch, arrival, hold, placement, spawn, release, fight,
// every player HP change in a rush fight with both positions, death / win inputs, the end), numbered with the time since the trace began.
// On from a Boss Rush entry (RushTravel / RushFight) until the flow ends (RushFlowClear).
static uint32_t RushBossAction(uint64_t a);  // training_ki_break.h (the ACTLOG record)
static void RushTraceBegin(const char* what) {
    g_rf.traceOn = 1; g_rf.traceN = 0; g_rf.traceT0 = GetTickCount(); g_rf.tracePhase = RT_IDLE; g_rf.traceCovers.on = 0; g_rf.traceCovers.covers = 0;
    RushTrace(RT_TRAVEL_POSTED, "%s", what);
}
static void RushTrace(int phase, const char* fmt, ...) {
    if (!g_rf.traceOn) return;
    char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap);
    const int from = g_rf.tracePhase; g_rf.tracePhase = phase;
    Log("RUSHTRACE #%d +%lu ms [%s%s%s] %s", ++g_rf.traceN, GetTickCount() - g_rf.traceT0, from != phase ? RushTracePhaseName(from) : "", from != phase ? " -> " : "",
        RushTracePhaseName(phase), m);
}
// a session started while sessionNext is set is a rush fight (TrainAttachArena / TrainStart)
static void RushSessionTake(void) {
    g_rf.session = g_rf.sessionNext; g_rf.sessionNext = 0;
    if (g_rf.session) {
        g_tr.practice = 0; g_rf.defeat.phase = RD_NONE; InterlockedIncrement(&g_rf.sessions); Log("RUSH session %s: Boss Rush fight (no Practice, no retry, no round-1 warp, no Return gate)", g_tr.tok);
        uint64_t c = 0, m = 0; PlayerHp(&c, &m); g_rf.traceHp = c; g_rf.traceHitAt = 0; g_rf.traceNextPoll = 0;
        RushTrace(RT_FIGHT, "rush session %s started (session #%ld), player HP %llu / %llu, covers shown for this trip / fight: %d", g_tr.tok, (long)g_rf.sessions, c, m, g_rf.traceCovers.covers);
    }
}
// the player was beaten in a rush fight: Boss Rematch ends the run (Nioh3Training_RushLosses); the fight stops where it is
// The defeat is shown (rush_flow_calc.h RushDefeatStep): the boss stops and stays, fade to black, at black Boss Match's loss (TrainLost:
// boss removed, player healed) and the Return object (test10), fade in. TrainBeatenTick calls this every tick while beaten: the loss counts once.
static void RushLost(void) {
    if (g_rf.defeat.phase != RD_NONE) return;
    const LONG n = InterlockedIncrement(&g_rf.losses);
    const DWORD now = GetTickCount();
    Log("RUSH: player beaten in %s (round %d): the Boss Rush fight ends here, no retry and no warp (loss #%ld)", g_tr.tok, g_tr.round, n);
    RushTrace(RT_ENDED, "run end input: loss #%ld reported to Boss Rematch (Nioh3Training_RushLosses)", n);
    g_rf.defeatBoss = g_nsp > 0 ? g_sp_actor[g_nsp - 1] : 0; g_rf.defeatAiAt = 0;
    RushDefeatBegin(&g_rf.defeat, now);
    { uint64_t c = 0, m = 0, bc = 0, bm = 0; PlayerHp(&c, &m); if (g_rf.defeatBoss) ActorHp(g_rf.defeatBoss, &bc, &bm);
      RushTrace(RT_LOST, "defeat shown: boss %p stops and stays (HP %llu / %llu), player stays at HP %llu / %llu for %d ms, then fade to black; the boss is removed and the player healed only at black",
                (void*)g_rf.defeatBoss, bc, bm, c, m, RUSH_DEFEAT_SHOW_MS); }
}
static int GateRushCleared(DWORD now);  // training_gate.h: the Return object for the arena the run ended in (clear or defeat)
static void TrainLost(void);              // training_session.h: Boss Match's loss
// game thread (RushFlowTick): the defeat's steps
static void RushDefeatTick(DWORD now) {
    if (g_rf.defeat.phase == RD_NONE) return;
    if (!g_tr.active) { g_rf.defeat.phase = RD_NONE; return; }  // the session already ended elsewhere
    const uint64_t a = g_rf.defeatBoss;
    if (a && g_nsp > 0 && g_sp_actor[g_nsp - 1] == a && now - g_rf.defeatAiAt >= 100) {  // AI off, re-applied: the game can switch it back on
        g_rf.defeatAiAt = now;
        __try { ((void (*)(uint64_t))GrFn(0x668D74))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { g_rf.defeatBoss = 0; }
    }
    const int act = RushDefeatStep(&g_rf.defeat, now, g_cfg_fade && g_fd_ok, FdAlpha());
    if (act == RDA_FADE_OUT) { FadeWant(1, "Boss Rush: defeated"); RushTrace(RT_LOST, "defeat: fade to black"); }
    else if (act == RDA_CLEANUP) {
        PlayerRecoverFull();
        if (RushDefeatAfterBlack(g_home.valid, g_rh.active || g_rh.want) == RDB_ARENA) {  // rush_flow_calc.h: stay, as a Boss Match loss
            g_rf.session = 0;  // the run is over: from here a lost Boss Match session
            TrainLost();       // training_session.h: Boss Match's loss (AutoRetryOnDeath 0): boss removed, player healed, back on the round-1 spot
            const int ok = GateRushCleared(now);
            RushTrace(RT_ENDED, "defeat at black (alpha %ld): Boss Match loss (boss removed, player healed, round-1 spot), the player stays in the arena; Return object %s",
                      FdAlpha(), ok ? "placed" : "NOT placed (GateSpawn failed)");
            FadeWant(0, "Boss Rush: defeat cleaned up");
        } else {
            RushTrace(RT_ENDED, "defeat at black (alpha %ld): boss removed, player healed, no stored spot (or a return already running): stays here, no Return object", FdAlpha());
            TrainStop("Boss Rush: player beaten");
            FadeWant(0, "Boss Rush: defeat cleaned up");
        }
    }
}
// C1 slice 2: RushSuppressSet, the arena-boss suppression, RushTravelImpl and the trip part of RushFlowClear moved to the Trips tool
// (tools/trips/trips_rush.h). The rush SESSION stays here: sessionNext / session / losses / defeat / the clear's Return object / RUSHTRACE.
static void RushFlowClear(const char* why) {  // the session part (the trip part: the tool's TpRushFlowEnd, which calls RushFlowEndHost)
    RushTrace(RT_ENDED, "flow over: %s", why);
    g_rf.traceOn = 0;
    g_rf.sessionNext = 0;
}
// game thread: the run's arena keeps its native boss deleted (the same exact-placement delete as the arena swap's dedupe)
// The rush fight's live inputs for the trace: every player HP change (a hit) with the player and boss positions, distance, boss action
// and HP; and a position line every 250 ms for the first 10 s after the session starts (where the player and boss are, whether the
// player moves). 2.0.16-test2: the 'shove' was a 1349-damage hit (23:07:03.021) that moved the player 2.5 m; only 500 ms samples showed it.
static void RushTraceFightTick(DWORD now) {
    if (!g_rf.traceOn || !g_rf.session || !g_tr.active) return;
    uint64_t c = 0, m = 0; if (!PlayerHp(&c, &m)) return;
    const int hit = c != g_rf.traceHp, poll = g_tr.tCmd && now - g_tr.tCmd < 10000 && (int)(now - g_rf.traceNextPoll) >= 0;
    if (!hit && !poll) return;
    if (poll) g_rf.traceNextPoll = now + 250;
    float p[4] = {0}, b[4] = {0}; PlayerPos(p);
    const uint64_t a = g_nsp > 0 ? g_sp_actor[g_nsp - 1] : 0; uint64_t bc = 0, bm = 0; uint32_t act = 0xFFFFFFFF; int bok = 0;
    if (a) { bok = GameRead(a + 0x110, b, 16); ActorHp(a, &bc, &bm); act = RushBossAction(a); }
    const float dx = b[0] - p[0], dy = b[1] - p[1], dz = b[2] - p[2], d = bok ? sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f : -1.0f;
    if (hit) {
        RushTrace(RT_FIGHT, "player HP %llu -> %llu / %llu (%+lld) at +%lu ms of the fight; player %.0f %.0f %.0f, boss %.0f %.0f %.0f, %.1f m, boss action 0x%X, boss HP %llu / %llu",
                  g_rf.traceHp, c, m, (long long)c - (long long)g_rf.traceHp, now - g_tr.tCmd, p[0], p[1], p[2], b[0], b[1], b[2], d, act, bc, bm);
        g_rf.traceHp = c; g_rf.traceHitAt = now;
    } else
        RushTrace(RT_FIGHT, "+%lu ms: player %.0f %.0f %.0f HP %llu / %llu, boss %.0f %.0f %.0f action 0x%X, %.1f m", now - g_tr.tCmd, p[0], p[1], p[2], c, m, b[0], b[1], b[2], act, d);
}
// game thread: a cleared run (rush_flow_calc.h RushClearStep). 2.0.16-test10: the player stays in the arena; after the kill and the
// card, the Boss Match / Training Return object (training_gate.h GateSpawn: the game's clear gadget) is placed, exactly as a Boss Match
// session does. The rush session becomes a finished Boss Match session (g_rf.session = 0), so GateTick's zone, the gate page (Mod menu /
// Return to where I was / Fight again) and the MissionRequestReturn diversion all run as after a Boss Match win. No practice state, no
// boss, no teleport. Leaving (Return to where I was / a new run's travel) stops the session: GateTick clears the gate then.
static void RushClearTick(DWORD now) {
    const int st = RushClearStep(g_rf.clearAt, now, g_home.valid, g_rh.active || g_rh.want);
    if (st == RCR_WAIT) return;
    g_rf.clearAt = 0;
    if (st == RCR_DROP) { Log("RUSH cleared: no Return object (%s): the player stays here", !g_home.valid ? "no stored spot" : "a return is already running"); return; }
    { uint64_t c = 0, m = 0; if (PlayerHp(&c, &m) && c < m) PlayerRecoverFull(); }
    if (!g_tr.active) { Log("RUSH cleared: no session any more, no Return object"); return; }
    g_rf.session = 0;  // the run is over: from here a finished Boss Match session (GateTick no longer skips it)
    g_tr.tWin = 0;     // and no 'respawn on win' (TrainTick): no boss comes back unless the player picks Fight again
    const int ok = GateRushCleared(now);
    Log("RUSH cleared: the player stays in the arena (world 0x%02X); Return object %s (tap A at it: the gate page, its Mod menu row opens the menus)",
        CurWorld(), ok ? "placed" : "NOT placed (GateSpawn failed)");
}
static void RushFlowTick(void) {
    if (g_rf.gateWorld && GameState() && GameState()[2]) { Log("RUSH: post-clear Return object gone (load)"); g_rf.gateWorld = 0; }
    TpRushSuppressTick();  // the run's arena keeps its native boss deleted: the Trips tool (trips_rush.h)
    RushTraceFightTick(GetTickCount());
    RushDefeatTick(GetTickCount());
    RushClearTick(GetTickCount());
}
// Boss Rush's trips are the Trips tool's ("trips" service rush_fight / travel / counter / flow_end, tools/trips/trips_rush.h). These
// exports stay one release as thin forwarders for an older Boss Rematch.
// Boss Rush, old entry (arena only, no boss): kept for an older Boss Rematch
N3T_API int Nioh3Training_RushTravel(uint32_t arenaMission) { return g_tv ? g_tv->RushTravel(arenaMission, 0) : 0; }
// Boss Rush: the run's arena travel with its first boss placed there on arrival, under the travel's own loading screen + fade (one load,
// as Boss Matches' cross-world Fight now): RushTravelArrive -> RushSwapImpl. 1 = started / pending.
N3T_API int Nioh3Training_RushTravelFight(uint32_t arenaMission, uint32_t bossMission) { return g_tv ? g_tv->RushTravel(arenaMission, bossMission) : 0; }
// Boss Rush: rush sessions started so far (Boss Rematch: the boss of a travel-with-boss started) and first bosses refused on arrival
N3T_API int Nioh3Training_RushSessions(void) { return (int)g_rf.sessions; }
N3T_API int Nioh3Training_RushTravelRefused(void) { return g_tv ? g_tv->Counter(N3TRIPS_CN_TRAVEL_REF) : 0; }
// Boss Rush: player losses in rush fights so far (Boss Rematch watches it change: the run ends with a death)
N3T_API int Nioh3Training_RushLosses(void) { return (int)g_rf.losses; }
// Boss Rush: the run ended. The tool clears the pending travel, the arena-boss suppression and the run's label, then calls this (host FlowEnd)
static void RushFlowEndHost(const char* b) {
    RushFlowClear(b);
    if (!strcmp(b, "Cleared")) {  // 2.0.16-test10: the player stays; the Return object is placed after the kill and the card (RushClearTick)
        g_rf.clearAt = GetTickCount() | 1;
        Log("RUSH cleared: Return object in %d ms (stored spot %d), the player stays in the arena", RUSH_CLEAR_SHOW_MS, g_home.valid);
    }
}
N3T_API void Nioh3Training_RushFlowEnd(const char* why) {
    if (g_tv) { g_tv->RushFlowEnd(why); return; }  // the tool calls RushFlowEndHost
    char b[80]; snprintf(b, sizeof b, "%s", why ? why : "run ended");
    RushFlowEndHost(b);
}
