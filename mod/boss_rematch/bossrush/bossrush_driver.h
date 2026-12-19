// bossrush_driver.h - Boss Rush driver (UI worker, GateReqTick ~33 ms): every boss in the run's one arena: the trip there (Boss Matches'
// 'Train in this arena', Post kReqFight + g_arenaOnlyRow; else Training's rush travel, Post kReqRushTravel: no boss, no session), then Training's
// summon (Post kReqHere) once the player is verified in that arena (the arena's own boss, player not there yet: its Fight now). A failure
// is retried once, then the run ends; no other arena. Only when the gates are clear (the summon: RushHereGate); never writes game memory.
// Wins: BossBattleModeEnd (fight::g_ends) or Training's "boss defeated" bit; deaths: bossrush_game.h (game thread) or Training's rush-fight
// losses (Nioh3Training_RushLosses: beaten in a rush session, no retry); a death ends the run.
// Included by rematch.cpp inside its UI namespace (with the other bossrush_*.h, before menu/boss_rush_menu.h).
// ---- the driver (UI worker) ----
brush::GateWait g_rushGate;  // the gate the queued boss waits on (logged once per reason; held too long = the run ends)
// the trip to the run's arena
brush::Trip g_rushTrip;
int g_rushArenaFailIdx = -1, g_rushArenaFails = 0;  // failed attempts (trip / location / summon) for run index g_rushArenaFailIdx
char g_rushArenaWhy[120] = "";                      // the last failure
uint32_t g_rushTripRefusals0 = 0;
bool g_rushTripLeft = false;  // Fight now left its "in the arena" state after the trip was posted (so a stale pass is not the arrival)
brush::TripKind g_rushTripKind = brush::kTripNone;  // the trip in flight
uint32_t g_rushTripStarts0 = 0;                    // g_rushTravelPosted when Training's rush travel was posted
bool g_rushTravelFight = false;                     // the current boss was posted as Training's trip with its boss (one load)
int g_rushSessions0 = 0, g_rushTravelRefused0 = 0;  // Training's rush sessions / refused first bosses when that trip was posted
void RushEnd(brush::Outcome o, const char* why) {
    const uint64_t now = Ms();
    brush::Finish(g_rush, o, now, why);
    RushModsSend(false, now);  // every end (cleared, died, ended, failed, title): stock at once
    g_rushWin.Disarm();
    g_rushWatch.store(false);
    g_rushTrip.on = false;
    g_rushTravelFight = false;
    g_rushTravelBossRow.store(-1);
    g_rushGate.Reset();
    g_rushArenaRow.store(-1);
    g_rushArenaAnyMission.store(false);
    g_rushRunArena = -1;
    RushTrainingFlowEnd(brush::OutcomeText(o));  // Training: no pending travel, the arena's native boss is not held any more
    g_rushWait[0] = 0;
    // the HUD's end-of-run card (bossrush_hud.h): up until A / Enter (Style Meter's result card rule), or Style Meter's ResultShowMs
    const int showMs = RushCardShowMs();
    brush::EndCardOpen(g_rushEndCard, now, showMs);
    g_rushSummaryUntil = brush::EndCardUntil(g_rushEndCard);
    Log("BossRush: end card up until %s (Style Meter's result card rule: A / Enter after %d ms%s)", showMs > 0 ? "confirm or timeout" : "confirm",
        N3CARD_ARM_MS, showMs > 0 ? ", [StyleMeter] ResultShowMs" : "; [StyleMeter] ResultShowMs 0 = no timeout");
    char a[24];
    Log("BossRush: %s - %s after %s, %d/%d bosses, difficulty %s", brush::OutcomeText(o), why ? why : "", brush::TimeText(g_rush.Elapsed(now), a, sizeof a),
        g_rush.Cleared(), g_rush.Total(), g_rush.diff.c_str());
    for (int i = 0; i < g_rush.Total(); ++i) {
        const brush::Entry& e = g_rush.e[(size_t)i];
        Log("BossRush:   %2d. %-40s %s%s", i + 1, e.name.c_str(), e.cleared ? brush::TimeText(e.splitMs, a, sizeof a) : "-", e.cleared ? "" : e.deaths ? " (died)" : " (not cleared)");
    }
    if (o == brush::kDiedEnd) ToastF(cOrange, 10000, "Boss Rush (%s): %s after %s", g_rush.diff.c_str(), why ? why : "", brush::TimeText(g_rush.Elapsed(now), a, sizeof a));
    else ToastF(o == brush::kCleared ? cGreen : cOrange, 10000, "Boss Rush %s (%s): %d/%d in %s (%s)", brush::OutcomeText(o), g_rush.diff.c_str(), g_rush.Cleared(), g_rush.Total(),
           brush::TimeText(g_rush.Elapsed(now), a, sizeof a), why ? why : "");
}
const char* RushArenaName() { const int ar = RushRunArenaRow(); return ar >= 0 ? g_rows[(size_t)ar].name : "?"; }
void RushArenaFailsFor(int idx) { if (g_rushArenaFailIdx != idx) { g_rushArenaFailIdx = idx; g_rushArenaFails = 0; g_rushArenaWhy[0] = 0; } }
// one failed attempt for the current boss (trip, location, refused summon): retried once after delayMs, then the run ends with
// "Couldn't summon <boss> in <arena>'s arena (why)". true = the run ended.
bool RushArenaFail(brush::Run& r, uint64_t now, const char* why, uint64_t delayMs) {
    RushArenaFailsFor(r.cur);
    ++g_rushArenaFails;
    snprintf(g_rushArenaWhy, sizeof g_rushArenaWhy, "%s", why ? why : "?");
    const std::string& boss = r.e[(size_t)r.cur].name;
    Log("BossRush: %s in %s's arena failed (attempt %d/%d): %s", boss.c_str(), RushArenaName(), g_rushArenaFails, brush::kArenaTries, g_rushArenaWhy);
    g_rushLastHere = false;
    g_rushTravelFight = false;
    r.phase = brush::kQueued;
    if (g_rushArenaFails >= brush::kArenaTries) {
        const std::string msg = brush::SummonFailText(boss, RushArenaName(), g_rushArenaWhy);
        RushEnd(brush::kFailed, msg.c_str());
        return true;
    }
    ToastF(cOrange, 5000, "Boss Rush: %s in %s's arena: %s. Trying again.", boss.c_str(), RushArenaName(), g_rushArenaWhy);
    r.readyAt = now + delayMs;
    return false;
}
// the next step for the current boss (no side effects): the driver picks its gate with it
brush::ArenaStep RushNextStep() {
    const int row = RushRowById(g_rush.e[(size_t)g_rush.cur].id), ar = RushRunArenaRow();
    RushArenaFailsFor(g_rush.cur);
    return brush::NextArenaStep(g_rushArenaFails, !RushHereWhy(row), row == ar, g_rushInArena.load() == 1, ar >= 0 && !RushArenaPickWhy(ar));
}
// Post the current boss in the run's arena: Training's summon with the player verified there, the arena's own boss by its Fight now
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
    SetPracticeNext(0);
    g_arenaOnlyRow.store(-1);
    g_rushRefusals0 = g_refusals.load();
    g_rushStarts0 = g_fightStarts.load();
    g_rushFights0 = fight::g_fights;
    const char* sumWhy = RushHereWhy(row);
    // one load: Training's trip places this boss on arrival when it can (brush::PickTripEx); else the arena-only trip, then the summon
    const bool carries = row != ar && !sumWhy && RushTravelFightSupported();
    const brush::TripKind trip = brush::PickTripEx(!RushArenaWhy(ar), !RushTrainTripWhy(ar), carries);
    const char* tripWhy = trip != brush::kTripNone ? nullptr : RushTrainTripWhy(ar);
    const brush::ArenaStep step = brush::NextArenaStep(g_rushArenaFails, !sumWhy, row == ar, g_rushInArena.load() == 1, !tripWhy);
    if (step == brush::kStepFail) {
        snprintf(why, n, "%s", brush::SummonFailText(e.name, g_rows[(size_t)ar].name, g_rushArenaFails ? g_rushArenaWhy : tripWhy).c_str());
        return 0;
    }
    if (step == brush::kStepBlocked) { snprintf(why, n, "%s", sumWhy ? sumWhy : "Training cannot summon it"); return 3; }
    if (step == brush::kStepTravel && brush::TripWithBoss(trip, carries)) {
        g_rushArenaAnyMission.store(true);  // Training's travel keeps the running mission: the position decides
        g_rushTravelBossRow.store(row);
        g_rushSessions0 = RushTrainingSessions();
        g_rushTravelRefused0 = RushTrainingTravelRefused();
        TripLabelRush(row, ar, g_rush.label, g_rush.cur, g_rush.Total());  // the loading screen: "Loading Boss Rush: <run>", "Arena: <arena>"
        if (!Post(kReqRushTravel, ar, "Boss Rush (to the run's arena with its boss, Training's rush travel)")) {
            g_rushTravelBossRow.store(-1);
            snprintf(why, n, "%s: trip request refused", g_rows[(size_t)ar].name);
            return 0;
        }
        g_rushTravelFight = true;
        g_rushLastHere = true;
        g_rushWin.Arm(fight::g_ends);
        Log("BossRush TRACE: %s posted as the trip to %s's arena with the boss placed on arrival (one load; sessions %d, refused %d)", e.name.c_str(),
            g_rows[(size_t)ar].name, g_rushSessions0, g_rushTravelRefused0);
        return 4;
    }
    if (step == brush::kStepTravel) {
        g_rushTripKind = trip;
        if (trip == brush::kTripNoBoss) {
            g_arenaOnlyRow.store(ar);  // the menu's 'Train in this arena' trip: Fight now with no boss
            g_rushArenaAnyMission.store(false);
        } else {
            g_rushArenaAnyMission.store(true);  // Training's rush travel keeps the running mission: the position decides
        }
        TripLabelRush(-1, ar, g_rush.label, g_rush.cur, g_rush.Total());  // the trip's loading screen is the run's, not Training's
        // no boss either way: Boss Matches' 'Train in this arena' mission trip, or Training's rush travel (its loading screen, fade, warp or
        // world switch, arena hold and settle; no Training session, no arena boss, the arena's own boss held deleted)
        const bool posted = trip == brush::kTripNoBoss ? Post(kReqFight, ar, "Boss Rush (to the run's arena, no boss)")
                                                        : Post(kReqRushTravel, ar, "Boss Rush (to the run's arena, Training's rush travel)");
        if (!posted) {
            g_arenaOnlyRow.store(-1);
            snprintf(why, n, "%s: trip request refused", g_rows[(size_t)ar].name);
            return 0;
        }
        g_rushTrip.Start(Ms(), trip == brush::kTripNoBoss ? brush::kMismatchMs : brush::kTrainTripMismatchMs);
        g_rushTripRefusals0 = g_refusals.load();
        g_rushTripStarts0 = g_rushTravelPosted.load();
        g_rushTripLeft = false;
        return 2;
    }
    const uint32_t kind = step == brush::kStepSummon ? kReqHere : kReqFight;
    g_rushLastHere = kind == kReqHere;
    TripLabelRush(row, ar, g_rush.label, g_rush.cur, g_rush.Total());  // boss k of N: "Boss Rush: <run> (k/N)", "<boss> - Arena: <arena>"
    if (!Post(kind, row, "Boss Rush")) { snprintf(why, n, "%s: request refused", e.name.c_str()); return 0; }
    g_rushWin.Arm(fight::g_ends);
    return 1;
}
// follow the trip to the run's arena; arrived = the next post summons there; refused / ended elsewhere / timed out = one failed attempt
void RushTripTick(brush::Run& r, uint64_t now) {
    const int fn = g_fn.load();
    if (fn != kFnPass) g_rushTripLeft = true;
    // done = the trip finished (in the arena or not): Fight now's arena-only pass, or Training's rush travel accepted and no swap / fade
    // running any more (ReturnInfo bit 8), the player loaded
    const Snap s = ReadSnap();
    const int ri = ReturnInfo();
    const bool done = g_rushTripKind == brush::kTripTraining
                          ? g_rushTravelPosted.load() != g_rushTripStarts0 && ri >= 0 && !(ri & 8) && s.player && !s.st[2]
                          : g_rushTripLeft && fn == kFnPass && g_fightArenaOnly;
    const brush::TripResult t = g_rushTrip.Step(g_refusals.load() != g_rushTripRefusals0, g_rushInArena.load() == 1, done, now);
    if (t == brush::kTripWait) { snprintf(g_rushWait, sizeof g_rushWait, "travelling to %.60s's arena", RushArenaName()); return; }
    g_rushWait[0] = 0;
    Log("BossRush: trip to %s's arena: %s", RushArenaName(), brush::TripText(t));
    if (t == brush::kTripArrived) { r.readyAt = now; return; }
    RushArenaFail(r, now, brush::TripText(t), 0);
}
void RushTickImpl() {
    const uint64_t now = Ms();
    RushLoad();
    brush::Run& r = g_rush;
    {   // trace: every run phase / boss change (logged on the tick after it happened, <= 33 ms)
        static int pPhase = -1, pCur = -1;
        if ((int)r.phase != pPhase || r.cur != pCur) {
            Log("BossRush TRACE: phase %s -> %s, boss %d/%d %s, ReturnInfo %d, in the run's arena %d, wait '%s'", brush::PhaseName(pPhase), brush::PhaseName(r.phase), r.cur + 1, r.Total(),
                r.cur >= 0 && r.cur < r.Total() ? r.e[(size_t)r.cur].name.c_str() : "-", ReturnInfo(), g_rushInArena.load(), g_rushWait);
            pPhase = (int)r.phase; pCur = r.cur;
        }
    }
    if (!r.Active()) {
        g_rushWatch.store(false); g_rushArenaRow.store(-1); RushModsSend(false, now);
        if (r.phase == brush::kDone && g_rushEndCard.open) {  // 2.0.16-test11: Style Meter's result card rule (shared/result_card.h)
            const int ri = ReturnInfo();
            const uint64_t was = g_rushEndCard.deadline;
            // the card is drawn only with the HUD on and EngineFix there: otherwise it is not up and must not hold Style Meter's card
            const bool drawn = g_rushCfg.hud && RushHudExport();
            const bool canPress = drawn && RushCardCanPress();
            const bool armed = canPress && !g_rushEndCard.st.closed && (double)now - g_rushEndCard.st.t0 >= N3CARD_ARM_MS;
            if (brush::EndCardTick(g_rushEndCard, now, canPress, armed && N3CardConfirmDown(), ri > 0 && (ri & 16)))
                Log("BossRush: end card closed by the player (confirm) after %llu ms", (unsigned long long)(now - (uint64_t)g_rushEndCard.st.t0));
            if (!drawn && g_rushEndCard.open) { g_rushEndCard.open = false; Log("BossRush: end card not drawn (HUD %s, EngineFix %s): closed", g_rushCfg.hud ? "on" : "off", RushHudExport() ? "there" : "missing"); }
            static bool heldLogged = false;
            const bool held = g_rushEndCard.deadline != was;
            if (held && !heldLogged) Log("BossRush TRACE: end card kept while Training returns the player home (ReturnInfo %d): until +%llu ms", ri, (unsigned long long)(g_rushEndCard.deadline - now));
            heldLogged = held;
            g_rushSummaryUntil = brush::EndCardUntil(g_rushEndCard);
            if (!g_rushEndCard.open) Log("BossRush: end card gone (%s): Style Meter's held result card may show now", g_rushEndCard.st.closed ? "confirmed" : drawn ? "timed out" : "not drawn");
        }
        RushPublish(now); return;
    }
    if (const int cd = CantDieGet(); brush::NoteInfHp(r, cd))  // the end card says when the run had infinite health / can't die on
        Log("BossRush: player %s during the run (Nioh3Training PlayerCantDie %d): a death cannot end it while on; the end card says so", cd == 1 ? "Infinite health ON" : "Can't die ON", cd);
    g_rushArenaRow.store(RushRunArenaRow());  // the game thread samples "in the run's arena" for it
    RushModsSend(true, now);  // the current boss's modifiers (momentum by index), refreshed every second
    const int ri = ReturnInfo();  // Nioh3Training in-place swap: bit 2 = the swapped-in boss is dead
    const bool retWon = ri > 0 && (ri & 2) && !(g_rushRetPrev & 2);
    g_rushRetPrev = ri > 0 ? ri : 0;
    const Snap s = ReadSnap();
    if (!g_live.load()) { RushEnd(brush::kFailed, "Boss Matches stopped"); RushPublish(now); return; }
    if (g_rushTitle.StepSnap(true, s.player, s.gm != 0, s.st[2] != 0, now)) { RushEnd(brush::kAborted, "returned to the title"); RushPublish(now); return; }
    // a death always ends the run, before anything else this tick (a win settling at the same time does not count). The run is
    // finished from here on, so the game's retry / Training's auto-retry that follows is just a fight outside the run.
    // Training's rush session: a beaten player (its lethal-hit floor keeps the native DEAD status off) ends the fight with no retry
    const int losses = RushTrainingLosses();
    const bool lost = losses != g_rushLossSeen;
    g_rushLossSeen = losses;
    if (lost) Log("BossRush: Training reports the player beaten in the rush fight (loss #%d)", losses);
    if (const uint32_t d = g_rushDeathCount.load(); g_rushDeathSeen != d || lost) {
        Log("BossRush TRACE: death inputs: Training rush losses %d (%s), native DEAD edges %u (seen %u), phase %s", losses, lost ? "new" : "unchanged", d, g_rushDeathSeen, brush::PhaseName(r.phase));
        g_rushDeathSeen = d;
        if (brush::Died(r, now)) { g_rushWatch.store(false); RushEnd(brush::kDiedEnd, r.why); RushPublish(now); return; }
    }
    if (r.phase == brush::kQueued) {
        if (g_rushTrip.on) RushTripTick(r, now);
        else if (brush::WantPost(r, now)) {
            // the summon (Training's, in place) has its own gate: the run's arena is often inside a replay mission or holds Training's idle boss
            const char* gate = g_req.load() ? "a request is pending" : RushNextStep() == brush::kStepSummon ? RushHereGate(s) : Gates(s, false);
            bool changed = false;
            if (g_rushGate.Step(gate, now, &changed, (s.st[3] | s.st[4]) != 0)) {
                char why[200];
                snprintf(why, sizeof why, "%s", brush::SummonFailText(r.e[(size_t)r.cur].name, RushArenaName(), gate).c_str());
                Log("BossRush: %s held for %llu s", gate, (unsigned long long)(brush::kGateWaitMaxMs / 1000));
                RushEnd(brush::kFailed, why); RushPublish(now); return;
            }
            if (changed) Log("BossRush: %d/%d %s waits: %s", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str(), gate);
            if (gate) snprintf(g_rushWait, sizeof g_rushWait, "%s", gate);
            else {
                char why[160];
                g_rushWait[0] = 0;
                const int rc = RushPostCurrent(why, sizeof why);
                if (!rc) { RushEnd(brush::kFailed, why); RushPublish(now); return; }
                if (rc == 3) { if (RushArenaFail(r, now, why, 3000)) { RushPublish(now); return; } }
                else if (rc == 2) Log("BossRush: %d/%d %s: travelling to the run's arena first", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str());
                else if (rc == 4) {
                    brush::Posted(r, now);
                    Log("BossRush: %d/%d %s requested (trip to the run's arena, the boss placed there on arrival: one load)", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str());
                }
                else {
                    brush::Posted(r, now);
                    Log("BossRush: %d/%d %s requested (%s)", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str(), g_rushLastHere ? "summon in the run's arena" : "Fight now");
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
        const bool began = g_fightStarts.load() != g_rushStarts0 || fight::g_fights != g_rushFights0;
        const brush::TravelFightState tf = g_rushTravelFight ? brush::TravelFightStep(g_rushSessions0, RushTrainingSessions(), g_rushTravelRefused0, RushTrainingTravelRefused(), began)
                                                             : began ? brush::kTfStarted : brush::kTfWait;
        if (tf == brush::kTfRefused) {
            g_rushTravelFight = false;
            Log("BossRush TRACE: Training placed the arena only (the boss was refused on arrival): one failed attempt, the retry summons in place");
            if (RushArenaFail(r, now, "the boss was refused on arrival in the run's arena", 2000)) { RushPublish(now); return; }
        } else if (tf == brush::kTfStarted) {
            brush::Started(r);
            Log("BossRush: %s started%s", r.e[(size_t)r.cur].name.c_str(), g_rushTravelFight ? " (placed on the trip's arrival, Training rush session)" : "");
            g_rushTravelFight = false;
        }
        else if (brush::StartTimedOut(r, now)) { RushEnd(brush::kFailed, "the boss did not start within 2 minutes"); RushPublish(now); return; }
    }
    if (r.phase == brush::kFighting) {
        const bool hold = RosterStillPending();  // Training still owns a multi-boss roster: an intermediate end is not the win
        const bool winStep = g_rushWin.Step(fight::g_ends, fight::g_fights, fight::g_active != 0, now, brush::kWinSettleMs, hold);
        if (winStep || retWon) {
            Log("BossRush TRACE: win inputs: boss-mode end settled %d, Training 'boss defeated' bit %d (ReturnInfo %d), roster pending %d", winStep, retWon, ri, hold);
            char a[24];
            const std::string name = r.e[(size_t)r.cur].name;
            g_rushWin.Disarm();
            // Training's "boss defeated" (its own boss mode end; the game's BossBattleModeEnd hook never fires for a Training-placed
            // boss): hand it to Boss Matches exactly as a native boss-mode end does, so the won Fight now attempt retires at the gate
            // (after the style meter result screen closes: not paused) and the next request passes "native replay/return still pending".
            if (retWon) { NoteNativeWin(); Log("BossRush: Training's win handed to Boss Matches (the won Fight now attempt retires once settled)"); }
            brush::Won(r, now);
            Log("BossRush: %s defeated (%s, split %s)", name.c_str(), retWon ? "Training: boss defeated" : "boss mode end", brush::TimeText(r.e[(size_t)(r.phase == brush::kDone ? r.cur : r.cur - 1)].splitMs, a, sizeof a));
            if (r.phase == brush::kDone) { RushEnd(brush::kCleared, "every boss defeated"); RushPublish(now); return; }
            ToastF(cGreen, 5000, "Boss Rush %d/%d: %s defeated. Next: %s", r.cur, r.Total(), name.c_str(), r.e[(size_t)r.cur].name.c_str());
        }
    }
    g_rushWatch.store(r.phase == brush::kStarting || r.phase == brush::kFighting);
    RushPublish(now);
}

