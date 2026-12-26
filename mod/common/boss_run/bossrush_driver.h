// bossrush_driver.h - Boss Rush driver (Boss Rush worker, ~33 ms): every boss in the run's one arena: the trip there (the Trips tool's
// Fight now with no boss, Post kReqFight + g_arenaOnlyRow; else its travel, Post kReqRushTravel: no boss, no session), then the boss there
// (Post kReqHere: the Trips tool's in-place swap, or the Bosses tool's summon) once the player is verified in that arena (the arena's own
// boss, player not there yet: its Fight now). A failure is retried once, then the run ends; no other arena. Only when the gates are clear
// (the summon: RushHereGate); never writes game memory.
// Wins: the Bosses tool's boss-mode win / our summon's death (FightNow, bossrush_fight_calc.h) or the Trips tool's "swapped boss dead" bit;
// deaths: the Bosses tool's player-died counter or the Trips tool's rush-fight losses (beaten in a rush fight, no retry); a death ends the run.
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (with the other bossrush_*.h, before menu/boss_rush_menu.h).
// ---- the driver (UI worker) ----
brush::GateWait g_rushGate;  // the gate the queued boss waits on (logged once per reason; held too long = the run ends)
// the trip to the run's arena
brush::Trip g_rushTrip;
int g_rushArenaFailIdx = -1, g_rushArenaFails = 0;  // failed attempts (trip / location / summon) for run index g_rushArenaFailIdx
char g_rushArenaWhy[120] = "";                      // the last failure
uint32_t g_rushTripRefusals0 = 0;
bool g_rushTripLeft = false;  // Fight now left its "in the arena" state after the trip was posted (so a stale pass is not the arrival)
brush::TripKind g_rushTripKind = brush::kTripNone;  // the trip in flight
uint32_t g_rushTripArrivals0 = 0;                  // the Trips tool's ARRIVALS counter when the trip was posted
bool g_rushTravelFight = false;                     // the current boss was posted as the Trips tool's travel with its boss (one load)
int g_rushSessions0 = 0, g_rushTravelRefused0 = 0;  // the Trips tool's rush sessions / refused first bosses when that trip was posted
brush::FightSignals g_fight;  // this tick's fight signals (FightNow)
brush::EndScene g_rushScene;  // the run's end: the card, and "Fight again" at the Return object restarts the run (bossrush_end_calc.h)
brush::LeftWatch g_rushLeft;
int g_rushLastArena = -1;     // the arena of the run that ended
bool RushAgainHas() { return N3_SVC_HAS(g_trips, N3TripsApi, again_take) && g_trips->again_offer && g_trips->again_take; }
brush::EndNow RushEndNow() {
    N3World w;
    N3WorldRead(&w);
    brush::EndNow n;
    n.posted = FightsStarted(); n.fights = g_fight.fights; n.bossActive = g_fight.active; n.trips = ReturnInfo();
    n.loading = w.loading != 0; n.player = w.player != 0;
    return n;
}
// something new began: the card goes at once and does not come back, "Fight again" is Boss Matches' own again
void RushSceneClose(const char* why) {
    if (g_rushEndCard.open || g_rushSummaryUntil) Log(BR_LOG ": end card closed (%s)", why);
    g_rushScene.open = false;
    g_rushEndCard.open = false;
    g_rushSummaryUntil = 0;
    if (RushAgainHas()) g_trips->again_offer(BR_ID, 0);
    RushGateDrop();
}
bool RushAgain();  // menu/boss_rush_menu.h
void RushEnd(brush::Outcome o, const char* why) {
    const uint64_t now = Ms();
    brush::Finish(g_rush, o, now, why);
    RushPickClose();
    RushModsSend(false, now);  // every end (cleared, died, ended, failed, title): stock at once
    g_rushWin.Disarm();
    g_rushWatch.store(false);
    g_rushTrip.on = false;
    g_rushTravelFight = false;
    g_rushTravelBossRow.store(-1);
    g_rushGate.Reset();
    g_rushArenaRow.store(-1);
    g_rushArenaAnyMission.store(false);
    if (g_rushRunArena >= 0) g_rushLastArena = g_rushRunArena;
    g_rushRunArena = -1;
    g_rushLeft = brush::LeftWatch{};
    TripsRefill(false);
    TripsFlowEnd(brush::OutcomeText(o));  // the Trips tool: no pending travel, the arena's native boss is not held any more
    if (g_summon && g_summon->despawn_owner) g_summon->despawn_owner(BR_ID, 1);  // a plain summon left standing
    g_rushSlot = 0;
    g_rushWait[0] = 0;
    // the HUD's end-of-run card (bossrush_hud.h): up until A / Enter, its timeout, or something new begins (EndScene)
    const int showMs = RushCardShowMs();
    brush::EndCardOpen(g_rushEndCard, now, showMs);
    N3CardPadsNew(&g_rushEndPads);
    g_rushSummaryUntil = brush::EndCardUntil(g_rushEndCard);
    brush::EndSceneOpen(g_rushScene, RushEndNow());
    Log(BR_LOG ": end card up for at most %d ms (A / Enter closes it after %d ms, a new fight, trip or load at once)", showMs, N3CARD_ARM_MS);
    char a[24];
    Log(BR_LOG ": %s - %s after %s, %d/%d bosses, difficulty %s", brush::OutcomeText(o), why ? why : "", brush::TimeText(g_rush.Elapsed(now), a, sizeof a),
        g_rush.Cleared(), g_rush.Total(), g_rush.diff.c_str());
    for (int i = 0; i < g_rush.Total(); ++i) {
        const brush::Entry& e = g_rush.e[(size_t)i];
        Log(BR_LOG ":   %2d. %-40s %s%s", i + 1, e.name.c_str(), e.cleared ? brush::TimeText(e.splitMs, a, sizeof a) : "-", e.cleared ? "" : e.deaths ? " (died)" : " (not cleared)");
    }
    if (o == brush::kDiedEnd) ToastF(cOrange, 10000, BR_NAME " (%s): %s after %s", g_rush.diff.c_str(), why ? why : "", brush::TimeText(g_rush.Elapsed(now), a, sizeof a));
    else ToastF(o == brush::kCleared ? cGreen : cOrange, 10000, BR_NAME " %s (%s): %d/%d in %s (%s)", brush::OutcomeText(o), g_rush.diff.c_str(), g_rush.Cleared(), g_rush.Total(),
           brush::TimeText(g_rush.Elapsed(now), a, sizeof a), why ? why : "");
}
const char* RushArenaName() { const int ar = RushRunArenaRow(); return ar >= 0 ? g_rows[(size_t)ar].name : "?"; }
void RushArenaFailsFor(int idx) { if (g_rushArenaFailIdx != idx) { g_rushArenaFailIdx = idx; g_rushArenaFails = 0; g_rushArenaWhy[0] = 0; } }
#if BR_CARDS
#include "bossrush_acts.h"
#endif
// one failed attempt for the current boss (trip, location, refused summon): retried once after delayMs, then the run ends with
// "Couldn't summon <boss> in <arena>'s arena (why)". true = the run ended.
bool RushArenaFail(brush::Run& r, uint64_t now, const char* why, uint64_t delayMs) {
    RushArenaFailsFor(r.cur);
    ++g_rushArenaFails;
    snprintf(g_rushArenaWhy, sizeof g_rushArenaWhy, "%s", why ? why : "?");
    const std::string& boss = r.e[(size_t)r.cur].name;
    Log(BR_LOG ": %s in %s's arena failed (attempt %d/%d): %s", boss.c_str(), RushArenaName(), g_rushArenaFails, brush::kArenaTries, g_rushArenaWhy);
    g_rushLastHere = false;
    g_rushTravelFight = false;
    r.phase = brush::kQueued;
    if (g_rushArenaFails >= brush::kArenaTries && RushActsBack(now, g_rushArenaWhy)) return false;
    if (g_rushArenaFails >= brush::kArenaTries) {
        const std::string msg = brush::SummonFailText(boss, RushArenaName(), g_rushArenaWhy);
        RushEnd(brush::kFailed, msg.c_str());
        return true;
    }
    ToastF(cOrange, 5000, BR_NAME ": %s in %s's arena: %s. Trying again.", boss.c_str(), RushArenaName(), g_rushArenaWhy);
    r.readyAt = now + delayMs;
    return false;
}
// the next step for the current boss (no side effects): the driver picks its gate with it
brush::ArenaStep RushNextStep() {
    const int row = RushRowById(g_rush.e[(size_t)g_rush.cur].id), ar = RushRunArenaRow();
    RushArenaFailsFor(g_rush.cur);
    return brush::NextArenaStep(g_rushArenaFails, !RushHereWhy(row), row == ar, g_rushInArena.load() == 1, ar >= 0 && !RushArenaPickWhy(ar));
}
// Post the current boss in the run's arena: the in-place swap / summon with the player verified there, the arena's own boss by its Fight now
// (it lands there), or first the trip there. 1 = the boss was requested, 2 = the trip was requested, 3 = blocked (why: one failed
// attempt), 0 + why = the run cannot go on.
int RushPostCurrent(char* why, size_t n) {
    brush::Entry& e = g_rush.e[(size_t)g_rush.cur];
    const int row = RushRowById(e.id);  // the catalogue is fixed for the session; the id is re-checked all the same
    if (const char* w = RushRowWhy(row)) { snprintf(why, n, "%s: %s", e.name.c_str(), w); return 0; }
    e.row = row;
    const int ar = RushRunArenaRow();
    if (ar < 0) { snprintf(why, n, "the run's arena (%s) is not in the boss catalogue", RushArenaPickName(g_rushCfg.arenaBoss)); return 0; }
    RushArenaFailsFor(g_rush.cur);
    g_arenaOnlyRow.store(-1);
    g_rushRefusals0 = g_refusals.load();
    g_rushStarts0 = FightsStarted();
    g_rushSessions0 = TripsSessions();
    g_rushFights0 = (uint32_t)g_fight.fights;
    const char* sumWhy = RushHereWhy(row);
    // one load: the Trips tool's travel places this boss on arrival when it can (brush::PickTripEx); else the arena-only trip, then the summon
    const bool carries = row != ar && !sumWhy && RushTravelFightSupported();
    const brush::TripKind trip = brush::PickTripEx(!RushArenaWhy(ar), !RushTrainTripWhy(ar), carries);
    const char* tripWhy = trip != brush::kTripNone ? nullptr : RushTrainTripWhy(ar);
    const brush::ArenaStep step = brush::NextArenaStep(g_rushArenaFails, !sumWhy, row == ar, g_rushInArena.load() == 1, !tripWhy);
    if (step == brush::kStepFail) {
        snprintf(why, n, "%s", brush::SummonFailText(e.name, g_rows[(size_t)ar].name, g_rushArenaFails ? g_rushArenaWhy : tripWhy).c_str());
        return 0;
    }
    if (step == brush::kStepBlocked) { snprintf(why, n, "%s", sumWhy ? sumWhy : "the Bosses tool cannot summon it"); return 3; }
    if (step == brush::kStepTravel && brush::TripWithBoss(trip, carries)) {
        g_rushArenaAnyMission.store(true);  // the Trips tool's travel keeps the running mission: the position decides
        g_rushTravelBossRow.store(row);
        g_rushTravelRefused0 = TripsTravelRefused();
        TripLabelRush(row, ar, g_rush.label, g_rush.cur, g_rush.Total());  // the loading screen: "Loading Boss Rush: <run>", "Arena: <arena>"
        if (!Post(kReqRushTravel, ar, BR_NAME " (to the run's arena with its boss, the Trips tool's travel)")) {
            g_rushTravelBossRow.store(-1);
            snprintf(why, n, "%s: trip request refused", g_rows[(size_t)ar].name);
            return 0;
        }
        g_rushTravelFight = true;
        g_rushLastHere = true;
        g_rushWin.Arm(g_fight.ends);
        Log(BR_LOG " TRACE: %s posted as the trip to %s's arena with the boss placed on arrival (one load; sessions %d, refused %d)", e.name.c_str(),
            g_rows[(size_t)ar].name, g_rushSessions0, g_rushTravelRefused0);
        return 4;
    }
    if (step == brush::kStepTravel) {
        g_rushTripKind = trip;
        if (trip == brush::kTripNoBoss) {
            g_arenaOnlyRow.store(ar);  // the menu's 'Train in this arena' trip: Fight now with no boss
            g_rushArenaAnyMission.store(false);
        } else {
            g_rushArenaAnyMission.store(true);  // the Trips tool's travel keeps the running mission: the position decides
        }
        TripLabelRush(-1, ar, g_rush.label, g_rush.cur, g_rush.Total());  // the trip's loading screen is the run's, not the tool's
        // no boss either way: Boss Matches' 'Train in this arena' mission trip, or Training's rush travel (its loading screen, fade, warp or
        // world switch, arena hold and settle; no Training session, no arena boss, the arena's own boss held deleted)
        const bool posted = trip == brush::kTripNoBoss ? Post(kReqFight, ar, BR_NAME " (to the run's arena, no boss)")
                                                        : Post(kReqRushTravel, ar, BR_NAME " (to the run's arena, the Trips tool's travel)");
        if (!posted) {
            g_arenaOnlyRow.store(-1);
            snprintf(why, n, "%s: trip request refused", g_rows[(size_t)ar].name);
            return 0;
        }
        g_rushTrip.Start(Ms(), trip == brush::kTripNoBoss ? brush::kMismatchMs : brush::kTrainTripMismatchMs);
        g_rushTripRefusals0 = g_refusals.load();
        g_rushTripArrivals0 = TripsCounter(N3TRIPS_CN_ARRIVALS);
        g_rushTripLeft = false;
        return 2;
    }
    const uint32_t kind = step == brush::kStepSummon ? kReqHere : kReqFight;
    g_rushLastHere = kind == kReqHere;
    TripLabelRush(row, ar, g_rush.label, g_rush.cur, g_rush.Total());  // boss k of N: "Boss Rush: <run> (k/N)", "<boss> - Arena: <arena>"
    if (!Post(kind, row, BR_NAME)) { snprintf(why, n, "%s: request refused", e.name.c_str()); return 0; }
    g_rushWin.Arm(g_fight.ends);
    return 1;
}
// Training still fades the last fight out (it reports that as a running trip; a menu's prewarm is none)
bool RushStillEnding() {
    const int ri = ReturnInfo();
    if (ri <= 0 || !(ri & (N3TRIPS_ST_RUNNING | N3TRIPS_ST_RETURNING))) return false;
    return !(N3_SVC_HAS(g_trips, N3TripsApi, prewarm_pending) && g_trips->prewarm_pending && g_trips->prewarm_pending());
}
// follow the trip to the run's arena; arrived = the next post summons there; refused / ended elsewhere / timed out = one failed attempt
void RushTripTick(brush::Run& r, uint64_t now) {
    // done = the trip finished (in the arena or not): the Trips tool placed the player and released control (ARRIVALS grew) and nothing
    // of it is still queued or running, the player loaded
    const int ri = ReturnInfo();
    if (ri > 0 && (ri & (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING))) g_rushTripLeft = true;
    N3World w;
    N3WorldRead(&w);
    const bool done = TripsCounter(N3TRIPS_CN_ARRIVALS) != g_rushTripArrivals0 && ri >= 0 && !(ri & (N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING)) && w.player && !w.loading;
    const brush::TripResult t = g_rushTrip.Step(g_refusals.load() != g_rushTripRefusals0, g_rushInArena.load() == 1, done, now);
    if (t == brush::kTripWait) { snprintf(g_rushWait, sizeof g_rushWait, "travelling to %.60s's arena", RushArenaName()); return; }
    g_rushWait[0] = 0;
    Log(BR_LOG ": trip to %s's arena: %s", RushArenaName(), brush::TripText(t));
    if (t == brush::kTripArrived) { r.readyAt = now; return; }
    RushArenaFail(r, now, brush::TripText(t), 0);
}
void RushTickImpl() {
    const uint64_t now = Ms();
    RushLoad();
    RushHudPartTick();
    TripsRefusalTick();
    g_fight = FightNow();
    brush::Run& r = g_rush;
    {   // trace: every run phase / boss change (logged on the tick after it happened, <= 33 ms)
        static int pPhase = -1, pCur = -1;
        if ((int)r.phase != pPhase || r.cur != pCur) {
            Log(BR_LOG " TRACE: phase %s -> %s, boss %d/%d %s, ReturnInfo %d, in the run's arena %d, wait '%s'", brush::PhaseName(pPhase), brush::PhaseName(r.phase), r.cur + 1, r.Total(),
                r.cur >= 0 && r.cur < r.Total() ? r.e[(size_t)r.cur].name.c_str() : "-", ReturnInfo(), g_rushInArena.load(), g_rushWait);
            pPhase = (int)r.phase; pCur = r.cur;
        }
    }
    N3SessionHold(g_core, BR_ID, r.Active() || g_rushScene.open);  // the Trips tool's "session": nobody adds enemies to a run
    if (!r.Active()) {
        g_rushWatch.store(false); g_rushArenaRow.store(-1); RushModsSend(false, now);
        if (r.phase != brush::kDone) g_rushScene.open = false;
        if (g_rushScene.open) {
            if (const char* why = brush::EndSceneStep(g_rushScene, RushEndNow(), now)) RushSceneClose(why);
            else RushGateHold();  // the Return object is Boss Rush's as long as the end of its run is on
            if (g_rushScene.open && RushAgainHas()) {
                g_trips->again_offer(BR_ID, 1);  // renewed every tick: it ends by itself with Boss Rush
                if (g_trips->again_take(BR_ID) && RushAgain()) { RushPublish(now); return; }
            }
        }
        ToolsHold(r.phase == brush::kDone && (g_rushEndCard.open || g_rushScene.open));  // referenced while a run or its end is up (they see the next fight)
        if (r.phase == brush::kDone && g_rushEndCard.open) {  // 2.0.16-test11: Style Meter's result card rule (shared/result_card.h)
            // the card is drawn only with the HUD on and the overlay there: otherwise it is not up and must not hold Style Meter's card
            const bool drawn = g_rushCfg.hud && RushCardOk();
            const bool canPress = drawn && RushCardCanPress();
            // A and the D-pad are the card's until a new fight begins (common/card_fight.h)
            const uint16_t pad = RushCardPad(N3CardPadsTick(&g_rushEndPads, BR_ID, (double)now, g_rushEndCard.st.t0, !g_rushEndCard.st.closed, canPress, 0));
            if (const char* w = N3CardPadsSay(&g_rushEndPads)) Log(BR_LOG ": A and the D-pad go back to the game (%s); the end card stays, A still closes it", w);
            const bool armed = canPress && !g_rushEndCard.st.closed && (double)now - g_rushEndCard.st.t0 >= N3CARD_ARM_MS;
            if (brush::EndCardTick(g_rushEndCard, now, canPress, armed && N3CardConfirmDown(pad)))
                Log(BR_LOG ": end card closed by the player (confirm) after %llu ms", (unsigned long long)(now - (uint64_t)g_rushEndCard.st.t0));
            if (const char* w = N3InputWhy()) Log(BR_LOG ": %s", w);
            if (!drawn && g_rushEndCard.open) { g_rushEndCard.open = false; Log(BR_LOG ": end card not drawn (HUD %s, overlay card %s): closed", g_rushCfg.hud ? "on" : "off", RushCardOk() ? "there" : "missing"); }
            g_rushSummaryUntil = brush::EndCardUntil(g_rushEndCard);
            if (!g_rushEndCard.open) Log(BR_LOG ": end card gone (%s): Style Meter's held result card may show now", g_rushEndCard.st.closed ? "confirmed" : drawn ? "timed out" : "not drawn");
        } else RushCardPadOff();
        RushPublish(now); return;
    }
    if (const int cd = CantDieGet(); brush::NoteInfHp(r, cd))  // the end card says when the run had infinite health / can't die on
        Log(BR_LOG ": player %s during the run (ctx assist.cant_die %d): a death cannot end it while on; the end card says so", cd == 1 ? "Infinite health ON" : "Can't die ON", cd);
    RushCardPadOff();
    ToolsHold(true);
    g_rushArenaRow.store(RushRunArenaRow());  // RushArenaTick samples "in the run's arena" for it
    RushModsSend(true, now);  // the current boss's modifiers (momentum by index), refreshed every second
    const int ri = ReturnInfo();  // the Trips tool's in-place swap: N3TRIPS_ST_BOSS_DEAD = the swapped-in boss is dead
    const bool retWon = ri > 0 && (ri & 2) && !(g_rushRetPrev & 2);
    const bool returning = ri > 0 && (ri & N3TRIPS_ST_RETURNING) && !(g_rushRetPrev & N3TRIPS_ST_RETURNING);
    g_rushRetPrev = ri > 0 ? ri : 0;
    N3World s;
    N3WorldRead(&s);
    if (g_rushTitle.StepSnap(true, s.player != 0, s.gm != 0, s.loading != 0, now)) { RushEnd(brush::kAborted, "returned to the title"); RushPublish(now); return; }
    if (returning) { RushEnd(brush::kAborted, "you returned to where you were"); RushPublish(now); return; }
    const bool tripBusy = RushTripBusy();
    if (g_rushLeft.Step((r.phase == brush::kFighting || (r.phase == brush::kQueued && r.cur > 0)) && !g_rushTrip.on && !tripBusy, s.loading != 0, s.player != 0, g_rushInArena.load() == 1, now)) {
        RushEnd(brush::kAborted, "you left the arena"); RushPublish(now); return;
    }
    // a death always ends the run, before anything else this tick (a win settling at the same time does not count). The run is
    // finished from here on, so the game's retry / Training's auto-retry that follows is just a fight outside the run.
    // the Trips tool's rush fight: a beaten player (its lethal-hit floor keeps the native DEAD status off) ends the fight with no retry
    const int losses = TripsLosses();
    const bool lost = losses != g_rushLossSeen;
    g_rushLossSeen = losses;
    if (lost) Log(BR_LOG ": the Trips tool reports the player beaten in the rush fight (loss #%d)", losses);
    // the Bosses tool's player alive -> dead edge (counted only while a boss is starting / fighting: the run's watch window)
    const uint32_t d = PlayerDeaths();
    if (!g_rushWatch.load() && !lost) g_rushDeathSeen = d;
    if (g_rushDeathSeen != d || lost) {
        Log(BR_LOG " TRACE: death inputs: rush losses %d (%s), player deaths %u (seen %u), phase %s", losses, lost ? "new" : "unchanged", d, g_rushDeathSeen, brush::PhaseName(r.phase));
        g_rushDeathSeen = d;
        if (brush::Died(r, now)) { RushPickDied(r.cur); g_rushWatch.store(false); RushEnd(brush::kDiedEnd, r.why); RushPublish(now); return; }
    }
    RushActsTick(now);
    if (RushPickHold(now)) { g_rushWatch.store(false); RushPublish(now); return; }  // a card first (bossrush_picks.h)
    if (r.phase == brush::kQueued) {
        if (g_rushTrip.on) RushTripTick(r, now);
        else if (brush::WantPost(r, now)) {
            // the summon (Training's, in place) has its own gate: the run's arena is often inside a replay mission or holds Training's idle boss
            const char* gate = RushNextStep() == brush::kStepSummon ? RushHereGate() : Gates(0);
            if (!gate && !r.cur && RushStillEnding()) gate = "the last fight is still being cleared away";
            bool changed = false;
            if (g_rushGate.Step(gate, now, &changed, s.paused != 0)) {
                char why[200];
                snprintf(why, sizeof why, "%s", brush::SummonFailText(r.e[(size_t)r.cur].name, RushArenaName(), gate).c_str());
                Log(BR_LOG ": %s held for %llu s", gate, (unsigned long long)(brush::kGateWaitMaxMs / 1000));
                RushEnd(brush::kFailed, why); RushPublish(now); return;
            }
            if (changed) Log(BR_LOG ": %d/%d %s waits: %s", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str(), gate);
            if (gate) snprintf(g_rushWait, sizeof g_rushWait, "%s", gate);
            else {
                char why[160];
                g_rushWait[0] = 0;
                const int rc = RushPostCurrent(why, sizeof why);
                if (!rc) { if (!RushActsBack(now, why)) RushEnd(brush::kFailed, why); RushPublish(now); return; }
                if (rc == 3) { if (RushArenaFail(r, now, why, 3000)) { RushPublish(now); return; } }
                else if (rc == 2) Log(BR_LOG ": %d/%d %s: travelling to the run's arena first", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str());
                else if (rc == 4) {
                    brush::Posted(r, now);
                    Log(BR_LOG ": %d/%d %s requested (trip to the run's arena, the boss placed there on arrival: one load)", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str());
                }
                else {
                    brush::Posted(r, now);
                    Log(BR_LOG ": %d/%d %s requested (%s)", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str(), g_rushLastHere ? "summon in the run's arena" : "Fight now");
                }
            }
        }
    } else if (r.phase == brush::kStarting) {
        if (g_refusals.load() != g_rushRefusals0) {  // the summon (or the arena boss's Fight now) was refused: retried once, then the run ends
            char why[120];
            AcquireSRWLockShared(&g_lock);
            snprintf(why, sizeof why, "%s", g_last);
            ReleaseSRWLockShared(&g_lock);
            if (RushArenaFail(r, now, why, 2000)) { RushPublish(now); return; }
        }
        const bool began = brush::FightBegan((uint32_t)g_fight.fights != g_rushFights0, TripsSessions() != g_rushSessions0, FightsStarted() != g_rushStarts0, tripBusy);
        const brush::TravelFightState tf = g_rushTravelFight ? brush::TravelFightStep(g_rushSessions0, TripsSessions(), g_rushTravelRefused0, TripsTravelRefused(), began)
                                                             : began ? brush::kTfStarted : brush::kTfWait;
        if (tf == brush::kTfRefused) {
            g_rushTravelFight = false;
            Log(BR_LOG " TRACE: the Trips tool placed the arena only (the boss was refused on arrival): one failed attempt, the retry summons in place");
            if (RushArenaFail(r, now, "the boss was refused on arrival in the run's arena", 2000)) { RushPublish(now); return; }
        } else if (tf == brush::kTfStarted) {
            brush::Started(r);
            g_rushWin.Arm(g_fight.ends);  // the last fight's boss mode can end while the trip clears it away: no win
            Log(BR_LOG ": %s started%s", r.e[(size_t)r.cur].name.c_str(), g_rushTravelFight ? " (placed on the trip's arrival)" : "");
            g_rushTravelFight = false;
        }
        else if (brush::StartTimedOut(r, now, tripBusy)) { if (!RushActsBack(now, "no fight there in time")) RushEnd(brush::kFailed, "the boss did not start in time"); RushPublish(now); return; }
    }
    if (r.phase == brush::kFighting) {
        const bool hold = false;  // a multi-boss roster: the Bosses tool's BOSSMODE_END comes only once every row is dead (no Training lookup)
        const bool winStep = g_rushWin.Step(g_fight.ends, g_fight.fights, g_fight.active, now, brush::kWinSettleMs, hold);
        if (winStep || retWon) {
            Log(BR_LOG " TRACE: win inputs: fight end settled %d, the Trips tool's 'boss defeated' bit %d (state %d)", winStep, retWon, ri);
            char a[24];
            const std::string name = r.e[(size_t)r.cur].name;
            g_rushWin.Disarm();
            const int fight = r.cur;
            brush::Won(r, now);
            RushPickWon(fight, r.e[(size_t)fight].splitMs);
            Log(BR_LOG ": %s defeated (%s, split %s)", name.c_str(), retWon ? "the Trips tool: boss defeated" : "boss fight end", brush::TimeText(r.e[(size_t)(r.phase == brush::kDone ? r.cur : r.cur - 1)].splitMs, a, sizeof a));
            if (r.phase == brush::kDone) { RushEnd(brush::kCleared, "every boss defeated"); RushPublish(now); return; }
            ToastF(cGreen, 5000, BR_NAME " %d/%d: %s defeated. Next: %s", r.cur, r.Total(), name.c_str(), r.e[(size_t)r.cur].name.c_str());
        }
    }
    g_rushWatch.store(r.phase == brush::kStarting || r.phase == brush::kFighting);
    RushPublish(now);
}

