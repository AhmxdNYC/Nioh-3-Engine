// bossrush_driver.h - Boss Rush driver (UI worker, GateReqTick ~33 ms): requests each boss with the existing Boss Matches Fight now
// (Post kReqFight) or Training's summon-here (Post kReqHere), only when the menu's own gates are clear; never writes game memory.
// Wins: BossBattleModeEnd (fight::g_ends) or Training's "boss defeated" bit; deaths: bossrush_game.h (game thread); a death ends the run.
// Included by rematch.cpp inside its UI namespace (with the other bossrush_*.h, before menu/boss_rush_menu.h).
// ---- the driver (UI worker) ----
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
// Arena "Where I'm standing": nullptr = Training can summon this boss where the player stands (checked before every boss), else why not
// Post the current boss with the menu's arena Fight now request (or summon-here). false + why = the run cannot go on.
bool RushPostCurrent(char* why, size_t n) {
    brush::Entry& e = g_rush.e[(size_t)g_rush.cur];
    const int row = RushRowById(e.id);  // the catalogue is fixed for the session; the id is re-checked all the same
    if (const char* w = RushRowWhy(row)) { snprintf(why, n, "%s: %s", e.name.c_str(), w); return false; }
    e.row = row;
    SetPracticeNext(0);
    g_arenaOnlyRow.store(-1);
    g_rushRefusals0 = g_refusals.load();
    g_rushStarts0 = g_fightStarts.load();
    g_rushFights0 = fight::g_fights;
    uint32_t kind = kReqFight;
    if (brush::UseHere(g_rushCfg.arena, g_rush.cur) && g_rushOwnOnly != g_rush.cur) {
        if (const char* w = RushHereWhy(row)) {
            ToastF(cOrange, 5000, "Boss Rush arena: %s (%s). It fights in its own arena.", e.name.c_str(), w);
            Log("BossRush: %s cannot be summoned where you stand (%s): own arena", e.name.c_str(), w);
        } else kind = kReqHere;
    }
    g_rushLastHere = kind == kReqHere;
    if (!Post(kind, row, "Boss Rush")) { snprintf(why, n, "%s: request refused", e.name.c_str()); return false; }
    g_rushWin.Arm(fight::g_ends);
    return true;
}
void RushTickImpl() {
    const uint64_t now = Ms();
    RushLoad();
    brush::Run& r = g_rush;
    if (!r.Active()) { g_rushWatch.store(false); RushModsSend(false, now); RushPublish(now); return; }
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
        if (brush::WantPost(r, now)) {
            const char* gate = g_req.load() ? "a request is pending" : Gates(s, false);
            if (gate) snprintf(g_rushWait, sizeof g_rushWait, "%s", gate);
            else {
                char why[160];
                g_rushWait[0] = 0;
                if (!RushPostCurrent(why, sizeof why)) { RushEnd(brush::kFailed, why); RushPublish(now); return; }
                brush::Posted(r, now);
                Log("BossRush: %d/%d %s requested (Fight now)", r.cur + 1, r.Total(), r.e[(size_t)r.cur].name.c_str());
            }
        }
    } else if (r.phase == brush::kStarting) {
        if (g_refusals.load() != g_rushRefusals0 && g_rushLastHere) {  // summon-here refused: the same boss again, in its own arena
            AcquireSRWLockShared(&g_lock);
            Log("BossRush: summon here refused for %s (%s): its own arena instead", r.e[(size_t)r.cur].name.c_str(), g_last);
            ReleaseSRWLockShared(&g_lock);
            ToastF(cOrange, 5000, "Boss Rush arena: %s could not be summoned here. It fights in its own arena.", r.e[(size_t)r.cur].name.c_str());
            g_rushOwnOnly = r.cur;
            g_rushLastHere = false;
            r.phase = brush::kQueued;
            r.readyAt = now;
        } else if (g_refusals.load() != g_rushRefusals0) {
            char why[200];
            AcquireSRWLockShared(&g_lock);
            snprintf(why, sizeof why, "%s: %s", r.e[(size_t)r.cur].name.c_str(), g_last);
            ReleaseSRWLockShared(&g_lock);
            RushEnd(brush::kFailed, why);
            RushPublish(now);
            return;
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
            brush::Won(r, now);
            Log("BossRush: %s defeated (%s, split %s)", name.c_str(), retWon ? "Training: boss defeated" : "boss mode end", brush::TimeText(r.e[(size_t)(r.phase == brush::kDone ? r.cur : r.cur - 1)].splitMs, a, sizeof a));
            if (r.phase == brush::kDone) { RushEnd(brush::kCleared, "every boss defeated"); RushPublish(now); return; }
            ToastF(cGreen, 5000, "Boss Rush %d/%d: %s defeated. Next: %s", r.cur, r.Total(), name.c_str(), r.e[(size_t)r.cur].name.c_str());
        }
    }
    g_rushWatch.store(r.phase == brush::kStarting || r.phase == brush::kFighting);
    RushPublish(now);
}

