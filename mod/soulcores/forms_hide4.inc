// forms_hide4.inc - FormHide4 parts (bosslog.cpp 6045-7100).
// Moved from Boss Rematch into Nioh3SoulCores.dll (tools plan S25). Part of forms.cpp's one translation unit: included inside
// namespace addon::bosslog (anonymous), same text as before.
// ---- FormHide4Tick parts (M12e #160111: split out of FormHide4Tick, same text; its statics/locals passed by reference) ----
// split from Fh4OwnerTick (#160571): no seal bound yet -> bind the first fresh seal or pick the no-seal end reason
static const char* Fh4NoSealReason(uint64_t player, double now, uint64_t& attempted, double& attemptedT, uint64_t cap, double capT) {
    const char* reason = nullptr;
    if (cap && capT >= g_fh4.started - .05 && AliveAtPress(cap)) {
        static uint64_t rejLogged = 0;
        if (rejLogged != cap) { rejLogged = cap; Log("FormHide=4 skip: seal %llX was already alive at the press (%.2f s ago) - not spawned by it, no form t=%.3f", (unsigned long long)cap, now - g_pressSnap.t, now); }
        attempted = cap; attemptedT = capT;
    }
    // report #22: the seal orb of this press landed -> the game used the core and its yokai is on the way (DOWN 16127 spawns 0.6-1.73 s
    // after the orb, i.e. after the throw ended). v2 gave the player back 0.4 s after the throw, so every DOWN use popped the samurai
    // back and hid it again 0.5-1.3 s later. Then wait SealOrbSpawnMs from the orb; with no orb, the throw-end rule stays.
    const bool orbOut = g_orbHooked.load() && g_orbT.load() >= g_fh4.started - .05 && g_orbSpawnMs.load() > 0;
    // #81879: a cold LEFT spawn arrived 1.97 s after its orb, inside the accepted use window but after
    // the old 1.8 s end. Keep one hide alive for the entire window in which this use can still bind a seal.
    const double useT = (std::max)(g_orbT.load(), g_sealEdgeT);
    const double normalNoSpawnAt = orbOut ? (std::max)(g_orbT.load() + g_orbSpawnMs.load() / 1000.0,
                                                useT + (std::max)(0, g_formNeedUseMs.load()) / 1000.0)
                                   : g_throwDoneT + g_noSpawnEndMs.load() / 1000.0;
    const double coldUntil = KnownTransformWaitUntil(g_fh4.started);
    Fh4ColdWaitLog(coldUntil, normalNoSpawnAt);
    const double noSpawnAt = (std::max)(normalNoSpawnAt, coldUntil);
    const double pressTimeoutAt = (std::max)(coldUntil, orbOut ? (std::max)(g_fh4.started + 2.5, noSpawnAt) : g_fh4.started + 2.5);
    if (cap && !FormSealExited(cap) && capT >= g_fh4.started - .05 && (coldUntil < 0 || capT <= noSpawnAt) && !(cap == attempted && capT == attemptedT)) {
        g_fh4.seal = attempted = cap; g_fh4.capT = attemptedT = capT;
        // report #22: the first fresh actor after the press is this form's seal (same rule as the delayed begin, #66107): a later capture
        // (C17E3 0.26 s after 16127, 20:02:16.38) must not end the form as a capture-change
        g_fh4.keepSeal = true;
        Log("FormHide=4 press hide binds the first fresh seal %llX %.2f s after the press (later captures are not adopted) t=%.3f",
            (unsigned long long)cap, now - g_fh4.started, now);
        g_fh4.started = now; FormHideEndBegin(player, cap);
        FormHideEndReason(player, cap, now);
    } else if (g_noSpawnEndMs.load() > 0 && g_sealEdgeT >= g_fh4.started - 1.5 && g_throwDoneT > g_sealEdgeT &&
               !(g_fkSealChr.load() && g_fkSealT >= g_fh4.started - .05) && now >= noSpawnAt) {
        reason = "throw-done-no-seal";  // report #19: throw over, no yokai came out -> give the player back now, not after 2.5 s
        if (orbOut) Log("FormHide=4 seal orb landed %.2f s ago and no seal spawned (%.2f s after the press)", now - g_orbT.load(), now - g_fh4.started);
        else Log("FormHide=4 throw ended %.2f s ago with no seal orb and no seal spawn (%.2f s after the press)", now - g_throwDoneT, now - g_fh4.started);
    } else if (now > pressTimeoutAt) reason = "press-no-seal";
    else if (g_sealCancelEndMs.load() > 0 && g_throwCutT >= g_fh4.started - 1.5) {
        // pc2 #59480/#59533: a hit (0x271F) cut the throw before the yokai spawned -> player hidden 2.1 s with no yokai.
        // FhSealActTick marks a seal action that went straight to a non-throw action; the hide begins ~0.3 s after that.
        reason = "throw-cancelled"; Log("FormHide=4 throw cut by action 0x%X %.2f s before the hide", g_throwCutAct, g_fh4.started - g_throwCutT);
    }
    return reason;
}
// split from Fh4OwnerTick (#160571): a later capture: keep it as an extra body of this seal or end as capture-change
    // #72299 / #72586 / #72621 / #72747 / #73244: a later motion-0 spawn under 1 m is the extra body of this press.
    // The 12:01 am press ended in 42 ms because that body was 0.2 m away and the old gate was 0.05 m.
    // At 1:49 am the same body was kept, then cut 1.8 s later: another spawn replaced the one note,
    // FormSlot0 still showed the kept body, and the missing note was treated as a new seal.
    // A body already kept for this seal stays kept. A missing distance is not far.
    // A capture of a different body still ends the form. No id list.
static const char* Fh4CaptureChangeReason(uint64_t player, double now, uint64_t& cap, double& capT) {
    const char* reason = nullptr;
    const uint64_t noteChr = g_fkSealChr.load();
    const uint32_t noteMot = g_fkSealMotion.load();
    const float noteDist = g_fkSealDist;
    const bool noted = noteChr == cap && g_fkSealT >= g_fh4.started - .05f;
    float remembered = -1.f;
    const bool already = KeptExtra(g_fh4.seal, cap, &remembered);
    const bool keep = already || (noted && !LaterSpawnReplacesLiveSeal(noteMot, noteDist));
    if (keep) {
        const float shownDist = noted ? noteDist : remembered;
        const uint32_t shownMot = noted ? noteMot : 0;
        if (!already) RememberKeptExtra(g_fh4.seal, cap, shownDist);
        static uint64_t emptyLogged = 0;
        static uint64_t alreadyLogged = 0;
        if (already && alreadyLogged != cap) {
            alreadyLogged = cap;
            Log("FormHide=4 later spawn %llX motion=%X dist=%.2f keep (gate 1 m, already kept) seal %llX t=%.3f",
                (unsigned long long)cap, shownMot, shownDist, (unsigned long long)g_fh4.seal, now);
        } else if (!already && emptyLogged != cap) {
            emptyLogged = cap;
            Log("FormHide=4 later spawn %llX motion=%X dist=%.2f keep (gate 1 m) seal %llX t=%.3f",
                (unsigned long long)cap, shownMot, shownDist, (unsigned long long)g_fh4.seal, now);
        }
        cap = g_fh4.seal; capT = g_fh4.capT;
        reason = FormHideEndReason(player, cap, g_fh4.started);
    } else {
        const uint32_t shownMot = noted ? noteMot : 0;
        const float shownDist = noted ? noteDist : -1.f;
        Log("FormHide=4 later spawn %llX motion=%X dist=%.2f new seal (gate 1 m%s) was %llX t=%.3f",
            (unsigned long long)cap, shownMot, shownDist, noted ? "" : ", no spawn note",
            (unsigned long long)g_fh4.seal, now);
        reason = "capture-change";
    }
    return reason;
}
// split from Fh4OwnerTick (#160571): the form ends: retire seals, drop requests, restore the player
static void Fh4EndForm(uint64_t player, double now, const char* reason, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    // #82145/#82155: retire only pending begin metadata on a failed press. Existing restore owns pad/player cleanup.
    const bool fcc = !strcmp(reason, "crouch-cancel");
    if (!strcmp(reason, "throw-done-no-seal") || !strcmp(reason, "press-no-seal") || !strcmp(reason, "throw-cancelled") || fcc) {
        pendAt = pendTrig = 0; pendEdge = pendSpawn = false; pendPlayer = pendCap = 0; pendCapT = -1;
    }
    if (fcc && g_fh4.seal) {  // human #122288: the press's yokai is already out -> it leaves with the cancel (never one alive at the press)
        const int ok = AliveAtPress(g_fh4.seal) ? -3 : SealQueueDespawn(g_fh4.seal);
        Log("FormCrouchCancel: bound seal %llX despawn ok=%d (-3 = alive at the press, left alone) t=%.3f", (unsigned long long)g_fh4.seal, ok, now);
    }
    RetireFormSeals(g_fh4.seal);
    ClearKeptExtras();
    Log("FormHide=4 end %s", reason);
    // pc2 #148386: the game reuses a despawned seal's chr address for the next form (Joro-gumo 279612DBFD0, uses #13/#14).
    // A ghost-exit or forced-end request keyed by that address and not consumed (#13 ended by seal-despawn first) ended
    // the next form at its begin (+0.42 s, 0 bursts). Requests belong to this form only: drop them at every end.
    if (const uint64_t gq = g_ghostReq.exchange(0)) Log("FormHide=4 end: dropped unconsumed ghost-exit request for seal %llX", (unsigned long long)gq);
    g_ghostReqAt.store(0);
    if (const uint64_t fq = g_fh4ForceEnd.exchange(0)) Log("FormHide=4 end: dropped unconsumed forced-end request for seal %llX", (unsigned long long)fq);
    ScUseEnd(reason, now);  // TASK #146237
    g_formEndT = now;  // TASK #144253
    g_fh4EndWhy = reason; g_nativeExitPending = false;
    if ((!strcmp(reason, "ghost-exit") || !strcmp(reason, "seal-despawn")) && g_plFadeMs.load() > 0 && g_fh4.root) {  // human #58173: the body fades in, no pop
        g_plFadeRoot = g_fh4.root; g_plFadeK8 = g_fh4.multiplier; g_plFadeK6 = g_fh4.fade;
        g_plFadeChr.store(player); g_plFadeT0.store(now);
    }
    Fh4Restore(player);
    if (fcc) Log("FormCrouchCancel: restore %s (player visible, FormBlockPad %s) t=%.3f", g_fh4.owner ? "FAILED - retried by the tick" : "ok",
                 g_fbActive.load() ? "still on" : "released", now);
    // pc #57103: the FormSlot0 capture outlives the form (cleared only at 60 s). A spawn-hit form (DOWN A2ACB) never consumed it, so
    // the same tick re-began a form on the stale LEFT seal -> hidden + locked 20 s. Every end consumes whatever capture is current.
    attempted = g_fs0CapChr.load(); attemptedT = g_fs0CapT;
    spawnUsed = g_fkSealChr.load(); spawnUsedT = g_fkSealT;  // pc #58825: the spawn hit of the seal that just ended never re-begins a form
}
// split from Fh4OwnerTick (#160571): the form stays up: seal root cache, apply, steer / follow / pin
static void Fh4LiveTick(uint64_t player, double now) {
    if (g_fh4.seal && now >= g_fh4.nextSealPoll) {  // pc #56435: hooks read this cache instead of walking the actor table per call
        uint64_t sr = 0;
        g_fh4.sealRoot = FormHideSealPresent(g_fhEnd.actorGlobal, g_fh4.seal) == 1 && Rd(g_fh4.seal + 0x20, sr) ? sr : 0;
        g_fh4.nextSealPoll = now + 0.1;
    }
    if (!Fh4Apply(player)) g_fh4Fault.store(true);
    if (g_fh4.seal) {
        Fh4Timer tm;
        const bool steer = FormSteerTick(now);
        const int fd = Fh4FollowDecide(now);
        // human #58223: in the SealExitRevealMs wait after the last hit the player stays where the yokai was at that hit (the
        // old instant ghost exit = the player left airborne), instead of riding it down for 200 ms
        const uint64_t gq = g_ghostReq.load();
        // human #58318: only NINJA style (chr+A95C=1) keeps the airborne end; SAMURAI rides the seal down to the ground
        static double styleAt = -1; static int heldStyle = -1;
        if (gq) {  // human #58330: style at the press, flipped by a switch queued during the form (re-read every tick)
            // human #58396: with FormStyleLive the game switches during the form, so chr+A95C is the real style (log 12:46 am:
            // A95C 1 with no queued chord -> player was ninja but got the samurai ground end)
            const int ps = g_fbPressStyle.load(), live = g_fbStyleLive.load() ? FbStyleNow() : -1;
            const int hs = live >= 0 ? live : ps >= 0 ? ps ^ (g_fbStyleQ.load() ? 1 : 0) : FbStyleNow();
            if (styleAt != g_ghostReqAt.load() || hs != heldStyle) { styleAt = g_ghostReqAt.load(); heldStyle = hs;
                Log("FormFollow end: style %d (press %d, switch %s, A95C %d) %s t=%.3f", hs, ps, g_fbStyleQ.load() ? "queued" : "none", FbStyleNow(), hs == 0 ? "samurai -> ground" : "ninja -> airborne", now); } }
        const bool exitHold = gq && gq == g_fh4.seal && now < g_ghostReqAt.load();
        if (steer && !exitHold) { g_fbLS.store(0); FormSteerHold(player, g_fh4.seal, now); }
        else if (fd == 1 && exitHold && heldStyle != 0) {
            static double heldAt = -1; static float hold[4] = {};
            if (heldAt != g_ghostReqAt.load() && Copy(hold, player + 0x110, 16)) {
                heldAt = g_ghostReqAt.load();
                Log("FormFollow hold: player kept at the last-hit spot %.1f %.1f %.1f until the reveal t=%.3f", hold[0], hold[1], hold[2], now);
            }
            if (heldAt == g_ghostReqAt.load() && FormFollowGroundTarget(player, hold)) {
                if (FormFollowWrite(player,hold)) g_followGround.used = true;
            }
        } else if (fd == 1) FormFollow(player, g_fh4.seal);
        else if (fd == 0) FormPin(player, g_fh4.seal);
        FormFallGuard(player, now);  // TASK #138833: every core, every mode (follow, pin, steer)
        Fh4KeepSeal();
    }  // timed: FH4perf ours= includes the pin + warp
}
// a form is up: end reasons, restore, pin/follow
static void Fh4OwnerTick(uint64_t player, double now, bool fccEnd, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {
    const char* reason = nullptr;
    if (fccEnd) reason = "crouch-cancel";  // human #122288: same end path as every other end (Fh4Restore)
    else if (const uint64_t gr = g_ghostReq.load(); gr && gr == g_fh4.seal && now >= g_ghostReqAt.load()) { g_ghostReq.store(0); reason = "ghost-exit"; }
    else if (const uint64_t fe = g_fh4ForceEnd.load(); fe && fe == g_fh4.seal) {
        g_fh4ForceEnd.store(0); reason = g_fh4ForceWhy;
        g_ghostFadeSeal.store(0); g_ghostHideAt.store(0); g_ghostT.store(now); g_ghostSeal.store(fe);
        if (FormHideSealPresent(g_fhEnd.actorGlobal, fe) == 1) GhostHideSeal(fe);  // #139042: a forced end (form-cap / idle-despawn-stuck) queued the despawn first; never read or write a freed seal (same rule as 05eb07e7)
    }
    else if (g_fhMode.load() != 4) reason = "mode-change";
    else if (player != g_fh4.owner) reason = "player-change";
    else if (g_fh4Fault.load()) reason = "apply-fault";
    else if (!g_fh4.seal) reason = Fh4NoSealReason(player, now, attempted, attemptedT, cap, capT);
    else if (cap != g_fh4.seal || capT != g_fh4.capT) reason = Fh4CaptureChangeReason(player, now, cap, capT);
    else reason = FormHideEndReason(player, cap, g_fh4.started);
    if (reason && !strcmp(reason, "seal-despawn") &&
        !NativeSealExitReady(g_fh4.seal, g_fh4.capT, player)) reason = nullptr;
    if (reason) Fh4EndForm(player, now, reason, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT);
    else Fh4LiveTick(player, now);
}
// no form up: arm/begin a form on a fresh seal capture or a pending delayed begin
static void Fh4CrouchCancelSeal(double now, bool fresh, uint64_t cap, double capT, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
    const bool spawnNew = sc && now >= st && now - st < 2.5 && (sc != spawnUsed || st != spawnUsedT);
    if (fresh || spawnNew) {
        const uint64_t s = fresh ? cap : sc;
        if (fresh) { attempted = cap; attemptedT = capT; }
        if (spawnNew) { spawnUsed = sc; spawnUsedT = st; }
        const int ok = AliveAtPress(s) ? -3 : SealQueueDespawn(s);
        Log("FormCrouchCancel: seal %llX of the cancelled press despawned ok=%d (-3 = alive at the press, left alone), no form t=%.3f",
            (unsigned long long)s, ok, now);
    }
}
static bool Fh4FreshOk(double now, double leftT, bool fresh, bool spawnBegin, uint64_t cap, double capT, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    const int needMs = g_formNeedSealActMs.load();
    const bool sealActOk = needMs <= 0 || now - g_sealEdgeT <= needMs / 1000.0;
    static uint64_t skipLogged = 0;
    if (fresh && !sealActOk && skipLogged != cap) { skipLogged = cap; Log("FormHide=4 skip: seal %llX captured without a seal throw in the last %d ms (summon-type core) - no form t=%.3f", (unsigned long long)cap, needMs, now); }
    // report #19: a trap-type core's yokai came out 10 s after its throw (2.4 s after the last use) 7 m away - the form grabbed and
    // teleported the player. A seal begins a form only within [Spirit] FormNeedUseMs of a soul-core use (the game's accept
    // HasSkill(0xEDC9), a seal/throw action start, or a d-pad LEFT/DOWN press). Universal, 0 = off.
    const int useMs = g_formNeedUseMs.load();
    // report #22: with the orb hooks in, only a use the game really made counts (its seal orb or a seal/throw action). The accept
    // and the d-pad edge are also there for refused presses: 20:02:02.35 a 16127 came out 2.37 s after a refused accept (no orb,
    // no throw, no item used) and v2 rejected it only by 0.17 s.
    const double useT = g_orbHooked.load() ? (std::max)(g_orbT.load(), g_sealEdgeT)
                                           : (std::max)((std::max)(g_rtAcceptT.load(), g_sealEdgeT), leftT);
    const bool useOk = useMs <= 0 || capT - useT <= useMs / 1000.0 || capT <= KnownTransformWaitUntil(useT);
    static uint64_t useSkipLogged = 0;
    if (fresh && !useOk) {
        if (useSkipLogged != cap) { useSkipLogged = cap; Log("FormHide=4 skip: seal %llX came out %.2f s after the last soul-core use (> %d ms) - not this press, no form t=%.3f", (unsigned long long)cap, capT - useT, useMs, now); }
        if (spawnBegin) { spawnUsed = cap; spawnUsedT = capT; } else { attempted = cap; attemptedT = capT; }
    }
    // #66107: an actor that was already in the actor table at the press was not spawned by it (DOWN uses 2/3 began a 9 s form on
    // such a C17E3 and dragged the player 10 m). Rejected for every core, no list.
    const bool bornOk = !AliveAtPress(cap);
    static uint64_t bornSkipLogged = 0;
    if (fresh && useOk && !bornOk) {
        if (bornSkipLogged != cap) { bornSkipLogged = cap; Log("FormHide=4 skip: seal %llX was already alive at the press (%.2f s ago) - not spawned by it, no form t=%.3f", (unsigned long long)cap, now - g_pressSnap.t, now); }
        if (spawnBegin) { spawnUsed = cap; spawnUsedT = capT; } else { attempted = cap; attemptedT = capT; }
    }
    bool freshOk = fresh && sealActOk && useOk && bornOk;
    return freshOk;
}
static void Fh4ArmBegin(uint64_t player, double now, bool padLeft, bool edge, bool freshOk, bool spawnBegin, uint64_t cap, double capT, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn) {
    if ((edge || freshOk) && pendAt <= 0) {
        pendAt = now + (spawnBegin ? 0 : g_fhDelayMs.load() / 1000.0); pendTrig = now; pendEdge = edge; pendPlayer = player;  // the spawn-hit seal is already out: no press delay
        // #66107: the first fresh actor after the press is the one the form binds. In test C a 2nd actor (C17E3) captured during
        // the 400 ms delay replaced the first (16127) and its 9 s life dragged the player. Remember the armed actor.
        pendCap = freshOk ? cap : 0; pendCapT = capT; pendSpawn = spawnBegin;
        { const int fs = g_styleFree.load(), sn = FbStyleNow(); g_fbPressArm.store(fs >= 0 ? fs : sn);  // human #58330
          Log("FormStyle press: free %d A95C %d -> %d", fs, sn, g_fbPressArm.load()); }
        if (padLeft) CoverStartSmoke(player, now);  // human #58146: smoke first, the player vanishes inside it
    }
}
// Fh4BeginGate helpers (split #164678)
static __forceinline bool Fh4DbgCut(const double& now, const bool& fresh, double& pendAt, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, const uint64_t& cap, const double& capT) {
    if (now < g_dbgCutSuppress) {  // pc #59670 DebugForceThrowCut: the faked-cut throw still makes a seal - remove it, no form
        const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
        const bool spawnNew = sc && now >= st && now - st < 2.5 && (sc != spawnUsed || st != spawnUsedT);
        if (fresh || spawnNew) {
            const uint64_t s = fresh ? cap : sc;
            if (fresh) { attempted = cap; attemptedT = capT; }
            if (spawnNew) { spawnUsed = sc; spawnUsedT = st; }
            const int ok = SealQueueDespawn(s);
            Log("DebugForceThrowCut: seal %llX from the cut throw despawned ok=%d, no form t=%.3f", (unsigned long long)s, ok, now);
            g_dbgCutSuppress = now + 0.5;
            pendAt = 0;
            return true;
        }  // the press itself still begins the hide (as a real cut does), so the throw-cancelled end is what gets tested
    }
    return false;
}
static __forceinline void Fh4SpawnCap(const double& now, const bool& edge, bool& fresh, bool& spawnBegin, const uint64_t& spawnUsed, const double& spawnUsedT, uint64_t& cap, double& capT) {
    if (!fresh && !edge) {  // human #58738/#58746: no FormSlot0 capture for some cores (30744) -> the seal spawn hit is the capture (every core, every slot)
        const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
        if (sc && !FormSealExited(sc) && now >= st && now - st < 2.5 && (sc != spawnUsed || st != spawnUsedT) && FormHideSealPresent(g_fhEnd.actorGlobal, sc) != 0) {
            cap = sc; capT = st; fresh = true; spawnBegin = true;
        }
    }
}
static __forceinline bool Fh4FormsOff(const bool& fresh, const bool& spawnBegin, double& pendAt, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, const uint64_t& cap, const double& capT) {
    if (!ScOn() && (pendAt <= 0 || g_pickOff.load())) {  // #81275: a pick-OFF core cancels an already armed begin too
        pendAt = 0;
        // human #61869: forms OFF - the game's own use; mark it so ON later never begins on it
        if (fresh) { if (spawnBegin) { spawnUsed = cap; spawnUsedT = capT; } else { attempted = cap; attemptedT = capT; } }
        return true;
    }
    return false;
}
static __forceinline void Fh4Adopt(const double& now, const bool& fresh, bool& keepArmed, bool& spawnBegin, double& pendTrig, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT, bool& freshOk) {
    if (pendCap && (pendCap != cap || pendCapT != capT) && FormHideSealPresent(g_fhEnd.actorGlobal, pendCap) != 0) {
        Log("FormHide=4 begin keeps the first fresh seal %llX (armed %.2f s ago); later actor %llX is not adopted t=%.3f",
            (unsigned long long)pendCap, now - pendTrig, (unsigned long long)cap, now);
        if (fresh && !spawnBegin) { attempted = cap; attemptedT = capT; }  // the later capture never begins its own form
        if (const uint64_t sc = g_fkSealChr.load(); sc && sc != pendCap) { spawnUsed = sc; spawnUsedT = g_fkSealT; }
        cap = pendCap; capT = pendCapT; spawnBegin = pendSpawn; freshOk = true; keepArmed = true;
    }
}
static bool Fh4BeginGate(uint64_t player, double now, const double& leftT, bool padLeft, bool& edge, bool& keepArmed, bool& spawnBegin, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {
    if (FormSealExited(cap)) return false;
    bool fresh = cap && now >= capT && now - capT < 2.5 && (cap != attempted || capT != attemptedT) &&
                       FormHideSealPresent(g_fhEnd.actorGlobal, cap) != 0;  // pc #57103: only a fresh capture of a live seal begins a form
    spawnBegin = false;
    if (now < g_fcc.suppressUntil) {  // human #122288: a crouch-cancelled press begins no form; a seal it still spawned leaves
        Fh4CrouchCancelSeal(now, fresh, cap, capT, attempted, attemptedT, spawnUsed, spawnUsedT);
        pendAt = 0;
        return false;
    }
    if (Fh4DbgCut(now, fresh, pendAt, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT)) return false;
    Fh4SpawnCap(now, edge, fresh, spawnBegin, spawnUsed, spawnUsedT, cap, capT);
    if (Fh4FormsOff(fresh, spawnBegin, pendAt, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT)) return false;
    bool freshOk = Fh4FreshOk(now, leftT, fresh, spawnBegin, cap, capT, attempted, attemptedT, spawnUsed, spawnUsedT);
    // human #58117: the trigger arms pendAt; the begin runs once it is due (delay 0 = same tick, exactly as before)
    Fh4ArmBegin(player, now, padLeft, edge, freshOk, spawnBegin, cap, capT, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn);
    if (pendAt <= 0) return false;
    if (pendPlayer != player || now - pendAt > 2.5) { pendAt = 0; return false; }
    if (now < pendAt) return false;
    Fh4Adopt(now, fresh, keepArmed, spawnBegin, pendTrig, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT, freshOk);
    pendCap = 0;
    edge = pendEdge && !(freshOk && g_fhDelayMs.load() > 0);  // a capture that came in during the delay is adopted as a capture begin
    pendAt = 0;
    return edge || freshOk;
}
static void Fh4BeginApply(uint64_t player, double now, bool edge, bool keepArmed, bool spawnBegin, double pendTrig, uint64_t cap, double capT, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT) {
    if (Rd(player + g_fh4HideOff.load(), g_fh4.hide) && Rd(player + g_fh4BlendOff.load(), g_fh4.blend) && std::isfinite(g_fh4.blend)) {
        // human #58208: started = the trigger, not the delayed begin: the DOWN seal's spawn hit lands inside the delay and was missed
        FormFollowGroundBegin(player);
        g_fh4.owner = player; g_fh4.started = pendTrig > 0 && pendTrig <= now ? pendTrig : now; g_fh4Fault.store(false);
        g_formUseTick.store(GetTickCount());  // human #60993: Training's infinite soul core keys off any form start
        // #66107: the x8 RunThrow window belongs to this accept only up to the hide. Test C: after a no-seal press hide ended at 0.58 s the
        // window (1.2 s) came back -> a 2nd 'rate 1.000 -> 8.000' on the idle player. Close it here so no end can re-open it.
        if (g_rtT0.exchange(-100) > -50) Log("RunThrow: closed at the form/hide begin - normal speed after it t=%.3f", now);
        FormBlockSet(true);
        if (!edge) {
            g_fh4.seal = attempted = cap; g_fh4.capT = attemptedT = capT;
            if (keepArmed && !spawnBegin) g_fh4.keepSeal = true;
            if (spawnBegin) { g_fh4.fromSpawn = true; spawnUsed = cap; spawnUsedT = capT; Log("FormHide=4 begin from the seal spawn hit (no FormSlot0 capture) seal=%llX desc=%X t=%.3f", (unsigned long long)cap, g_fkSealDesc.load(), now); }
            FormHideEndBegin(player, cap); FormHideEndReason(player, cap, now);
        }
        if (!Fh4Apply(player)) { g_fh4Fault.store(true); Fh4Restore(player); }
        else Log("FormHide=4 begin player=%llX seal=%llX root=%llX t=%.3f",
            (unsigned long long)player, (unsigned long long)g_fh4.seal, (unsigned long long)g_fh4.root, now);
    }
}
static __forceinline void Fh4BeginTick(uint64_t player, double now, const double& leftT, bool padLeft, bool& edge, bool& keepArmed, bool& spawnBegin, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {
    if (g_fhMode.load() == 4 && g_fh4Ready.load() && player && Fh4BeginGate(player, now, leftT, padLeft, edge, keepArmed, spawnBegin, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT)) {
        Fh4BeginApply(player, now, edge, keepArmed, spawnBegin, pendTrig, cap, capT, attempted, attemptedT, spawnUsed, spawnUsedT);
    }
}
static void Fh4PressQueueTick() {
    PressGhostTick();
    switch (pressq::Tick(g_pressQ, GetTickCount64(), g_ghostSeal.load() != 0, g_fh4.owner != 0 || g_fbActive.load(), g_pickLearned.load(), [](bool first) {
        const double now = Now();
        // The physical press can snapshot the dying old seal. Once it unlinks, its pooled address
        // may be reused by this replay's new seal. Capture actors still alive BEFORE publishing input.
        // Retries are the same logical press: recapturing could blacklist its delayed new spawn.
        if (first) {
            const bool ok = PressSnapTake(now);
            Log("FormCore queued press snapshot: %zu live actors%s t=%.3f", g_pressSnap.nodes.size(),
                ok ? "" : " - actor table unreadable, no snapshot", now);
        }
        g_pickT.store(now); g_pickLearned.store(false);
    })) {
    case pressq::Step::Pulse:
        Log("FormCore queued press fired: dir=%c try %d t=%.3f", g_pressQ.dir.load() == 1 ? 'L' : 'D', g_pressQ.tries.load(), Now());
        break;
    case pressq::Step::Done: Log("FormCore queued press: new seal spawned t=%.3f", Now()); break;
    case pressq::Step::Expired: Log("FormCore queued press: dropped after %d ms t=%.3f", (int)pressq::kWindowMs, Now()); break;
    case pressq::Step::GaveUp: Log("FormCore queued press: no seal after %d tries, gave up t=%.3f", pressq::kMaxTries, Now()); break;
    default: break;
    }
}
static void Fh4GhostSealTick(double now) {
    if (const uint64_t gs = g_ghostSeal.load()) {  // pc #57569: keep the ghost seal hidden; drop it once it is gone (or after 20 s)
        const int pr = FormHideSealPresent(g_fhEnd.actorGlobal, gs);
        if (pr == 0 || now - g_ghostT.load() > 20) {
            g_ghostSeal.store(0);
            if (g_tailSeal.load() == gs) g_tailSeal.store(0);
            if (pr == 0) FormSizeForget(gs);  // regression #143392: freed while the ghost, it never updates again, so no restore runs
            Log("SealGhostExit: seal %llX %s %.3f s after the last hit t=%.3f", (unsigned long long)gs, pr == 0 ? "despawned by itself" : "timeout (20 s)",
                now - g_ghostT.load(), now);
        } else if (pr == 1) GhostHideSealLive(gs);
    }
}
static void Fh4PrimarySeal(uint64_t player, uint64_t& cap, double& capT) {
    double primaryAt = 0;
    const uint64_t primary = PressPrimarySeal(&primaryAt);
    if (primary) {
        cap = primary; capT = primaryAt;
        AcquireSRWLockExclusive(&g_fh4Lock);
        if (g_fh4.owner && g_fh4.seal && g_fh4.seal != primary && !g_ghostReq.load()) {
            Log("FormPrimary: promote %llX -> %llX for pressed core %X", (unsigned long long)g_fh4.seal,
                (unsigned long long)primary, g_pickCore.load());
            g_fh4.seal = primary; g_fh4.capT = primaryAt; g_fh4.keepSeal = true;
            FormHideEndBegin(player, primary);
        }
        ReleaseSRWLockExclusive(&g_fh4Lock);
    }
}
// pc #56435: 1 line/s cost report (ticks/s ~ game frames/s)
static void Fh4PerfTick(double now) {
    static double nextPerf = 0;
    g_fh4Perf.ticks.fetch_add(1);
    if (now >= nextPerf) {
        LARGE_INTEGER fq; QueryPerformanceFrequency(&fq);
        if (nextPerf > 0 && (g_scProbes.load() || g_sieLog.load()))
            Log("FH4perf ticks=%ld parts=%ld mult=%ld alpha=%ld writes=%ld ours=%.0fus holding=%d mask=%X t=%.3f", g_fh4Perf.ticks.exchange(0),
                g_fh4Perf.parts.exchange(0), g_fh4Perf.mult.exchange(0), g_fh4Perf.alpha.exchange(0), g_fh4Perf.writes.exchange(0),
                g_fh4Perf.qpc.exchange(0) * 1e6 / (double)fq.QuadPart, g_fh4.owner != 0, g_fh4Mask.load(), now);
        nextPerf = now + 1;
    }
}
static void Fh4HoldLog(uint64_t player, double now) {
    if (g_fh4.owner && player == g_fh4.owner && now >= g_fh4.nextLog) {
        uint8_t h = 255; float b = -1, k6 = -1, k8 = -1;
        Rd(player + g_fh4HideOff.load(), h); Rd(player + g_fh4BlendOff.load(), b);
        uint64_t root = 0;
        if (Rd(player + 0x20, root) && root && root == g_fh4.root) {
            Rd(root + 0x248, k6); Rd(root + 0x3A8, k8);
        }
        float sp[4] = {}, pp[4] = {};
        if (g_fh4.seal) Copy(sp, g_fh4.seal + 0x110, 16);
        Copy(pp, player + 0x110, 16);
        Log("FormHide=4 hold B440=%u B444=%.6f k6=%.6f k8=%.6f age=%.3f fault=%d player=%.0f %.0f %.0f seal=%.0f %.0f %.0f follow=%d",
            (unsigned)h, b, k6, k8, now - g_fh4.started, g_fh4Fault.load(), pp[0], pp[1], pp[2], sp[0], sp[1], sp[2], g_fh4.follow);
        g_fh4.nextLog = now + 1;
    }
}
void FormHide4Tick(uint64_t player) {
    static bool leftWas = false;
    static double pendAt = 0, pendTrig = 0; static bool pendEdge = false; static uint64_t pendPlayer = 0;  // human #58117
    static uint64_t pendCap = 0; static double pendCapT = -1; static bool pendSpawn = false;  // #66107: the actor a fresh begin was armed with
    bool keepArmed = false;
    static uint64_t attempted = 0;
    static double attemptedT = -1;
    bool spawnBegin = false;
    static uint64_t spawnUsed = 0; static double spawnUsedT = -1;  // a spawn-hit seal begins one form only (the end resets 'attempted' to the FormSlot0 capture)
    Fh4PressQueueTick();
    if (g_fhMode.load() != 4 && !g_fh4.owner && !g_ghostSeal.load()) return;
    uint64_t cap = g_fs0CapChr.load(); double capT = g_fs0CapT; const double now = Now();
    FormSteerPoll(now);  // human #130513: FormSteer / FormSteerCm follow the ini while the game stays open
    Fh4GhostSealTick(now);
    if (g_fhMode.load() != 4 && !g_fh4.owner) return;
    Fh4PrimarySeal(player, cap, capT);
    if (g_fh4.owner && (g_fh4.fromSpawn || g_fh4.keepSeal)) { cap = g_fh4.seal; capT = g_fh4.capT; }  // keep the spawn-hit seal (FormSlot0 never captures it)
    else if (g_fh4.owner && !g_fh4.seal) {  // #81879: binding is required even when follow is OFF (pin mode).
        const uint64_t sc = g_fkSealChr.load(); const double st = g_fkSealT;
        if (sc && st >= g_fh4.started - .05 && !(cap && capT >= g_fh4.started - .05) && now - st >= 0.3 && !AliveAtPress(sc)) {
            Log("FormHide=4 seal from spawn hit (no FormSlot0 capture) chr=%llX desc=%X t=%.3f", (unsigned long long)sc, g_fkSealDesc.load(), now);
            cap = sc; capT = st; g_fh4.fromSpawn = true;
        }
    }
    Fh4PerfTick(now);
    const bool left = (PadButtons(nullptr, nullptr) & 4) != 0;
    bool edge = g_fhPress.load() &&  // human #58117: not const, a delayed begin restores the edge it was armed with
        ((left && !leftWas && g_fhPress.load() != 2) || FhSealActTick(player, cap, capT, now));
    static double leftT = -9;  // human #58146: only a form started within 1 s of a d-pad LEFT press gets the cover
    if (left && !leftWas) leftT = now;
    static bool downWas = false;  // human #58208: the DOWN (traveling) core gets the same cover
    const bool down = (PadButtons(nullptr, nullptr) & 2) != 0;  // XINPUT_GAMEPAD_DPAD_DOWN
    if (down && !downWas) leftT = now;
    if (left && !leftWas) g_pressSlot.store(1);  // #61200: which d-pad slot this form came from (its own start-smoke template)
    if (down && !downWas) g_pressSlot.store(2);
    downWas = down;
    const bool padLeft = now - leftT < 1.0;
    leftWas = left;
    {   // #66107: the first soul-core use signal of a press (d-pad edge, the game's accept, the seal/throw action) snapshots the live actors
        static double lastSig = -100;
        const double rt = g_rtAcceptT.load(), sig = (std::max)((std::max)(rt, g_sealEdgeT), leftT);
        if (sig > lastSig + 1e-6) {
            lastSig = sig;
            // report #22: a refused press (no orb, no throw) still took a snapshot, and the 2.5 s rule then kept it for the next real press
            // (20:01:40.58 refused -> 42.86 real, 2.3 s). Its actors may die and their pooled addresses come back as the real yokai
            // (214C6A523F0 was B18D3, then 16127) -> wrongly 'alive at the press'. A snapshot the game never followed with a use is replaced.
            const bool unused = g_pressSnap.t > 0 && sig - g_pressSnap.t > 0.3 && g_orbHooked.load() && !UseConfirmedSince(g_pressSnap.t);
            // TASK #144253 (human #144249 'teleported into another entity mid transformation'): live 02:39:11.65 snapshot, 92E03 yokai
            // 1584937F360 spawned 11.73 and its form ended 13.62; the next press (13.65, Transform 17D62) came 2.2 s after the snapshot, so the
            // 2.5 s rule kept it. That address, freed and reused by another actor 86 m away, was 'spawned after the press' and the form bound it
            // (14.23), warping the player there. A snapshot is one press: once a form has ended after it, the next signal takes a new one.
            const bool finished = g_pressSnap.t > 0 && g_formEndT > g_pressSnap.t;
            if ((sig - g_pressSnap.t > 2.5 || unused || finished) && now - sig < 0.25) {
                const bool ok = PressSnapTake(now);
                Log("FormHide=4 press snapshot: %zu live actors%s (a form binds only an actor spawned after this) t=%.3f",
                    g_pressSnap.nodes.size(), ok ? "" : " - actor table unreadable, no snapshot", now);
                if (ScOn()) ScUseGameStart(now);  // TASK #146224: a use without a d-pad edge still gets its SoulCoreUse lines
            }
        }
    }
    FccCoreTick(now);  // human #122288: core count guard after a crouch cancel
    const bool fccEnd = g_fccEndReq.exchange(false) && now - g_fcc.cancelT < 1.0;  // never a stale request on a later form
    AcquireSRWLockExclusive(&g_fh4Lock);
    if (fccEnd && !g_fh4.owner) {  // human #122288: crouch inside the window before the begin -> the armed begin is dropped
        Log("FormCrouchCancel: no form up yet - armed begin %s dropped, no hide t=%.3f", pendAt > 0 ? "(pending)" : "(none)", now);
        pendAt = pendTrig = 0; pendEdge = pendSpawn = false; pendPlayer = pendCap = 0; pendCapT = -1;
    }
    if (g_fh4.owner) {
        Fh4OwnerTick(player, now, fccEnd, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT);
    } else {
        Fh4BeginTick(player, now, leftT, padLeft, edge, keepArmed, spawnBegin, pendAt, pendTrig, pendEdge, pendPlayer, pendCap, pendCapT, pendSpawn, attempted, attemptedT, spawnUsed, spawnUsedT, cap, capT);
    }
    Fh4HoldLog(player, now);
    ReleaseSRWLockExclusive(&g_fh4Lock);
}

void FormHideDirectTick(uint64_t pchr) {
    static uint64_t owner = 0, seal = 0, attempted = 0, extra = 0, extraDone = 0, sealAtHide = 0;  // sealAtHide: g_fkSealChr when the seal was bound
    static double attemptedT = -1, hideT = 0, pressT = 0;
    static uint8_t saved = 0, extraSaved = 0;
    static int pins = 0;
    static bool wasLeft = false;
    const int mode = g_fhMode.load();
    const uint64_t cap = g_fs0CapChr.load();
    const double capT = g_fs0CapT;
    const double now = Now();
    if (!owner && mode != 3) return;
    uint32_t hideOff = g_fh4HideOff.load();
    auto guarded = [&]() {
        uint32_t ho = 0;
        if (!Fh4CheckSetHide(&ho)) return false;
        hideOff = ho;
        g_fh4HideOff.store(ho);
        g_fh4BlendOff.store(ho + 4u);
        return true;
    };
    bool leftEdge = false, actEdge = false;
    if (g_fhPress.load() && mode == 3) {
        const bool left = (PadButtons(nullptr, nullptr) & 0x0004) != 0;  // XINPUT_GAMEPAD_DPAD_LEFT
        const bool padEdge = left && !wasLeft;
        wasLeft = left;
        if (padEdge) Log("FormHide=3 pad LEFT edge (XInput) t=%.3f", now);
        leftEdge = padEdge && g_fhPress.load() != 2;  // FormHidePress=2: seal action only, the pad edge is logged for timing
        actEdge = FhSealActTick(pchr, cap, capT, now);  // pc #55814: pad-independent
    }
    if (owner) {
        if (pchr != owner) {
            Log("FormHide=3 abandon: player changed %llX -> %llX; no stale-pointer restore", (unsigned long long)owner, (unsigned long long)pchr);
            owner = 0;
            g_fhEnd.active = false;
            return;
        }
        const char* reason = nullptr;
        if (!seal) {  // press-hide waiting for the seal capture
            if (mode == 3 && cap && capT >= pressT - 0.05) {
                seal = attempted = cap;
                sealAtHide = g_fkSealChr.load();
                attemptedT = capT;
                hideT = now;
                pins = 0;
                FormHideEndBegin(pchr, cap);
                FormHideEndReason(pchr, cap, hideT);
                Log("FormHide=3 press-hide adopted seal=%llX %.3f s after the press t=%.3f", (unsigned long long)cap, capT - pressT, now);
                return;
            }
            reason = mode != 3 ? "mode-change" : now - pressT > 2.5 ? "press-no-seal-2.5s" : nullptr;
        } else {
            reason = mode != 3 ? "mode-change" : cap != seal || capT != attemptedT ? "capture-change" : FormHideEndReason(pchr, seal, hideT);
        }
        if (!reason) {
            if (!seal) return;
            if (FormPin(pchr, seal) && (++pins == 1 || pins % 600 == 0)) Log("FormHide=3 pin #%d t=%.3f", pins, now);
            const uint64_t sc = g_fkSealChr.load();
            if (g_fhExtra.load() && sc && sc != seal && sc != pchr && sc != sealAtHide && sc != extraDone && guarded()) {  // only a chr loaded after binding
                extraDone = sc;
                uint8_t eb = 0xFF, ea = 0xFF;
                const uint8_t hide = 1;
                const bool ok = Rd(sc + hideOff, eb) && WrBytes(sc + hideOff, &hide, 1) && Rd(sc + hideOff, ea) && ea == 1;
                if (ok) { extra = sc; extraSaved = eb; }
                Log("FormHide=3 EXTRA seal chr=%llX hide byte %u->%u ok=%d t=%.3f", (unsigned long long)sc, (unsigned)eb, (unsigned)ea, ok, now);
            }
            return;
        }
        uint8_t current = 0xFF, after = 0xFF;
        if (!guarded() || !Rd(owner + hideOff, current)) return;  // keep ownership so a later tick can retry
        if (extra) {  // only touch the extra chr while it is provably still a live actor
            // TASK #164655: g_fhEnd.actorGlobal is only set by FormHideEndBegin with FormHideUntilEnd=1; with UntilEnd=0 it stayed 0, the
            // walk read -1 and the EXTRA seal chr kept its hide byte forever. Resolve the actor table on its own (same guard as the begin).
            const int present = FormHideSealPresent(ActorTableGlobal(), extra);
            uint8_t ec = 0xFF;
            const bool eok = present == 1 && Rd(extra + hideOff, ec) && ec == 1 && WrBytes(extra + hideOff, &extraSaved, 1);
            Log("FormHide=3 EXTRA restore chr=%llX present=%d byte=%u ok=%d", (unsigned long long)extra, present, (unsigned)ec, eok);
            extra = 0;
        }
        if (current != 1) {
            Log("FormHide=3 restore skipped (%s): byte changed externally to %u; saved=%u", reason, (unsigned)current, (unsigned)saved);
            owner = 0;
            g_fhEnd.active = false;
            return;
        }
        const bool ok = WrBytes(owner + hideOff, &saved, 1) && Rd(owner + hideOff, after) && after == saved;
        Log("FormHide=3 RESTORE (%s) player=%llX saved=%u byte=%u->%u ok=%d pins=%d t=%.3f", reason, (unsigned long long)owner,
            (unsigned)saved, (unsigned)current, (unsigned)after, ok, pins, now);
        if (ok) { owner = 0; g_fhEnd.active = false; }
        return;
    }
    const bool press = (leftEdge || actEdge) && pchr;
    if (!press && (mode != 3 || !pchr || !cap || now < capT || (attempted == cap && attemptedT == capT))) return;
    if (!press) { attempted = cap; attemptedT = capT; }
    if (!ScOn()) return;  // human #61869: forms OFF = no new mode-3 hide
    if (!guarded()) { Log("FormHide=3: full 29-byte A550E8 guard differs - skipped"); static bool s_off = false; if (!s_off) { s_off = true; PSkip_Off("SoulCores", "FormHide=3", "FormHide"); } return; }  // #163749
    uint8_t before = 0xFF, after = 0xFF;
    if (!Rd(pchr + hideOff, before)) { Log("FormHide=3: hide-byte read failed - skipped"); return; }
    const uint8_t hide = 1;
    const bool wrote = WrBytes(pchr + hideOff, &hide, 1);
    if (wrote) {  // retain the backup even if the readback fails
        owner = pchr;
        saved = before;
        hideT = now;
        pins = 0;
        extra = 0;
        if (press) {
            seal = 0;
            pressT = now;
        } else {
            seal = cap;
            sealAtHide = g_fkSealChr.load();
            FormHideEndBegin(pchr, cap);
            FormHideEndReason(pchr, cap, hideT);  // observe the initial live state immediately
        }
    }
    const bool ok = wrote && Rd(pchr + hideOff, after) && after == hide;
    Log("FormHide=3 APPLY (%s) player=%llX saved=%u byte=%u->%u ok=%d seal=%llX untilEnd=%d t=%.3f", press ? (actEdge ? "seal action" : "seal press") : "capture",
        (unsigned long long)pchr, (unsigned)before, (unsigned)before, (unsigned)after, ok, (unsigned long long)(press ? 0 : cap), g_fhUntilEnd.load(), now);
}
// FormHideTick helpers (split #163701)
static __forceinline void FormHideOwnerChangedEnd(uint64_t& undone, const uint64_t& done) {
    Log("FormHideUntilEnd abandon: native player changed; no unhide on replacement player");
    g_fhEnd.active = false;
    undone = done;
}
void FormHideTick(uint64_t pchr) {
    static uint64_t done = 0, undone = 0;
    static double hideT = 0;
    static int pins = 0;
    const uint64_t cap = g_fs0CapChr.load();
    if (!pchr || !cap) return;
    if (!ScOn() && done != cap) { done = undone = cap; return; }  // human #61869: forms OFF = no new native hide
    if (g_fhUntilEnd.load() && g_fhEnd.active && g_fhEnd.player != pchr) {
        FormHideOwnerChangedEnd(undone, done);
        return;
    }
    auto call = [&](uint8_t h) {
        uint32_t ho = 0;
        if (!Fh4CheckSetHide(&ho)) { Log("FormHide: A550E8 bytes differ - skipped"); static bool s_off = false; if (!s_off) { s_off = true; PSkip_Off("SoulCores", "FormHide", "FormHide"); } return false; }  // #163749
        g_fh4HideOff.store(ho);
        g_fh4BlendOff.store(ho + 4u);
        uint8_t before = 0xFF, after = 0xFF;
        Rd(pchr + ho, before);
        bool ok = true;
        __try {
            ((void (*)(uint64_t, uint8_t))(GameAt(Grva(kSetHideModelFn))))(pchr, h);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ok = false;
        }
        Rd(pchr + ho, after);
        Log("FormHide A550E8(player %llX, %u) ok=%d [chr+%X] %u->%u seal chr %llX t=%.3f", (unsigned long long)pchr, h, ok, ho, before, after,
            (unsigned long long)cap, Now());
        return ok;
    };
    if (done != cap) {  // pc #55665: hide on the capture frame (was +0.5 s, the throw showed)
        done = cap;
        hideT = Now();
        pins = 0;
        if (call(1)) {
            FormHideEndBegin(pchr, cap);
            FormHideEndReason(pchr, cap, hideT);
        }
    }
    if (done == cap && undone != cap) {
        if (const char* reason = FormHideEndReason(pchr, cap, hideT)) {
            const bool ok = call(0);
            if (ok || !g_fhUntilEnd.load()) { undone = cap; g_fhEnd.active = false; }
            Log("FormHide: unhide (%s) ok=%d, %d seal pins", reason, ok, pins);
        } else if (g_fhMode.load() >= 2) {
            if (FormPin(pchr, cap)) ++pins;
        }
    }
}
// pc #55633 [Spirit] SealLife=1: why the seal chr despawns ~5 s after capture. (a) 2BFC90 (actor registry unlink, rdx = actor) logs every
// actor removed 0..40 s after a capture with a deep return chain, marking the captured / spawn seal chrs; (b) snapshots the captured seal chr
// [0,C000) and its [+3A0] ext [0,2000) at capture +0.3/+1.3/+2.3/+3.3/+4.3 s and logs 4-byte fields that move like a clock (float +-0.5..1.5/s,
// steady; or int +20..200/s). SealKeepOff=<hex>[,<hex>..] (offsets into the seal chr, 'e' prefix = ext) + SealKeepSec: hold those floats at their
// capture +0.5 s value until capture + SealKeepSec (default 25).
std::atomic<int> g_slMode{0};
uint32_t g_slKeepOff[8] = {};
bool g_slKeepExt[8] = {};
int g_slKeepN = 0;
double g_slKeepSec = 25;
double g_slScanAt = 0.3;  // SealLifeScanAtMs: first clock-scan sample after capture
std::atomic<int> g_slLoop{0};
uint32_t g_slLoopMotion = 0;
double g_slLoopAt = 4.0, g_slLoopEvery = 4.0;
void HkSealUnlink(uint64_t, uint64_t actor, uint64_t, uint64_t, const uint64_t* sp) {
    if (!g_slMode.load() || !actor) return;
    const uint64_t cap = g_fs0CapChr.load();
    const double t = Now(), dt = t - g_fs0CapT;
    if (!cap || dt < 0 || dt > 40) return;
    const bool isCap = actor == cap, isSeal = actor == g_fkSealChr.load() || actor == g_fkAppSeal.load();
    static std::atomic<int> n{0};
    if (!isCap && !isSeal && n.load() >= 30) return;
    if (n.fetch_add(1) >= 60) return;
    uint32_t key = 0;
    Rd(actor, key);
    char via[600] = "";
    size_t vl = 0;
    int found = 0;
    for (int k = 0; k < 400 && found < 14 && vl + 40 < sizeof(via); ++k) {
        const uint64_t v = StackArg(sp, k);
        if (!LooksLikeRet(v)) continue;
        vl += (size_t)snprintf(via + vl, sizeof(via) - vl, " +%llX(fn %X)", (unsigned long long)(v - g_base), FnStart(v));
        ++found;
    }
    Log("SealLife UNLINK actor=%llX key>>4=%X cap=%d seal=%d dtCap=%.3f via%s t=%.3f", (unsigned long long)actor, key >> 4, isCap, isSeal, dt,
        vl ? via : " -", t);
}
// SealDefer=1 (pc #55633): the seal chr leaves through the despawn queue: 681044(mgr+BD0, actor) (callers: wrapper 681E9C at 681EB6, and
// E462E1), drained by 5BC9A0 -> 2BF7E8 unlink. Both E8 sites are retargeted; while capture < SealKeepSec a request for the captured seal chr is
// held (not queued) and re-issued by SealLifeTick at the deadline or on a new capture. Other actors pass straight through.
std::atomic<int> g_sdMode{0};
uint64_t g_seoForce = 0;  // SealEndOnIdle: this seal's own despawn request passes SealDefer
void (*g_sdOrig)(uint64_t, uint64_t) = nullptr;
uint64_t g_sdHeld = 0, g_sdList = 0;
int g_sdSkips = 0;
double g_sdHeldT = 0;
// pc #59670 TEST ONLY: [Spirit] DebugHoldSeal=N swallows every despawn request (the game's and ours) for the seal of every Nth form, for
// up to DebugHoldSealSec (default 35) after its capture, then re-issues the last one - a yokai that will not leave, to prove FormMaxSec and
// the SealEndOnIdle retry / forced end. 0 = off (release).
std::atomic<int> g_dbgHoldSeal{0}, g_dbgHoldSec{35};
uint64_t g_dbgHeld = 0, g_dbgHoldFor = 0;
int g_dbgHeldN = 0;
void HkDespawnEnq(uint64_t list, uint64_t actor) {
    const uint64_t cap = g_fs0CapChr.load();
    // not in the first 0.5 s: a request then is for the previous object at a reused address (swallowing it crashed the game, pc2 run A)
    if (actor && actor == g_dbgHoldFor && Now() - g_fs0CapT >= 0.5 && Now() - g_fs0CapT < g_dbgHoldSec.load()) {
        if (!g_dbgHeldN++) Log("DebugHoldSeal: despawn request for seal %llX swallowed (caller +%llX) t=%.3f", (unsigned long long)actor,
            (unsigned long long)((uint64_t)_ReturnAddress() - g_base), Now());
        g_dbgHeld = actor;
        return;
    }
    if (actor && actor == cap) {
        const double dt = Now() - g_fs0CapT;
        if (g_sdMode.load() && dt >= 0 && dt < g_slKeepSec && actor != g_seoForce) {
            if (!g_sdHeld) {
                g_sdHeldT = Now();
                Log("SealDefer HOLD despawn request seal=%llX list=%llX caller=+%llX dtCap=%.3f", (unsigned long long)actor, (unsigned long long)list,
                    (unsigned long long)((uint64_t)_ReturnAddress() - g_base), dt);
            }
            g_sdHeld = actor;
            g_sdList = list;
            ++g_sdSkips;
            return;
        }
        Log("SealDefer pass despawn request seal=%llX caller=+%llX dtCap=%.3f", (unsigned long long)actor, (unsigned long long)((uint64_t)_ReturnAddress() - g_base), dt);
    }
    g_sdOrig(list, actor);
}
void SealDeferRelease(const char* why) {
    if (!g_sdHeld || !g_sdOrig) return;
    const uint64_t a = g_sdHeld, l = g_sdList;
    g_sdHeld = 0;
    const int pr = FormHideSealPresent(ActorTableGlobal(), a);  // report #67: a held request must not queue a seal the game already freed
    if (pr != 1) {
        Log("SealDefer RELEASE (%s) seal=%llX dropped, present=%d (already gone or table unreadable), %d requests swallowed", why,
            (unsigned long long)a, pr, g_sdSkips);
        g_sdSkips = 0;
        return;
    }
    int ok = 1;
    __try { g_sdOrig(l, a); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    Log("SealDefer RELEASE (%s) seal=%llX queued ok=%d held %.1f s, %d requests swallowed", why, (unsigned long long)a, ok, Now() - g_sdHeldT, g_sdSkips);
    g_sdSkips = 0;
}
// Queue the seal's despawn through 681E9C (the game's own wrapper: [4745348]+BD0 -> 681044, natural caller +681EBB), byte-checked.
// Returns 1 ok, 0 fault, -1 bytes not found (off). A SealDefer hold lets this request through (g_seoForce).
int SealQueueDespawn(uint64_t cap) {
    static int bytesOk = -1;
    if (bytesOk < 0) {
        static const uint8_t want[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D};
        uint8_t b[sizeof(want)] = {};
        bytesOk = Copy(b, GameAt(Grva(kSealDespawnFn)), sizeof(b)) && !memcmp(b, want, sizeof(want));
        if (!bytesOk) { Log("SealEnd: 681E9C bytes not found in this update - off"); PSkip_Off("SoulCores", "SealEnd", "SealEndOnHit"); }  // #163749
    }
    if (!bytesOk) return -1;
    // report #67: never queue an actor that is not in the actor table. FormCap queued seal 25243899130 in the frame the game had already
    // despawned it; the despawn drain (5BC9A0 -> 2BF7E8) then read the freed chr's +3B0 and crashed (Nioh3.exe+2BF847). -1 (table
    // unreadable) is not proof of life either. -2 = not queued (gone or unknown).
    const int pr = FormHideSealPresent(ActorTableGlobal(), cap);
    if (pr != 1) {
        Log("SealQueueDespawn: seal %llX not queued, present=%d (already gone or table unreadable) t=%.3f", (unsigned long long)cap, pr, Now());
        return -2;
    }
    int ok = 1;
    g_seoForce = cap;
    __try { ((void (*)(uint64_t))(GameAt(Grva(kSealDespawnFn))))(cap); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    g_seoForce = 0;
    return ok;
}
// SealEndOnIdle=1 (pc #56896, ally trace #56896): the captured seal yokai plays its attack action(s) and, for some cores, then idles until the
// game's own despawn request. Ibaraki 5129B: action C53 for 4.87 s, then 0x1 (idle) 0.84 s, then despawn. A2ACB: C53 -> C56 -> C57 (multi-part)
// and despawn with no idle. Action id = PlayerActId(seal) ([[[[chr+3B0]+8]+E8]]). On the first attack -> idle (0x1) edge we queue the despawn
// ourselves through 681E9C (the game's wrapper: [4745348]+BD0 -> 681044, same path as the natural caller +681EBB), so FormHide=4 ends on
// seal-despawn. Never on a hit: only when the action itself becomes idle. A held SealDefer request is released instead.
std::atomic<int> g_seoMode{0};
// SealEndOnIdleTick helpers (split #164821)
static __forceinline void SeoStuckCheck(const uint64_t cap, const double& queuedT, int& stuck) {
    const double now = Now();
    const int pr = FormHideSealPresent(g_fhEnd.actorGlobal, cap);
    if (pr == 0) { Log("SealEndOnIdle seal=%llX gone %.3f s after our despawn%s", (unsigned long long)cap, now - queuedT, stuck ? " (after the retry)" : ""); stuck = 2; }
    else if (pr == 1 && stuck == 0 && now - queuedT >= 1.0) {
        stuck = 1;
        const int ok = SealQueueDespawn(cap);
        Log("SealEndOnIdle seal=%llX still alive %.3f s after the despawn - retry queued ok=%d t=%.3f", (unsigned long long)cap, now - queuedT, ok, now);
    } else if (pr == 1 && stuck == 1 && now - queuedT >= 2.0) {
        stuck = 2;
        const bool form = g_fh4.owner && g_fh4.seal == cap;
        if (form) { g_fh4ForceWhy = "idle-despawn-stuck"; g_fh4ForceEnd.store(cap); }
        Log("SealEndOnIdle seal=%llX still alive %.3f s after despawn + retry - %s t=%.3f", (unsigned long long)cap, now - queuedT,
            form ? "forcing the form end (seal held invisible)" : "no form on it, left alone", now);
    }
}
void SealEndOnIdleTick() {
    if (!g_seoMode.load()) return;
    static uint64_t lastCap = 0;
    static bool seenAtk = false, fired = false;
    static uint32_t lastId = 0;
    static double queuedT = 0;  // pc #59670 (pc2 #59665): our despawn was queued ok=1 but the yokai stayed 45 s - check it really went
    static int stuck = 0;       // 0 watching, 1 retried, 2 done
    const uint64_t cap = g_fs0CapChr.load();
    if (cap != lastCap) { lastCap = cap; seenAtk = false; fired = false; lastId = 0; queuedT = 0; stuck = 0; }
    if (cap && fired && queuedT > 0 && stuck < 2) {
        SeoStuckCheck(cap, queuedT, stuck);
    }
    if (!cap || fired) return;
    const uint32_t id = PlayerActId(cap);
    if (id == 0xFFFF || id == 0xFFFFFFFF || id == 0) return;
    if (id != 1) { seenAtk = true; lastId = id; return; }
    if (!seenAtk) return;
    fired = true;
    const double dt = Now() - g_fs0CapT;
    if (g_sdHeld == cap) {
        Log("SealEndOnIdle seal=%llX action 0x%X -> idle 0x1 dtCap=%.3f: releasing held SealDefer request", (unsigned long long)cap, lastId, dt);
        SealDeferRelease("idle");
        return;
    }
    const int ok = SealQueueDespawn(cap);
    if (ok < 0) return;
    if (ok > 0) queuedT = Now();
    Log("SealEndOnIdle seal=%llX action 0x%X -> idle 0x1 dtCap=%.3f: despawn queued via 681E9C ok=%d t=%.3f", (unsigned long long)cap, lastId, dt, ok, Now());
}
// human #61026 (#61000): [Spirit] SealIdleEnd=1 - ONE end rule for every soul core, no per-core table: the form ends (the existing ghost exit +
// exit smoke, same path as the last-hit end) the moment the seal yokai's attack animation is over, before it shows its idle pose.
// Signals, read every frame from the bound seal chr:
//   action id [[ctrl+E8]] (ctrl = [[chr+3B0]+8], PlayerActId), its row motion u16 [[[ctrl+E8]+20]+20] and file act u16 [row+C]
//   (Nioh3CamKiProbe ReadAction), and the main motion player of mo = [chr+40]: frame float +290, end frame float +320, play rate +324,
//   loop byte +339 (notes boss-speed-lever-22389: 93B66C does mo+290 += dt * mo+324, end +320, loop +339).
// The attack is over on the first of (after a non-idle attack action was seen and SealIdleMinMs after the bind):
//   act  : the action becomes 0x1 (idle; Ibaraki 5129B C53 -> 0x1, ally trace #56896)
//   loop : (SealIdleLoop=1) a looping motion starts right after a non-looping one that played to its end frame (idle motions loop)
//   hold : (SealIdleHold=1) a non-looping motion sits on its end frame, rate > 0, frame not moving, for SealIdleHoldMs (default 100)
// SealIdleEnd=1: these are the only end rule (the hit / [SealLastHit] ends and the early lead smoke are off; FormMaxSec stays, a core
// whose idle edge is never seen ends on its own despawn). 2: hit rules stay as well, whichever is first. The old SealEndOnIdle despawn
// is skipped while SealIdleEnd is on (the ghost exit lets the hidden yokai finish by itself). SealIdleLog=1 (default) logs every
// action / motion change of the seal from the bind until it is gone ('SealMotion' lines), so one session shows the real signal.
std::atomic<int> g_sieMode{0}, g_sieMinMs{300}, g_sieLoop{1}, g_sieHold{1}, g_sieHoldMs{100};
bool g_sieNativeEnd = false;
uint64_t g_sieFireSeal = 0;  // game thread: SealEndOnHitTick ends this seal's form
const char* g_sieWhy = "";
struct SieSample { uint32_t act = 0xFFFFFFFF; uint16_t mot = 0, fact = 0; float f = 0, e = 0, rate = 0; uint8_t loop = 0; bool moOk = false; };
void SieRead(uint64_t chr, SieSample& s) {
    s = SieSample{};
    uint64_t ai = 0, ctrl = 0, obj = 0, row = 0, mo = 0;
    if (Rd(chr + 0x3B0, ai) && ai && Rd(ai + 8, ctrl) && ctrl && Rd(ctrl + 0xE8, obj)) {
        if (!obj) s.act = 0xFFFF;
        else {
            uint32_t id = 0;
            if (Rd(obj, id)) s.act = id;
            if (Rd(obj + 0x20, row) && row) { Rd(row + 0x0C, s.fact); Rd(row + 0x20, s.mot); }
        }
    }
    if (Rd(chr + 0x40, mo) && mo && Rd(mo + 0x290, s.f) && Rd(mo + 0x320, s.e) && Rd(mo + 0x324, s.rate) && Rd(mo + 0x339, s.loop))
        s.moOk = std::isfinite(s.f) && std::isfinite(s.e) && std::isfinite(s.rate) && s.f > -1.f && s.f < 1e6f && s.e >= 0.f && s.e < 1e6f && s.loop <= 1;
    // pc live read #61061: mo+290/+320 stay 0 on every seal; the action frame counter that does run is float [ctrl+78] (resets to ~0 at each
    // action change, ~60/s x rate; Gaki C53, Dweller C5B/C5C/C5D). No end frame was found, so it is logged only (loop/hold rules stay idle).
    if (ctrl) { float af = 0; if (Rd(ctrl + 0x78, af) && std::isfinite(af)) s.f = af; }
}
// TASK #146322: the seal's live next-move state (seal_data_hits.h SdhQueue; offsets from notes/next-act-146322.md, offline RE of v2.02).
static bool SdqRec(uint64_t a, uint64_t row, SdhTrans& r) {
    uint8_t b[0x80];
    if (!a || !Copy(b, a, sizeof b)) return false;
    for (int i = 0; i < SDH_TR_TGT; ++i) { uint16_t v; memcpy(&v, b + 2 * i, 2); r.tgt[i] = v; r.w[i] = b[0x54 + i]; }
    uint32_t fl; memcpy(&fl, b + 0x48, 4);
    r.kind = b[0x19]; r.enabled = r.kind != 0xFF && !(fl & 0x2000040u); r.remap = b[0x2B] != 0;
    // bounds: -100..-106 name a word of the live action row (+0x100, +0x24, +0x102, +0xE8, +0xEA, +0x26, +0xEE); a word with its sign bit
    // set is an invalid bound (the game skips the window test); a resolved negative value counts as 0
    static const uint16_t kRef[7] = {0x100, 0x24, 0x102, 0xE8, 0xEA, 0x26, 0xEE};
    int bnd[2];
    for (int j = 0; j < 2; ++j) {
        int16_t v; memcpy(&v, b + 0x0C + 2 * j, 2);
        if (j == 1 && (uint16_t)v == SDH_TR_END_OF_MOVE) { bnd[j] = SDH_TR_END_OF_MOVE; continue; }
        if (v <= -100 && v >= -106) {
            int16_t w = -1;
            if (!row || !Rd(row + kRef[-100 - v], w)) return false;  // regression #146415: an unread bound is not the game's invalid bound
            if (w < 0) { bnd[j] = -1; continue; }  // sign bit set in the row word: the game skips the window test
            v = w;
        }
        bnd[j] = v < 0 ? 0 : v;
    }
    r.start = bnd[0]; r.end = bnd[1];
    return true;
}
static uint64_t SdqCommonTable(uint32_t off) {  // [[g]+off], g = the game's action-system global (0x47452E0)
    uint64_t g = 0, t = 0;
    if (!Rd(GameAt(Grva(0x47452E0)), g) || !g || !Rd(g + off, t)) return 0;
    return t;
}
// TASK #146620 (human #146616/#146622; pc2 RESULT #146829, 6 Doji 5129B uses on BR 87a8500f): the hit rows' frames run on the ACTIVE motion
// clip's clock, not on the action frame ctrl+0x60. Doji C53 hits at row f356 while ctrl+0x60 reads f154 (clip slot BC0 on, frame 356.1/620),
// so 'before its last source' compared the wrong clock and the form ended only at idle. The game's own clip pick (0x4814F4 / 0x481414,
// notes/move-end-146620.md): the first slot whose flag byte is set (+0x10D7 -> +0x1060, +0x1183 -> +0x10F0, +0xBC0 -> +0xB38), else the
// default frame +0x290. With no extra slot on, ctrl+0x60 stays the clock (proven on E268E / EF258 / A42D: live end on the hit close).
float SealHitFrame(uint64_t chr, float actionFrame) {
    uint64_t mo = 0;
    if (!chr || !Rd(chr + 0x40, mo) || !mo) return actionFrame;
    static const uint32_t slot[3][2] = {{0x10D7, 0x1060}, {0x1183, 0x10F0}, {0xBC0, 0xB38}};
    for (const auto& sl : slot) {
        uint8_t on = 0; float f = 0;
        if (Rd(mo + sl[0], on) && on && Rd(mo + sl[1], f) && f == f && f >= 0.f) return f;
    }
    return actionFrame;
}
void SealQueueRead(uint64_t chr, SdhQueue& q) {
    q = SdhQueue{};
    uint64_t ai = 0, ctrl = 0, P = 0, row = 0, flags = 0;
    if (!chr || !Rd(chr + 0x3B0, ai) || !ai || !Rd(ai + 8, ctrl) || !ctrl || !Rd(ctrl + 0xE8, P) || !P) return;
    uint32_t id = 0;
    if (!Rd(P, id) || !Rd(P + 0x20, row) || !row) return;
    q.act = id;
    float af = 0; q.frame = Rd(ctrl + 0x78, af) && std::isfinite(af) ? af : 0.f;  // the live action frame (SieRead, proven vs hitbox rows)
    uint16_t lk = 0xFFFF; if (Rd(row + 0xE0, lk)) q.link = lk;
    if (!Rd(ctrl + 0x758, q.resv) || !Rd(ctrl + 0xA8, flags) || !Rd(ctrl + 0x2E8, q.overlay) || !Rd(ctrl + 0x348, q.cache)) return;
    q.held = (flags & 0x8000ull) != 0; q.fireNow = (flags & (1ull << 30)) != 0;
    if (q.resv && !SdqRec(q.resv, row, q.resvT)) return;
    auto add = [&](uint64_t rec) {
        if (q.nt >= SDH_TR_MAX) { q.listCut = true; return; }
        if (!SdqRec(rec, row, q.t[q.nt])) { q.listCut = true; return; }
        ++q.nt;
    };
    uint64_t base = 0; uint16_t first = 0, cnt = 0;  // own list: action+0x50 pointer array, first +0x58, count +0x5A
    if (!Rd(P + 0x50, base) || !Rd(P + 0x58, first) || !Rd(P + 0x5A, cnt)) return;
    if (cnt > 512) return;
    if (cnt && !base) q.listCut = true;  // regression #146415: records counted but no array: not proven empty
    for (int i = 0; i < cnt && base; ++i) { uint64_t rec = 0; if (!Rd(base + 8ull * (first + i), rec) || !rec) { q.listCut = true; break; } add(rec); }
    // common lists (layer 0): u16 id vectors at action+0xD8/+0xE0 and +0xC0/+0xC8, records [tbl+0x468] + id*0x80 (< [tbl+0x470])
    static const uint32_t kVec[2][2] = {{0xD8, 0x5BE0}, {0xC0, 0x5BF8}};
    for (const auto& v : kVec) {
        uint64_t b0 = 0, b1 = 0;
        if (!Rd(P + v[0], b0) || !Rd(P + v[0] + 8, b1)) { q.listCut = true; continue; }
        if (!b0 || b1 <= b0) continue;
        if (b1 - b0 > 2 * 256) { q.listCut = true; continue; }
        const uint64_t tbl = SdqCommonTable(v[1]); uint64_t recs = 0, recEnd = 0;
        if (!tbl || !Rd(tbl + 0x468, recs) || !recs || !Rd(tbl + 0x470, recEnd)) { q.listCut = true; continue; }
        for (uint64_t a = b0; a < b1; a += 2) {
            uint16_t cid = 0; if (!Rd(a, cid)) { q.listCut = true; break; }
            const uint64_t rec = recs + 0x80ull * cid;
            if (recEnd && (recEnd < recs ? cid >= recEnd : rec >= recEnd)) { q.listCut = true; break; }  // +0x470: end pointer (or a count)
            add(rec);
        }
    }
    q.ok = true;
}
void SealIdleEndTick() {
    const int mode = g_sieMode.load(), lg = g_sieLog.load();
    const bool hitFallback = g_ghostOn.load() > 0 && g_coverOn.load() > 0;
    if (mode <= 0 && lg <= 0 && !hitFallback) return;
    static uint64_t seal = 0;
    static uint32_t sid = 0;
    static double t0 = 0, segT = 0, holdT = 0, nextPresent = 0;
    static SieSample prev;
    static bool seenAtk = false, fired = false, segEnded = false, prevSegEnded = false, oddLogged = false;
    static float lastDf = 0;
    static int lines = 0, segs = 0;
    const double now = Now();
    const uint64_t cur = g_fh4.owner ? g_fh4.seal : 0;
    auto over = [&](const char* why) {
        Log("SealMotion core=%X seal=%llX watch over (%s) +%d ms: %d motion segments, idle end %s%s", sid, (unsigned long long)seal, why,
            (int)((now - t0) * 1000.0), segs, fired ? "fired: " : "not fired", fired ? g_sieWhy : "");
        seal = 0;
    };
    static bool wasOn = false;
    const bool on = g_fh4.owner != 0;
    if (on && !wasOn && seal) over("new form");  // the same chr address can come back for the next form
    // report #22: the watch belongs to one form. It kept logging the seal's motions (form=0) until its despawn 1.5-10 s later, which read
    // like a form state that was never cleared. It ends with the form now and names the end that made the idle rule unnecessary.
    if (!on && wasOn && seal) { char w[64]; snprintf(w, sizeof(w), "form ended: %s", g_fh4EndWhy); over(w); }
    wasOn = on;
    if (cur && cur != seal) {
        if (seal) over("new seal");
        seal = cur; g_sieFireSeal = 0; g_sieNativeEnd = false; t0 = now; segT = now; holdT = 0; nextPresent = now + 0.1;
        uint32_t k = 0; Rd(seal, k); sid = k >> 4;
        seenAtk = fired = segEnded = prevSegEnded = oddLogged = false; lastDf = 0; lines = 0; segs = 1;
        SieRead(seal, prev);
        if (lg) Log("SealMotion core=%X seal=%llX bind act 0x%X mot %X file %X f=%.2f/%.2f loop=%d rate=%.3f mo=%d (SealIdleEnd=%d) t=%.3f", sid,
            (unsigned long long)seal, prev.act, prev.mot, prev.fact, prev.f, prev.e, prev.loop, prev.rate, prev.moOk, mode, now);
        if (prev.act != 1 && prev.act != 0 && prev.act != 0xFFFF && prev.act != 0xFFFFFFFF) seenAtk = true;
        return;
    }
    if (!seal) return;
    if (now >= nextPresent) {
        nextPresent = now + 0.1;
        if (FormHideSealPresent(g_fhEnd.actorGlobal, seal) == 0) { over("seal gone"); return; }
        if (now - t0 > 15.0) { over("15 s"); return; }
    }
    SieSample s;
    SieRead(seal, s);
    const bool formOn = g_fh4.owner && g_fh4.seal == seal;
    const int ms = (int)((now - t0) * 1000.0);
    if (!s.moOk && prev.moOk && !oddLogged && lg) {
        oddLogged = true;
        Log("SealMotion core=%X +%d ms motion fields odd/unreadable f=%.3f e=%.3f rate=%.3f loop=%u (loop/hold rules need them)", sid, ms, s.f, s.e, s.rate, s.loop);
    }
    const bool both = s.moOk && prev.moOk;
    const bool change = s.act != prev.act || s.mot != prev.mot || (both && (fabsf(s.e - prev.e) > 0.01f || s.f < prev.f - 0.5f || s.loop != prev.loop));
    if (change) {
        ++segs;
        if (lg && ++lines <= 60)
            Log("SealMotion core=%X +%d ms act 0x%X->0x%X mot %X->%X file %X->%X f=%.2f/%.2f loop %d->%d rate=%.3f (prev ran %d ms, left at f=%.2f/%.2f%s) form=%d t=%.3f",
                sid, ms, prev.act, s.act, prev.mot, s.mot, prev.fact, s.fact, s.f, s.e, prev.loop, s.loop, s.rate, (int)((now - segT) * 1000.0), prev.f, prev.e,
                segEnded ? ", had reached its end" : "", formOn, now);
        prevSegEnded = segEnded;
        segEnded = false; holdT = 0; segT = now; lastDf = 0;
    } else if (both) {
        const float df = s.f - prev.f;
        if (df > 1e-4f) lastDf = df;
        const bool atEnd = !s.loop && s.e > 0.f && s.e - s.f <= (2.f * lastDf > 0.5f ? 2.f * lastDf : 0.5f);
        if (atEnd && !segEnded) {
            segEnded = true;
            if (lg && ++lines <= 60) Log("SealMotion core=%X +%d ms end frame reached act 0x%X mot %X f=%.2f/%.2f rate=%.3f (motion ran %d ms) form=%d t=%.3f", sid, ms, s.act,
                s.mot, s.f, s.e, s.rate, (int)((now - segT) * 1000.0), formOn, now);
        }
        if (atEnd && fabsf(df) < 1e-4f && s.rate > 0.f) { if (!holdT) holdT = now; }
        else holdT = 0;
    }
    const uint32_t pa = prev.act;
    const SieSample was = prev;
    prev = s;
    if (s.act != 1 && s.act != 0 && s.act != 0xFFFF && s.act != 0xFFFFFFFF) seenAtk = true;
    // A resumed attack invalidates a latched terminal edge while a helper was still active.
    if (fired && change && s.act != 1 && s.act != 0 && s.act != 0xFFFF && s.act != 0xFFFFFFFF) {
        fired = false; g_sieFireSeal = 0; g_sieNativeEnd = false;
    }
    if (fired || !formOn || (mode <= 0 && !hitFallback) || !seenAtk || ms < g_sieMinMs.load()) return;
    const char* why = nullptr;
    if (s.act == 1 && pa != 1) why = "act->idle 0x1";
    else if (g_sieLoop.load() > 0 && change && both && s.loop && !was.loop && prevSegEnded) why = "looping motion after the attack motion ended";
    else if (g_sieHold.load() > 0 && holdT > 0 && (now - holdT) * 1000.0 >= g_sieHoldMs.load()) why = "attack motion held on its end frame";
    if (!why) return;
    fired = true;
    g_sieWhy = why;
    g_sieNativeEnd = s.act == 1; // only native idle, not a predicted motion end, can teach counts
    g_sieFireSeal = seal;
    Log("seal idle end core=%X t=%dms act 0x%X->0x%X mot %X->%X f=%.2f/%.2f loop=%d (%s): ghost exit + exit smoke now t=%.3f", sid, ms, pa, s.act, was.mot, s.mot,
        s.f, s.e, s.loop, why, now);
}
// SealEndOnHit=1 (pc #57014, human #57010): end the form right after the seal's LAST hit window closes, not at the idle edge: the recovery
// pose sits inside the attack action (Ibaraki C53 = 4.9 s, its last hit closes at 2.57 s). Hit windows = attack collision objects in the
// pool [45C6F38]+0x20+i*8 (0xFA0 slots, obj+8 = owner actor; freed slot = window end, Training FRAMEPROBE) owned by the seal or by an actor
// spawned through 65A8A8 after it (Ibaraki throws a helper EE49E that owns the first burst). A "burst" = the pool going from none to some of
// those colliders. The gaps between bursts (0.7 s Ibaraki, 1.2 s A2ACB) are as long as the recovery, so a quiet-time rule cannot tell them
// apart; instead each core has a burst count: [SealHits] <chrId hex>=N (seeded 5129B=2, A2ACB=2, ally trace #57014). When burst N closes we
// queue the despawn (681E9C). A core with no count is learned: the bursts of a form that ended by itself are written to [SealHits], so its
// next form ends on the hit; until then SealEndOnIdle stays the fallback.
