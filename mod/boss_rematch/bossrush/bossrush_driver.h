// bossrush_driver.h - Boss Rush driver (UI worker, GateReqTick ~33 ms): every boss in the run's one arena: the trip there (Boss Matches'
// 'Train in this arena', Post kReqFight + g_arenaOnlyRow; else Training's arena trip, Post kReqFight in Practice), then Training's
// summon (Post kReqHere) once the player is verified in that arena (the arena's own boss, player not there yet: its Fight now). A failure
// is retried once, then the run ends; no other arena. Only when the gates are clear (the summon: RushHereGate); never writes game memory.
// Wins: BossBattleModeEnd (fight::g_ends) or Training's "boss defeated" bit; deaths: bossrush_game.h (game thread); a death ends the run.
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
uint32_t g_rushTripStarts0 = 0;                    // g_fightStarts when Training's trip was posted
void RushPublish(uint64_t now) {
    char l[2][64] = {};
    uint32_t c[2] = {};
    int n = 0;
    char a[24], b[24];
    const brush::Run& r = g_rush;
    if (g_rushCfg.overlay && r.Active()) {
        const brush::Entry* e = r.Current();
        if (r.diff != "Default") snprintf(l[0], 64, "Boss Rush %d/%d | %.12s | %s", r.cur + 1, r.Total(), r.diff.c_str(), brush::TimeText(r.Elapsed(now), a, sizeof a));
        else snprintf(l[0], 64, "Boss Rush %d/%d | %s", r.cur + 1, r.Total(), brush::TimeText(r.Elapsed(now), a, sizeof a));
        c[0] = cCyan;
        const int secs = brush::NextInSecs(r, now);
        if (r.phase == brush::kQueued && secs > 0) snprintf(l[1], 64, "Next: %.40s in %d", e ? e->name.c_str() : "?", secs);
        else if (r.phase == brush::kQueued) snprintf(l[1], 64, "Next: %.36s | %s", e ? e->name.c_str() : "?", g_rushWait[0] ? "waiting" : "now");
        else if (r.phase == brush::kStarting) snprintf(l[1], 64, "%.36s | starting", e ? e->name.c_str() : "?");
        else {
            int kind = 0;
            const int sp = RushSpeedNow(&kind);
            if (kind) snprintf(l[1], 64, "%.24s | %s | %d%% %s", e ? e->name.c_str() : "?", brush::TimeText(r.Segment(now), b, sizeof b), sp, N3RushKindName(kind));
            else snprintf(l[1], 64, "%.36s | %s", e ? e->name.c_str() : "?", brush::TimeText(r.Segment(now), b, sizeof b));
        }
        c[1] = r.phase == brush::kFighting ? cWhite : cGray;
        n = 2;
    } else if (g_rushCfg.overlay && r.phase == brush::kDone && now < g_rushDoneShowUntil) {
        snprintf(l[0], 64, "Boss Rush %s | %.12s | %s", brush::OutcomeText(r.outcome), r.diff.c_str(), brush::TimeText(r.Elapsed(now), a, sizeof a));
        if (r.outcome == brush::kDiedEnd) snprintf(l[1], 64, "%.63s", r.why);
        else snprintf(l[1], 64, "%d/%d bosses", r.Cleared(), r.Total());
        c[0] = r.outcome == brush::kCleared ? cGreen : cOrange;
        c[1] = cWhite;
        n = 2;
    }
    AcquireSRWLockExclusive(&g_rushOvLock);
    memcpy(g_rushOv, l, sizeof l); memcpy(g_rushOvC, c, sizeof c); g_rushOvN = n;
    ReleaseSRWLockExclusive(&g_rushOvLock);
}
void RushEnd(brush::Outcome o, const char* why) {
    const uint64_t now = Ms();
    brush::Finish(g_rush, o, now, why);
    RushModsSend(false, now);  // every end (cleared, died, ended, failed, title): stock at once
    g_rushWin.Disarm();
    g_rushWatch.store(false);
    g_rushTrip.on = false;
    g_rushGate.Reset();
    g_rushArenaRow.store(-1);
    g_rushArenaAnyMission.store(false);
    g_rushRunArena = -1;
    g_rushWait[0] = 0;
    g_rushDoneShowUntil = now + 15000;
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
    const brush::TripKind trip = RushTripKind(ar);
    const char* tripWhy = trip != brush::kTripNone ? nullptr : RushTrainTripWhy(ar);
    const brush::ArenaStep step = brush::NextArenaStep(g_rushArenaFails, !sumWhy, row == ar, g_rushInArena.load() == 1, !tripWhy);
    if (step == brush::kStepFail) {
        snprintf(why, n, "%s", brush::SummonFailText(e.name, g_rows[(size_t)ar].name, g_rushArenaFails ? g_rushArenaWhy : tripWhy).c_str());
        return 0;
    }
    if (step == brush::kStepBlocked) { snprintf(why, n, "%s", sumWhy ? sumWhy : "Training cannot summon it"); return 3; }
    if (step == brush::kStepTravel) {
        g_rushTripKind = trip;
        if (trip == brush::kTripNoBoss) {
            g_arenaOnlyRow.store(ar);  // the menu's 'Train in this arena' trip: Fight now with no boss
            g_rushArenaAnyMission.store(false);
        } else {
            SetPracticeNext(1);  // Training's arena trip, exactly the 'Training - Choose an arena' pick: the arena's boss waits in Idle
            g_rushArenaAnyMission.store(true);  // an in-place swap keeps the running mission: the position decides
        }
        if (!Post(kReqFight, ar, trip == brush::kTripNoBoss ? "Boss Rush (to the run's arena, no boss)" : "Boss Rush (to the run's arena, Training's trip)")) {
            g_arenaOnlyRow.store(-1); SetPracticeNext(0);
            snprintf(why, n, "%s: trip request refused", g_rows[(size_t)ar].name);
            return 0;
        }
        g_rushTrip.Start(Ms(), trip == brush::kTripNoBoss ? brush::kMismatchMs : brush::kTrainTripMismatchMs);
        g_rushTripRefusals0 = g_refusals.load();
        g_rushTripStarts0 = g_fightStarts.load();
        g_rushTripLeft = false;
        return 2;
    }
    const uint32_t kind = step == brush::kStepSummon ? kReqHere : kReqFight;
    g_rushLastHere = kind == kReqHere;
    if (!Post(kind, row, "Boss Rush")) { snprintf(why, n, "%s: request refused", e.name.c_str()); return 0; }
    g_rushWin.Arm(fight::g_ends);
    return 1;
}
// follow the trip to the run's arena; arrived = the next post summons there; refused / ended elsewhere / timed out = one failed attempt
void RushTripTick(brush::Run& r, uint64_t now) {
    const int fn = g_fn.load();
    if (fn != kFnPass) g_rushTripLeft = true;
    // done = the trip finished (in the arena or not): Fight now's arena-only pass, or Training's Practice session started (not loading)
    const Snap s = ReadSnap();
    const bool done = g_rushTripKind == brush::kTripTraining
                          ? g_fightStarts.load() != g_rushTripStarts0 && RushTrainingSessionMode() == 2 && s.player && !s.st[2]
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
    if (!r.Active()) { g_rushWatch.store(false); g_rushArenaRow.store(-1); RushModsSend(false, now); RushPublish(now); return; }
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
    if (const uint32_t d = g_rushDeathCount.load(); g_rushDeathSeen != d) {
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
        if (g_fightStarts.load() != g_rushStarts0 || fight::g_fights != g_rushFights0) { brush::Started(r); Log("BossRush: %s started", r.e[(size_t)r.cur].name.c_str()); }
        else if (brush::StartTimedOut(r, now)) { RushEnd(brush::kFailed, "the boss did not start within 2 minutes"); RushPublish(now); return; }
    }
    if (r.phase == brush::kFighting) {
        const bool hold = RosterStillPending();  // Training still owns a multi-boss roster: an intermediate end is not the win
        if (g_rushWin.Step(fight::g_ends, fight::g_fights, fight::g_active != 0, now, brush::kWinSettleMs, hold) || retWon) {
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

