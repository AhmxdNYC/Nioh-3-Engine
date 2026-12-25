// trips_rush.h - Boss Rush's trips (C1 slice 2): the run's arena travel (with its first boss placed on arrival under the same cover)
// and the run's next boss in the run's arena (the in-place swap with Fight now's transition). MOVED from Training (pre-move lines):
//   training_session.h:499-507   SwapGate (pure game reads; [ArenaSwap] CrossWorldEarly / the DarkRealm switch through the host)
//   training_fightnow.h:28-38    RushTravelPlace;  :112-135 RushSwapImpl;  :65-83 FightNowImpl's travel arrival -> TpTravelArrival
//   training_rush_flow.h:76-81   RushSuppressSet;  :129 RushFlowTick's arena-boss suppression -> TpRushSuppressTick
//   training_rush_flow.h:136-173 RushTravelImpl and the bodies of Nioh3Training_RushTravel / _RushTravelFight / _RushTravelRefused /
//                                _RushFlowEnd (with RushFlowClear's trip part)
//   training_pipes.h:29-48       Nioh3Training_RushFight's body -> TpRushFight
// Training's rush SESSION (sessionNext / session / losses / defeat / the clear's Return object / the RUSHTRACE timeline) stays in Training:
// the host's RushSessionNext / FlowEnd / TraceBegin / TraceOn / CoverStep. Training-only calls are host hooks (trips_host.h, "host edit").
#pragma once
#define RushTravelArrive TpTravelArrive  // rush_flow_calc.h's names for the moved lines (trips_calc.h)
#define RUSH_ARRIVE_NONE TP_ARRIVE_NONE
#define RUSH_ARRIVE_ARENA_ONLY TP_ARRIVE_ARENA_ONLY
#define RUSH_ARRIVE_WITH_BOSS TP_ARRIVE_WITH_BOSS
// The trip part of Training's g_rf (training_spawn.h; same field names): travel = the arena row (mission) the pending Boss Rush trip goes
// to; travelBoss = the boss placed there on arrival under the travel's own cover; the run's arena keeps its native boss deleted (suppress*).
static struct { volatile LONG travelRefused, ended; uint32_t travel, travelBoss, suppressPl, suppressChr; int suppressWorld; char suppressId[16]; } g_rf;
// ---- training_session.h:499-507
static const char* SwapGate(const ArenaRow* r) {
    const uint8_t* st = GameState();
    if (!st) return "game state unreadable";
    if (st[2] && !(g_cfg_xearly && g_xw_busy)) return "a load is running";
    if (!PlayerChar()) return "no player";
    if (CurWorld() != r->world) return "boss is in another world";
    if (StageState() != 5) return "stage streamer not ready";
    return 0;
}
// ---- training_fightnow.h:28-38
static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission);
// Boss Rush arena travel: Fight now's arena warp + hold + settle (StartArenaEx), with no boss: no boss resources, no CreateDynamic, no
// arena session (no Practice, NoDeath, retry or Return gate). The arena's own native placement is deleted if its trigger makes it.
static int RushTravelPlace(ArenaRow* ra) {
    StopSession("Boss Rush: travel to the run's arena");  // host edit: if (g_tr.active) TrainStop(...)
    TripReset();  // host edit: memset(&g_fb, ...); memset(&g_np, ...)
    g_ar_bgm = 0;
    Log("RUSH travel %s (%s): player to the arena start %.0f %.0f %.0f, no boss (Boss Rush)", ra->id, ra->name, ra->p[0], ra->p[1], ra->p[2]);
    return StartArenaEx(ra->chr, ra->p, ra->b, ra->p[3] + 180.0f, ra->placement, 1);
}
// ---- training_fightnow.h:108-135
// Boss Rush: the run's next boss in the run's arena, the same in-place arena swap as Fight now (FightNowPlace: player at the arena's
// start pose, the boss at the arena's boss spot, arena session, retry in the arena), with the boss's own character, placement and music.
// A boss Training has no single character for (a multi-boss roster) or no arena row: Training's summon where the player stands (TrainStart),
// which the Boss Rush driver used for every boss before. Called under the same fade / entry loading screen as Fight now (RushFightEntry).
static int RushSwapImpl(uint32_t bossMission, uint32_t arenaMission) {
    WavesFightReset();
    ArenaRow* rb = FindRow(bossMission);
    ArenaRow* ra = FindRow(arenaMission);
    const int roster = rb ? RosterMulti(rb) : 0;  // host edit: const FallbackRoster* roster = rb ? FallbackRosterFind(rb->id) : 0
    if (!ra || !rb || !rb->chr || roster) {
        Log("RUSH boss 0x%X in arena 0x%X: %s, Training's summon here", bossMission, arenaMission, !ra ? "no arena row" : !rb ? "no boss row" : "a multi-boss roster");
        RushSessionNext(1);  // a rush session: no retry / warp / Return gate (host edit: g_rf.sessionNext = 1)
        const int ok = Nioh3Training_Summon(bossMission);
        RushSessionNext(0);  // host edit: g_rf.sessionNext = 0
        return ok;
    }
    if (SwapGate(ra)) { Log("RUSH %s in %s's arena: refused (%s)", rb->id, ra->id, SwapGate(ra)); return 0; }
    TripReset();  // host edit: memset(&g_fb, ...); memset(&g_np, ...)
    static ArenaRow c;  // the arena's poses, the boss's identity
    c = *ra; c.chr = rb->chr; c.placement = rb->placement; c.bgm = rb->bgm; c.mission = rb->mission;
    snprintf(c.id, sizeof c.id, "%s", rb->id); snprintf(c.name, sizeof c.name, "%s", rb->name);
    Log("RUSH %s (%s) in %s's arena (%s): arena swap in place (no mission load), world 0x%02X; rush session (no Practice, retry, warp or gate)", rb->id, rb->name, ra->id, ra->name, ra->world);
    g_tp_rush_place = bossMission != TP_BOSS;  // what carries over between the bosses is the run's: its start is filled up once (refill, asked by Boss Rush)
    RushSessionNext(1);  // host edit: g_rf.sessionNext = 1
    const int ok = FightNowPlace(&c);
    g_tp_rush_place = 0;
    RushSessionNext(0);  // host edit: g_rf.sessionNext = 0
    if (ok && !KeepGearTripOn()) KeepGearBegin(arenaMission, ra->world);  // the run's travel normally started the trip already
    return ok;
}
// ---- training_fightnow.h:65-83 (inside FightNowImpl; Training's FightNowImpl asks this at the same place through the view)
static int TpTravelArrival(uint32_t mission) {  // 1 / 0 = a Boss Rush travel landed (placed / refused); -1 = not a travel arrival
    {   // Boss Rush arena travel, in the arena's world now (directly, at black, or on the cross-world arrival): the player only, no boss
        ArenaRow* tr = FindRow(mission);
        const int arrive = tr ? RushTravelArrive(g_rf.travel, g_rf.travelBoss, tr->mission, CurWorld(), tr->world) : RUSH_ARRIVE_NONE;
        if (arrive != RUSH_ARRIVE_NONE) {
            const uint32_t boss = g_rf.travelBoss;
            float pp[4] = {0}; PlayerPos(pp);
            g_rf.travel = 0; g_rf.travelBoss = 0;
            RushTrace(RT_ARRIVED, "in %s's world 0x%02X, player at %.0f %.0f %.0f: %s", tr->id, tr->world, pp[0], pp[1], pp[2],
                      arrive == RUSH_ARRIVE_WITH_BOSS ? "placing the arena + first boss under this cover (one load)" : "placing the arena only");
            // 2.0.16-test2: the travel placed no boss, the first boss came 18 s later with its own loading screen + fade (a second load).
            // Now the first boss is placed here, under the travel's cover, exactly as Boss Matches' cross-world Fight now.
            if (arrive == RUSH_ARRIVE_WITH_BOSS) {
                if (RushSwapImpl(boss, tr->mission)) return 1;
                InterlockedIncrement(&g_rf.travelRefused);  // Boss Rematch: the boss did not start, one failed attempt (it summons in place next)
                RushTrace(RT_ARRIVED, "the first boss 0x%X was refused in %s's arena: arena only, Boss Rematch retries the boss in place", boss, tr->id);
            }
            return RushTravelPlace(tr);
        }
    }
    return -1;  // host edit: not a travel arrival (Training's FightNowImpl goes on)
}
// ---- training_rush_flow.h:76-81
static void RushSuppressSet(const ArenaRow* ra) {
    if (!ra || (g_rf.suppressPl == ra->placement && g_rf.suppressWorld == ra->world)) return;
    g_rf.suppressPl = ra->placement; g_rf.suppressChr = ra->chr; g_rf.suppressWorld = ra->world;
    snprintf(g_rf.suppressId, sizeof g_rf.suppressId, "%s", ra->id);
    Log("RUSH arena %s (%s): its native boss (placement %u chr %u) stays deleted while the run uses this arena", ra->id, ra->name, ra->placement, ra->chr);
}
// ---- training_rush_flow.h:129 (RushFlowTick: the run's arena keeps its native boss deleted; Training's RushFlowTick calls this)
static void TpRushSuppressTick(void) {
    __try {  // host edit: Training's pump handler cleared g_rf.suppressPl on a fault
    if (g_rf.suppressPl) ArenaNativeDuplicateOf(g_rf.suppressPl, g_rf.suppressChr, g_rf.suppressWorld, "RUSH arena boss");
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUSH arena boss suppression faulted %08lX, off", GetExceptionCode()); g_rf.suppressPl = 0; }
}
static volatile LONG g_tg_ended;  // trips_gate.h: the Return object after a run waits from here
// ---- training_rush_flow.h:134-158
// Boss Rush: the player to the run's arena with no boss: Fight now's entry (loading screen, fade, same-world warp or cross-world switch),
// then the arena warp + hold + settle with no boss (FightNowImpl -> RushTravelPlace). 1 = started / pending.
static int RushTravelImpl(uint32_t arenaMission, uint32_t bossMission) {
    if (!FightResolved()) return 0;
    if (TrDlcBlockMission(arenaMission)) { Log("RUSH travel 0x%X: refused (%s)", arenaMission, N3BlockWhy(TrDlcBlockMission(arenaMission))); return 0; }
    ArenaRow* ra = FindRow(arenaMission);
    if (!ra) { Log("RUSH travel 0x%X: no arena row", arenaMission); return 0; }
    if (CurWorld() == ra->world && SwapGate(ra)) { Log("RUSH travel %s: refused (%s)", ra->id, SwapGate(ra)); return 0; }
    if (g_fd.pend || XwActive()) { Log("RUSH travel %s: a switch is already running", ra->id); return 0; }  // host edit: g_xw.active
    ClearPicks();  // host edit: g_practice_next = 0; g_arena_only_next = 0; g_practice_arena_mission = 0;
    RushSuppressSet(ra);
    {   float p[4] = {0}; PlayerPos(p); char w[200];
        snprintf(w, sizeof w, "travel to %s (%s) %s, first boss 0x%X, from world 0x%02X at %.0f %.0f %.0f to world 0x%02X", ra->id, ra->name, CurWorld() == ra->world ? "same world" : "cross-world",
                 bossMission, CurWorld(), p[0], p[1], p[2], ra->world);
        RushTraceBegin(w); }
    g_rf.ended = 0; g_tg_ended = 0;
    g_rf.travel = ra->mission;
    g_rf.travelBoss = bossMission;
    SetPick(ra);  // host edit: g_pick = ra;
    TripOwnSet(bossMission == TP_BOSS ? N3TRIP_BOSS_MATCH : N3TRIP_BOSS_RUSH, bossMission, ra->mission, "Boss Rush travel");
    const int ok = FightNowEntry(ra->mission);
    if (!ok) { g_rf.travel = 0; g_rf.travelBoss = 0; }
    Log("RUSH travel %s (%s): %s%s -> %d", ra->id, ra->name, CurWorld() == ra->world ? "same world" : "cross-world switch", bossMission ? ", the first boss placed on arrival under the same cover" : "", ok);
    RushTrace(ok ? RT_WORLD_SWITCH : RT_ENDED, "Fight now entry -> %d", ok);
    return ok;
}
// ---- training_rush_flow.h:161-166 (Nioh3Training_RushTravelFight's body; Nioh3Training_RushTravel = this with no boss)
// Boss Rush: the run's arena travel with its first boss placed there on arrival, under the travel's own loading screen + fade (one load,
// as Boss Matches' cross-world Fight now): RushTravelArrive -> RushSwapImpl. 1 = started / pending.
static int TpRushTravelFight(uint32_t arenaMission, uint32_t bossMission) {  // host edit: was N3T_API int Nioh3Training_RushTravelFight
    if (bossMission && TrDlcBlockMission(bossMission)) { Log("RUSH boss 0x%X: refused (%s)", bossMission, N3BlockWhy(TrDlcBlockMission(bossMission))); return 0; }
    return RushTravelImpl(arenaMission, bossMission);
}
// ---- training_rush_flow.h:172-181 (Nioh3Training_RushFlowEnd's body + RushFlowClear's trip part :83/:86; the session part is the host's FlowEnd)
// Boss Rush: the run ended: no pending travel, the arena's native boss is not held any more
static int TpRunning(void);  // trips_svc.h
static void BossModeEnd(const char* why);  // trips_return.h
static void TpRushFlowEnd(const char* why) {  // host edit: was N3T_API void Nioh3Training_RushFlowEnd
    char b[80]; snprintf(b, sizeof b, "%s", why ? why : "run ended");
    if (g_rf.suppressPl || g_rf.travel) Log("RUSH flow over (%s): arena %s released", b, g_rf.suppressId[0] ? g_rf.suppressId : "-");  // RushFlowClear (host edit: why -> b)
    const int mid = TpEndMidTravel(g_rf.travel, TpRunning());
    if (mid) Log("RUSH flow over (%s) on the way: the trip lands without its boss", b);
    g_rf.travelBoss = 0; if (!mid) g_rf.travel = 0;
    InterlockedExchange(&g_rf.ended, !strcmp(b, "Cleared") ? 0 : 1);  // TpRushEndedTick
    g_tg_ended = (LONG)(GetTickCount() | 1);
    g_rf.suppressPl = g_rf.suppressChr = 0; g_rf.suppressWorld = 0; g_rf.suppressId[0] = 0;  // RushFlowClear's trip fields
    TripLabelForget(N3TRIP_BOSS_RUSH);  // the run's loading-screen label (k/N) never reaches a later trip
    FlowEnd(b);  // host edit: the session part (RushFlowClear's trace end + sessionNext, the clear's Return object) is Training's
}
// Game thread, after a run that was not cleared: a travel that never landed is forgotten, and with Training off the tool's own boss goes with its
// boss mode (Training clears its own session: RushEndTick). Waits for a running trip, a load and the game's own death.
static void TpRushEndedTick(void) {
    static DWORD idle;
    const uint8_t* st = GameState();
    if (!g_rf.ended) { idle = 0; return; }
    if (TpRunning() || !st || st[2] || !PlayerChar()) { idle = 0; return; }
    if (!idle) { idle = GetTickCount() | 1; return; }
    if (GetTickCount() - idle < 1500) return;
    InterlockedExchange(&g_rf.ended, 0);
    if (g_rf.travel) { Log("RUSH travel 0x%X never landed: forgotten", g_rf.travel); g_rf.travel = 0; }
    if (!g_th_on && g_tp_boss) { DespawnAll("the run is over"); BossModeEnd("the run is over"); }
}
// ---- training_pipes.h:26-48 (Nioh3Training_RushFight's body)
// Boss Rush (Boss Rematch): the run's next boss in the run's arena with Fight now's own same-world transition: the entry loading screen
// (EntryLsBegin), fade to black, the in-place arena swap at black (RushSwapImpl -> FightNowPlace), hold until the arena settled, fade in.
// Without the fade overlay: the entry loading screen and the swap at once (FightNowEntry's own fallback). 1 = started / pending.
static int TpRushFight(uint32_t bossMission, uint32_t arenaMission) {  // host edit: was N3T_API int Nioh3Training_RushFight
    if (!FightResolved()) return 0;
    if (TrDlcBlockMission(bossMission)) { Log("RUSH boss 0x%X: refused (%s)", bossMission, N3BlockWhy(TrDlcBlockMission(bossMission))); return 0; }
    ArenaRow* rb = FindRow(bossMission);
    ArenaRow* ra = FindRow(arenaMission);
    if (ra && SwapGate(ra)) { Log("RUSH boss 0x%X in %s's arena: refused (%s)", bossMission, ra->id, SwapGate(ra)); return 0; }
    g_rf.ended = 0; g_tg_ended = 0;
    EntryAbort();  // as Fight now: a new pick supersedes any pending warp / fallback (host edit: g_en.active = 0)
    RushSuppressSet(ra);  // (above, was training_rush_flow.h): the arena's native boss stays deleted while the run uses it
    TripOwnSet(N3TRIP_BOSS_RUSH, bossMission, arenaMission, "Boss Rush fight");
    {   float p[4] = {0}; PlayerPos(p); char w[200];
        snprintf(w, sizeof w, "fight: boss 0x%X (%s) in arena 0x%X (%s), same-world swap, player at %.0f %.0f %.0f", bossMission, rb ? rb->name : "?", arenaMission, ra ? ra->id : "?", p[0], p[1], p[2]);
        RushTraceBegin(w); }
    TpCoverEnsure(1);  // audit #27: bind the cover now if the tick has not yet (never waits for the overlay)
    if (!g_cfg_fade || !g_fd_ok || g_xw_busy || g_fd.inside || !g_cfg_enable) {
        EntryLsBegin(rb ? rb : ra); int ok = RushSwapImpl(bossMission, arenaMission); if (!ok) EntryLs(0, "refused"); else g_el.tSwap = GetTickCount(); return ok;
    }
    if (g_fd.pend) return 0;  // a switch is already waiting for black
    EntryLsBegin(rb ? rb : ra);
    g_fd.pend = 1; g_fd.cross = 0; g_fd.mission = bossMission; g_fd.rushArena = arenaMission; g_fd.tPend = GetTickCount(); g_fd.phase = 0; FadeWant(1, "same-world switch (Boss Rush)");
    return 1;
}
