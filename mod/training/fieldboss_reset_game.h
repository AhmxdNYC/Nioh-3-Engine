// user 2026-12-23 'Field boss instant reset' ([Summon] FieldBossReset, default 0 in the shipped ini; hotkey Shift + P =
// [Practice] KeyFieldBossReset, VK code, 0 = off). For a NATIVE boss fight in the open field / a mission (the game's own boss, e.g. Demon of
// Pride rising from his Yokai Realm shadow): when a hit would kill the player there is no death, no death screen, no shrine respawn. The
// fight resets on the spot, the same pieces as the Training round reset (TrainRetry, training_session.h):
//   player: Player::RecoverFull + full HP (PlayerRecoverFull), FreshRoundSignal (style meter run, result card, DPS meter, Attack names list,
//           Arts Proficiency run, Ki refill), back where you stood when the boss bar appeared (PlayerRecoveryWarp, the same warp + camera reset
//           as a Training round); BeatenNotice line on screen when [Summon] BeatenNotice is on.
//   boss:   the game's own boss is NOT deleted or respawned (a field boss belongs to the mission script: deleting it would end the encounter),
//           so the Training live-delete path does not apply. It is refilled (Boss vitals BV_REFILL: HP + Ki to max, Ki waits out a running
//           Ki break) and put back where it was when its boss bar appeared (BossPlace: the same native place call as 'Reset fight').
// Armed only while: the switch is on, a borrowed native boss slot is alive (native_slots_game.h), no Training / Boss Match / arena / Boss Rush
// session (those keep their own reset), offline (online check 85930 = 0), not loading. Infinite health ON takes precedence (no lethal hit).
// Not reset (no proven game call): the player's buffs / debuffs / status ailments, leftover projectiles, the boss's Dark Realm state.
// user 2026-12-23 fix ("he is active right away, no shadow / proximity"): log 03:35:06 shows the FIRST encounter was the game's own (slot claim,
// FIGHT start and his rise 0x4E53 in the same 30 ms, exactly as before this feature: 03:23:50 .. 03:30:13), so nothing woke the dormant shadow
// early. The problem was every reset after it: the player went back to the point where his bar appeared (~315 units from him) and he was
// placed awake on his spot, so he hit again within ~1.5 s (rounds 1-36 in 80 s). Now a reset
//   - replays the boss's own entrance: the first boss action seen right after the fight started (0x4E53 for Demon of Pride, his rise from the
//     shadow, ~6.4 s) is forced again with SetActionID's forced transition 66C4A8 (the Repeat move / KiBreakActFix path) after BossPlace;
//     [Summon] FieldBossIntro (default 1). Ids below 0x4E20 (shared idle / move ids) are never replayed.
//   - puts the player back where they walked from: the position [Summon] FieldBossBackMs (default 3000) before his bar appeared, from a 250 ms
//     position history, when it is farther from him than the trigger point and within 3000 units (else the trigger point as before).
// Turning him back into the dormant shadow itself would need the encounter script's state (not found): this is the closest to the real start.
// user 2026-12-23 fix 2 ("he still appears and fights without me getting close; he comes back in the Dark Realm"): log 03:43:30 .. 03:46:03
// shows every reset replayed 0x4E53 at once (rounds 1-9) and the Dark Realm entered at 03:45:05 (TOKOYAMI enter) was never left before the
// 03:46:03 reset. Now a reset
//   - ends the boss's Dark Realm with the boss's own leave call (SetCharacterTokoyami 9BB02C(actor, 0, 0) = DrSet(a, 0), the 'Dark Realm' row's
//     release path); the player's realm flag [mgr+0] is recomputed by the game from the spheres, so the player side ends with it.
//   - holds the boss dormant at his spot ([Summon] FieldBossWait, default 1): his entrance is forced once (it cuts off the attack he was in),
//     then the game's own AI-off (668D74, re-applied every 100 ms when the game turns it back on, like BOSSHOLD) and a native fade to 0
//     ([Summon] FieldBossHide, default 1, 2BC5DC alpha lerp - the bystander hide path). He wakes when the player comes within the distance at
//     which the game itself started the fight ([Summon] FieldBossWakeRadius, 0 = that learned distance, clamped 250..1200), or when he
//     takes damage: fade in, AI on (66982C), his entrance again (the rise from the shadow) and a fresh round signal, like the first start.
//   - any exit (switch off, a session starts, the slot ends or changes) gives the AI back and fades him in: never left held.
// The dormant shadow itself (the black pool before the rise) stays the encounter script's: not found, so he is hidden instead.
// user 2026-12-23 fix 3 ("every boss", items, puddles): the reset now covers every game boss fighting at once (duo / trio fights: each native
// slot with a spawn record is refilled, ends its Dark Realm, goes back to its own spot and waits dormant; any one waking wakes all), puts the
// items and soul cores back to the fight start (round_items_game.h, [Summon] RoundItems) and logs the realm manager's entries (RealmProbe,
// read only: removing the extra Yokai Realm pools needs a proven game call, not found yet). A boss with no entrance action is not hidden
// while dormant (he would be invisible in his arena), only held. The player's start is the point where the boss bar appeared (inside a fog
// gate), and the wake radius is kept below the player's start distance (log 03:57: start 411 units, radius 410 -> woke after 109 ms).
// FieldBossBackMs now defaults to 0 (the walked-from point could be outside a fog gate). Shift + P switches the whole instant reset:
// FieldBossReset and the Training FreshRound together.
static int DrIsOn(uint64_t chr); static void DrSet(uint64_t chr, int on); static int DrInRealm(void);
static void IhNativeAi(uint64_t actor, int on); static int BhAiOn(uint64_t a);
static int g_cfg_fbr_wait = 1, g_cfg_fbr_hide = 1, g_cfg_fbr_wake = 0;
static int g_cfg_fbr = 0, g_cfg_fbr_intro = 1, g_cfg_fbr_back = 0;
// user 2026-12-24 'Boss start: before the gate' ([Summon] FieldBossResetAtGate, default 0; BossRematch row 'Boss start' sets it):
// the reset puts the player back before the boss's gate instead of where his bar appeared. The point comes from BossRematch
// (Nioh3Training_SetResetStart, after its gate warp of a Boss tab start), else the walked-from point (FbrBackMsFor). The boss waits
// dormant until the player walks back in (the existing wake radius = where the game started the fight).
static int g_cfg_fbr_gate = 0;
static volatile LONG g_fbr_rs_seq; static float g_fbr_rs[4]; static int g_fbr_rs_ok, g_fbr_rs_mission;
// per boss of the fight (native slot index): its spot, its entrance, dormant state
typedef struct { uint64_t act; float bp[4]; int haveB; uint32_t intro; int introDone; DWORD tStart; uint64_t hpHold; int held, hidden; } FbrBoss;
static FbrBoss g_fbrb[N3T_SLOTS];
static struct { int slot; uint64_t act; float pp[4]; int haveP, pending, round; DWORD tAt, tOnline; int online; float trig, wakeR; int wait; DWORD tWait, tReapply; int nOff; } g_fbr = {-1};
#define FBR_HIST 32
static struct { float p[4]; DWORD t; int ok; } g_fbr_hist[FBR_HIST]; static int g_fbr_hn; static DWORD g_fbr_ht;
// A borrowed boss with a spawn record = a field / mission boss. Record-less ones (Carnage / Depths Commanders and Floor Bosses, Picture Scroll
// wave bosses) are left alone: a lost Depths floor stays lost.
static int FbrSlotOk(int s) { return g_slot_native[s] && !g_slot_norec[s] && g_slot_act[s] && NativeSlotAlive(s); }
static int FbrNativeSlot(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (FbrSlotOk(s)) return s; return -1; }
N3T_API int Nioh3Training_GetFieldBossReset(void) { return g_cfg_fbr; }
N3T_API int Nioh3Training_SetFieldBossReset(int on, int persist) {
    g_cfg_fbr = on ? 1 : 0;
    if (!g_cfg_fbr) InterlockedExchange(&g_fbr_live, 0);
    if (persist) { char ini[MAX_PATH]; TrIniPath(ini); WritePrivateProfileStringA("Summon", "FieldBossReset", g_cfg_fbr ? "1" : "0", ini); }
    Log("FIELDBOSS RESET: %s%s", g_cfg_fbr ? "ON" : "OFF", persist ? " (saved to [Summon] FieldBossReset)" : "");
    return g_cfg_fbr;
}
N3T_API int Nioh3Training_SetFieldBossResetAtGate(int on, int persist) {
    g_cfg_fbr_gate = on ? 1 : 0;
    if (persist) { char ini[MAX_PATH]; TrIniPath(ini); WritePrivateProfileStringA("Summon", "FieldBossResetAtGate", g_cfg_fbr_gate ? "1" : "0", ini); }
    Log("FIELDBOSS RESET: reset start %s%s", g_cfg_fbr_gate ? "before the gate" : "where the boss bar appeared", persist ? " (saved to [Summon] FieldBossResetAtGate)" : "");
    return g_cfg_fbr_gate;
}
N3T_API int Nioh3Training_GetFieldBossResetAtGate(void) { return g_cfg_fbr_gate; }
// user 2026-12-25 'When you die in a boss fight' (death_mode.h): 0 = normal death (shrine), 1 = reset the round in the arena
N3T_API int Nioh3Training_GetDeathMode(void) { return g_cfg_death_reset; }
N3T_API int Nioh3Training_SetDeathMode(int reset, int persist) {
    g_cfg_death_reset = reset ? 1 : 0;
    if (persist) { char ini[MAX_PATH]; TrIniPath(ini); WritePrivateProfileStringA("Summon", "DeathInBossFight", g_cfg_death_reset ? "1" : "0", ini); }
    Log("DEATH MODE: %s%s", g_cfg_death_reset ? "reset the round in the arena (NoDeath + round reset / field boss instant reset)" : "normal death (the game's death screen, shrine respawn)", persist ? " (saved to [Summon] DeathInBossFight)" : "");
    return g_cfg_death_reset;
}
// BossRematch: the gate point its Boss tab start warped the player to (x y z yaw), or null when that trip ends
N3T_API void Nioh3Training_SetResetStart(const float* p, int mission) {
    if (p && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2])) { memcpy(g_fbr_rs, p, 16); g_fbr_rs_ok = 1; g_fbr_rs_mission = mission; }
    else g_fbr_rs_ok = 0;
    InterlockedIncrement(&g_fbr_rs_seq);
    if (p) Log("FIELDBOSS RESET: Boss tab gate point %.0f %.0f %.0f yaw %.0f (mission 0x%X) = the reset start while 'before the gate' is on", g_fbr_rs[0], g_fbr_rs[1], g_fbr_rs[2], g_fbr_rs[3], mission);
}
static void FbrLoadIni(const char* ini) {
    g_cfg_fbr = GetPrivateProfileIntA("Summon", "FieldBossReset", 0, ini) != 0;
    g_cfg_death_reset = GetPrivateProfileIntA("Summon", "DeathInBossFight", 0, ini) != 0;  // user 2026-12-25: default 0 = normal death
    Log("DEATH MODE: [Summon] DeathInBossFight %d (%s)", g_cfg_death_reset, g_cfg_death_reset ? "1 = reset the round in the arena" : "0 = normal death, shrine respawn (default)");
    g_cfg_fbr_intro = GetPrivateProfileIntA("Summon", "FieldBossIntro", 1, ini) != 0;
    g_cfg_fbr_back = GetPrivateProfileIntA("Summon", "FieldBossBackMs", 0, ini); if (g_cfg_fbr_back < 0) g_cfg_fbr_back = 0; if (g_cfg_fbr_back > 7000) g_cfg_fbr_back = 7000;
    g_cfg_fbr_wait = GetPrivateProfileIntA("Summon", "FieldBossWait", 1, ini) != 0;
    g_cfg_fbr_gate = GetPrivateProfileIntA("Summon", "FieldBossResetAtGate", 0, ini) != 0;
    Log("FIELDBOSS RESET: FieldBossResetAtGate %d (1 = a reset puts you before the boss's gate, he waits until you walk in)", g_cfg_fbr_gate);
    g_cfg_fbr_hide = GetPrivateProfileIntA("Summon", "FieldBossHide", 1, ini) != 0;
    g_cfg_fbr_wake = GetPrivateProfileIntA("Summon", "FieldBossWakeRadius", 0, ini); if (g_cfg_fbr_wake < 0) g_cfg_fbr_wake = 0; if (g_cfg_fbr_wake > 3000) g_cfg_fbr_wake = 3000;
    Log("FIELDBOSS RESET: FieldBossWait %d (dormant until you come close), FieldBossHide %d, FieldBossWakeRadius %d (0 = the distance the game started the fight at)", g_cfg_fbr_wait, g_cfg_fbr_hide, g_cfg_fbr_wake);
    Log("FIELDBOSS RESET: FieldBossIntro %d (replay his entrance on a reset), FieldBossBackMs %d (0 = player back where the boss bar appeared)", g_cfg_fbr_intro, g_cfg_fbr_back);
    Log("FIELDBOSS RESET: [Summon] FieldBossReset %d (every game boss fight: Shift + P resets it; a lethal hit resets it only with DeathInBossFight 1)", g_cfg_fbr);
}
static int FbrFade(uint64_t a, float target) {  // native alpha lerp (2BC5DC on [a+0x20]+0x240), the bystander hide path
    uint64_t c = 0; if (!Rd64(a + 0x20, &c) || !c) return 0;
    __try { ((void (*)(uint64_t, float, float))GrFn(0x2BC5DC))(c + 0x240, target, 15.0f); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static int FbrIntro(const FbrBoss* b) {  // the boss's own entrance, forced (66C4A8, the Repeat move path)
    if (!b->intro) return 0;
    const uint64_t ctrl = ActorCtrl(b->act); int ok = 0;
    if (ctrl) __try { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, (uint64_t)b->intro, 0, 0.0f); ok = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { ok = -1; }
    return ok;
}
static int FbrLeaveDarkRealm(uint64_t a) {  // the boss's own Dark Realm leave call (9BB02C(actor, 0, 0)); -1 = he was not in it
    MsDarkHoldClear("field boss reset");  // user 2026-12-23: a picked repeat must not pull him back into the realm after the reset
    int was = 0; __try { was = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    if (!was) return -1;
    const int pin = DrInRealm();
    __try { DrSet(a, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    int now = 1; __try { now = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { now = -1; }
    Log("FIELDBOSS RESET: boss Dark Realm ended (his own leave call 9BB02C), sphere now %d, player was in the realm %d", now, pin);
    return now == 0;
}
static void FbrHoldStart(int s) {  // dormant: entrance cuts off his attack, AI off, faded out (only with an entrance), until the player comes close
    FbrBoss* b = &g_fbrb[s]; const uint64_t a = b->act;
    const int ok = FbrIntro(b);
    int off = 1; __try { IhNativeAi(a, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { off = 0; }
    b->hidden = FbrHideWanted(g_cfg_fbr_hide, b->intro) ? FbrFade(a, 0.0f) : 0;
    { uint64_t hc = 0, hm = 0; b->hpHold = ActorHp(a, &hc, &hm) && hm ? hc : 0; }  // after the refill: he wakes when he loses HP from here
    b->held = off;
    if (off) { g_fbr.wait = 1; g_fbr.tWait = GetTickCount(); g_fbr.tReapply = g_fbr.tWait; g_fbr.nOff = 0; }
    Log("FIELDBOSS RESET: boss %c dormant at his spot (entrance 0x%X cut-in %d, AI off %d -> %d, hidden %d); wakes within %.0f units", 'A' + s, b->intro, ok, off, BhAiOn(a), b->hidden, g_fbr.wakeR);
}
static void FbrWakeAll(const char* why) {  // the first start again: visible, AI on, the entrance, a fresh round (every held boss)
    g_fbr.wait = 0; int n = 0;
    const int wake = strcmp(why, "player came close") == 0 || strcmp(why, "he took damage") == 0;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        FbrBoss* b = &g_fbrb[s]; if (!b->held) continue;
        b->held = 0; const uint64_t a = b->act;
        if (!a || !ActorInTable(a)) { Log("FIELDBOSS RESET: hold of boss %c ends (%s), boss gone", 'A' + s, why); continue; }
        if (b->hidden) FbrFade(a, 1.0f);
        b->hidden = 0;
        int on = 1; __try { IhNativeAi(a, 1); } __except (EXCEPTION_EXECUTE_HANDLER) { on = 0; }
        const int ok = wake && g_cfg_fbr_intro ? FbrIntro(b) : 0; ++n;
        Log("FIELDBOSS RESET: boss %c wakes (%s) after %lu ms: AI on %d -> %d, entrance 0x%X %d (AI re-held %d times)", 'A' + s, why, GetTickCount() - g_fbr.tWait, on, BhAiOn(a), b->intro, ok, g_fbr.nOff);
    }
    if (wake && n) FreshRoundSignal("field boss wakes");
}
static void FbrReset(void) {
    PlayerRecoverFull();
    FreshRoundSignal("field boss instant reset");
    RoundItemsRestore("field boss reset");  // fix 3: items + soul cores back to the fight start
    int w = -9, nb = 0;
    if (g_fbr.haveP) w = PlayerRecoveryWarp(g_fbr.pp);
    float pp[4]; const float* t = g_fbr.haveP ? g_fbr.pp : (PlayerPos(pp) ? pp : 0);
    for (int s = 0; s < N3T_SLOTS; ++s) {  // fix 3: every boss of the fight
        FbrBoss* b = &g_fbrb[s];
        if (!b->act || g_slot_act[s] != b->act || !FbrSlotOk(s)) continue;
        const uint64_t a = b->act; int bp = 0;
        FbrLeaveDarkRealm(a);  // fix 2: before refill / place (the sphere is centred on him)
        const int bv = Nioh3Training_BossVitalsSet(s, BV_REFILL, 0);
        if (b->haveB) {
            float yaw = 0.0f;
            if (t) { const float dx = t[0] - b->bp[0], dz = t[2] - b->bp[2]; if (dx * dx + dz * dz >= 1.0f) yaw = atan2f(dx, dz) * 57.2957795f; }
            bp = BossPlace(a, b->bp, yaw, "field boss reset");
        }
        Log("FIELDBOSS RESET: boss %c %p refill %d, back to its spot %.0f %.0f %.0f (%d)", 'A' + s, (void*)a, bv, b->bp[0], b->bp[1], b->bp[2], bp);
        if (g_cfg_fbr_wait) FbrHoldStart(s);  // fix 2: dormant until the player comes close (the entrance plays when he wakes)
        else if (g_cfg_fbr_intro && b->intro) Log("FIELDBOSS RESET: boss %c entrance 0x%X replayed (forced 66C4A8) -> %d", 'A' + s, b->intro, FbrIntro(b));
        ++nb;
    }
    ++g_fbr.round;
    Log("FIELDBOSS RESET round %d: player full HP + fresh round + items, back to the fight start %.0f %.0f %.0f (Warp %d); %d boss(es) reset",
        g_fbr.round, g_fbr.pp[0], g_fbr.pp[1], g_fbr.pp[2], w, nb);
    if (g_cfg_beat_notice && g_cfg_fbr_gate) BhkSay("You were beaten - walk back in to start round %d", g_fbr.round + 1);
    else if (g_cfg_beat_notice) BhkSay("You were beaten - the fight starts again (round %d)", g_fbr.round + 1);
}
static void FbrBossSeen(int s, DWORD now) {  // a boss of this fight seen for the first time: remember its spot
    FbrBoss* b = &g_fbrb[s]; memset(b, 0, sizeof *b);
    b->act = g_slot_act[s]; b->tStart = now;
    __try { memcpy(b->bp, (void*)(b->act + 0x110), 16); b->haveB = isfinite(b->bp[0]) && isfinite(b->bp[2]); } __except (EXCEPTION_EXECUTE_HANDLER) { b->haveB = 0; }
    if (g_cfg_fbr) Log("FIELDBOSS RESET: boss %c chr %u actor %p joins the fight, its spot %.0f %.0f %.0f", 'A' + s, g_slot_chr[s], (void*)b->act, b->bp[0], b->bp[1], b->bp[2]);
}
// game thread, every pump frame (after NativeSlotsTick)
static void FbrTick(void) {
    const DWORD now = GetTickCount();
    const uint8_t* gs = GameState();
    const int s = FbrNativeSlot();
    if (g_cfg_fbr && s >= 0 && (!g_fbr.tOnline || now - g_fbr.tOnline >= 1000)) { g_fbr.tOnline = now; g_fbr.online = CdOnlineRead(); }
    // a native field route trip (noBoss 2) is the game's own boss fight: it gets this reset; any other arena trip is a mod session
    const int session = g_tr.active || g_bm.active || (g_ar.active && g_ar.noBoss != 2) || g_rf.session;
    const int armed = FbrArmedCalc(g_cfg_fbr, session, s >= 0, g_fbr.online, !gs || gs[2], PlayerChar() != 0);
    if (g_cfg_fbr && s < 0 && now - g_fbr_ht >= 250) {  // player position history while no boss fight (the walk up to him)
        g_fbr_ht = now; const int k = g_fbr_hn++ % FBR_HIST; g_fbr_hist[k].ok = PlayerPos(g_fbr_hist[k].p) && !(gs && gs[2]); g_fbr_hist[k].t = now;
        if (g_fbr_hist[k].ok) g_fbr_hist[k].p[3] = CamYawDeg();
    }
    if (g_fbr.wait && (s < 0 || s != g_fbr.slot || g_slot_act[s] != g_fbr.act)) FbrWakeAll("fight changed");  // never left held
    if (s >= 0 && (s != g_fbr.slot || g_slot_act[s] != g_fbr.act)) {  // a new boss fight: remember where it started
        memset(g_fbrb, 0, sizeof g_fbrb);
        g_fbr.slot = s; g_fbr.act = g_slot_act[s]; g_fbr.round = 0; g_fbr.pending = 0;
        FbrBossSeen(s, now);
        const FbrBoss* b = &g_fbrb[s];
        g_fbr.haveP = PlayerPos(g_fbr.pp); if (g_fbr.haveP) g_fbr.pp[3] = CamYawDeg();
        g_fbr.trig = g_fbr.haveP && b->haveB ? sqrtf(FbrDist2(g_fbr.pp, b->bp)) : 0.0f;  // fix 2: the distance the game started the fight at
        const int backMs = FbrBackMsFor(g_cfg_fbr_gate, g_cfg_fbr_back);
        int gated = 0;
        if (g_cfg_fbr_gate && g_fbr_rs_ok && g_fbr.haveP && b->haveB) {  // user 2026-12-24: the Boss tab's gate point
            const float dg = FbrDist2(g_fbr_rs, b->bp), dt = FbrDist2(g_fbr.pp, b->bp);
            if (FbrGateOk(dg, dt)) { memcpy(g_fbr.pp, g_fbr_rs, 16); gated = 1; Log("FIELDBOSS RESET: start point = before the gate (Boss tab gate point, %.0f from him; the fight started at %.0f)", sqrtf(dg), sqrtf(dt)); }
            else Log("FIELDBOSS RESET: Boss tab gate point not used (%.0f from him, the fight started at %.0f): walked-from point instead", sqrtf(dg), sqrtf(dt));
        }
        if (!gated && backMs > 0 && g_fbr.haveP && b->haveB) {  // optional: back where the player walked from, FieldBossBackMs before the bar appeared
            int best = -1; for (int k = 0; k < FBR_HIST; ++k) if (g_fbr_hist[k].ok && now - g_fbr_hist[k].t <= 20000u) {
                const DWORD age = now - g_fbr_hist[k].t;
                if ((int)age >= backMs && (best < 0 || age < now - g_fbr_hist[best].t)) best = k; }
            if (best >= 0) {
                const float* q = g_fbr_hist[best].p;
                const float dq = FbrDist2(q, b->bp), dt = FbrDist2(g_fbr.pp, b->bp);
                if (FbrBackOk(dq, dt, FbrDist2(q, g_fbr.pp))) { Log("FIELDBOSS RESET: start point = where the player walked from %lu ms earlier (%.0f from him, trigger point %.0f)", now - g_fbr_hist[best].t, sqrtf(dq), sqrtf(dt)); memcpy(g_fbr.pp, q, 16); }
            }
        }
        g_fbr.wakeR = FbrWakeRadiusFrom(g_cfg_fbr_wake, g_fbr.trig, g_fbr.haveP && b->haveB ? sqrtf(FbrDist2(g_fbr.pp, b->bp)) : 0.0f);  // fix 3
        if (g_cfg_fbr) {
            Log("FIELDBOSS RESET: boss %c chr %u actor %p, its spot %.0f %.0f %.0f, player start %.0f %.0f %.0f, wake radius %.0f (armed %d: session %d, online %d)",
                'A' + s, g_slot_chr[s], (void*)g_fbr.act, b->bp[0], b->bp[1], b->bp[2], g_fbr.pp[0], g_fbr.pp[1], g_fbr.pp[2], g_fbr.wakeR, armed, session, g_fbr.online);
            RoundItemsSnapshot("field boss fight start");  // fix 3
        }
    }
    if (s >= 0) for (int k = 0; k < N3T_SLOTS; ++k) {  // fix 3: the other bosses of the same fight (duo / trio)
        if (FbrSlotOk(k) && g_fbrb[k].act != g_slot_act[k]) FbrBossSeen(k, now);
        FbrBoss* b = &g_fbrb[k];
        if (!b->act || b->introDone || g_slot_act[k] != b->act) continue;  // the boss's entrance = his first boss-specific action right after he joined
        if (now - b->tStart > 1500) { b->introDone = 1; continue; }
        const uint64_t ctrl = ActorCtrl(b->act); uint32_t id = 0xFFFFFFFFu;
        if (ctrl) __try { id = ((uint32_t (*)(uint64_t))GrFn(0x358528))(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { id = 0xFFFFFFFFu; }
        if (FbrIntroOk(id)) { b->intro = id; b->introDone = 1; Log("FIELDBOSS RESET: boss %c entrance action 0x%X (%lu ms after the start), replayed on a reset", 'A' + k, id, now - b->tStart); }
    }
    if (s < 0 && g_fbr.slot >= 0) { g_fbr.slot = -1; g_fbr.act = 0; g_fbr.pending = 0; memset(g_fbrb, 0, sizeof g_fbrb); }
    if (armed && !g_fbr_live) { PhDamageEntryInstall(); HpDmgHookInstall("field boss instant reset"); }
    InterlockedExchange(&g_fbr_live, armed);
    if (g_fbr.wait && s >= 0 && s == g_fbr.slot) {  // fix 2: dormant bosses: wake on the player coming close / damage, else keep their AI off
        float pp[4]; int close_ = 0, hurt = 0;
        const int haveP = PlayerPos(pp) && !(gs && gs[2]);
        for (int k = 0; k < N3T_SLOTS; ++k) {
            const FbrBoss* b = &g_fbrb[k]; if (!b->held) continue;
            uint64_t hc = 0, hm = 0;
            if (haveP && b->haveB && FbrWakeCalc(FbrDist2(pp, b->bp), g_fbr.wakeR)) close_ = 1;
            if (b->hpHold && ActorHp(b->act, &hc, &hm) && hm && hc < b->hpHold) hurt = 1;
        }
        if (!g_cfg_fbr || session) FbrWakeAll(!g_cfg_fbr ? "switched off" : "a session started");
        else if (close_ || hurt) FbrWakeAll(close_ ? "player came close" : "he took damage");
        else if (now - g_fbr.tReapply >= 100) {
            g_fbr.tReapply = now;
            for (int k = 0; k < N3T_SLOTS; ++k) { const FbrBoss* b = &g_fbrb[k];
                if (b->held && BhAiOn(b->act) == 1) { IhNativeAi(b->act, 0); if (++g_fbr.nOff <= 10) Log("FIELDBOSS RESET: the game switched boss %c's AI back on while dormant, off again (#%d)", 'A' + k, g_fbr.nOff); } }
        }
    }
    if (InterlockedExchange(&g_fbr_beaten, 0) && s >= 0 && !g_fbr.pending) { g_fbr.pending = 1; g_fbr.tAt = now + 200; }  // let the saved hit land first
    if (g_fbr.pending && (int)(now - g_fbr.tAt) >= 0) { g_fbr.pending = 0; if (s >= 0) FbrReset(); }
}
// user 2026-12-25: a Boss Match (Training round) reset puts the player at the Boss tab's gate point when 'Boss start: before the gate'
// is on and that point belongs to this fight (farther from the boss's spawn than the round-1 spot, within 80 m of it); the respawned boss
// keeps his AI off until the player comes back within the round-1 distance (+2 m) or hurts him.
static struct { int on, armedSpawn; uint64_t act, hp; float wake; DWORD tReapply; } g_ftg;
static int FbrTrainGatePoint(float* out) {
    if (!g_cfg_fbr_gate || !g_fbr_rs_ok || g_rf.session) return 0;
    const float bp[4] = {g_tr.bp[0], g_tr.bp[1], g_tr.bp[2], 0.0f};
    const float dg = FbrDist2(g_fbr_rs, bp), dt = FbrDist2(g_tr.pp, bp);
    if (!FbrGateOk(dg, dt)) { Log("TRAIN retry: Boss tab gate point not used (%.0f from the boss spawn, round 1 started at %.0f)", sqrtf(dg), sqrtf(dt)); return 0; }
    memcpy(out, g_fbr_rs, 16);
    g_ftg.wake = sqrtf(dt) + 200.0f;
    return 1;
}
static void FbrTrainHoldArm(int on) { g_ftg.on = 0; g_ftg.armedSpawn = on && g_cfg_fbr_wait; g_ftg.act = 0; g_ftg.hp = 0; }
static void FbrTrainHoldTick(DWORD now) {
    if (g_ftg.armedSpawn && !g_tr.tRespawn && g_nsp > 0 && g_sp_actor[g_nsp - 1]) {  // the new boss is in the world: hold him
        g_ftg.armedSpawn = 0; g_ftg.on = 1; g_ftg.act = g_sp_actor[g_nsp - 1];
        uint64_t hc = 0, hm = 0; g_ftg.hp = ActorHp(g_ftg.act, &hc, &hm) ? hc : 0;
        IhNativeAi(g_ftg.act, 0); g_ftg.tReapply = now;
        Log("TRAIN round %d: boss %p waits before the gate start (AI off until you come within %.0f)", g_tr.round, (void*)g_ftg.act, g_ftg.wake);
    }
    if (!g_ftg.on) return;
    if (!g_tr.active || g_nsp <= 0 || g_sp_actor[g_nsp - 1] != g_ftg.act) { g_ftg.on = 0; return; }
    float pp[4]; uint64_t hc = 0, hm = 0;
    const float bp[4] = {g_tr.bp[0], g_tr.bp[1], g_tr.bp[2], 0.0f};
    float b[4]; int haveB = 0; __try { memcpy(b, (void*)(g_ftg.act + 0x110), 16); haveB = isfinite(b[0]) && isfinite(b[2]); } __except (EXCEPTION_EXECUTE_HANDLER) { haveB = 0; }
    const int close_ = PlayerPos(pp) && FbrDist2(pp, haveB ? b : bp) <= g_ftg.wake * g_ftg.wake;
    const int hurt = g_ftg.hp && ActorHp(g_ftg.act, &hc, &hm) && hc < g_ftg.hp;
    if (close_ || hurt || !g_cfg_fbr_gate) {
        g_ftg.on = 0; IhNativeAi(g_ftg.act, 1); IhDefault(0);
        Log("TRAIN round %d: boss wakes (%s)", g_tr.round, close_ ? "player walked in" : hurt ? "he took damage" : "before the gate switched off");
        FreshRoundSignal("boss match boss wakes");
    } else if (now - g_ftg.tReapply >= 100) { g_ftg.tReapply = now; if (BhAiOn(g_ftg.act) == 1) IhNativeAi(g_ftg.act, 0); }
}
// user 2026-12-25: Shift + P in a fight = reset it now (a Boss Match round, or a game boss fight while the instant reset is on);
// with no fight it switches the instant reset on / off as before (the Player Training Tools row does the same).
static int FbrToggleKey(void) {  // Shift + P (boss_hotkeys_game.h BHK_FBRESET): the whole instant reset, game bosses and Training rounds
    if (g_tr.active && !g_rf.session) {
        Log("FIELDBOSS RESET: Shift + P in a Boss Match round %d -> reset now", g_tr.round);
        TrainRetry("Shift + P");
        BhkSay("Round reset (Shift + P) - round %d", g_tr.round);
        return g_cfg_fbr;
    }
    if (g_tr.active && g_rf.session) { BhkSay("Boss Rush: no instant reset"); return g_cfg_fbr; }
    if (g_cfg_fbr && g_fbr_live && g_fbr.slot >= 0) {
        Log("FIELDBOSS RESET: Shift + P in a game boss fight -> reset now");
        FbrReset();
        BhkSay("Boss fight reset (Shift + P)");
        return g_cfg_fbr;
    }
    const int v = Nioh3Training_SetFieldBossReset(!g_cfg_fbr, 1);
    g_cfg_fresh_round = v;
    { char ini[MAX_PATH]; TrIniPath(ini); WritePrivateProfileStringA("Summon", "FreshRound", v ? "1" : "0", ini); }
    Log("FIELDBOSS RESET: Shift + P -> FieldBossReset %d and FreshRound %d (saved)", v, v);
    BhkSay("Boss instant reset %s", v ? "ON" : "OFF");
    return v;
}
