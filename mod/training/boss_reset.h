// boss_reset.h - 'Boss instant reset' (row on the Fight options page, [Summon] BossInstantReset, off by default): in the game's own field and mission boss
// fights a hit that would kill the player starts the fight again at once: no death, no shrine. First made by Zack7214 in public v2.0.29 (Field boss reset).
//  player: what he used up comes back through the Trips tool's refill (try_*: what he had when the boss bar came up, never more than he can carry, the
//          storehouse untouched, never Arts Proficiency), and he stands where he stood then.
//  boss:   never deleted, he belongs to the mission. Out of his Dark Realm, health and Ki full, back on his spot; there he waits, unseen if he has an
//          entrance to come back with, until the player comes near or hits him. Then he begins as he did the first time.
//  meters: a fresh round (the Combat tool's fight_round), so do our own practice and arena rounds while the row is on.
// Several bosses at once: all that live. One that has fallen stays down. Not where a mod of ours leads the fight (Practice, arena, Boss Rush, Roguelike), not in
// the Carnage and the Depths (their bosses have no spawn record: a lost floor stays lost), never online, not while Infinite health or Can't die is on.
// Not put back: buffs and marks on the boss, shots in the air, pools on the ground.
// Game thread, from the pump after NativeSlotsTick. The hit side: player/boss_reset_hit.h. Rules: boss_reset_calc.h. Every game call by pattern (Grva).
#pragma once
#define BRS_OWNER "BossReset"
static int g_cfg_brs, g_cfg_brs_say;
static int g_brs_can;  // -1 = the game's lethal decision is not found on this version: the row goes away
typedef struct { uint64_t a; float at[4]; int haveAt, seenEntrance, held, hidden; uint32_t entrance; DWORD t0; uint64_t hp; } BrsBoss;
static struct { int slot, begun, round, waits; DWORD t0, tBegin, tOnline, tBeat, tHold; int online; float start[4]; int haveStart; float wake; BrsBoss b[N3T_SLOTS]; } g_brs = {.slot = -1, .online = -1};

// The same fight begins again: the Style Meter, the DPS Meter and the Attack Names list start over
static void TrFreshRound(const char* why) {
    const N3CombatApi* t = Tcb();
    Log("ROUND %d begins (%s)", N3_SVC_HAS(t, N3CombatApi, fight_round) && t->fight_round ? t->fight_round("Training", why) : 0, why);
}
static void BrsSay(int round) { if (g_cfg_brs_say) BhkSay("The fight starts again (round %d)", round); }
static void BrsLoadIni(const char* ini) {
    g_cfg_brs = GetPrivateProfileIntA("Summon", "BossInstantReset", 0, ini) != 0;
    g_cfg_normal_death = GetPrivateProfileIntA("Summon", "NormalDeath", 0, ini) != 0;  // player/death_mode.h
    g_cfg_brs_say = GetPrivateProfileIntA("Summon", "BossResetNotice", 0, ini) != 0;
    Log("BOSS RESET: %s, notice %s", g_cfg_brs ? "on" : "off", g_cfg_brs_say ? "on" : "off");
}
static int BrsSet(int on) {  // any thread; saved
    char ini[MAX_PATH]; TrIniPath(ini);
    g_cfg_brs = on != 0; WritePrivateProfileStringA("Summon", "BossInstantReset", g_cfg_brs ? "1" : "0", ini);
    Log("BOSS RESET: %s (saved)", g_cfg_brs ? "on" : "off");
    return g_cfg_brs;
}
static int DmSet(int on) {  // any thread; saved. The page says "Normal death in boss fights"
    char ini[MAX_PATH]; TrIniPath(ini);
    g_cfg_normal_death = on != 0; WritePrivateProfileStringA("Summon", "NormalDeath", g_cfg_normal_death ? "1" : "0", ini);
    Log("NORMAL DEATH: %s (saved)", g_cfg_normal_death ? "on" : "off");
    return g_cfg_normal_death;
}
static const N3TripsApi* BrsTrips(void) {
    if (!GetModuleHandleW(L"Core.dll")) return 0;
    const N3TripsApi* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 15, NULL);
    return N3_SVC_HAS(t, N3TripsApi, try_end) && t->try_begin && t->try_again && t->try_end ? t : 0;
}
static int BrsRun(void) {  // a Roguelike run leads the game
    const N3TripsApi* t = (const N3TripsApi*)N3ToolGet(N3_TRIPS_SVC, 18, NULL);
    return N3_SVC_HAS(t, N3TripsApi, run_state) && t->run_state && t->run_state(NULL, 0) != N3RUN_NONE;
}
static int BrsSlot(int s) { return g_slot_native[s] && !g_slot_norec[s] && g_slot_act[s] && NativeSlotAlive(s); }
static void BrsHooks(void) {
    if (g_brs_can) return;
    const uint32_t want = N3CB_CAP_HP | N3CB_CAP_ATTACKER | N3CB_CAP_JUDGE, c = TcbWant(want, "Boss instant reset");
    if (!(c & N3CB_CAP_ATTACKER) || (c & N3CB_CAP_PENDING)) return;  // no Combat tool yet, or it waits for the game code: asked again
    g_brs_can = (c & N3CB_CAP_JUDGE) && PhDamageEntryInstall() ? 1 : -1;
    if (g_brs_can < 0) { Log("BOSS RESET: not on this game version (the game's lethal decision or its health damage was not found)"); PSkip_Off("Training", "boss instant reset", "BossInstantReset"); }
}
static void BrsAi(uint64_t a, int on) { __try { IhNativeAi(a, on); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSS RESET: AI %d of %p faulted", on, (void*)a); } }
static int BrsEnter(const BrsBoss* b) {  // his entrance, the way the game starts an action
    const uint64_t ctrl = b->entrance ? ActorCtrl(b->a) : 0;
    if (!ctrl) return 0;
    __try { DrForceNative(ctrl, b->entrance); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void BrsWake(const char* why, int begin) {  // begin 0 = only let go of them
    int n = 0;
    g_brs.waits = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        BrsBoss* b = &g_brs.b[s];
        if (!b->held) continue;
        b->held = 0;
        if (!ActorInTable(b->a)) continue;
        if (b->hidden) ByFade(b->a, 1.0f);
        b->hidden = 0;
        BrsAi(b->a, 1);
        const int e = begin && BrsEnter(b); ++n;
        Log("BOSS RESET: boss %c goes on (%s), AI %d, entrance 0x%X %d", 'A' + s, why, BhAiOn(b->a), b->entrance, e);
    }
    if (n && begin) TrFreshRound("the boss begins");
}
static void BrsWaitAt(int s) {  // on his spot: his entrance cuts off what he was doing, then he stands still
    BrsBoss* b = &g_brs.b[s]; uint64_t top = 0;
    BrsEnter(b); BrsAi(b->a, 0);
    b->hidden = b->entrance ? ByFade(b->a, 0.0f) : 0;
    if (!ActorHp(b->a, &b->hp, &top)) b->hp = 0;
    b->held = g_brs.waits = 1; g_brs.tHold = GetTickCount();
}
static void BrsReset(void) {
    const N3TripsApi* t = BrsTrips();
    const int filled = t ? t->try_again(BRS_OWNER) : 0;
    if (filled != 1) PlayerRecoverFull();  // the refill's trial went to another mod meanwhile: at least his health
    const int put = g_brs.haveStart ? PlayerRecoveryWarp(g_brs.start) : 0;
    int n = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) {
        BrsBoss* b = &g_brs.b[s];
        if (!b->a || g_slot_act[s] != b->a || !BrsSlot(s)) continue;
        __try { if (!g_pst.v[PS_DARK_REALM] && DrIsOn(b->a)) { DrSet(b->a, 0); Log("BOSS RESET: boss %c out of his Dark Realm, now %d", 'A' + s, DrIsOn(b->a)); } }
        __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSS RESET: leaving the Dark Realm faulted"); }
        MstFresh(b->a);
        BvSetEx(s, BV_REFILL, 0, 0);
        if (b->haveAt) {
            const float dx = g_brs.start[0] - b->at[0], dz = g_brs.start[2] - b->at[2];
            BossPlace(b->a, b->at, g_brs.haveStart && dx * dx + dz * dz >= 1.0f ? atan2f(dx, dz) * 57.2957795f : 0.0f, "boss instant reset");
        }
        BrsWaitAt(s); ++n;
    }
    ++g_brs.round;
    Log("BOSS RESET: round %d: refill %d, player back at the start %d, %d boss(es) wait on their spot (they begin within %.0f units)", g_brs.round + 1, filled, put, n, g_brs.wake);
    TrFreshRound("boss instant reset");
    BrsSay(g_brs.round + 1);
}
static void BrsJoin(int s, DWORD now) {  // a boss of this fight, seen for the first time
    BrsBoss* b = &g_brs.b[s]; memset(b, 0, sizeof *b);
    b->a = g_slot_act[s]; b->t0 = now;
    __try { memcpy(b->at, (void*)(b->a + 0x110), sizeof b->at); b->haveAt = isfinite(b->at[0]) && isfinite(b->at[1]) && isfinite(b->at[2]); } __except (EXCEPTION_EXECUTE_HANDLER) { b->haveAt = 0; }
}
static void BrsForget(void) {
    if (g_brs.begun == 1) { const N3TripsApi* t = BrsTrips(); if (t) t->try_end(BRS_OWNER); }
    memset(g_brs.b, 0, sizeof g_brs.b); g_brs.slot = -1; g_brs.begun = 0; g_brs.tBeat = 0; g_brs.waits = 0;
}
// Shift + P (KeyFieldBossReset). Game thread.
static void BrsKey(void) {
    if (g_rf.session || BrsRun()) { BhkSay("No instant reset in a run"); return; }
    if (g_tr.active) { TrainRetry("Shift + P"); BhkSay("The round starts again"); return; }
    if (g_cfg_brs && g_brs.slot >= 0) {
        if (g_brs.waits) return;  // just done
        if (g_brs_live) { g_brs.tBeat = 0; InterlockedExchange(&g_brs_beaten, 0); BrsReset(); if (!g_cfg_brs_say) BhkSay("The fight starts again"); }
        else BhkSay("The fight cannot start again now%s", PhMode() ? ": Infinite health or Can't die is on" : "");
        return;
    }
    if (g_brs_can < 0) { BhkSay("Boss instant reset: not on this game version"); return; }
    if (!TrModOn()) return;
    const int on = BrsSet(!g_cfg_brs);
    BhkSay("Boss instant reset %s%s", on ? "ON" : "OFF", !on ? "" : g_cfg_normal_death ? ": only with this key (Normal death is on)" : ": a deadly hit starts the fight again");
}
static void BrsTick(void) {
    const DWORD now = GetTickCount(); const uint8_t* gs = GameState();
    if (!g_cfg_brs && g_brs.slot < 0) return;  // off costs nothing
    int s = 0; while (s < N3T_SLOTS && !BrsSlot(s)) ++s;
    if (s == N3T_SLOTS) s = -1;
    const int on = g_cfg_brs && TrModOn() && !PhMode(), session = PhSession() || g_rf.session || BrsRun(), loading = !gs || gs[2];
    if (g_brs.slot >= 0) {  // over when none of its bosses lives any more
        int k = 0; while (k < N3T_SLOTS && !(g_brs.b[k].a && g_slot_act[k] == g_brs.b[k].a && BrsSlot(k))) ++k;
        if (k == N3T_SLOTS) { BrsWake("the fight is over", 0); BrsForget(); }
    }
    if (on && s >= 0) {
        BrsHooks();
        if (!g_brs.tOnline || now - g_brs.tOnline >= 1000) { g_brs.tOnline = now | 1; g_brs.online = CdOnlineRead(); }
        if (g_brs.slot < 0 && !session && !loading) {
            g_brs.slot = s; g_brs.round = 0; g_brs.t0 = now; g_brs.tBegin = 0;
            BrsJoin(s, now);
            g_brs.haveStart = PlayerPos(g_brs.start); if (g_brs.haveStart) g_brs.start[3] = CamYawDeg();
            g_brs.wake = BrsWakeRadius(g_brs.haveStart && g_brs.b[s].haveAt ? sqrtf(BrsDist2(g_brs.start, g_brs.b[s].at)) : 0.0f);
            Log("BOSS RESET: boss %u at %.0f %.0f %.0f, the player began at %.0f %.0f %.0f", g_slot_chr[s], g_brs.b[s].at[0], g_brs.b[s].at[1], g_brs.b[s].at[2], g_brs.start[0], g_brs.start[1], g_brs.start[2]);
        }
    }
    if (g_brs.slot >= 0 && !g_brs.begun && (!g_brs.tBegin || now - g_brs.tBegin >= 250)) {  // what he has now is what each round starts with
        const N3TripsApi* t = BrsTrips(); const int r = t ? t->try_begin(BRS_OWNER) : 0;
        g_brs.tBegin = now | 1;
        if (r == 1) g_brs.begun = 1; else if (now - g_brs.t0 > 3000) { g_brs.begun = -1; Log("BOSS RESET: not in this fight (the refill answered %d)", r); }
    }
    if (g_brs.slot >= 0) for (int k = 0; k < N3T_SLOTS; ++k) {
        BrsBoss* b = &g_brs.b[k];
        if (BrsSlot(k) && b->a != g_slot_act[k]) BrsJoin(k, now);
        if (!b->a || b->seenEntrance || g_slot_act[k] != b->a) continue;
        if (now - b->t0 > 1500) { b->seenEntrance = 1; continue; }
        const uint64_t ctrl = ActorCtrl(b->a); uint32_t act = 0;
        __try { if (ctrl) act = IhReadAction(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { act = 0; }
        if (BrsEntrance(act)) { b->entrance = act; b->seenEntrance = 1; Log("BOSS RESET: boss %c begins with action 0x%X", 'A' + k, act); }
    }
    const int armed = BrsArmed(on && g_brs_can == 1, session, g_brs.slot >= 0, g_brs.online, loading, PlayerChar() != 0, g_brs.begun == 1);
    InterlockedExchange(&g_brs_live, armed);
    if (g_brs.waits && !armed) BrsWake("the reset is off", 0);  // never left standing
    else if (g_brs.waits) {
        float pp[4]; const int have = PlayerPos(pp); const char* why = 0; const int again = now - g_brs.tHold >= 100;
        for (int k = 0; k < N3T_SLOTS && !why; ++k) {
            const BrsBoss* b = &g_brs.b[k]; uint64_t hc = 0, hm = 0;
            if (!b->held) continue;
            if (have && b->haveAt && BrsDist2(pp, b->at) <= g_brs.wake * g_brs.wake) why = "the player came near";
            else if (b->hp && ActorHp(b->a, &hc, &hm) && hm && hc < b->hp) why = "he was hit";
            else if (again && BhAiOn(b->a) == 1) BrsAi(b->a, 0);  // the game switched it on again
        }
        if (again) g_brs.tHold = now;
        if (why) BrsWake(why, 1);
    }
    if (!armed) { InterlockedExchange(&g_brs_beaten, 0); g_brs.tBeat = 0; return; }
    if (InterlockedExchange(&g_brs_beaten, 0) && !g_brs.tBeat) g_brs.tBeat = (now + 200) | 1;  // the hit lands first
    if (g_brs.tBeat && (int)(now - g_brs.tBeat) >= 0) { g_brs.tBeat = 0; BrsReset(); }
}
