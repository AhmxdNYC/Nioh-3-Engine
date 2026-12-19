// bridge 4718: NativeEnter = 1: the fog gate, arena intro cutscene, boss BGM, boss gauge/HUD, clear flags and rewards are all driven by the boss's mission script, which only exists in the mission's own placement DB. So Fight now does the native mission load
// (returns 0 so the caller requests it) and, once the player has landed, warps him into the arena box (the table's player start) where the script's PlacementBox trigger starts the native fight (verified live: Yamagata, 23:12).
// All mission rows need their native placement/script database. No mission allowlist.
// Explicit roster/field summons retain their separate API; fallback is synchronous and scoped.
static const NativeEntryBox* NativeEntryBoxFor(const ArenaRow* r) {
    for (unsigned i = 0; i < sizeof g_native_entry_boxes / sizeof *g_native_entry_boxes; ++i) {
        const NativeEntryBox* b = &g_native_entry_boxes[i];
        if (!strcmp(b->id, r->id) && b->placement == r->placement) return b;
    }
    return 0;
}
static int NativeEntryNoBossMode(uint32_t mission, uint32_t placement) {
    for (unsigned i = 0; i < sizeof g_native_no_boss_mode / sizeof *g_native_no_boss_mode; ++i) {
        const NativeNoBossMode* e = &g_native_no_boss_mode[i];
        if (e->mission && e->mission == mission && e->placement == placement) return 1;
    }
    return 0;
}
// Resolve only game-data roster placements in this mission, with exact wrapper identity.
// A catalogue's first placement need not be the branch the native script creates.
static __attribute__((noinline)) uint64_t NativeEntryActor(uint32_t placement, uint32_t chr) {
    uint64_t w = FindWrapper(placement), a = 0, rec = 0;
    __try {
        if (!w || !Rd64(w, &a) || !a || a == PlayerChar() || InSp(a) ||
            !Rd64(w + 0x18, &rec) || !rec || *(uint32_t*)rec != placement ||
            *(uint32_t*)(rec + 4) != chr || ActorByHandle(placement) != a) return 0;
        return a;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int NativeBossFighting(uint32_t placement);
// #88516: BR armed a door the boss script waits on (WaitWarpStart). That script creates the row's own placement;
// same-character roster bodies already standing in the mission are background extras (RB24D 574946), not the fight.
static uint32_t g_en_doorMission;
static uint32_t NativeEntryPlacement(const ArenaRow* r) {
    if (NativeEntryActor(r->placement, r->chr)) return r->placement;
    if (g_en_doorMission && g_en_doorMission == r->mission) return 0;
    for (unsigned i = 0; i < sizeof g_native_roster_candidates / sizeof *g_native_roster_candidates; ++i) {
        const NativeRosterCandidate* c = &g_native_roster_candidates[i];
        if (!strcmp(c->id, r->id) && NativeEntryActor(c->placement, c->chr) && NativeBossFighting(c->placement))
            return c->placement;
    }
    return 0;
}
static __attribute__((noinline)) int NativeBossReady(const ArenaRow* r, uint32_t placement) {
    uint64_t actor = ActorByHandle(placement), hp = 0;
    if (!NativeBossFighting(placement) || !actor || !Rd64(actor + 0x3A0, &hp) || !hp) return 0;
    __try {
        Log("ENTER %s: native actor %p alive/AI active, Ki %.3f/%.3f (read only)", r->id, (void*)actor, *(float*)(hp + 0xAC), *(float*)(hp + 0xB0));
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int NativeBossFighting(uint32_t placement) {
    uint64_t actor = ActorByHandle(placement), hp = 0, ctrl = 0, algo = 0;
    if (!actor || !Rd64(actor + 0x3A0, &hp) || !hp || !Rd64(actor + 0x3B0, &ctrl) || !ctrl || !Rd64(ctrl + 0x50, &algo) || !algo) return 0;
    __try {
        // No AI target: idle 0x4E21 background / same-character extra, not the fight.
        if (*(int32_t*)(hp + 0x48) == 1 || !*(uint64_t*)(hp + 0x58) || !*(uint64_t*)(hp + 0x50) || !*(uint32_t*)(algo + (TrIsDlc2() ? 0x15A4u : 0x1574u))) return 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// A selected boss may be the last native wave. Earlier enemies from that same
// script-requested group prove entry succeeded; never replace a running wave.
static uint32_t NativeEntryWaveLive(const ArenaRow* r) {
    for (unsigned i = 0; i < sizeof g_native_entry_wave_members / sizeof *g_native_entry_wave_members; ++i) {
        const NativeEntryWaveMember* m = &g_native_entry_wave_members[i];
        if (strcmp(m->id, r->id)) continue;
        uint64_t a = NativeEntryActor(m->placement, m->chr);
        if (a && NativeBossReady(r, m->placement)) return m->placement; // active AI, not a dormant pre-created placeholder
    }
    return 0;
}
// Literal post-gate creator dependencies may be ordinary prerequisite enemies.
// Caller requires an acknowledged gate before these can finish entry ownership.
static uint32_t NativeEntrySequenceLive(const ArenaRow* r) {
    for (unsigned i = 0; i < sizeof g_native_entry_sequence_members / sizeof *g_native_entry_sequence_members; ++i) {
        const NativeEntrySequenceMember* m = &g_native_entry_sequence_members[i];
        if (m->mission != r->mission || m->boss != r->placement) continue;
        if (NativeEntryActor(m->placement, m->chr) && NativeBossReady(r, m->placement)) return m->placement;
    }
    return 0;
}
static int g_native_fallback, g_native_roster;
static int NativeMissionRow(const ArenaRow* r) { return r && r->mission && r->id[0] != 'S' && !g_native_roster; }
// human #121995: a Training page 'Train in a boss arena' pick goes to the boss's arena (arena swap in place / cross-world switch) as a Practice
// session. That mission skips native-first until the session attaches or the next pick, so the async swap / switch arrival keeps the arena route.
// Boss Rush arena travel (g_rf.travel): never a native mission load, Training's in-place / cross-world arena route
static int NativeFirst(const ArenaRow* r) { return g_cfg_enable && NativeMissionRow(r) && !g_native_fallback && !(r && g_practice_arena_mission && r->mission == g_practice_arena_mission) && !(r && g_rf.travel && r->mission == g_rf.travel); }
static __attribute__((noinline)) int MsRead(uint32_t* mission, uint8_t* journey, uint32_t* mode);
static int FightNowImpl(uint32_t mission);
// human #107514 'Train in this arena': set by Boss Rematch right before its Fight now request; consumed by that entry only.
// The entry then warps to the row's arena spot and ends (route 6): no boss wait, no nudge, no in-mission fallback summon.
static int g_arena_only_next;
static struct { int active, confirmed, sawLoad, warped, fellBack, route, lateWarn, nudged, moved, fell, safeOk, dormant, waveOwned, drops, gated, anchored, anchorOk, noBossMode, arenaOnly; DWORD tGate; float safe[4], target[4], anchor[4], stableY, prevY; ArenaRow* row; DWORD t0, tReady, tWarp, tWatch, tStable, tFall; } g_en;
// Boss Rematch calls this for a waves row only. 1 = the first wave group was checked. 2 = BossBattleModeEnd with no BossBattleMode.
N3T_API void Nioh3Training_WavesFight(int phase) {
    if (phase == 1) {
        if (g_wavesOn) return;
        FlEnsure();
        int open = 0;
        uint64_t token = 0;
        char idbuf[16];
        idbuf[0] = 0;
        AcquireSRWLockShared(&g_flLock);
        if (g_fl.open >= 0) {
            open = 1;
            token = g_fl.rec[g_fl.open].token;
            snprintf(idbuf, sizeof idbuf, "%s", g_fl.rec[g_fl.open].boss_id);
        }
        ReleaseSRWLockShared(&g_flLock);
        const char* want = g_en.row && g_en.row->id[0] ? g_en.row->id : "";
        if (!open || (want[0] && _stricmp(idbuf, want) != 0)) {
            const char* name = g_en.row && g_en.row->name[0] ? g_en.row->name : "waves";
            FightBegin(FL_BOSSMATCH, name, want, 0);
            AcquireSRWLockShared(&g_flLock);
            token = g_fl.open >= 0 ? g_fl.rec[g_fl.open].token : 0;
            ReleaseSRWLockShared(&g_flLock);
        }
        g_wavesOn = 1;
        g_wavesToken = token;
        if (g_np.armed && !g_np.started) NativePhaseEvent(1);
        Log("FIGHT waves start: first wave group checked");
        return;
    }
    if (phase != 2 || !g_wavesOn) return;
    g_wavesOn = 0;
    FlEnsure();
    int mine = 0;
    AcquireSRWLockShared(&g_flLock);
    mine = g_fl.open >= 0 && g_fl.rec[g_fl.open].token == g_wavesToken;
    ReleaseSRWLockShared(&g_flLock);
    Log("FIGHT waves win: BossBattleModeEnd with no BossBattleMode");
    if (!mine) return;
    if (g_np.armed) {
        g_np.active = 0;
        g_np.releasing = 1;
        FightFinish(FL_WIN);
        g_np.releasing = 0;
        g_np.ended = 1;
        g_np.pendingAt = 0;
    } else FightFinish(FL_WIN);
}
// #71861: a warp target can have no floor (RB24D, R25E4: 135 m fall, player dies). Remember the last spot the player actually stood on and go back to it.
static void EnterTarget(const float* t, float yaw) { g_en.target[0] = t[0]; g_en.target[1] = t[1]; g_en.target[2] = t[2]; g_en.target[3] = yaw; g_en.tStable = 0; g_en.tFall = 0; g_en.drops = 0; }
// BossAnchor on a native-first load. The in-place swap already stands a far 'start' row BossDistance from the boss,
// on the boss's floor. Native-first was warping to the mission start instead, so a live boss stayed off camera
// (D95FA: 5694 units, and a fall respawned at that start). Same distance rule, no per-row list.
static int NativeAnchorPoint(const ArenaRow* r, float pp[4]) {
    if (!r || !g_cfg_anchor || g_cfg_bossdist <= 0 || strcmp(r->kind, "start")) return 0;
    float dx = r->b[0] - r->p[0], dz = r->b[2] - r->p[2], d = sqrtf(dx * dx + dz * dz);
    if (!(d > (float)g_cfg_bossdist)) return 0;
    float k = (float)g_cfg_bossdist / d;
    pp[0] = r->b[0] - dx * k; pp[1] = r->b[1] + 50.0f; pp[2] = r->b[2] - dz * k;
    pp[3] = atan2f(dx, dz) * 57.2957795f;
    for (int i = 0; i < 4; ++i) if (!isfinite(pp[i])) return 0;
    return 1;
}
static int NativeFightRecoverPos(float p[4]) {
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    if (g_ph_anchor_dead) return 0; // the stand already dropped the player; do not warp back to it
    // #88516: only a stand the player has actually stood on (1 s, on the anchor) is a recovery point; an unvalidated
    // row-derived stand can be mid-air (RB24D 90723 33256 82978: four recovery warps, then death).
    if (!g_en.anchored || !g_en.anchorOk || !g_en.row || g_en.fellBack) return 0;
    if (!MsRead(&mission, &journey, &mode) || mission != g_en.row->mission) return 0;
    memcpy(p, g_en.anchor, sizeof g_en.anchor);
    return 1;
}
// Two 250 ms samples dropping >= 1 m. A near-boss stand is 0.5 m above the boss, so 3 m under it is a void
// (the floorless stand). A catalogue warp is often a few meters above the real floor: the measured landing
// is 325 units (3.25 m) and must settle. Only a fall still going at 10 m under that warp is a void.
static int EnterFalling(float targetY, float y, int drops, int anchored) {
    if (drops < 2 || !(y < targetY - 300.0f)) return 0;
    return anchored || y < targetY - 1000.0f;
}
static const char* NativeRouteTag(void) { return g_en.confirmed ? (g_en.fellBack ? "fallback" : "native") : 0; }
// 0 unowned/ended, 1 native pending, 2 native alive, 3 fallback pending, 4 fallback alive, 5 failed.
// Pending ownership is visible before BR's admission callback, and survives entry completion.
N3T_API int Nioh3Training_NativeEntryRoute(uint32_t mission) {
    return g_en.row && g_en.row->mission == mission ? g_en.route : 0;
}
N3T_API int Nioh3Training_FightNow(uint32_t mission);
// #71926: BR opened the door this mission's boss script waits for; its intro and CreateAndWait run now, so hold the near-boss move and the fallback.
N3T_API void Nioh3Training_NativeGatePending(uint32_t mission) {
    g_en_doorMission = mission;
    Log("ENTER: boss door pending for mission 0x%X; roster extras are not the boss and no near-boss stand until the script's own boss", mission);
}
N3T_API void Nioh3Training_NativeGateOpened(uint32_t mission) {
    if (mission) g_en_doorMission = mission;
    // Route 2 can be an idle same-character body. The door still starts the real Create; resume the watch.
    if (!g_en.row || g_en.row->mission != mission || g_en.gated || g_en.fellBack) return;
    if (!g_en.active && g_en.route != 1 && g_en.route != 2) return;
    g_en.gated = 1; g_en.tGate = GetTickCount();
    g_en.active = 1; g_en.dormant = 0; g_en.route = 1;
    g_en.anchored = 0; g_en.anchorOk = 0; // hazard recovery must not warp to that idle body's stand
    Log("ENTER %s: boss door opened by BR; waiting for the script's own boss", g_en.row->id);
}
static void EntryCoverBegin(ArenaRow* r);
N3T_API void Nioh3Training_NativeEntryResult(uint32_t mission, int accepted) {
    if (!g_en.active || !g_en.row || g_en.row->mission != mission) return;
    if (accepted) { g_en.confirmed = 1; EntryCoverBegin(g_en.row); }
    else { EntryCoverEnd("native request refused"); Log("ENTER %s: native request not admitted; auto-enter cancelled", g_en.row->id); g_en.active = 0; g_en.route = 0; g_en.confirmed = 0; }
}
// Exact placement and spawn-key identity; no arbitrary same-character scan or story writes.
static int NativePhaseMatches(void) {
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    return g_np.armed && g_np.row && g_en.confirmed && MsRead(&mission, &journey, &mode) &&
        mission == g_np.row->mission && CurWorld() == g_np.row->world;
}
static uint64_t RosterNativeActor(unsigned i) {
    uint64_t w = FindWrapper(g_fb.row->placement[i]), a = 0, rec = 0;
    if (!w || !Rd64(w, &a) || !a || a == PlayerChar() || InSp(a) || !Rd64(w + 0x18, &rec) || !rec ||
        *(uint32_t*)rec != g_fb.row->placement[i] || *(uint32_t*)(rec + 4) != g_fb.row->chr[i]) return 0;
    return ActorByHandle(g_fb.row->placement[i]) == a ? a : 0;
}
// A boss that hit the player is in the fight even with no bar yet. Bar and HP change are the other proofs.
static void RosterNotePlayerHit(uint64_t attacker) {
    if (!FallbackMulti() || !g_fb.native || g_fb.ended || !attacker) return;
    for (unsigned i = 0; i < g_fb.row->count; ++i) {
        if ((g_fb.killed | g_fb.owned) & (1u << i)) continue;
        if (RosterNativeActor(i) == attacker) { g_fb.struck |= 1u << i; return; }
    }
}
static int RosterBarOn(uint64_t actor);
static void RosterWakeMember(unsigned i, uint64_t a);
static void RosterRequestBar(unsigned i);
static long long RosterBarRows(void);
static void RosterCapturePose(uint64_t a) {
    if (g_fb.pose || !a || !PlayerPos(g_fb.pp)) return;
    memcpy(g_fb.bp, (const void*)(a + 0x110), sizeof g_fb.bp);
    g_fb.face = g_fb.pp[3] + 180.0f; g_fb.pose = 1;
}
// Called on the script/game thread before native mission-clear wait mode starts.
// A native member can die before the frame poll records it, so inspect exact roster
// identities as well as the confirmed mask. Never treat a missing actor as dead.
N3T_API int Nioh3Training_NativeRosterPending(void) {
    if (!NativePhaseMatches() || g_np.ended || !FallbackMulti() || !g_fb.native || g_fb.ended || g_fb.complete) return 0;
    for (unsigned i = 0; i < g_fb.row->count; ++i) {
        if (g_fb.killed & (1u << i)) continue;
        uint64_t a = 0, hp = 1, mx = 0; int dead = 0;
        if (g_fb.owned & (1u << i)) {
            if (i == g_fb.index && g_fb.handle) a = ActorByHandle(g_fb.handle);
        } else a = RosterNativeActor(i);
        if (a) ActorDeadNow(a, &dead, &hp, &mx);
        if (!a || !dead) return 1; // HP zero alone can be an unfinished finisher.
    }
    return 0;
}
static inline __attribute__((always_inline, nodebug)) void RosterAttachNext(const int next, const DWORD now) {
    if (!g_tr.active) {
        memset(&g_tr, 0, sizeof g_tr); snprintf(g_tr.tok, sizeof g_tr.tok, "%s", g_en.row->id);
        g_tr.active = g_tr.arena = g_tr.hasStart = 1; g_tr.round = 1;
        memcpy(g_tr.pp, g_fb.pose ? g_fb.pp : g_en.row->p, sizeof g_tr.pp);
        memcpy(g_tr.bp, g_fb.pose ? g_fb.bp : g_en.row->b, sizeof g_tr.bp); g_tr.face = g_fb.pose ? g_fb.face : g_tr.pp[3] + 180.0f;
        g_ar.world = g_en.row->world;
    }
    g_fb.index = (unsigned)next; g_fb.owned |= 1u << next; g_fb.nextAt = 0;
    g_tr.chr = g_ar.chr = g_fb.row->chr[next];
    g_ar.placement = g_arena_placement = g_fb.row->placement[next];
    g_dead_at = 0; g_dead_id = 0; g_tr.tCmd = now; g_tr.tRespawn = now + 1;
    g_tr.tReport = g_tr.tWin = g_tr.tFade = g_tr.tFadeAt = 0; g_tr.bodyGone = 0;
    Log("ROSTER %s: no native next member after 2 s; request chr %u at saved arena spot", g_fb.row->id, g_tr.chr);
}
static void NativeRosterTick(DWORD now) {
    if (!FallbackMulti() || !g_fb.native || g_fb.ended || g_fb.complete || !g_en.warped) return;
    if (PlayerDeadNow()) { FightFinish(FL_LOSS); return; }
    unsigned alive = 0;
    uint64_t dormantAt[FALLBACK_ROSTER_MAX];
    memset(dormantAt, 0, sizeof dormantAt);
    for (unsigned i = 0; i < g_fb.row->count; ++i) {
        if ((g_fb.killed | g_fb.owned) & (1u << i)) continue;
        uint64_t a = RosterNativeActor(i), hp = 1, maxhp = 0; int dead = 0;
        if (!a) { g_fb.zeroAt[i] = 0; continue; } // disappearance is not proof of a kill
        ActorDeadNow(a, &dead, &hp, &maxhp);
        if (!dead && maxhp && hp) {
            // The first sample is the baseline. A later difference means this body is in the fight.
            if (!(g_fb.hpSeen & (1u << i))) { g_fb.hpSeen |= 1u << i; g_fb.hp0[i] = hp; }
            int engaged = (g_fb.woke & (1u << i)) || (g_fb.struck & (1u << i)) || g_fb.hp0[i] != hp || RosterBarOn(a);
            if (engaged) {
                g_fb.seen |= 1u << i; g_fb.zeroAt[i] = 0; alive |= 1u << i;
                RosterCapturePose(a);
                // The script can start a roster body that already fights (it hit the player or lost HP)
                // without ever calling ShowBossGauge. Ask once, and only after this boss mode is up or a
                // roster kill has happened, so a door intro is not given a bar. No AI write and no second spawn.
                if ((g_np.active || g_fb.killed) && !RosterBarOn(a) && !(g_fb.woke & (1u << i)) && !(g_fb.barAsked & (1u << i)) &&
                    ((g_fb.struck & (1u << i)) || g_fb.hp0[i] != hp))
                    { g_fb.barAsked |= 1u << i; g_fb.barAskAt[i] = now; g_fb.barTries[i] = 1; RosterRequestBar(i); }
                // The request can be refused (another boss's bar up, HUD still opening). While this body is still alive and engaged with no bar, ask again every 1.5 s, at most 5 times;
                // by then the earlier owner's bar has closed and the HUD is idle.
                else if ((g_fb.barAsked & (1u << i)) && !RosterBarOn(a) && (int)(now - g_fb.barAskAt[i]) >= 1500) {
                    // Another boss's bar row up (the earlier owner is still alive): the call can be refused, so a try does not count against the cap of 5;
                    // at most 3 such probes, then wait. When the rows drop to 0 (that boss died) the counted tries start, still 1.5 s apart.
                    long long rows = RosterBarRows();
                    if (rows > 0) { if (g_fb.barBusy[i] < 3) { g_fb.barBusy[i]++; g_fb.barAskAt[i] = now; RosterRequestBar(i); } }
                    else if (g_fb.barTries[i] < 5) { g_fb.barAskAt[i] = now; g_fb.barTries[i]++; RosterRequestBar(i); }
                }
            } else dormantAt[i] = a; // present, but no bar, no HP change, no hit: not holding the fight
        }
        else if (g_fb.seen & (1u << i)) {
            if (!dead && maxhp && !hp) { if (!g_fb.zeroAt[i]) g_fb.zeroAt[i] = now; }
            else g_fb.zeroAt[i] = 0;
            if (dead || (g_fb.zeroAt[i] && now - g_fb.zeroAt[i] >= 4500)) RosterDefeat(i, now);
            else alive |= 1u << i; // unresolved death/finisher: never duplicate it
        }
    }
    if (g_fb.complete) { FightFinish(FL_WIN); if (g_tr.active) g_tr.tWin = now; return; }
    // A spawned boss's death never reaches the script End hook, so boss mode stays active and the
    // request below never runs. A kill recorded after this phase armed, with no remaining body in
    // the world, is the same as End: drop the hold. nextAt (2 s) is the member request. pendingAt
    // stays the 8 s win grace and must not block that request. Do not finish the fight.
    if (g_np.active && (g_fb.killed & ~g_np.killedAtArm) && !alive && !g_sp.active && !g_fb.handle) {
        int left = 0;
        for (unsigned j = 0; j < g_fb.row->count; ++j) if (!(g_fb.killed & (1u << j)) && dormantAt[j]) left = 1;
        if (!left) {
            g_np.active = 0;
            if (!g_np.pendingAt) g_np.pendingAt = now + 8000;
            Log("ROSTER %s: kill with nothing live in this boss mode; next request waits 2 s", g_fb.row->id);
        }
    }
    // An engaged member, an unresolved finisher, or a script phase still owns the next request.
    // pendingAt is the win grace only. A roster with another member does not wait it out.
    if (g_np.active || alive || g_sp.active || g_fb.handle) return;
    int next = RosterNextIndex();
    // No kill yet: a door walk-up or intro has no bar, and forcing one would start the boss early.
    // After a kill, wait out nextAt so a script phase can bring the next body. nextAt 0 is allowed:
    // NativePhaseEvent clears it when that phase has started, and the phase-active check above already returned.
    int wakeDue = g_fb.killed && (!g_fb.nextAt || (int)(now - g_fb.nextAt) >= 0);
    if (next >= 0 && dormantAt[next] && wakeDue) {
        // Wake the existing body. SummonStart would put a second copy on the arena spot.
        RosterWakeMember((unsigned)next, dormantAt[next]);
        g_fb.woke |= 1u << next; g_fb.seen |= 1u << next; g_fb.zeroAt[next] = 0;
        RosterCapturePose(dormantAt[next]);
        return;
    }
    if (!g_fb.nextAt || (int)(now - g_fb.nextAt) < 0 || next < 0) return;
    // Attach only for the missing dynamic member; native actors remain script-owned.
    RosterAttachNext(next, now);
}
static int NativeNamedActorLive(uint32_t placement, uint32_t chr) {
    uint64_t w = FindWrapper(placement), a = 0, rec = 0, hp = 1, mx = 0; int dead = 0;
    if (!w || !Rd64(w, &a) || !a || a == PlayerChar() || !Rd64(w + 0x18, &rec) || !rec ||
        *(uint32_t*)rec != placement || *(uint32_t*)(rec + 4) != chr || ActorByHandle(placement) != a) return 0;
    ActorDeadNow(a, &dead, &hp, &mx);
    return !dead && (!mx || hp > 0); // unknown health is not proof the named actor is dead
}
static int NativeNamedLive(void) {
    const ArenaRow* r = g_np.row; if (!r) return 1;
    if (NativeNamedActorLive(r->placement, r->chr)) return 1;
    for (unsigned i = 0; i < sizeof g_native_roster_candidates / sizeof *g_native_roster_candidates; ++i) {
        const NativeRosterCandidate* c = &g_native_roster_candidates[i];
        if (!strcmp(c->id, r->id) && NativeNamedActorLive(c->placement, c->chr)) return 1;
    }
    if (FallbackMulti() && g_fb.handle) {
        uint64_t a = ActorByHandle(g_fb.handle), hp = 1, mx = 0; int dead = 0;
        if (a) { ActorDeadNow(a, &dead, &hp, &mx); if (!dead && (!mx || hp > 0)) return 1; }
    }
    return 0;
}
static void NativePhaseTick(DWORD now) {
    if (!g_np.armed || g_np.ended || g_np.active || !g_np.pendingAt || (int)(now - g_np.pendingAt) < 0) return;
    if (PlayerDeadNow()) { FightFinish(FL_LOSS); return; }
    if (NativeNamedLive()) return;
    if (FallbackMulti() && !g_fb.complete) return; // confirmed remaining identity belongs to NativeRosterTick
    g_np.releasing = 1; FightFinish(FL_WIN); g_np.releasing = 0;
    if (g_tr.active && !g_tr.tWin) g_tr.tWin = now;
    g_np.ended = 1; g_np.pendingAt = 0;
}
// EnterTick helpers (split #164067)
static inline __attribute__((always_inline)) void EnterTickFallback(DWORD now, ArenaRow* r) {
    // Same loaded mission/world, no boss, not loading: one synchronous arena fallback.
    // Bypass legacy summon/cross-world routes without re-arming entry or overwriting home.
    Log("ENTER %s: no native boss after waiting; one in-mission arena fallback", r->id);
    g_en.active = 0; g_en.fellBack = 1; g_en.route = 3;
    Log("ENTER %s: route=fallback pending; late-native uniqueness requires live validation; exact-placement dedupe active", r->id);
    int sf = g_cfg_fn_summon; g_cfg_fn_summon = 0;
    g_native_fallback = 1; g_pick = r;
    int ok = FightNowImpl(r->mission);
    g_native_fallback = 0; g_cfg_fn_summon = sf;
    if (!ok) g_en.route = 5;
    Log("ENTER %s: fallback accepted %d, request-to-fallback %lu ms", r->id, ok, now - g_en.t0);
}
static inline __attribute__((always_inline, nodebug)) void EnterTickBoxLog(const NativeEntryBox* box, ArenaRow* r) {
    g_en.nudged = 1; Log("ENTER %s: script entry box %u reached; native GatherWarp/temp guard unchanged", r->id, box->box);
}
static void EnterTick(void) {
    if (!g_en.confirmed) return;
    DWORD now = GetTickCount();
    const uint8_t* st = GameState(); if (!st) return;
    ArenaRow* r = g_en.row;
    if (g_en.active && now - g_en.t0 > 300000) { Log("ENTER %s: timeout, giving up", r->id); g_en.active = 0; g_en.route = 5; return; }
    if (st[2]) {
        if (!g_en.sawLoad) Log("ENTER %s: load started (+%lu ms)", r->id, now - g_en.t0);
        g_en.sawLoad = 1; g_en.tReady = 0;
        // An intro/load is not boss-spawn proof. Resume the fallback window after it settles.
        if (g_en.warped) g_en.tWarp = now;
        return;
    }
    if (!g_en.sawLoad) return;
    uint32_t mission = 0, mode = 0; uint8_t journey = 0;
    if (!MsRead(&mission, &journey, &mode) || !PlayerChar() || StageState() != 5 || CurWorld() != r->world) {
        g_en.tReady = 0; if (g_en.warped) g_en.tWarp = now; return;
    }
    if (mission != r->mission) {
        // #107683: an entry that already ended (arena-only route 6, fallback, placement) has no fallback left to cancel: close it under its own name
        if (g_en.warped) { if (g_en.active) Log("ENTER %s: mission changed; fallback cancelled", r->id); else Log("ENTER %s: mission left (entry ended, route %d)", r->id, g_en.route); g_en.active = 0; g_en.route = 0; g_en.confirmed = 0; }
        return;
    }
    NativeRosterTick(now);
    NativePhaseTick(now);
    if (g_en.fellBack && now - g_en.tWatch >= 500) {
        g_en.tWatch = now;
        uint64_t spawned = g_nsp > 0 ? g_sp_actor[g_nsp - 1] : 0, hp = 0, maxhp = 0;
        if (g_en.route == 3 && spawned && ActorHp(spawned, &hp, &maxhp) && hp && maxhp) {
            g_en.route = 4;
            Log("ENTER %s: route=fallback live actor=%p; native actor uniqueness UNPROVEN, verify live", r->id, (void*)spawned);
        }
        uint32_t nativePlacement = NativeEntryPlacement(r);
        uint64_t nativeActor = nativePlacement ? ActorByHandle(nativePlacement) : 0;
        if (nativeActor && nativeActor != spawned && !g_en.lateWarn) {
            g_en.lateWarn = 1;
            Log("ENTER %s: LATE NATIVE candidate=%p placement=%u fallback=%p; duplicate risk UNPROVEN; exact-placement dedupe owns deletion, observer deletes nothing", r->id, (void*)nativeActor, nativePlacement, (void*)spawned);
        }
    }
    if (!g_en.active) return;
    if (g_en.warped) {
        float cur[4];
        if (g_en.active && now - g_en.tFall >= 250 && PlayerPos(cur)) {
            g_en.drops = g_en.tFall && g_en.prevY - cur[1] >= 100.0f ? g_en.drops + 1 : 0; g_en.prevY = cur[1]; g_en.tFall = now;
            if (EnterFalling(g_en.target[1], cur[1], g_en.drops, g_en.anchored) && g_en.safeOk) {
                Log("ENTER %s: player falling at %.0f %.0f %.0f (target y %.0f); back to last solid spot %.0f %.0f %.0f", r->id, cur[0], cur[1], cur[2], g_en.target[1], g_en.safe[0], g_en.safe[1], g_en.safe[2]);
                g_en.fell = 1;
                if (g_en.anchored) g_en.anchored = 0; // hazard recovery must not warp back onto this stand
                if (Warp(g_en.safe[0], g_en.safe[1], g_en.safe[2], g_en.safe[3], 1)) { EnterTarget(g_en.safe, g_en.safe[3]); g_en.tWarp = now; }
                return;
            }
            if (!g_en.tStable || fabsf(cur[1] - g_en.stableY) > 20.0f) { g_en.tStable = now; g_en.stableY = cur[1]; }
            else if (now - g_en.tStable >= 1000) {
                memcpy(g_en.safe, cur, sizeof cur); g_en.safe[3] = g_en.target[3]; g_en.safeOk = 1;
                if (g_en.anchored && !g_en.anchorOk && fabsf(cur[0] - g_en.anchor[0]) < 300.0f && fabsf(cur[2] - g_en.anchor[2]) < 300.0f && fabsf(cur[1] - g_en.anchor[1]) < 400.0f) {
                    g_en.anchorOk = 1; Log("ENTER %s: near-boss stand validated (player stood 1 s at %.0f %.0f %.0f)", r->id, cur[0], cur[1], cur[2]);
                }
            }
        }
        uint32_t sequencePlacement = g_en.gated ? NativeEntrySequenceLive(r) : 0;
        if (sequencePlacement) {
            Log("ENTER %s: native script prerequisite placement %u live after gate; request-to-sequence %lu ms; script owns remaining enemies, no fallback", r->id, sequencePlacement, now - g_en.t0);
            g_en.active = 0; g_en.route = 2; return;
        }
        uint32_t wavePlacement = NativeEntryWaveLive(r);
        if (wavePlacement) {
            Log("ENTER %s: native wave member placement %u live; request-to-wave %lu ms; script owns remaining waves, no fallback", r->id, wavePlacement, now - g_en.t0);
            g_en.waveOwned = 1; g_en.active = 0; g_en.route = 2; return;
        }
        uint32_t nativePlacement = NativeEntryPlacement(r);
        if (nativePlacement && NativeBossReady(r, nativePlacement)) {
            // #88516: a door-waiting script owns the player's arrival (its own warp); never stand the player from row data there.
            if (!g_en.anchored && g_en_doorMission != r->mission && !NativeEntryBoxFor(r) && NativeAnchorPoint(r, g_en.anchor) &&
                Warp(g_en.anchor[0], g_en.anchor[1], g_en.anchor[2], g_en.anchor[3], 1)) {
                g_en.anchored = 1; g_en.nudged = 1; g_en.moved = 1; g_en.tWarp = now; EnterTarget(g_en.anchor, g_en.anchor[3]);
                Log("ENTER %s: boss live far from the mission start; stood %d units from placement %u at %.0f %.0f %.0f", r->id, g_cfg_bossdist, nativePlacement, g_en.anchor[0], g_en.anchor[1], g_en.anchor[2]);
                return;
            }
            // A far stand can be the void. Ending entry on this tick skips the fall sampler, and hazard
            // recovery then warps back to the same point. Wait until the player has stood still for 1 s
            // (or 4 s, so a real void still trips) before calling the boss live.
            if (g_en.anchored && !g_en.fell) {
                int stood = g_en.tStable && now - g_en.tStable >= 1000;
                if (!stood && now - g_en.tWarp < 4000) return;
            }
            if (!g_en.gated && NativeEntryNoBossMode(r->mission, nativePlacement)) g_en.noBossMode = 1;
            Log("ENTER %s: native boss placement %u live; request-to-boss %lu ms, warp-to-boss %lu ms; no Training HP/Ki write", r->id, nativePlacement, now - g_en.t0, now - g_en.tWarp);
            g_en.active = 0; g_en.route = 2; return;
        }
        // #71861: the script already placed this boss but keeps it dormant (dojo teacher: lesson enemies come first, box at the row's start). Moving away leaves the
        // script's box, and the fallback's dedupe would delete the teacher and then wait forever. The script owns this fight: never move, never replace.
        // A WaitWarpStart door is still creating the fighting body; an idle same-character extra is not that teacher.
        if (!g_en.gated && !g_en.dormant && nativePlacement && !g_en.fell) {
            g_en.dormant = 1; g_en.active = 0; g_en.route = 2;
            if (g_np.started) Log("ENTER %s: native boss placement %u live (fight started); request-to-boss %lu ms, warp-to-boss %lu ms; no Training HP/Ki write", r->id, nativePlacement, now - g_en.t0, now - g_en.tWarp);
            else Log("ENTER %s: placement %u is live but script-dormant; staying in the mission's own flow, no move and no fallback", r->id, nativePlacement);
            return;
        }
        if (g_en.gated) {
            if (now - g_en.tGate < 120000) return;
            g_en.gated = 0; g_en.nudged = 1; g_en.tWarp = now - 30000;
            Log("ENTER %s: no boss 120 s after the door opened", r->id);
        }
        // #71644: some placements only spawn once the player is near them (Otoroshi appeared 0.6-1.1 s after the
        // fallback moved the player 9 m from it, twice). Try that before creating a replacement. Position comes from the row's own data.
        if (!g_en.nudged && now - g_en.tWarp >= 10000) {
            g_en.nudged = 1;
            float dx = r->b[0] - r->p[0], dz = r->b[2] - r->p[2], d = sqrtf(dx * dx + dz * dz);
            if (g_cfg_bossdist > 0 && d > g_cfg_bossdist) {
                float k = g_cfg_bossdist / d, pp[4]; pp[0] = r->b[0] - dx * k; pp[1] = r->b[1] + 50.0f; pp[2] = r->b[2] - dz * k; pp[3] = atan2f(dx, dz) * 57.2957795f;
                if (Warp(pp[0], pp[1], pp[2], pp[3], 1)) { g_en.moved = 1; g_en.tWarp = now; EnterTarget(pp, pp[3]); Log("ENTER %s: no boss after 10 s; moved %d units from placement %u, waiting 15 s", r->id, g_cfg_bossdist, r->placement); }
                else Log("ENTER %s: near-boss move failed", r->id);
            } else Log("ENTER %s: already within %d units of the boss, no move", r->id, g_cfg_bossdist);
            return;
        }
        if (now - g_en.tWarp >= (g_en.moved ? 15000u : 30000u)) {
            EnterTickFallback(now, r);
        }
        return;
    }
    if (!g_en.tReady) { g_en.tReady = now; Log("ENTER %s: native mission ready, settling", r->id); }
    if (now - g_en.tReady < 3000) return;
    if (PlayerPos(g_en.safe)) { g_en.safe[3] = r->p[3]; g_en.safeOk = 1; }  // the mission's own spawn: solid by definition
    const NativeEntryBox* box = g_en.arenaOnly ? 0 : NativeEntryBoxFor(r);  // #107514: never step into a script entry box that starts the boss
    const float* target = box ? box->target : r->p;
    int w = Warp(target[0], target[1], target[2], target[3], 1);
    if (!w) { Log("ENTER %s: arena warp failed; entry cancelled", r->id); g_en.active = 0; g_en.route = 5; return; }
    g_en.warped = 1; g_en.tWarp = now; EnterTarget(target, target[3]);
    if (g_en.arenaOnly) {
        g_en.active = 0; g_en.route = 6;
        Log("ENTER %s: Train in this arena: in the arena at %.0f %.0f %.0f (+%lu ms); no boss wait, no fallback", r->id, target[0], target[1], target[2], now - g_en.t0);
        return;
    }
    if (box) EnterTickBoxLog(box, r);
    Log("ENTER %s: native arena warp succeeded (+%lu ms); waiting up to 30 ready seconds for boss", r->id, now - g_en.t0);
}
// bridge 6047: stage cell streaming after a world switch. Per-cell update 31DFB8 (called for every cell of the set stage+0x500+0x40 by 31D480,
// from the per-frame stage update 39FBF4 -> 31D28C) only STARTS a cell load (type 0 cells, record +0xD5 == 0) while
//   (A) 1FBFA30(stage) + loading areas of list stage+0x19C0 < 4   (31E0B2: 83 F8 04 = cmp eax,4; 1FBFA30 = type-0 ids in stage+0x1A90 + release queue stage+0x1AA8)
//   (B) map size [stage+0x1B48] < 4                              (31E0BB: 48 83 BB 48 1B 00 00 04)
// so at most 4 cells load at once, and after a world switch the old world's releases count against the same 4 slots.
// [ArenaSwap] CrossWorldCellLoads = N (5..64) raises both imm8 to N from the world request until the new world's cells are all loaded (or 60 s), then restores 4.
// g_cfg_xcells, g_cfg_xblock, and g_xs live in Nioh3DarkRealm.dll (step 4c).
// bridge 6047b (state numbers corrected in 6047c: 1 223BDB0, 2 223B3A8, 3 223B3F8, 4 223B8F0 world switch, 5 MissionLoadStep): mission load sequencer (handlers via 5A29F0, state mirrored in u32 B+0x45BA21C): 5 MissionLoadStep 223AF50 waits 1FC6674(stage+0x500) AND LoadIsLoadEnd
// 3B3424 BEFORE it consumes the request (the world switch); 8 223C4A8 waits LoadIsLoadEnd again; 0xB 223BE08 UiLoadingScreenEnd; 0xF 223C308 fixed 30/100 dt60 timer, then
// StopFlagSet(2,0) = GAMESTATE[2] cleared. LoadIsLoadEnd gate G5 = ObjectListAnyNotReady([45B9E60]) = any character resource entry with +0x2C8 == 0, i.e. the
// boss resources requested by CrossWorldPreload hold state 1 (the world switch) until the boss model is loaded (Ally: switch at +6.5 s vs +0.1 s without).
// SeqState lives in common/game_readers.h (gap 2).
static __attribute__((noinline)) int LoadGates(void) {  // bit set = that LoadIsLoadEnd gate currently blocks (read-only predicates, game thread): 1 G2 area list, 2 G3 request queue, 4 G5 resource list, 8 G7 blocker list, 16 G8 area objects
    uint64_t s = StageMgr(), rm = 0; int g = 0; if (!s) return -1;
    __try {
        if (((uint8_t (*)(uint64_t))(B + Grva(0x8B3868)))(s + 0x540)) g |= 1;
        if (((uint8_t (*)(uint64_t))(B + Grva(0x3B3974)))(s + 0x450)) g |= 2;
        if (GrRd64(Grva(0x45B9E60), &rm) && rm && ((uint8_t (*)(uint64_t))(B + Grva(0x13335C)))(rm)) g |= 4;
        uint32_t a = 0, b = 0; if (!((uint8_t (*)(uint32_t*, uint32_t*))(B + Grva(0x2BE284)))(&a, &b)) g |= 8;
        if (!((uint8_t (*)(uint64_t, uint8_t, int32_t))(B + Grva(0x3B3A28)))(s, 0, -1)) g |= 16;
        // pc2 #6801 extra predicates of 3B3424 / 223AF50 (read-only): 32 G1 3B35B4 not ready, 64 G4 UI pair 3B3934, 128 G6 D3958(stage+0x540,[stage+0x504]) null, 256 G9 3B2970, 512 1FC6674 (state 5 own gate)
        if (*(volatile uint8_t*)(B + Grva(0x45C6F2C)) && !((uint8_t (*)(void))(B + Grva(0x3B3934)))()) g |= 64;
        if (*(volatile int32_t*)(s + 0x504) != -1 && !((uint64_t (*)(uint64_t, uint32_t))(B + Grva(0xD3958)))(s + 0x540, *(volatile uint32_t*)(s + 0x504))) g |= 128;
        if (((int (*)(void))(B + Grva(0x46518)))() && ((uint8_t (*)(void))(B + Grva(0x3B2970)))()) g |= 256;
        if (!((uint8_t (*)(uint64_t))(B + Grva(0x1FC6674)))(s + 0x500)) g |= 512;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    return g;
}
