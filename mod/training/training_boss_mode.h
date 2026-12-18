static void StageLog(const char* tag) {
    uint64_t s = StageMgr(); if (!s) { Log("%s stage mgr null", tag); return; }
    uint64_t sub = s + 0x500; uint64_t n = *(uint64_t*)(sub + 0x60);
    char buf[700]; int k = 0;
    for (uint64_t i = 0; i < n && i < 48 && k < 600; ++i) {
        uint64_t e = ((uint64_t (*)(uint64_t, uint64_t))(B + Grva(0xD3B9C)))(sub + 0x40, i);
        if (e) k += snprintf(buf + k, sizeof buf - k, "%u%s ", *(uint32_t*)e >> 4, *(uint8_t*)(e + 0xE8) ? "*" : "");
    }
    buf[k] = 0;
    float* c = (float*)(s + 0x10B0);
    Log("%s world=0x%02X cell=%d state=%u loaded(%llu)=[%s] centre=%.0f %.0f %.0f req world=0x%02X start=%u", tag, *(uint8_t*)sub, *(int32_t*)(sub + 4),
        *(uint8_t*)(sub + 0x389), n, buf, c[0], c[1], c[2], *(uint8_t*)(B + Grva(0x45BC428)), *(uint32_t*)(B + Grva(0x45BC42C)));
}
// native Player::SetPos (VM 23AB4DC) tail for the non-riding case
// bridge 6514: the game's own loading screen widget (script UI::LoadStart / UI::LoadEnd: [45C84A8]+748h) = native fade to black + loading emblem.
static __attribute__((noinline)) int LoadScreen(int on) {
    __try { ((void (*)(void))(B + (on ? Grva(0x6372A0) : Grva(0x3B1B6C))))(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("LOADSCREEN %d: exception %08lX", on, GetExceptionCode()); return 0; }
    Log("LOADSCREEN %s called", on ? "start" : "end"); return 1;
}
static int Warp(float x, float y, float z, float yaw, int full) {
    uint64_t pl = ((uint64_t (*)(int))(B + Grva(0x20A914)))(0);
    if (!pl) return 0;
    if (*(int32_t*)(pl + (TrIsDlc2() ? 0xAB94u : 0xAB84u)) != -1 && ((uint8_t (*)(void))(B + Grva(0x20CF24)))()) return -1;  // SetPos takes its attached/riding branch then
    __attribute__((aligned(16))) float p[4] = {x, y, z, 1.0f};
    ((void (*)(uint64_t, const float*, float))(B + Grva(0x1C27010)))(pl, p, yaw);
    uint64_t comp = *(uint64_t*)(pl + 0x3B0), ph = *(uint64_t*)(comp + 0x28); if (!ph) ph = *(uint64_t*)(comp + 0x18);
    ((void (*)(uint64_t))(*(uint64_t*)(*(uint64_t*)ph + 0xD0)))(ph);
    RpNoteWarp(GetTickCount());  // GH #158 / #128938: no floor proof from the settle window after a warp
    if (!full) return 1;
    uint64_t cm = 0, c0 = 0, am = 0;  // TASK #194914: every global read checked before the writes through it
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &am) || !am) { Log("WARP: character manager unreadable, stream centre not moved"); return 1; }
    memcpy((void*)(am + 0xD0), (void*)(pl + 0x110), 16);
    ((void (*)(void))(B + Grva(0xA429B4)))();
    ((void (*)(uint64_t))(B + Grva(0x1C2A3CC)))(pl + 0x110);
    uint64_t s = StageMgr(); if (!s) { Log("WARP: stage manager unreadable, stream centre not moved"); return 1; }
    memcpy((void*)(s + 0x10B0), (void*)(pl + 0x110), 16); *(uint8_t*)(s + 0x10C0) = 1;
    ((void (*)(uint64_t, uint64_t))(B + Grva(0x3A083C)))(s + 0x500, s + 0x10B0);  // bridge 6047: rdx = centre pointer, as the native SetPos tail (23AB6C1) and 39E58D pass it
    return 1;
}

// ---- boss mode (bridge 4576): native replica of Mission::BossBattleMode (VM 23A2DCC) / ...End (23A2F70) without a VM context, and Mission::SetMissionFlag (70275C)
static int g_cfg_bossmode = 1, g_cfg_notify = 1, g_cfg_bgm = 1;
// bridge 4717: owner fallbacks when no live registered actor exists yet. (a) OwnerWaitMs: keep retrying PickOwner this long before spawning with owner = player; (b) OwnerActivate: while waiting, ActivatePlacement (1180740) one registered enemy-record placement per 250 ms (max 12) to get a live owner.
static int g_cfg_ownwait = 0, g_cfg_ownact = 0;
// ---- boss BGM (bridge 4640). Sound state object S = 5A16F8(); S+0xB4 = boss BGM id (-1 none). Natives behind the script wrappers: PlayBossBGM 29057EC(-, hash), StopBossBGM 59FFDC, RequestBossBattleBgmEndState 2906098.
// The field music is not touched, so StopBossBGM hands it back. Per-boss hash = first Sound::PlayBossBGM constant of the boss script (Nioh3Training_bgm.tsv); bosses without one keep the automatic boss music.
static uint32_t g_ar_bgm; static DWORD g_bgm_stop_at; static int g_bgm_on;
static void BgmStart(uint32_t h) {
    ((void (*)(uint32_t, uint32_t))(B + Grva(0x29057EC)))(0, h); g_bgm_on = 1; g_bgm_stop_at = 0;
    uint64_t S = ((uint64_t (*)(void))(B + Grva(0x5A16F8)))(); Log("BGM PlayBossBGM(0x%08X) called, state %p +B4=0x%08X", h, (void*)S, S ? *(uint32_t*)(S + 0xB4) : 0);
}
static void BgmEnd(void) {  // boss died: native end state now, plain stop after the victory sting
    if (!g_bgm_on) return;
    ((void (*)(void))(B + Grva(0x2906098)))(); g_bgm_stop_at = GetTickCount() + 6000; Log("BGM RequestBossBattleBgmEndState called, StopBossBGM in 6 s");
}
static void BgmStop(const char* why) {
    if (!g_bgm_on) return;
    ((void (*)(void))(B + Grva(0x59FFDC)))(); g_bgm_on = 0; g_bgm_stop_at = 0; Log("BGM StopBossBGM (%s): field music is back", why);
}
static void BgmTick(void) { if (g_bgm_on && g_bgm_stop_at && (int)(GetTickCount() - g_bgm_stop_at) >= 0) BgmStop("after boss end"); }
static uint64_t CharMgr(void) { uint64_t cm = 0; GrRd64(Grva(0x45B9E40), &cm); return cm; }
static uint64_t FindWrapper(uint32_t id) { uint64_t cm = CharMgr(); return cm ? ((uint64_t (*)(uint64_t, uint32_t))(B + Grva(0x135B78)))(cm, id) : 0; }
static struct { int active; uint32_t id; int v0, diff, await; uint32_t seq; uint64_t actor; DWORD t0, last, since; } g_bm;
// ActorByHandle lives in common/game_readers.h (gap 2).
// live-object death predicate 4892A8 (the tail of 7E11F0 / Duel::IsAliveBoss); a dynamic boss (CreateDynamic handle) has no registered wrapper, so use the actor table
static int ActorInTable(uint64_t x) { uint64_t cur[1024]; int n = Actors(cur, 1024); for (int i = 0; i < n; ++i) if (cur[i] == x) return 1; return 0; }
static int BossAliveSensor(uint32_t id) { uint64_t a;
    if (g_bm.await) { if (!g_bm.actor && g_newSeq != g_bm.seq && g_newH == id) g_bm.actor = g_newActor; if (!g_bm.actor) return -1; a = ActorInTable(g_bm.actor) ? g_bm.actor : 0;
        if (!a) { a = ActorByHandle(id); if (a) { g_bm.actor = a; Log("BBM form kept: handle %u actor %p", id, (void*)a); } else return -1; } }
    else a = ActorByHandle(id); if (!a) { uint64_t w = FindWrapper(id); return w ? (int)(((uint8_t (*)(uint64_t))(B + Grva(0x7E11F0)))(w) & 1) : -1; } return (int)(((uint8_t (*)(uint64_t))(B + Grva(0x4892A8)))(a) & 1); }
static int BossModeBegin(uint32_t id, int notify) {
    uint64_t cm = CharMgr(), c0 = 0; if (!cm || !Rd64(cm, &c0) || !c0) { Log("BBM: no character manager"); return 0; }
    const int dlc2 = TrIsDlc2();
    *(uint8_t*)(c0 + (dlc2 ? 0x26C2u : 0x26AAu)) = 1;
    uint64_t w = FindWrapper(id);
    if (!w) { Log("BBM %u: no registered wrapper (dynamic boss): HUD/mode steps only, no listener message", id); notify = 0; }
    if (!((uint8_t (*)(uint64_t))(B + Grva(0x1341F8)))(cm)) {
        ((void (*)(uint64_t))(B + Grva(0x1C19E14)))(cm);
        int keep = w && *(uint32_t*)(w + 0x28) == 0x4ACDF && ((uint8_t (*)(uint64_t, uint32_t))(B + Grva(0x374184)))(cm, 0xC12);
        if (!keep) { const uint32_t d = dlc2 ? 0x60u : 0u; *(uint8_t*)(c0 + 0x3036u + d) = 0; *(uint8_t*)(c0 + 0x3037u + d) = 0; }
        ((void (*)(uint32_t))(B + Grva(0x1C20600)))(0);
        if (((uint8_t (*)(void))(B + Grva(0x85948)))() && *(uint8_t*)(c0 + (dlc2 ? 0x30BAu : 0x305Au)) == 0) ((void (*)(uint8_t))(B + Grva(0x1CA885C)))(1);
    } else Log("BBM %u: 1341F8 true (script lock set), HUD/mode steps skipped as the native does", id);
    if (notify && w) {  // listener message {wrapper+0x20}, as at 23A2EBD..F3B
        uint32_t v = *(uint32_t*)(w + 0x20); uint64_t out[2] = {0, 0};
        ((void (*)(uint64_t*, uint32_t*))(B + Grva(0xE33410)))(out, &v);
        uint64_t tmp[2] = {out[0], out[1]}; out[0] = out[1] = 0;
        ((void (*)(uint64_t, uint64_t*))(B + Grva(0x66BBF4)))(w, tmp);
        uint64_t obj = tmp[1];
        if (obj && InterlockedDecrement((volatile LONG*)(obj + 8)) == 0) {
            void** vt = *(void***)obj; ((void (*)(uint64_t))vt[0])(obj);
            if (InterlockedDecrement((volatile LONG*)(obj + 0xC)) == 0) ((void (*)(uint64_t))vt[1])(obj);
        }
    }
    g_bm.seq = g_newSeq; g_bm.actor = 0; g_bm.await = g_watch && g_watch_id == id;
    g_bm.active = 1; g_bm.id = id; g_bm.t0 = g_bm.last = GetTickCount(); g_bm.v0 = BossAliveSensor(id); g_bm.diff = 0; g_bm.since = 0;
    Log("BBM %u: BossBattleMode applied (wrapper %p, +26AA=1, alive sensor %d, notify %d)", id, (void*)w, g_bm.v0, notify);
    return 1;
}
static void SummonFinish(uint32_t h, uint32_t bgm) { if (g_cfg_bossmode) BossModeBegin(h, g_cfg_notify); if (g_cfg_bgm && bgm) BgmStart(bgm); Log("SUMMON done: handle 0x%X", h); }
static void BossModeEnd(const char* why) {
    IhStop(why, 0);
    uint64_t cm = CharMgr(); if (!cm) return;
    if (((uint8_t (*)(uint64_t))(B + Grva(0x1C1AE20)))(cm)) ((void (*)(uint64_t))(B + Grva(0x1C0CFB4)))(cm);
    ((void (*)(uint64_t))(B + Grva(0x1C0CEEC)))(cm); ((void (*)(uint64_t))(B + Grva(0x1C0D068)))(cm);
    ((void (*)(uint64_t))(B + Grva(0x1C0E83C)))(cm); ((void (*)(uint64_t))(B + Grva(0x9DECF8)))(cm);
    Log("BBM END (%s): BossBattleModeEnd steps done", why);
}
// #6774/#6777: native kill (old Boss Rematch-only build, captures/pc/oldest_kill_2050.log 20:53:30.555-.557): the boss script's Character::ForceDropItem +
// ForceDropAmurita and BossBattleModeEnd all run in the same ms as the death; the game plays its own death animation. Ours ended boss mode / BGM only after
// "HP 0 stable 4.5 s". Now the confirmed kill (h_cond skip or ForceKillActor, drop already inside 786C84 per BossLoot) ends boss mode + BGM end state at once,
// hides the bar and starts the body fade (#6746), in that order. The 4.5 s sensor / HP-0 paths in BossTick stay as fallbacks for kills we did not see.
static DWORD g_dead_at; static uint32_t g_dead_id;
static void BossKilledNow(uint64_t a, const char* why) {
    if (!a) return;
    uint64_t cur = 1, mx = 0; int dead = 0, ended = 0;
    if (g_bm.active && ActorByHandle(g_bm.id) == a) {
        if (ActorDeadNow(a, &dead, &cur, &mx)) {
            DWORD now = GetTickCount(); g_dead_at = now; g_dead_id = g_bm.id;
            Log("BBM +%lu ms boss %u killed (%s, hp+48 %d, HP %llu / %llu): boss mode ends now, as the native kill", now - g_bm.t0, g_bm.id, why, dead, cur, mx);
            BgmEnd(); BossModeEnd("boss killed"); g_bm.active = 0; ended = 1;
        } else Log("BBM boss %u: kill (%s) not applied yet (hp+48 %d, HP %llu / %llu), boss mode kept", g_bm.id, why, dead, cur, mx);
    }
    GaugeHideOnKill(a, why);
    if (ended) FakeGaugeHide("boss mode end");  // no-op when the kill-hide above already took the bar down
}
static __attribute__((noinline)) int ActorHp(uint64_t a, uint64_t* cur, uint64_t* max) {  // Character::GetHpRate parts: [[actor+0x3A0]+0x58] / [+0x50]
    uint64_t h = 0; *cur = *max = 0; if (!a) return 0;
    __try { if (!Rd64(a + 0x3A0, &h) || !h) return 0; return Rd64(h + 0x58, cur) && Rd64(h + 0x50, max); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) void BossTick(void) {
    if (!g_bm.active) { g_db_act = 0; g_fin_live = 0; return; }
    DWORD now = GetTickCount();
    {   // #7234: every pump frame (before any hit of this frame): is the boss at HP <= 1 and in the finisher/down state (death sensor 4892A8 = 1)? h_cond lets that hit kill.
        uint64_t fa = 0;
        if (g_cfg_deathblow && (g_cfg_cutscene || g_cfg_loot) && !g_db_done && g_db_act) {
            uint64_t c = 9, m = 0; int dd = 0;
            if (ActorHp(g_db_act, &c, &m) && m && c <= 1 && ActorDeadNow(g_db_act, &dd, &c, &m) == 0) { __try { if (((uint8_t (*)(uint64_t))(B + Grva(0x4892A8)))(g_db_act) & 1) fa = g_db_act; } __except (EXCEPTION_EXECUTE_HANDLER) { fa = 0; } }
        }
        static int finLogs; if (fa != g_fin_live) { if (fa && ++finLogs <= 20) Log("DEATHBLOW finisher state: boss %p at HP 1 in the finisher/down state -> its next lethal hit kills (CutsceneOnKill)", (void*)fa); g_fin_live = fa; }
    }
    // #6774: DeathBlowRequired=0 - the HP-floor kill is checked every pump frame (not only on the 250 ms tick), so the boss dies on the frame its HP hits
    // the floor like a native kill. g_db_act is only a hint (validated by ActorByHandle on the full tick below).
    int floorNow = 0; if (!g_cfg_deathblow && !g_cfg_nofin && !g_db_done && g_db_act && g_bm.v0 >= 0) { uint64_t c = 9, m = 0; floorNow = ActorHp(g_db_act, &c, &m) && m && c <= 1; }
    if (now - g_bm.last < 250 && !floorNow) return; g_bm.last = now;
    {   // full-fight heartbeat (user play-test 12:27): boss + player HP every 2 s, one line per 25 % boss-HP step, player 0 HP
        static DWORD hbAt; static int lastPct = 101, plDead; uint64_t bc = 0, bmx = 0, pc = 0, pm = 0;
        if (now - hbAt >= 2000) { hbAt = now;
            int okb = ActorHp(ActorByHandle(g_bm.id), &bc, &bmx), okp = ActorHp(PlayerChar(), &pc, &pm);
            Log("HB +%lu ms boss HP %llu/%llu%s player HP %llu/%llu%s", now - g_bm.t0, bc, bmx, okb ? "" : " (n/a)", pc, pm, okp ? "" : " (n/a)");
            if (okb && bmx) { int pct = (int)(bc * 100 / bmx); if (pct < lastPct - 24 || pct <= 1 || pct > lastPct + 50) { Log("HB boss HP milestone %d %%", pct); lastPct = pct; } }
            if (okp && pm) { if (pc == 0 && !plDead) { plDead = 1; Log("HB player HP 0 (dead)"); } else if (pc > 0) plDead = 0; }
        }
    }
    static uint64_t lastHc, lastHm; { uint64_t c = 0, m = 0; if (ActorHp(ActorByHandle(g_bm.id), &c, &m) && m) { lastHc = c; lastHm = m; } }
    int v = BossAliveSensor(g_bm.id);
    if (g_bm.v0 < 0) { if (v >= 0) { g_bm.v0 = v; Log("BBM +%lu ms actor in table, death sensor baseline %d", now - g_bm.t0, v); } else if (now - g_bm.t0 > 8000) { Log("BBM actor never appeared, giving up"); g_bm.active = 0; } return; }
    {   // #6185 [Summon] DeathBlowRequired / CutsceneOnKill / BossLoot, summoned (ASI-spawned) bosses only. Without its mission script a summoned boss sits at HP 1
        // after the death blow (log 12:30: HP 1 / 51712, sensor 0->1 for ~2.3 s = the finisher, then 1->0 = back up) and needs a second finisher.
        //  DeathBlowRequired = 0: kill natively as soon as the boss HP reaches the floor (<= 1), no finisher needed.
        //  CutsceneOnKill = 1 (or BossLoot = 1): keep the death blow, but when the first finisher animation ends (sensor 1 -> 0 at HP <= 1, or FinisherKillTimeoutMs
        //  after it started) kill natively, so one finisher plays the final animation and the boss dies.
        //  BossLoot = 1: that native kill is EnemyForceKillWithItemDrop (drop table + Amrita); 0 = EnemyForceKill (no drop).
        static DWORD sess, finAt, killSess; static int prevV;
        if (sess != g_bm.t0) { sess = g_bm.t0; finAt = 0; prevV = v; g_db_done = 0; }
        uint64_t act = ActorByHandle(g_bm.id); int ours = 0;
        g_db_act = act;  // h_cond: lethal hits on this actor skip the death-blow revive when DeathBlowRequired=0
        for (int i = 0; i < g_nsp; ++i) if (act && g_sp_actor[i] == act) ours = 1;
        uint64_t fc = 0, fm = 0;
        { static DWORD dgAt; uint64_t dc = 9, dm = 0; if (act && ActorHp(act, &dc, &dm) && dm && dc <= 1 && now - dgAt > 5000) { dgAt = now; Log("DEATHBLOW diag: hp %llu ours %d done %d nsp %d act %p", dc, ours, g_db_done, g_nsp, (void*)act); } }
        if (!g_db_done && !g_cfg_nofin && act && ActorHp(act, &fc, &fm) && fm && fc <= 1) {  // #7467: with KiBreakNoFinisher NfTick does the HP-floor kill
            const char* why = 0;
            if (!g_cfg_deathblow) why = "HP floor, DeathBlowRequired=0";
            else if (g_cfg_cutscene || g_cfg_loot) {
                if (v == 1 && prevV != 1 && !finAt) { finAt = now; Log("DEATHBLOW +%lu ms boss %u at HP %llu / %llu: finisher started (sensor %d -> 1)", now - g_bm.t0, g_bm.id, fc, fm, prevV); }
                if (finAt && v == 0 && prevV == 1) why = "first finisher ended";
                else if (finAt && now - finAt >= (DWORD)g_cfg_fin_timeout) why = "finisher timeout";
            }
            if (why) { g_db_done = 1; Log("DEATHBLOW +%lu ms boss %u HP %llu / %llu: %s -> native kill (BossLoot %d)", now - g_bm.t0, g_bm.id, fc, fm, why, g_cfg_loot); ForceKillActor(act, g_cfg_loot, why); if (!g_bm.active) { g_db_act = 0; return; } }
        }
        // #6643: the raw HP 0 write (4df272c..fa17802) is gone (the game revived the boss to HP 1 anyway, and it is a suspect in a PC hard freeze).
        // The death-blow revive is now skipped inside the damage function (h_cond); this only reports if the boss is still at HP 1 1.5 s after the kill.
        static DWORD killAt; static int reported, retries;
        if (sess != killSess) { killSess = sess; killAt = 0; reported = 0; retries = 0; }
        if (g_db_done && !killAt) killAt = now;
        if (g_db_done && !reported && killAt && now - killAt >= 1500 && act && ActorHp(act, &fc, &fm) && fm && fc == 1) {
            reported = 1; Log("KILL boss still at HP 1 %d ms after the native kill (death-blow hook %s)", (int)(now - killAt), o_cond ? "on" : "OFF");
        }
        // #7234: the kill must take like a mission kill. Dead (hp+48 == 1 or HP 0) after our kill / the finisher-kill skip -> boss mode end, bar off, body fade NOW
        // (not after the 4.5 s 'HP 0 stable' fallback + BodyFadeDelayMs). Still at HP 1 -> force kill again every 500 ms (6 tries; from the 2nd the EB2/894 gates are cleared).
        if (g_db_done && act && g_bm.active) {
            uint64_t kc = 1, km = 0; int kd = 0;
            if (ActorDeadNow(act, &kd, &kc, &km)) { BossKilledNow(act, "kill applied"); if (!g_bm.active) { g_db_act = 0; g_fin_live = 0; return; } }
            else if (killAt && retries < 6 && now - killAt >= 500u * (DWORD)(retries + 1) && ActorHp(act, &kc, &km) && km && kc <= 1) {
                retries++; Log("KILL retry %d: boss %u still at HP %llu / %llu %lu ms after the kill", retries, g_bm.id, kc, km, now - killAt);
                ForceKillActorEx(act, g_cfg_loot, "kill retry", retries >= 2); if (!g_bm.active) { g_db_act = 0; g_fin_live = 0; return; }
            }
        }
        prevV = v;
    }
    if (v != g_bm.v0) { if (!g_bm.since) { g_bm.since = now; Log("BBM +%lu ms alive sensor %d -> %d", now - g_bm.t0, g_bm.v0, v); } }
    else g_bm.since = 0;
    {   // user play-test 12:49: boss HP hit 0 but the sensor had already flickered at HP 1 (new baseline), so no transition ever fired and boss mode / bar stayed up: HP 0 stable for 4.5 s = dead
        static DWORD hp0Since; uint64_t zc = 1, zm = 0;
        if (ActorHp(ActorByHandle(g_bm.id), &zc, &zm) && zm && zc == 0) { if (!hp0Since) hp0Since = now; }
        else hp0Since = 0;
        if (hp0Since && now - hp0Since >= 4500) {
            hp0Since = 0; g_dead_at = now; g_dead_id = g_bm.id;
            Log("BBM +%lu ms boss %u dead (HP 0 stable 4.5 s, sensor %d)", now - g_bm.t0, g_bm.id, v);
            BgmEnd(); BossModeEnd("boss dead (HP 0)"); FakeGaugeHide("boss mode end"); g_bm.active = 0;
            KillFadeNow(ActorByHandle(g_dead_id));  // #7234: fade the body now, as after a mission kill (not BodyFadeDelayMs later)
            return;
        }
    }
    if (g_bm.since && now - g_bm.since >= 1500) {
        if (v < 0 && lastHm && lastHc * 100 <= lastHm * 3) {  // user play-test: the boss left the table at <=3 % HP = it was killed (finisher done), not a player death / reset: victory path
            Log("BBM +%lu ms boss %u actor gone at %llu / %llu HP: treated as killed", now - g_bm.t0, g_bm.id, lastHc, lastHm);
            g_dead_at = now; g_dead_id = g_bm.id; BgmEnd(); BossModeEnd("boss dead (gone at low HP)"); FakeGaugeHide("boss mode end"); g_bm.active = 0; return;
        }
        if (v < 0) {  // bridge 4739: the actor left the table (player died / respawn reset the arena), the boss was not killed: no victory end state, just leave boss mode
            Log("BBM +%lu ms boss %u actor gone, not dead (player died or area reset): leaving boss mode without the victory sting", now - g_bm.t0, g_bm.id);
            BgmStop("boss gone");
            BossModeEnd("boss gone");
            FakeGaugeHide("boss mode end");
            g_bm.active = 0;
            return;
        }
        uint64_t hc = 0, hm = 0;  // bridge 5350: a sensor drift right after a fast respawn (round 2) must not end boss mode while the boss still has HP
        if (ActorHp(ActorByHandle(g_bm.id), &hc, &hm) && hm && hc > 0) { Log("BBM +%lu ms boss %u sensor %d -> %d but HP %llu / %llu: not dead, new baseline", now - g_bm.t0, g_bm.id, g_bm.v0, v, hc, hm); g_bm.v0 = v; g_bm.since = 0; return; }
        if (now - g_bm.since < 4500) return;  // HP 0 but the actor is still in the table: the finisher / break hand-off may still be running (no duel script) - keep boss mode up for 4.5 s of stable death sensor
        g_dead_at = now; g_dead_id = g_bm.id;  // bridge 5360: the only proof of a kill for the training round
        Log("BBM +%lu ms boss %u dead (sensor %d, was %d)", now - g_bm.t0, g_bm.id, v, g_bm.v0);
        BgmEnd();
        BossModeEnd("boss dead");
        FakeGaugeHide("boss mode end");
        g_bm.active = 0;
    }
}
