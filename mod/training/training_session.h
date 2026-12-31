#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
// user #14267 Infinite health ON: HP below max -> set back to max at once. Direct write of the HP field PlayerHp reads ([[actor+0x3A0]+0x58]);
// if the write does not stick 3 times (the game keeps HP elsewhere), Player::RecoverFull every 250 ms instead (proven: TrainRetry).
static void PlayerRefill(uint64_t c, uint64_t m) {
    uint64_t me = PlayerChar(), h = 0; const DWORD now = GetTickCount();
    if (c == 0) {  // field write does not undo a death the hit hook missed (Yamagata and the same class of hit)
        if (now - g_cd_t >= 250) { g_cd_t = now; if (InterlockedIncrement(&g_ph_logs) <= 50) Log("TRAIN infinite health: player HP 0 / %llu -> RecoverFull", m); PlayerRecoverFull(); }
        return;
    }
    if (g_ph_wfail < 3 && me && Rd64(me + 0x3A0, &h) && h) {
        uint64_t back = 0;
        __try { *(volatile uint64_t*)(h + 0x58) = m; back = *(volatile uint64_t*)(h + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { back = 0; }
        if (back == m) { if (InterlockedIncrement(&g_ph_logs) <= 50) Log("TRAIN infinite health: player HP %llu -> %llu / %llu (refilled)", c, m, m); return; }
        ++g_ph_wfail; Log("TRAIN infinite health: HP write did not stick (%llu, try %d of 3)%s", back, g_ph_wfail, g_ph_wfail >= 3 ? ": Player::RecoverFull from now on" : "");
    }
    if (now - g_cd_t >= 250) { g_cd_t = now; if (InterlockedIncrement(&g_ph_logs) <= 50) Log("TRAIN infinite health: player HP %llu / %llu -> RecoverFull", c, m); PlayerRecoverFull(); }
}
// bridge 5158: release of the resource refs the ASI took with 3F9E58(chr,2,0). 1C1DF80(chr,0) = 3F9900(chr,2,0), exact inverse, one call per ref we took.
// Pool of PoolMax characters: when a new boss needs a ref and the pool is full, the oldest chr that is not the current boss is released one tick later (actor already deleted by Despawn).
#define POOLMAX 8
static struct { uint32_t chr; int refs; DWORD t; } g_pool[POOLMAX]; static int g_cfg_pool = 3;
static void PoolAdd(uint32_t chr) {
    for (int i = 0; i < POOLMAX; ++i) if (g_pool[i].chr == chr) { g_pool[i].refs++; g_pool[i].t = GetTickCount(); return; }
    for (int i = 0; i < POOLMAX; ++i) if (!g_pool[i].chr) { g_pool[i].chr = chr; g_pool[i].refs = 1; g_pool[i].t = GetTickCount(); return; }
}
static int PoolInUse(uint32_t chr) { for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] && g_sp_chr[i] == chr) return 1; return 0; }
static void PoolTick(uint32_t cur) {  // game thread; keep at most g_cfg_pool loaded chars, never release the current boss
    if (g_cfg_pool <= 0) return;
    // user #22984 (live 12:10, 4th summon released Kagetoki's resources while he stood as Boss A and he vanished): a character a tracked
    // spawned actor still uses is never released either; the pool may then hold more than PoolMax until those bosses are removed.
    int n = 0, old = -1; for (int i = 0; i < POOLMAX; ++i) if (g_pool[i].chr) { n++; if (g_pool[i].chr != cur && !PoolInUse(g_pool[i].chr) && (old < 0 || g_pool[i].t < g_pool[old].t)) old = i; }
    if (n <= g_cfg_pool || old < 0 || GetTickCount() - g_pool[old].t < 1500) return;
    uint32_t c = g_pool[old].chr; int r = g_pool[old].refs; g_pool[old].chr = 0; g_pool[old].refs = 0;
    for (int k = 0; k < r; ++k) ResRelease(c);
    Log("POOL: released char %u (%d ref(s)) via 1C1DF80, pool was %d (max %d)", c, r, n, g_cfg_pool);
}
// boss token (arena row id like R7B35, or a character number) -> character id, 0 = unknown
static uint32_t TokChr(const char* tok, uint32_t* bgm) {
    uint32_t chr = 0, b = 0;
    for (int i = 0; i < g_nrows; ++i) if (!_stricmp(g_rows[i].id, tok)) { chr = g_rows[i].chr; b = g_rows[i].bgm; break; }
    for (int i = 0; !chr && i < g_nsum; ++i) if (!_stricmp(g_sum[i].id, tok)) chr = g_sum[i].chr;
    if (!chr) chr = (uint32_t)strtoul(tok, 0, 0);
    if (bgm) *bgm = b;
    return chr;
}
static int SummonStart(const char* tok, float d) {
    if (g_sp.active) { Log("SUMMON %s: previous spawn %u still loading", tok, g_sp.id); return 0; }
    uint32_t bgm = 0, chr = TokChr(tok, &bgm);
    if (!chr) { Log("SUMMON: unknown boss '%s'", tok); return 0; }
    if (g_bm.active) { IhKeepForSummon(); BossModeEnd("new summon"); }  // #14304: the held session boss stays idle (slot hold), not AI on
    BgmStop("new summon"); g_vf.attempt = 0; g_vf.active = 0; g_vf.respawnAt = 0;
    g_sp.slot = g_sp_slot_next; g_sp_slot_next = -1; g_sp.id = chr; g_sp.dist = d; g_sp.owner = 0; g_sp.boss = 1; g_sp.bgm = bgm; g_sp.tOwn = 0; g_sp.t0 = GetTickCount();
    uint64_t e = ResEntry(chr);
    if (!e || !*(uint8_t*)(e + 0x2c8)) { ResRequest(chr); PoolAdd(chr); }
    Log("SUMMON %s -> char %u dist %.0f world 0x%02X: %s", tok, chr, d, CurWorld(), e && *(uint8_t*)(e + 0x2c8) ? "resources already loaded" : "Load::Character requested");
    g_sp.active = 1; SpawnTick();
    return 1;
}
// A LIVE boss that a round reset removes: the game's own AI-off first, a short fade, the delete LIVE_DEL_MS later. The game updates a boss's AI on a thread
// of its own; a boss deleted in the middle of that crashed the game (Rodrigo & Cerberus, R4A21; found and fixed by Zack7214, public v2.0.29). The next
// round's boss waits for it (TrainTick). A dead boss's AI does not run: he keeps the ways he had.
static void IhNativeAi(uint64_t actor, int on);
static int BhAiOn(uint64_t a);
#define LIVE_DEL_MS 250
static struct { uint64_t a; uint32_t h0, h1; DWORD due; int tries; } g_ld[8];
static int LiveDelPending(void) { for (int k = 0; k < 8; ++k) if (g_ld[k].a) return 1; return 0; }
static int LiveDeleteQueue(int idx, const char* why) {
    uint64_t hc = 0, hm = 0; int k = 0;
    if (idx < 0 || idx >= g_nsp || !g_sp_actor[idx]) return 0;
    const uint64_t a = g_sp_actor[idx];
    if (!ActorInTable(a) || !ActorHp(a, &hc, &hm) || !hm || !hc) return 0;
    while (k < 8 && g_ld[k].a) ++k;
    if (k == 8) return 0;
    __try { IhNativeAi(a, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DESPAWN #%d %p (%s): AI off faulted, deleted at once", idx, (void*)a, why); return 0; }
    FadeOutActor(idx, 6.0f);
    g_ld[k].h0 = *(uint32_t*)a; g_ld[k].h1 = *(uint32_t*)(a + 4); g_ld[k].due = GetTickCount() + LIVE_DEL_MS; g_ld[k].tries = 0; g_ld[k].a = a;
    if (g_aw.a == a) g_aw.a = 0;
    if (g_mon.a == a) g_mon.a = 0;
    Log("DESPAWN #%d %p (%s): alive (HP %llu / %llu): AI off (now %d), deleted in %d ms", idx, (void*)a, why, hc, hm, BhAiOn(a), LIVE_DEL_MS);
    SlotForget(a); g_sp_actor[idx] = 0; g_sp_handle[idx] = 0;
    return 1;
}
static void LiveDelTick(void) {
    const DWORD now = GetTickCount();
    for (int k = 0; k < 8; ++k) {
        const uint64_t a = g_ld[k].a;
        if (!a || (int)(now - g_ld[k].due) < 0) continue;
        if (GameState() && GameState()[2]) { g_ld[k].due = now + 500; continue; }  // never during a load
        if (!ActorInTable(a) || *(uint32_t*)a != g_ld[k].h0 || *(uint32_t*)(a + 4) != g_ld[k].h1) { g_ld[k].a = 0; Log("DESPAWN %p: already gone", (void*)a); continue; }
        if (BhAiOn(a) == 1 && g_ld[k].tries < 4) {  // something switched it back on
            g_ld[k].tries++; g_ld[k].due = now + LIVE_DEL_MS;
            __try { IhNativeAi(a, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { }
            continue;
        }
        g_ld[k].a = 0; ActorDelete(a);
        Log("DESPAWN %p: deleted (AI %d, switched off again %d times)", (void*)a, BhAiOn(a), g_ld[k].tries);
    }
}
static void TrainClear2(const char* why, int reset) {  // remove our boss and its HUD/BGM state. reset: the session goes on, a living boss leaves as above
    IhStop(why, 0);
    if (g_bm.active) { BossModeEnd(why); g_bm.active = 0; }
    BgmStop(why); FakeGaugeHide(why);  // the force-hide inside is required: without it the HUD gauge row keeps reading the despawned actor (crash 0xC0000005 at 4893CC, bridge 4942 test)
    for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] && !(reset && LiveDeleteQueue(i, why))) Despawn(i);
    g_nsp = 0; g_watch = 0; g_mon.a = 0;
}
static void TrainClear(const char* why) { TrainClear2(why, 0); }
// bridge 12614 (cx-pc study 10541): one despawn-all transaction for every entry point. Cancels a pending spawn so a late actor cannot appear after it, deletes every tracked actor,
// and resets the 32-slot counter only after the removal pass (individual Despawn never lowers g_nsp, so tracking otherwise stops after 32 cumulative spawns).
static int DespawnAll(const char* why) {
    int removed = 0, gone = 0; const int defer = !strcmp(why, "menu") || !strcmp(why, "command");  // GH #108: user despawns wait out a dead boss's death
    g_sp.active = 0; g_watch = 0; g_mon.a = 0;
    for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i]) { if (Despawn2(i, defer)) removed++; else gone++; }
    g_nsp = 0;
    Log("DESPAWN ALL (%s): %d deleted, %d already gone, slots reset", why, removed, gone);
    return removed;
}
// Report "Fights": last 20 rounds. Practice / Boss Match start here. A story boss starts from Boss Rematch's BossBattleMode hook.
static FlLog g_fl;
static SRWLOCK g_flLock = SRWLOCK_INIT;
static int g_flReady;
static void FlEnsure(void) {
    if (g_flReady) return;
    FlInit(&g_fl);
    g_flReady = 1;
}
static void FlNow(FlClock* c) {
    SYSTEMTIME st; GetLocalTime(&st);
    c->y = st.wYear; c->mo = st.wMonth; c->d = st.wDay; c->h = st.wHour; c->mi = st.wMinute; c->s = st.wSecond;
}
static void FightLabel(char* out, int cap, const char* tok, uint32_t chr) {
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (chr) {
        for (int i = 0; i < g_nrows; ++i) if (g_rows[i].chr == chr) {
            const char* n = g_rows[i].name; const char* p = strstr(n, " (");
            snprintf(out, (size_t)cap, "%.*s", p ? (int)(p - n) : (int)strlen(n), n);
            return;
        }
        for (int i = 0; i < g_nsum; ++i) if (g_sum[i].chr == chr) { snprintf(out, (size_t)cap, "%s", g_sum[i].name); return; }
    }
    snprintf(out, (size_t)cap, "%s", tok && tok[0] ? tok : "boss");
}
static const char* NativeRouteTag(void);
static void FightBegin(int mode, const char* name, const char* id, uint32_t chr) {
    if (mode == FL_BOSSMATCH) EntryCoverFight();
    char routed[FL_NAME];
    const char* route = mode == FL_BOSSMATCH ? NativeRouteTag() : 0;
    if (route) { snprintf(routed, sizeof routed, "[%s] %s", route, name && name[0] ? name : "boss"); name = routed; }
    FlEnsure();
    FlClock c; FlNow(&c);
    AcquireSRWLockExclusive(&g_flLock);
    FlStart(&g_fl, mode, name, GetTickCount(), &c);
    FlIdentify(&g_fl, id, chr);
    ReleaseSRWLockExclusive(&g_flLock);
    Log("FIGHT start: %s | %s | boss_id=%s character_id=%u", name && name[0] ? name : "boss", FlModeName(mode), id && id[0] ? id : "unknown", chr);
}
static int NativeNamedLive(void);
static int FightFinish(int result) {
    if (g_np.armed) {
        // Leaving after a completed native kill commits the held result now; a
        // resumed phase, living named actor or unfinished roster is still a quit.
        int exitWin = result == FL_QUIT && !g_np.ended && !g_np.active && g_np.pendingAt &&
            (!FallbackMulti() || g_fb.complete) && !NativeNamedLive();
        if (exitWin) { result = FL_WIN; g_np.ended = 1; g_np.pendingAt = 0; }
        if (result == FL_WIN && !g_np.releasing && !exitWin) { NativePhaseEvent(2); return 0; }
        if (result == FL_LOSS || result == FL_QUIT) { g_np.ended = 1; g_np.active = 0; g_np.pendingAt = 0; }
    }
    if (FallbackMulti()) {
        if (result == FL_WIN && !g_fb.complete) return 0; // native clear/first death cannot finish the roster
        if (result == FL_LOSS || result == FL_QUIT) { g_fb.ended = 1; g_sp.active = 0; g_tr.tRespawn = 0; }
    }
    FlEnsure();
    FlClock c; FlNow(&c);
    char name[FL_NAME]; int mode = 0, ok = 0;
    name[0] = 0;
    AcquireSRWLockExclusive(&g_flLock);
    if (g_fl.open >= 0) {
        snprintf(name, sizeof name, "%s", g_fl.rec[g_fl.open].name);
        mode = g_fl.rec[g_fl.open].mode;
        ok = FlEnd(&g_fl, result, GetTickCount(), &c);
    }
    ReleaseSRWLockExclusive(&g_flLock);
    if (ok) Log("FIGHT end: %s | %s | %s", name[0] ? name : "boss", FlModeName(mode), FlResultName(result));
    return ok;
}
static int PlayerDeadNow(void) {
    uint64_t c = 0, m = 0;
    __try { return PlayerHp(&c, &m) && m && c == 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void FightPlayerWatch(void) {
    FlEnsure();
    uint32_t t0 = 0; int open = 0;
    AcquireSRWLockShared(&g_flLock);
    if (g_fl.open >= 0) { open = 1; t0 = g_fl.rec[g_fl.open].t0; }
    ReleaseSRWLockShared(&g_flLock);
    if (!open || (GetTickCount() - t0) < 500) return;  // ignore the corpse from the round that just ended
    if (PlayerDeadNow()) FightFinish(FL_LOSS);
}
static void FightBeginSession(void) {
    char name[FL_NAME];
    if (FallbackMulti()) snprintf(name, sizeof name, "%s", g_fb.name);
    else FightLabel(name, (int)sizeof name, g_tr.tok, g_tr.chr);
    FightBegin(g_tr.practice ? FL_PRACTICE : FL_BOSSMATCH, name, g_tr.tok, g_tr.chr);
}
// The mission-record and HasDLC reads moved to common/dlc_read.h (one copy with Boss Rematch and the Bosses tool); same bodies.
#include "../common/dlc_read.h"
#include "../common/chr_present.h"
static int TrMissionEra(uint32_t id) { const uint32_t r = Grva(0x45B9E30); return r ? N3MissionEra(B + r, id) : -1; }
// System::HasDLC1 (bit 8, Keian / era 8) and System::HasDLC2 (bit 9, Shimabara / era 9) share one bitset reader (0x605300 on v2.02, 0x58129C on DLC2).
static int TrOwnsDlcBit(int bit) { return bit < 0 || bit >= 64 ? -1 : N3OwnsDlcBit(bit); }
static int Nioh3Training_ChrMissions(uint32_t chr, uint32_t* ids, int cap);
static int TrDlcBlockMission(uint32_t mission) { const uint32_t r = Grva(0x45B9E30); return r ? N3DlcBlockMission(B + r, mission) : 0; }  // N3_BLOCK_*
static int TrDlcBlockChr(uint32_t chr) {
    if (!chr) return 0;
    uint32_t mids[32]; int bl[32];
    const int n = Nioh3Training_ChrMissions(chr, mids, 32);
    for (int i = 0; i < n && n <= 32; ++i) bl[i] = TrDlcBlockMission(mids[i]);
    const uint32_t gd = Grva(0x45B9E30);
    return gd ? N3BlockChr(B + gd, chr, bl, n <= 32 ? n : 0) : 0;
}
static int TrainStart(const char* tok, float d) {
    if (TrDlcBlockChr(TokChr(tok, 0))) { g_practice_next = 0; Log("TRAIN %s: refused (%s)", tok, N3BlockWhy(TrDlcBlockChr(TokChr(tok, 0)))); return 0; }
    if (GameState() && GameState()[2]) { g_practice_next = 0; Log("TRAIN %s: a load is running, refused", tok); return 0; }  // #121923: a refused session never leaves Practice set
    memset(&g_np, 0, sizeof g_np);
    memset(&g_fb, 0, sizeof g_fb);
    TrainClear("train start");
    g_ar.active = 0; g_ar.placement = g_arena_placement = 0;
    memset(&g_tr, 0, sizeof g_tr); g_tr_died = 0; g_sess_h = 0; snprintf(g_tr.tok, sizeof g_tr.tok, "%s", tok); g_tr.tCmd = GetTickCount(); g_tr.round = 1;
    // user #14546 (live 23:39 'IDLEHOLD adopted the load hold: chr 0'): only the arena path set g_tr.chr, so in a 'Training here' session the
    // Idle hold, the drill, MvBossChr and aggro saw boss character 0: no drill, Stand-still picks unfiltered, aggro skipped the held boss.
    g_tr.chr = TokChr(tok, 0);
    g_tr.practice = g_practice_next; g_practice_next = 0;  // user #13223
    RushSessionTake();  // Boss Rush: a rush fight (no Practice, no retry / warp / gate)
    if (TrNoDeath()) PlayerSetNoDeath(1);
    g_tr.tRespawn = GetTickCount() + 300;  // the native delete of the previous boss is applied on a later frame: spawn shortly after
    g_tr.active = 1; IhDefaultSession(); BossMatchDefaults(); Log("TRAIN start %s dist %.0f (round 1)", tok, d); g_cfg_tr_dist = (int)d;
    FightBeginSession(); TripsFightFirst();
    return 1;
}
static int g_cfg_tr_respawn = 2000;
// user #7118 / round-2: [Summon] AutoRetryOnDeath (g_cfg_autoretry, default 0; legacy key InstantRespawn read as fallback). 0 = player beaten -> TrainLost: the boss is
// removed (boss mode / BGM / bar ended), player healed and put back on the round-1 spot, NO respawn: the Return gate appears. 1 = instant round reset (TrainRetry).
// Fight again is the Trips tool's: every way in asks it (TrainRetry), and it calls the two halves here with the refill in between.
#include "orphan_rules.h"
static int LiveDelQueued(uint64_t a) { for (int k = 0; a && k < 8; ++k) if (g_ld[k].a == a) return 1; return 0; }
// The session's boss lives but nobody holds him: into the spawn table and a free slot again, as WatchTick does with a new one. 1 = taken back
static int OrphanTrack(const char* why) {
    if (!g_tr.active || !g_sess_h || g_watch) return 0;
    const uint64_t a = ActorByHandle(g_sess_h); uint64_t hc = 0, hm = 0; uint32_t chr = 0;
    if (!a) return 0;
    __try { chr = *(volatile uint32_t*)a >> 4; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (!ActorHp(a, &hc, &hm)) hc = hm = 0;
    if (!OrphanAdoptOk(1, InSp(a), LiveDelQueued(a), a == PlayerChar(), chr, g_sess_chr, hc, hm)) return 0;
    if (g_nsp >= MAXSP && SpCompact() >= MAXSP) { Log("ORPHAN %s: boss %p seen, the spawn table is full", why, (void*)a); return 0; }
    g_sp_chr[g_nsp] = g_sess_chr; g_sp_handle[g_nsp] = g_sess_h; g_sp_actor[g_nsp++] = a;
    FallbackTracked(g_sess_h, g_sess_chr);
    int have = 0; for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_act[s] == a) have = 1;
    const int fs = have ? -1 : SlotFree();
    if (fs >= 0) {
        float xyz[4] = {0}; __try { memcpy(xyz, (void*)(a + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        g_slot_act[fs] = a; g_slot_chr[fs] = g_sess_chr; memset(&g_sph[fs], 0, sizeof g_sph[0]);
        memcpy(g_slot_sp[fs], xyz, sizeof xyz); g_slot_sp_ok[fs] = 1; SlotNew(fs); g_slot_ih[fs] = 1;
    }
    Log("ORPHAN %s: session boss %p (handle %08X chr %u, HP %llu / %llu) taken back, slot %d", why, (void*)a, g_sess_h, g_sess_chr, (unsigned long long)hc, (unsigned long long)hm, fs);
    return 1;
}
static void TrainAgainClose(const char* why) {
    if (!g_tr.active) return;
    OrphanTrack("round reset");  // else he stays in the world next to the new one
    if (g_np.armed) FightFinish(PlayerDeadNow() ? FL_LOSS : FL_QUIT); // commit held kill before replacing the attempt
    LootClearAsk();  // #65174: no reload here, so the last round's pickups would stay (training_loot.h)
    if (FallbackMulti()) {
        g_fb.index = 0; g_fb.ended = g_fb.complete = 0; g_fb.handle = 0; g_sp.active = 0;
        memset(&g_np, 0, sizeof g_np);
        g_fb.native = 0; g_fb.killed = g_fb.seen = g_fb.woke = g_fb.hpSeen = g_fb.struck = 0; g_fb.owned = 1; g_fb.nextAt = 0; memset(g_fb.zeroAt, 0, sizeof g_fb.zeroAt); memset(g_fb.hp0, 0, sizeof g_fb.hp0);
        g_tr.chr = g_fb.row->chr[0]; g_ar.chr = g_tr.chr;
        g_ar.placement = g_arena_placement = g_fb.row->placement[0];
        g_ar.active = 0;
    }
    TrainClear2(why, 1); PlayerRecoverFull();  // health at once, as at every end of a round; the rest is the tool's refill
}
static int g_cfg_brs; static void TrFreshRound(const char* why); static void BrsSay(int round);  // boss_reset.h
static void TrainAgainStart(const char* why) {
    if (!g_tr.active) return;
    if (TrNoDeath() && !g_tr.nodeath) PlayerSetNoDeath(1);
    TrSafeStart("retry");
    if (g_tr.hasStart) { int w = PlayerRecoveryWarp(g_tr.pp); Log("TRAIN retry: player back to the round-1 position %.0f %.0f %.0f -> %d", g_tr.pp[0], g_tr.pp[1], g_tr.pp[2], w); }
    g_dead_at = 0; g_dead_id = 0; g_tr_died = 0;
    g_tr.round++; g_tr.beaten = 0; g_tr.lost = 0; g_tr.tWin = 0; g_tr.bodyGone = 0; g_tr.tFade = 0; g_tr.tFadeAt = 0; g_tr.tBeat = 0; g_tr.tCmd = GetTickCount(); g_tr.tRespawn = GetTickCount() + g_cfg_tr_respawn;  // bridge 6566: 300 ms after the delete the new boss kept ai+1AA8 = -1 (passive, only jumps)
    IhDefault(0);
    Log("TRAIN retry (%s): round %d", why, g_tr.round);
    if (g_cfg_brs) { TrFreshRound("a round of our own"); BrsSay(g_tr.round); }  // boss_reset.h
    FightBeginSession();
}
static void TrainRetry(const char* why) {
    if (!g_tr.active) { Log("TRAIN retry (%s): no session", why); return; }
    if (!g_rf.session && TripsFightAgain("Training", why)) return;  // a stuck Boss Rush fight goes on by the run's own rules: health, no items
    TrainAgainClose(why); TrainAgainStart(why);
}
static volatile DWORD g_gate_maskUntil;  // #9909: the buttons stay the Return object's until then, after a lost round's put-back
static void TrainLost(void) {  // AutoRetryOnDeath 0: player beaten -> boss gone, no respawn, wait for the Return gate choice
    g_gate_maskUntil = GetTickCount() + 2500; if (!g_gate_maskUntil) g_gate_maskUntil = 1;  // #9909: the put-back lands next to the gate: no unmasked frames while the position settles
    TrainClear2("player beaten", 1); PlayerRecoverFull(); if (TrNoDeath() && !g_tr.nodeath) PlayerSetNoDeath(1);
    g_sp.active = 0; g_vf.active = 0; g_vf.respawnAt = 0;
    TrSafeStart("lost");
    if (g_tr.hasStart) { int w = PlayerRecoveryWarp(g_tr.pp); Log("TRAIN lost: player back to the round-1 position %.0f %.0f %.0f -> %d", g_tr.pp[0], g_tr.pp[1], g_tr.pp[2], w); }
    g_dead_at = 0; g_dead_id = 0;
    g_tr.beaten = 0; g_tr.tBeat = 0; g_tr.tRespawn = 0; g_tr.tReport = 0; g_tr.tWin = 0; g_tr.bodyGone = 0; g_tr.tFade = 0; g_tr.tFadeAt = 0; g_tr.lost = 1;
    Log("TRAIN round %d lost (AutoRetryOnDeath 0): boss removed, no respawn; Return gate: Return to where I was / Fight again", g_tr.round);
}
static void TrainStop(const char* why) {
    FightFinish(PlayerDeadNow() ? FL_LOSS : FL_QUIT);  // no-op when the round already ended as a win or a loss
    if (FallbackMulti()) g_sp.active = 0; // quitting during next-boss resource loading must cancel it
    TrainClear(why); if (g_tr.nodeath || g_tr_nodeath_now) PlayerSetNoDeath(0);  // user #13197: also a summon's NoDeath (g_tr.nodeath is lost on the session memset)
    memset(&g_np, 0, sizeof g_np);
    memset(&g_fb, 0, sizeof g_fb);
    g_sum_nodeath = 0;
    g_ar.active = 0; g_ar.placement = g_arena_placement = 0;
    g_tr.active = 0; g_rf.session = 0; g_tr_died = 0; Log("TRAIN stop (%s)", why);
}// human #121968 (live 23:19: Hanzo killed in a Training-here session, the menu stayed on Active bosses and 'Train here' / 'Train in a boss
// arena' stayed hidden): an in-place Training session (no arena, no native Boss Match) whose won boss body is gone has nothing left to run,
// so it ends like Despawn all (#121923). Fight again = the Training page pick / Repeat last. Arena sessions keep their Return gate.
static int AnySlotAlive(void);
static int TrainWonEndsSession(int active, int arena, int won, int bodyGone, int spawnPending, int slotAlive, int nativeSlots) {
    return active && !arena && won && bodyGone && !spawnPending && !slotAlive && !nativeSlots;
}
static void TrainWonBodyGone(void) {
    if (TrainWonEndsSession(g_tr.active, g_tr.arena, g_tr.tWin != 0, g_tr.bodyGone, g_sp.active, AnySlotAlive(), NativeSlotsActive())) TrainStop("boss defeated, body removed");
}

// bridge 5338: Fight now in the boss's own arena (in-place ARENA swap, no load) becomes a retry-able session: round 1 pose = arena player start / boss spawn, so 'player beaten' and 'retry'
// warp back into the arena and respawn the boss there (no open-world summon). NoDeath + round reset as for 'train'.
static void TrainAttachArena(const ArenaRow* r, const float* pp, const float* bp, float face) {
    IhStop("new arena session", 0);
    if (g_tr.active && g_tr.nodeath) PlayerSetNoDeath(0);
    memset(&g_tr, 0, sizeof g_tr); g_tr_died = 0; g_sess_h = 0; snprintf(g_tr.tok, sizeof g_tr.tok, "%s", r->id); g_tr.tCmd = GetTickCount(); g_tr.round = 1; g_tr.chr = r->chr; g_tr.arena = 1;
    memcpy(g_tr.pp, pp, 4 * sizeof(float)); memcpy(g_tr.bp, bp, 3 * sizeof(float)); g_tr.face = face; g_tr.hasStart = 1;
    g_tr.practice = g_practice_next; g_practice_next = 0;  // user #13223
    RushSessionTake();  // Boss Rush: a rush fight (no Practice, no retry / warp / gate)
    g_practice_arena_mission = 0;  // human #121995: the arena Practice session is attached
    if (TrNoDeath()) PlayerSetNoDeath(1);
    g_tr.active = 1; IhDefaultSession(); BossMatchDefaults(); Log("TRAIN arena session %s: round 1 pose player %.0f %.0f %.0f boss %.0f %.0f %.0f (retry stays in the arena)", r->id, pp[0], pp[1], pp[2], bp[0], bp[1], bp[2]);
    FightBeginSession();
}
static int PhSession(void) { return g_tr.active || g_bm.active || g_ar.active; }
// user #22918 Infinite health. The saved toggle (g_cfg_cantdie) is the gate. Return ends the session
// (g_tr / g_bm / g_ar) but must not stop the heal or the hit cut. Game thread, every pump frame.
static void PhJudgeWant(void);  // training_nofinisher.h
static void InfHpTick(void) {
    PlayerHazardRecoverTick();
    if(g_ph_native_death_actor && g_ph_native_death_actor==PlayerChar()) return;
    if (!TrModOn()) return;  // PhMode is 0 then, so the damage hooks and the recovery above stand down with it
    // Return (TrainStop) clears g_tr / g_ar and the saved toggle was left ON, so the heal must not require a live session.
    if (g_cfg_cantdie == PH_CANTDIE) {  // human 2026-12-18: Can't die everywhere, off in online play outside a session
        const int on = CdOnlineRead(); const LONG was = InterlockedExchange(&g_cd_online, on);
        if (was != on && !PhSession()) Log("CANT DIE EVERYWHERE: %s", on ? "online play: Can't die paused" : "offline: Can't die active");
    }
    const int mode = PhMode();
    if (!mode) { if (PH_NODEATH_PROTECT()) PhDamageEntryInstall(); return; }  // GH #158: NoDeath world-kill cut
    PhDamageEntryInstall();
    HpDmgHookInstall("Infinite health (#22918)");
    PhJudgeWant();
    uint64_t c = 0, m = 0;
    if (PlayerHp(&c, &m) && PhMatchRefill(mode, 1, c, m)) PlayerRefill(c, m);
}
// Returns 1 when this confirmed kill is consumed by the roster rather than a final win.
static int FallbackNext(DWORD now) {
    if (!FallbackMulti()) return 0;
    if (g_fb.ended || !g_fb.handle || g_dead_id != g_fb.handle) return 1;
    RosterDefeat(g_fb.index, now);
    if (g_fb.complete) return 0;
    if (g_fb.native) {
        TrainClear("roster dynamic member dead"); g_fb.handle = 0;
        g_dead_at = 0; g_dead_id = 0; g_tr.tReport = 0;
        return 1; // EnterTick gives the native script first chance at the next identity
    }
    Log("FALLBACK sequence %s: defeated %u/%u chr %u; next chr %u", g_tr.tok,
        g_fb.index + 1, g_fb.row->count, g_tr.chr, g_fb.row->chr[g_fb.index + 1]);
    TrainClear("fallback next boss");
    g_fb.index = (unsigned)RosterNextIndex(); g_fb.handle = 0; g_tr.chr = g_fb.row->chr[g_fb.index];
    g_ar.active = 0; g_ar.chr = g_tr.chr;
    g_ar.placement = g_arena_placement = g_fb.row->placement[g_fb.index];
    g_dead_at = 0; g_dead_id = 0;
    g_tr.tCmd = now; g_tr.tRespawn = now + 1000; g_tr.tReport = 0;
    g_tr.tWin = g_tr.tFade = g_tr.tFadeAt = 0; g_tr.bodyGone = 0;
    return 1; // retain one fight-history entry, same round/arena pose; do not heal/warp player
}
static void FallbackSpawn(void) {
    if (!FallbackMulti()) { SummonStart(g_tr.tok, (float)g_cfg_tr_dist); return; }
    if (g_fb.ended) { g_tr.tReport = 0; return; }
    if (FallbackDedupe()) { g_tr.tRespawn = GetTickCount() + 100; return; }
    char tok[32]; snprintf(tok, sizeof tok, "%u", g_tr.chr);
    SummonStart(tok, (float)g_cfg_tr_dist); // SpawnTick uses g_tr.bp / face unchanged
}
static inline __attribute__((always_inline)) void TrainNoDeathTick(DWORD now) {
    if (!g_ph_native_death_actor && TrNoDeath() && (!g_tr_nodeath_now || g_nd_char != PlayerChar()) && PlayerChar() && now - g_nd_try >= 1000 && !(GameState() && GameState()[2])) {
        g_nd_try = now; Log("TRAIN NoDeath re-apply (user #14147): %s", !g_tr_nodeath_now ? "was off" : "player character changed"); PlayerSetNoDeath(1);
    }
    else if (g_cfg_normal_death && !g_rf.session && g_tr_nodeath_now && !g_sum_nodeath && PlayerChar() && now - g_nd_try >= 1000 && !(GameState() && GameState()[2])) {  // chosen in the middle of a fight
        g_nd_try = now; PlayerSetNoDeath(0);
    }
}
static inline __attribute__((always_inline)) void TrainBeatenTick(DWORD now) {
    // AutoRetryOnDeath 1 = the 'dejavu' instant round reset (player + boss) 2 s after the player is beaten; 0 (default) = TrainLost: boss removed, player healed,
    // NO respawn, the arena Return gate (spawned only while idle, #7138) offers Return to where I was / Fight again (Fight again = the same TrainRetry)
    // #8827 toggle matrix: AutoRetryOnDeath 0 relies on the Return gate for 'Fight again'; with ReturnGate 0 there is no gate, so a defeat resets the round (as 1)
    // user #13223: a Practice (Training) session always retries in place: player revived at the round-1 pose, boss respawned in Idle stance; it never
    // ends on a defeat (only the player's own Return). AutoRetryOnDeath keeps applying to Boss Rematch Fight now sessions.
    // user #14150: the retry keeps the chosen stance (TrainRetry -> IhDefault(0): Stand still stays Stand still, Fight normally stays CPU); repeat
    // moves and aggro are global and untouched. Was IhDefault(1) here = always back to Stand still.
    if (g_tr_died) {  // player/death_mode.h: the game's own death, then no session any more
        if (DmStopDue(now - g_tr_died, GameState() && GameState()[2])) TrainStop("normal death");
        return;
    }
    if (g_tr.beaten && g_rf.session) { RushLost(); return; }  // Boss Rush: the run ends; no retry, no warp back, no Return gate
    if (g_tr.beaten && g_tr.practice && now - g_tr.tBeat >= (DWORD)g_cfg_beat_ms) TrainRetry("player beaten (Practice: retry in place)");
    else if (g_tr.beaten && now - g_tr.tBeat >= (DWORD)g_cfg_beat_ms) {  // #14267: BeatenRespawnMs (default 0 = instant)
        if (g_cfg_autoretry || !g_cfg_gate) TrainRetry(g_cfg_autoretry ? "player beaten" : "player beaten, ReturnGate 0"); else TrainLost(); }
}
static inline __attribute__((always_inline)) void TrainBodyFadeTick(DWORD now) {
    // user play-test 13:11 (corpse stays) + #6185: the body stays on the floor BodyFadeDelayMs after the kill (finisher / death animation untouched), then fades out like
    // mission scripts (Character::FadeOut f30); native delete 6 s later frees the slot (immediately if the fade could not start). BodyFade = 0: the body stays.
    if (g_tr.tWin && g_cfg_tr_win <= 0 && !g_tr.bodyGone && !g_tr.tFade && g_cfg_body_fade && now - g_tr.tWin >= (DWORD)g_cfg_body_delay && g_nsp > 0 && g_sp_actor[g_nsp - 1]) {
        Log("TRAIN round %d: fading out the dead boss body %d ms after the kill", g_tr.round, g_cfg_body_delay);
        if (FadeOutActor(g_nsp - 1, 30.0f)) g_tr.tFade = now; else { g_tr.bodyGone = 1; Despawn(g_nsp - 1); TrainWonBodyGone(); }
    }
}
static void TrainTick(void) {
    if (!g_tr.active) return;
    DWORD now = GetTickCount();
    if (g_tr.tRespawn && (int)(now - g_tr.tRespawn) >= 0 && LiveDelPending()) g_tr.tRespawn = (now + 50) | 1;  // the old boss leaves first
    if (g_tr.tRespawn && (int)(now - g_tr.tRespawn) >= 0) { g_tr.tRespawn = 0; g_tr.tReport = 1; FallbackSpawn(); }
    if (g_tr.tReport && g_nsp > 0 && g_sp_actor[g_nsp - 1]) { Log("TRAIN round %d: boss in the world %lu ms after the command", g_tr.round, now - g_tr.tCmd); g_tr.tReport = 0; }
    TrainNoDeathTick(now);
    uint64_t c = 0, m = 0;
    const int ph = !g_ph_native_death_actor && PlayerHp(&c, &m) ? PhDecide(PhMode(), TrNoDeath(), g_tr.beaten, g_tr.lost, c, m) : PH_NONE;  // player_hp.h; PhMode: 0 while Training is off on the Mods page
    if (ph == PH_REFILL) PlayerRefill(c, m);  // user #14267 Infinite health ON: never lose HP
    else if (ph == PH_BEATEN && !g_tr_died && !g_rf.session && DmBeaten(g_cfg_normal_death, 0, c) != DM_RESET) {
        if (DmBeaten(g_cfg_normal_death, 0, c) == DM_DIED) { FightFinish(FL_LOSS); g_tr_died = now | 1; Log("TRAIN round %d: the player died (Normal death): the game goes on by itself, the session ends", g_tr.round); }
    }
    else if (ph == PH_BEATEN && g_tr_died) { }
    else if (ph == PH_BEATEN && !g_rf.session && RetryGraceIgnore(g_tr.beaten, now - g_tr.tCmd, g_tr.round > 1)) {
        PlayerRefill(c, m);
        static DWORD at; if (now - at > 1000) { at = now; Log("TRAIN round %d: deadly reading %lu ms after the reset is the last round's: health back", g_tr.round, now - g_tr.tCmd); }
    }
    else if (ph == PH_BEATEN) {
        if (!g_tr.beaten) FightFinish(FL_LOSS);
        g_tr.beaten = 1; g_tr.tBeat = now; Log("TRAIN round %d: player beaten (HP %llu / %llu), %s in %d ms", g_tr.round, c, m, g_rf.session ? "ending the Boss Rush fight (no retry)" : g_tr.practice ? "resetting the round in place (Practice session)" : g_cfg_autoretry ? "resetting the round (AutoRetryOnDeath 1)" : "removing the boss for the Return gate (AutoRetryOnDeath 0)", g_cfg_beat_ms);
        RushTrace(RT_LOST, "death input: PhDecide = beaten, player HP %llu / %llu (CantDie %d, NoDeath %d, native-death actor %d), last player HP change %lu ms ago", c, m, g_cfg_cantdie, TrNoDeath(), g_ph_native_death_actor != 0, g_rf.traceHitAt ? now - g_rf.traceHitAt : 0UL);
    }
    TrainBeatenTick(now);
    if (!g_tr.active) return;
    KillFadeDue();
    if (!g_tr.tWin && !g_tr.tRespawn && !g_sp.active && g_nsp > 0 && !g_bm.active && g_tr.tReport == 0 && now - g_tr.tCmd > 3000 && g_dead_at && g_dead_at >= g_tr.tCmd && g_dead_id) {
        if (FallbackNext(now)) return;
        g_tr.tWin = now; FightFinish(FL_WIN); { uint64_t hc = 0, hm = 0; ActorHp(g_sp_actor[g_nsp - 1], &hc, &hm); Log("TRAIN round %d: boss defeated%s (death seen for handle 0x%X at +%lu ms, boss HP %llu / %llu, nsp %d)", g_tr.round, g_cfg_tr_win > 0 ? ", respawning" : " ('retry' for another round)", g_dead_id, now - g_tr.tCmd, hc, hm, g_nsp);
          RushTrace(RT_WON, "win input: death seen for boss handle 0x%X at +%lu ms, boss HP %llu / %llu", g_dead_id, now - g_tr.tCmd, hc, hm); }
    }
    if (g_tr.tWin && g_cfg_tr_win > 0 && !g_rf.session && now - g_tr.tWin >= (DWORD)g_cfg_tr_win) TrainRetry("respawn on win");
    TrainBodyFadeTick(now);
    if (g_tr.tFade && !g_tr.bodyGone && now - g_tr.tFade >= FadeDeleteMs()) { g_tr.bodyGone = 1; if (g_nsp > 0 && g_sp_actor[g_nsp - 1]) { Log("TRAIN round %d: deleting the faded boss body", g_tr.round); Despawn(g_nsp - 1); } TrainWonBodyGone(); }
}
// TASK #194914: Nioh3Training_FightNow / _FightNowChr / _Summon run synchronously on the caller's thread (the Boss Rematch menu, no __try)
// into StartArena, Warp, XwStart, TrainStart, PlayerSetNoDeath, ... which call / dereference these game addresses without SEH. On a build
// where any of them is not found the three exports return 0 (not handled) and write one Report line. The list is every Grva() reached from
// the three exports (tests/fight_resolved_test.py recomputes it from the source and fails when it is out of date), minus 1CEE8C8 (optional:
// skipped inside GaugeForceHide) and 31E0B2 / 31E0BB (byte-checked by CellCapSet before any write),
// and what the test lists as OPTIONAL (the camera reset, the start point: they do without, and the test checks that).
#define FIGHT_RVAS(X) X(0xD3B9C) X(0x133440) X(0x134314) X(0x135B78) X(0x20A914) X(0x20CF24) X(0x2BC5DC) X(0x681E9C) X(0x300F44) \
    X(0x3A083C) X(0x3B28FC) X(0x3F9E58) X(0x59FFDC) X(0x5D1D8C) X(0x668D74) X(0x66982C) X(0x66BBF4) X(0x9DECF8) X(0xA429B4) X(0x1BF7D68) \
    X(0x1C0CEEC) X(0x1C0CFB4) X(0x1C0D068) X(0x1C0E83C) X(0x1C1AE20) X(0x1C208BC) X(0x1C27010) X(0x1C2A3CC) X(0x1CEC2E0) X(0x1D115D4) \
    X(0x22399B8) X(0x2386460) X(0x45B9E30) X(0x45B9E40) X(0x45B9E58) X(0x45B9E60) X(0x45BC428) X(0x45BC42C) X(0x45C84A8) X(0x4745348) X(0x47514D0) \
    X(0x4759910)
static int FightResolved(void) {
    static volatile LONG st;  // 0 = not checked yet, 1 = every address found, 2 = some missing (checked once: Grva results never change)
    if (st) return st == 1;
    char miss[512] = ""; int bad = 0;
#define FR_CHECK(r) if (!Grva(r)) { size_t l = strlen(miss); ++bad; if (l < sizeof miss - 12) snprintf(miss + l, sizeof miss - l, " %X", (unsigned)(r)); }
    FIGHT_RVAS(FR_CHECK)
#undef FR_CHECK
    if (bad) { Log("FIGHTNOW / SUMMON off: %d game address(es) not found on this build:%s (Fight now, Fight now for a boss and Summon return 0)", bad, miss);
               PSkip_Off("Training", "Fight now / Summon (game addresses not found)", NULL); }
    InterlockedExchange(&st, bad ? 2 : 1);
    return !bad;
}
static volatile LONG g_tr_summon;  // for Boss Practice's page: 0 = the game's code is not looked at yet, 1 = bosses can be put into the world, -1 = not on this game version
// Nioh3Training_Summon(missionId or charId) starts a no-load session (1 = started; bridge 4942).
static int Nioh3Training_Summon(uint32_t id) {
    if (!FightResolved()) return 0;  // #194914
    int bl = TrDlcBlockMission(id);
    if (bl == N3_BLOCK_NOT_IN_GAME && !FindRow(id)) bl = 0;  // no mission of ours: a character id
    if (!bl) bl = TrDlcBlockChr(id);
    if (bl) { Log("SUMMON %u (0x%X): refused (%s)", id, id, N3BlockWhy(bl)); return 0; }
    const char* t = SummonTok(id); char tok[32];
    if (t) snprintf(tok, sizeof tok, "%s", t); else snprintf(tok, sizeof tok, "%u", id);
    return TrainStart(tok, (float)g_cfg_tr_dist);
}

// ---- Fight now without a loading screen: a catalogued boss in the world we stand in (asked through the Trips tool)
typedef uint64_t (*ReqFn)(uint32_t, uint8_t, uint32_t, void*);
static int Nioh3Training_FightNow(uint32_t mission);
static uint32_t g_imgSize;
#define PH_EXTRA_PROTECTION() EntryCoverProtect()
#define PH_MODE() PhMode()  // human 2026-12-18 Can't die everywhere (online gate)
#include "player/boss_reset_hit.h"
#define PH_RESET_LIVE() (g_brs_live != 0)
#define PH_RESET_HIT(player, hp, dmg) BrsHit(player, hp, dmg, dmg, "health damage")
#include "player/player_hp_entry.h"
// [BossAI] AttackCooldownPct is not Training's (2.0.28: another mod's own setting).
// SwapGate (the in-place swap's game-state gate) moved to the Trips tool (tools/trips/trips_rush.h); trips_access.h forwards it.
// preload: when the game pauses (the mod menu opens) request the model resources of the nearest catalogued bosses of this world
static void PreloadNearby(const char* tag) {
    float pos[4]; if (!PlayerPos(pos)) return;
    int w = CurWorld(), done[8] = {0}, nsel = 0, idx[8];
    for (int k = 0; k < g_cfg_preload_max && k < 8; ++k) {
        int best = -1; float bd = 1e30f;
        for (int i = 0; i < g_nrows; ++i) {
            if (g_rows[i].world != w) continue;
            int dup = 0; for (int j = 0; j < nsel; ++j) if (idx[j] == i) dup = 1;
            if (dup) continue;
            float dx = g_rows[i].b[0] - pos[0], dz = g_rows[i].b[2] - pos[2], d = dx * dx + dz * dz;
            if (d < bd) { bd = d; best = i; }
        }
        if (best < 0) break;
        idx[nsel++] = best;
    }
    (void)done;
    for (int j = 0; j < nsel; ++j) {
        ArenaRow* r = &g_rows[idx[j]];
        uint64_t e = ResEntry(r->chr);
        if (e && *(uint8_t*)(e + 0x2c8)) { Log("%s: %s char %u already loaded", tag, r->id, r->chr); continue; }
        ResRequest(r->chr); PoolAdd(r->chr);
        Log("%s: requested resources of %s %s (char %u)", tag, r->id, r->name, r->chr);
    }
}
static void PreloadTick(void) {
    static int wasPaused; static DWORD readySince; static int ambientWorld = -2;
    const uint8_t* st = GameState(); if (!st) return;
    int paused = (st[3] | st[4]) && !st[2];
    static uint8_t last[6]; if (memcmp(last, st, 6)) { Log("GAMESTATE bytes %u %u %u %u %u %u", st[0], st[1], st[2], st[3], st[4], st[5]); memcpy(last, st, 6); }
    if (paused && !wasPaused && g_cfg_preload && g_cfg_enable && PlayerChar()) PreloadNearby("PRELOAD (menu opened)");
    wasPaused = paused;
    if (g_cfg_ambient && g_cfg_preload && g_cfg_enable) {  // PreloadAmbient = 1: also once per world, 4 s after the player landed
        int w = PlayerChar() && !st[2] && StageState() == 5 ? CurWorld() : -1;
        if (w < 0) readySince = 0; else if (!readySince) readySince = GetTickCount();
        if (w >= 0 && w != ambientWorld && GetTickCount() - readySince > 4000) { ambientWorld = w; PreloadNearby("PRELOAD (landed)"); }
    }
}

// ---- C API (bridge 4506), game thread; the Trips tool calls it through its host table:
//   int  Nioh3Training_FightNow(uint32_t missionId)  1 = the boss was swapped in place (warp + live spawn, no mission load): do NOT call MissionRequestById;
//                                                    0 = not handled (other world, row not in the table, Enable=0, a load is running): do the native request.
//   int  Nioh3Training_Version(void)
#define N3T_API __declspec(dllexport)
// ally #89: boss name for a character id (arena table), for the menu's Boss A / B rows of bosses with no recorded move list. 1 = found.
// Report (EngineFix GetProcAddress). Missing on an older Training build: the Fights section is skipped.
// mode: 1 Boss Match, 2 Practice, 3 normal boss. phase: 1 start, 2 win (boss died), 3 loss (player died), 4 quit/left.
static int TrRosterPending(void) {
    return (g_np.armed && !g_np.ended && g_np.logOpen) || (FallbackMulti() && !g_fb.complete && !g_fb.ended);
}
static int RosterLogOpen(void) {
    if (!TrRosterPending()) return 0;
    FlEnsure(); AcquireSRWLockShared(&g_flLock); int open = g_fl.open >= 0; ReleaseSRWLockShared(&g_flLock); return open;
}
static void Nioh3Training_FightMark(int mode, int phase, const char* name) {
    if (phase == 1 && RosterLogOpen()) return;
    if (phase == 1) { FightBegin(mode, name && name[0] ? name : "boss", 0, 0); if (g_np.armed) g_np.logOpen = 1; return; }
    if (phase == 4 && PlayerDeadNow()) phase = 3;
    if (phase == 2) FightFinish(FL_WIN);
    else if (phase == 3) FightFinish(FL_LOSS);
    else if (phase == 4) FightFinish(FL_QUIT);
}
// The same with the row's own id.
static void Nioh3Training_FightMarkEx(int mode, int phase, const char* name, const char* id) {
    if (phase == 1 && RosterLogOpen()) return;
    if (phase == 1) { FightBegin(mode, name && name[0] ? name : "boss", id, 0); if (g_np.armed) g_np.logOpen = 1; }
    else Nioh3Training_FightMark(mode, phase, name);
}
// Attempt token prevents delayed native clear from changing a newer Practice / Boss Match row.
static uint64_t Nioh3Training_FightToken(void) {
    FlEnsure(); AcquireSRWLockShared(&g_flLock);
    uint64_t token = g_fl.open >= 0 ? g_fl.rec[g_fl.open].token : 0;
    ReleaseSRWLockShared(&g_flLock); return token;
}
static void Nioh3Training_FightConfirmWin(uint64_t token) {
    if (g_np.armed) { if (!g_np.ended && g_np.logOpen && token == Nioh3Training_FightToken()) NativePhaseEvent(2); return; }
    if (FallbackMulti() && (!g_fb.complete || g_fb.ended)) return;
    FlEnsure(); FlClock c; FlNow(&c);
    AcquireSRWLockExclusive(&g_flLock);
    FlRec prior = {0};
    if (g_fl.count) prior = g_fl.rec[(g_fl.next + FL_CAP - 1) % FL_CAP];
    int ok = FlConfirmWin(&g_fl, token, GetTickCount(), &c);
    ReleaseSRWLockExclusive(&g_flLock);
    if (ok) Log("FIGHT %s: %s | %s | win (native mission clear, attempt %llu)",
        prior.result == FL_OPEN ? "end" : "corrected", prior.name, FlModeName(prior.mode), (unsigned long long)token);
}
N3T_API int Nioh3Training_BossName(uint32_t chr, char* out, int cap) {
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    for (int i = 0; chr && i < g_nrows; ++i) if (g_rows[i].chr == chr) {
        const char* n = g_rows[i].name; const char* p = strstr(n, " (");
        snprintf(out, (size_t)cap, "%.*s", p ? (int)(p - n) : (int)strlen(n), n); return 1;
    }
    for (int i = 0; chr && i < g_nsum; ++i) if (g_sum[i].chr == chr) { snprintf(out, (size_t)cap, "%s", g_sum[i].name); return 1; }
    return 0;
}
#include "boss_ai/boss_tree.h"  // TASK #154225: [BossTree] Log / Edit, KTBT parser 257F68 hook (edited boss behaviour trees)
// user #22984: Practice > Summon a boss here. CanSummon(mission) = 1 when the catalogue row resolves to one boss (multi-boss rows do not:
// their bosses are in the roster). Roster = the summon-only per-boss rows: RosterEntry fills the name and returns the character id (0 = none).
N3T_API int Nioh3Training_CanSummon(uint32_t mission) { return SummonTok(mission) != 0; }
N3T_API int Nioh3Training_RosterCount(void) { return g_nroster; }
N3T_API uint32_t Nioh3Training_RosterEntry(int i, char* name, int cap) {
    for (int k = 0; k < g_nsum; ++k) if (!g_sum[k].mission && i-- == 0) { if (name && cap > 0) snprintf(name, (size_t)cap, "%s", g_sum[k].name); return g_sum[k].chr; }
    if (name && cap > 0) name[0] = 0;
    return 0;
}
// Arena mission ids whose row character is this id (seal spawn chr or a boss chr). The count is the full set (capped at 32).
// -1 = more than 32, so the caller must not treat the list as complete. 0 = no mission link.
static int Nioh3Training_ChrMissions(uint32_t chr, uint32_t* ids, int cap) {
    if (!chr) return 0;
    uint32_t got[32];
    int n = 0;
    for (int r = 0; r < g_nrows; ++r) {
        if (g_rows[r].chr != chr || !g_rows[r].mission) continue;
        int seen = 0;
        for (int j = 0; j < n; ++j) if (got[j] == g_rows[r].mission) seen = 1;
        if (seen) continue;
        if (n >= 32) return -1;
        got[n++] = g_rows[r].mission;
    }
    if (ids && cap > 0) for (int j = 0; j < n && j < cap; ++j) ids[j] = got[j];
    return n;
}
N3T_API int Nioh3Training_GetIdleHold(void);
N3T_API int Nioh3Training_SetMoveAllowed(uint32_t chr, uint32_t id, int allowed, int persist);
N3T_API int Nioh3Training_SetMoveRepeat(uint32_t chr, uint32_t id, int on);
N3T_API int Nioh3Training_SetRepeatGap(int ms, int persist);
N3T_API int Nioh3Training_SetRepeatLast(uint32_t chr, int n);
N3T_API int Nioh3Training_SetIdleHold(int on);
