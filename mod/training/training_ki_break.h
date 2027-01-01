static void KbLog(const char* fmt, ...) {
    if (InterlockedIncrement(&g_kb_lines) > 400) return;
    char m[600]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m);
}
static __attribute__((noinline)) int KbCollect(uint64_t* out, int max, uint32_t* who) {
    int n = KbCollectHud(out, max, who);  // common/boss_hud_read.h
    if (g_bm.active && n < max) { uint64_t a = ActorByHandle(g_bm.id); int dup = 0; for (int i = 0; i < n; ++i) if (out[i] == a) dup = 1; if (a && !dup) { if (who) who[n] = g_bm.id; out[n++] = a; } }
    return n;
}
static void KbxStart(int s, uint64_t a, uint64_t ai, uint64_t ctrl, int nBreak, float kc, uint64_t hc, uint64_t hm, int s23, int exh, uint64_t w0, uint64_t wA8);
static void KbxTick(int s, uint64_t a, uint64_t ai, uint64_t ctrl, DWORD now, int broken);
// #10087 who sets the Ki-break bit 0x3A on a watched boss: A4F098(ctrl) = the hit-apply's 'Ki-break hit' (66FC28, hit flag bit 43, default break time)
// and 236DF4C(ctrl, s) = the action-event setter (2004E69, break time from the current action's event = the stagger action). Log only: caller,
// action id, Ki, bits before the call.
static void (*o_kbA4F)(uint64_t); static void (*o_kb236)(uint64_t, float); static volatile LONG g_kbset_n;
static uint32_t ActIdOf(uint64_t ctrl);
static __attribute__((noinline)) void KbSetLog(const char* which, uint64_t ctrl, float secs, uintptr_t ra, int haveBits, uint64_t bitsBefore) {
    for (int i = 0; i < KB_MAX; ++i) { uint64_t a = g_kb[i].a, ai = 0, c = 0, st = 0; if (!a || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &c) || c != ctrl) continue;
        if (InterlockedIncrement(&g_kbset_n) > 200) return;
        float kc = 0; uint64_t w0 = 0, wA8 = 0; __try { if (Rd64(a + 0x3A0, &st) && st) kc = *(float*)(st + 0xAC); w0 = haveBits ? bitsBefore : *(volatile uint64_t*)(ctrl + 0x1060); wA8 = *(volatile uint64_t*)(ctrl + 0xA8); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        void* fr[3] = {0}; USHORT k = RtlCaptureStackBackTrace(1, 3, fr, 0); uint32_t f[3] = {0}; for (int j = 0; j < k && j < 3; ++j) f[j] = fr[j] ? (uint32_t)((uintptr_t)fr[j] - B) : 0;
        Log("KIBRK SET %s boss %p: from %X (%X %X %X), %.2f s, action 0x%X, Ki %.1f, bits1060 before %016llX A8 %016llX%s", which, (void*)a, (uint32_t)(ra - B), f[0], f[1], f[2], secs, ActIdOf(ctrl), kc, w0, wA8,
            (w0 & (1ull << 0x3A)) ? " (bit 0x3A already set)" : ""); return; }
}
// #152300: A4F098 takes no length argument; it writes ctrl+0x1014 itself = (float)word [[ctrl+0xE0]+0xE8 action row]+0x31E, or game param 0xA3FA when that
// word is < 0, and does nothing when bit 0x3A is already set. The old log printed a -1.00 s placeholder here (read as 'timer -1' in GH #188); log the real value.
static void KbSetA4F(uint64_t ctrl) { uint64_t w0 = 0; __try { w0 = *(volatile uint64_t*)(ctrl + 0x1060); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    uintptr_t ra = (uintptr_t)__builtin_return_address(0); o_kbA4F(ctrl);
    float secs = 0.0f; __try { secs = *(volatile float*)(ctrl + 0x1014); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    KbSetLog("A4F098 hit-apply", ctrl, secs, ra, 1, w0); }
static void KbSet236(uint64_t ctrl, float s) { KbSetLog("236DF4C action event", ctrl, s, (uintptr_t)__builtin_return_address(0), 0, 0); o_kb236(ctrl, s); }
// pc2 #9508: boss current-action logger (read only). Every pump frame (>= 40 ms) for each boss (KbCollect): id = native 358528(state) = dword at
// current-action state+E8 (FFFF = no current action); logs each change and buckets per (arena chr, id): samples, entries, total ms.
// Written to Nioh3Training_actions.tsv in the game folder every 10 s (chr, action id, entries, samples, ms) so boss move lists can be built by id.
static int g_cfg_actlog = 1;
#define AL_MAX 768
static struct { uint32_t chr, id; uint32_t entries, samples; DWORD ms; } g_al[AL_MAX]; static int g_al_n;
static struct { uint64_t a; uint32_t who, id, chr; DWORD t, seen; int valid; } g_alw[KB_MAX];
// Boss Rush trace (training_rush_flow.h): the boss actor's current action as ACTLOG recorded it; 0xFFFFFFFF = none recorded
static uint32_t RushBossAction(uint64_t a) { for (int i = 0; i < KB_MAX; ++i) if (g_alw[i].a == a && g_alw[i].valid) return g_alw[i].id; return 0xFFFFFFFFu; }
static DWORD g_al_lastDump, g_al_lastTick; static int g_al_dirty; static volatile LONG g_al_lines;
static int AlSlot(uint32_t chr, uint32_t id) { for (int i = 0; i < g_al_n; ++i) if (g_al[i].chr == chr && g_al[i].id == id) return i; if (g_al_n >= AL_MAX) return -1; g_al[g_al_n].chr = chr; g_al[g_al_n].id = id; return g_al_n++; }
static void AlDump(void) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s/Nioh3Training_actions.tsv", g_dir);
    FILE* f = fopen(p, "wb"); if (!f) return;
    fprintf(f, "chr\taction_id\tentries\tsamples\tms\r\n");
    for (int i = 0; i < g_al_n; ++i) fprintf(f, "%u\t0x%X\t%u\t%u\t%lu\r\n", g_al[i].chr, g_al[i].id, g_al[i].entries, g_al[i].samples, (unsigned long)g_al[i].ms);
    fclose(f);
}
#include "../common/boss_moves.h"
#include "../common/move_catalog.h"  // pc2 #23907: live move catalogue (runtime game data over the optional hand tables)
static int g_cfg_handmoves = 1;  // [Debug] HandMoves: 1 = seed the catalogue with the hand tables (fallback), 0 = nothing by hand
// user #13786: one MOVE line per finished boss action of a catalogued boss (not capped like ACTLOG): what the boss actually did, its kind
// (attack / wind-up / link / twitch / movement from boss_moves.h), how long it really ran and whether a Training REPEAT forced it.
static volatile LONG g_mvlog_lines;
static void MoveDoneLog(uint32_t chr, uint32_t id, uint32_t next, DWORD ran) {
    int i = N3MoveFind(chr, id);
    if (id == 0xFFFFFFFF || InterlockedIncrement(&g_mvlog_lines) > 200000) return;
    if (i < 0) {  // a catalogued boss did an id the list does not have yet (other Ki / HP phase): logged so tools/gen_boss_moves.py can add it
        if (N3MoveFind(chr, 2) >= 0) Log("MOVE chr %u 0x%X NEW (not in the move list) ran %lu ms -> 0x%X", chr, id, (unsigned long)ran, next);
        return;
    }
    const N3Move* m = &kN3Moves[i];
    Log("MOVE chr %u 0x%X %c ran %lu ms (typ %u) -> 0x%X%s%s%s", chr, id, m->kind ? m->kind : '?', (unsigned long)ran, m->ms, next,
        *m->label ? " \"" : "", m->label, *m->label ? "\"" : "");
}
// TASK #160333: the game's chr for boss actor a (ai = [a+0x3B0]): purpose-hook chr of its brain [ai+0x50], else its spawn record
// (handle a+4 -> FindWrapper -> [w+0x18] = {handle, chr}, as PRUNE reads it), else the arena chr. Was always g_ar.chr = 0 outside Training.
static uint32_t AlActorChr(uint64_t a, uint64_t ai) {
    uint64_t brain = 0, w = 0, rec = 0; uint32_t h = 0, rc = 0;
    if (!Rd64(ai + 0x50, &brain)) brain = 0;
    __try { h = *(volatile uint32_t*)(a + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { h = 0; }
    if (h) w = FindWrapper(h);
    __try { if (w && Rd64(w + 0x18, &rec) && rec && *(volatile uint32_t*)rec == h) rc = *(volatile uint32_t*)(rec + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { rc = 0; }
    const uint32_t c = BtActorChr(brain, rc, g_ar.chr);
    if (c) return c;
    for (int s = 0; s < N3T_SLOTS; ++s) if (g_slot_native[s] && g_slot_act[s] == a && g_slot_chr[s]) return g_slot_chr[s];  // 2026-12-19: Carnage boss (no record)
    return 0;
}
#include "ai_decision_log.h"  // #177453 / #177454: plan, AI request, chosen attack, timers
#define AIDEC_SLOTS 16
static struct { uint64_t actor; AiDecSnap prev; int seen; } g_aidec[AIDEC_SLOTS];
static int g_aidec_next;
static volatile LONG g_aidec_lines;
// Reads the AI controller (algo = [actor+0x3B0]+0x50) and the combo brain (actor+0xB100).
// Fail closed: a bad pointer logs nothing. Does not write the game.
static int AiDecRead(uint64_t actor, uint64_t algo, uint64_t ctrl, AiDecSnap* s) {
    memset(s, 0, sizeof *s);
    s->plan = s->req = s->attack = s->idx = -1; s->recast = -1.f;
    if (!algo || (algo & 7) || algo < 0x10000) return 0;
    __try {
        const int dlc2 = TrIsDlc2();
        const uint32_t d30 = dlc2 ? 0x30u : 0u;
        s->plan = *(volatile short*)(algo + (dlc2 ? 0x1436u : 0x1426u));
        s->beh = AiBehaviour(algo);
        s->atk = *(volatile int*)(algo + (dlc2 ? 0xFB4u : 0xF9Cu));
        s->t1554 = *(volatile float*)(algo + 0x1554u + d30);
        s->t1930 = *(volatile float*)(algo + 0x1930u + d30);
        s->t1938 = *(volatile float*)(algo + 0x1938u + d30);
        s->t1558 = *(volatile float*)(algo + 0x1558u + d30);
        s->t1568 = *(volatile float*)(algo + 0x1568u + d30);
        s->t1db8 = *(volatile float*)(algo + (dlc2 ? 0x1DF8u : 0x1DB8u));
        s->t192c = *(volatile float*)(algo + 0x192Cu + d30);
        if (s->plan >= 0 && s->plan < 256) {
            int n = *(volatile unsigned char*)(algo + (dlc2 ? 0x2080u : 0x1FF8u));
            uint64_t p = *(volatile uint64_t*)(algo + (dlc2 ? 0x1520u : 0x14F0u));
            if (p && (p & 3) == 0 && s->plan < n) s->recast = *(volatile float*)(p + (uint64_t)s->plan * 4);
        }
        if (ctrl > 0x10000) {
            int req = *(volatile int*)(ctrl + 0x2E4);
            if (req >= 0 && req <= 0xFFFF) s->req = req;
            uint64_t b = actor > 0x10000 ? *(volatile uint64_t*)(actor + (dlc2 ? 0xB110u : 0xB100u)) : 0;
            if (b > 0x10000 && (b & 7) == 0 && *(volatile unsigned char*)(b + 0xBA) && *(volatile unsigned char*)(b + 0xB8)) {
                int idx = *(volatile int*)(b + 0xBC);
                uint64_t recp = *(volatile uint64_t*)(ctrl + 0x260);
                if (idx >= 0 && idx < 6 && recp > 0x10000 && (recp & 1) == 0) {
                    unsigned id = *(volatile unsigned short*)(recp + (uint64_t)idx * 2);
                    if (id && id != 0xFFFF) { s->attack = (int)id; s->idx = idx; }
                }
            }
        }
        s->ok = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { s->ok = 0; }
    return s->ok;
}
static void AiDecTick(uint64_t actor, uint64_t algo, uint64_t ctrl, uint32_t chr) {
    AiDecSnap now;
    if (!AiDecRead(actor, algo, ctrl, &now)) return;
    int i = 0; for (; i < AIDEC_SLOTS && g_aidec[i].actor != actor; ++i) {}
    if (i == AIDEC_SLOTS) { i = g_aidec_next; g_aidec_next = (g_aidec_next + 1) % AIDEC_SLOTS; g_aidec[i].actor = actor; g_aidec[i].seen = 0; }
    const int want = AiDecWant(g_aidec[i].seen ? &g_aidec[i].prev : 0, &now);
    g_aidec[i].prev = now; g_aidec[i].seen = 1; g_aidec[i].actor = actor;
    if (!want || InterlockedIncrement(&g_aidec_lines) > 3000) return;
    char nm[48] = ""; Nioh3Training_BossName(chr, nm, (int)sizeof nm);
    char line[480]; AiDecFormat(line, sizeof line, nm, chr, &now);
    Log("%s", line);
}
#include "moves/move_states_game.h"  // in which state a boss uses a move
static void MvPlanSeen(uint64_t a, uint32_t chr, uint64_t ai, uint32_t id, int started, DWORD now);  // moves/move_combo.h: which plan started which action
static __attribute__((noinline)) void ActLogTick(void) {
    if (!g_cfg_actlog) return;
    DWORD now = GetTickCount(); if (now - g_al_lastTick < 40) return; g_al_lastTick = now;
    uint64_t act[KB_MAX]; uint32_t who[KB_MAX] = {0}; int n = KbCollect(act, KB_MAX, who);
    for (int k = 0; k < n; ++k) {
        uint64_t a = act[k], ai = 0, ctrl = 0; uint32_t id = 0xFFFFFFFF;
        if (!(ctrl = ActorCtrlAi(a, &ai))) continue;
        __try { id = ((uint32_t (*)(uint64_t))GrFn(0x358528))(ctrl); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        uint64_t addrs[KB_MAX]; uint32_t whos[KB_MAX], seens[KB_MAX];
        for (int i = 0; i < KB_MAX; ++i) { addrs[i] = g_alw[i].a; whos[i] = g_alw[i].who; seens[i] = g_alw[i].seen; }
        int reset = 0, s = KbPickSlot(addrs, whos, seens, KB_MAX, a, who[k], now, 10000, &reset);
        if (s < 0) continue;
        if (reset) { memset(&g_alw[s], 0, sizeof g_alw[s]); g_alw[s].a = a; g_alw[s].who = who[k]; }
        else if (!g_alw[s].who && who[k]) g_alw[s].who = who[k];
        if (!g_alw[s].chr) g_alw[s].chr = AlActorChr(a, ai);  // TASK #160333: once per boss slot, the actor's own chr
        uint32_t chr = g_alw[s].chr;
        if (g_alw[s].valid) {
            int b = AlSlot(chr, g_alw[s].id); if (b >= 0) { g_al[b].samples++; g_al[b].ms += now - g_alw[s].seen; }
        }
        MvPlanSeen(a, chr, ai, id, g_alw[s].valid && g_alw[s].id != id, now);
        if (!g_alw[s].valid || g_alw[s].id != id) {
            int b = AlSlot(chr, id); if (b >= 0) g_al[b].entries++;
            if (g_alw[s].valid) MoveDoneLog(chr, g_alw[s].id, id, now - g_alw[s].t);
            if (InterlockedIncrement(&g_al_lines) < 3000) Log("ACTLOG boss %p chr %u: action 0x%X (prev 0x%X, ran %lu ms)", (void*)a, chr, id, g_alw[s].valid ? g_alw[s].id : 0xFFFFFFFF, g_alw[s].valid ? now - g_alw[s].t : 0UL);
            g_alw[s].id = id; g_alw[s].t = now; g_al_dirty = 1;
            MstSee(s, a, chr, id);
        }
        g_alw[s].valid = 1; g_alw[s].seen = now;
        { uint64_t algo = 0; if (!Rd64(ai + 0x50, &algo)) algo = 0; AiDecTick(a, algo, ctrl, chr); }  // #177453 / #177454, not the ACTLOG line above
    }
    if (g_al_dirty && now - g_al_lastDump > 10000) { g_al_lastDump = now; g_al_dirty = 0; AlDump(); }
}
// Boss-specific Training menu preferences, selection veto and commit backstop.
#define MV_CHASE_MAX (N3T_SLOTS + 1)  // user #14309: one chase entry per Training boss
static void AgSeqFace(uint64_t st);  // aggro.h, user #14546: a Stand-still sequence boss faces the player before its head is forced
#define MV_PREFORCE(st) AgSeqFace(st)
#include "moves/move_toggle.h"
#include "moves/move_combo_hold.h"  // a combo under Stand still
static void IhNativeAi(uint64_t actor, int on) { ((void (*)(uint64_t))(on ? GrFn(0x66982C) : GrFn(0x668D74)))(actor); }
static uint32_t IhReadAction(uint64_t ctrl) { return ((uint32_t (*)(uint64_t))GrFn(0x358528))(ctrl); }
#include "ih_alive.h"
static __attribute__((noinline)) int IhEligible(uint64_t actor, uint64_t ctrl) {
    (void)ctrl;
    uint64_t ai = 0, stats = 0; int why = 0;
    if (!IhAlive(actor) || !Rd64(actor + 0x3B0, &ai) || !ai || !Rd64(actor + 0x3A0, &stats) || !stats) return 0;
    __try {
        if (!BhScreenVisible(&why) || KbState(ai, 0x23) || KbState(ai, 0x35) || KbState(ai, 0xB0) || KbState(ai, 0x2C)) return 0;
        if (!(*(float*)(stats + 0xAC) > 0)) return 0; // also excludes an unflagged first Ki break and NaN
        if (*(float*)(stats + 0xF4) > 0 || *(float*)(stats + 0x10C) > 0 || *(float*)(stats + 0x114) > 0 || *(uint8_t*)(stats + 0x11B)) return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
#include "idle_hold.h"
static void DrForceNative(uint64_t ctrl, uint32_t id) { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, (uint64_t)id, 0, 0.0f); }  // SetActionID forced transition (MvRepTick)
static void AgDrillFace(uint64_t a);  // aggro.h, user #14147: Stand still + aggro: the boss turns to the player before each forced move
#define DR_PREFORCE(a) AgDrillFace(a)
#define DR_GAP(chr) MvGapEffChr(chr)  // user #14309: per-boss gap (human #68578: none between members of a Last 2 / 3 cycle)
#define DR_NEXT(chr, id) MvRepNextChr(chr, id)  // human #68578
#define DR_HAND(chr, id, cur) MvHandFlow(chr, id, cur)  // human #122193: Stand still Flow
#define DR_SEQ(chr) Nioh3Training_GetMoveRepeatSeq(chr)  // user #14546: a sequence repeat is forced by MvRepTick, not the drill
#include "drill.h"  // user #13529: move drill in the Stand still stance
// human #122228 Player log ([Record] PlayerLog): mod/playerlog (batch F: it ticks itself from Core, Training has no part in it)
// Boss aggro / Reset boss position: training/aggro.h (declared in aggro_decl.h).
static int IhIdleStance(void) { return InterlockedCompareExchange(&g_ih_idle_stance, 0, 0) != 0; }
static int TrActive(void) { return g_tr.active; }
static int TrMatchHeld(void) {  // a boss match that runs as its own mission (GameState v3 broker)
    const N3GameStateApi* gs = (const N3GameStateApi*)N3SvcGet(N3ToolCore(), N3_GAMESTATE_SVC, 3);
    return gs && N3_SVC_HAS(gs, N3GameStateApi, match_held_on) && gs->match_held_on && gs->match_held_on();
}
static int SlotIdleDefault(void) { return BvDummy(g_tr.active, g_tr.practice, TrMatchHeld()); }  // a boss put there now is a training dummy
static volatile LONG g_st_due, g_st_idle, g_st_armed, g_st_bmgen;
static void BossMatchDefaults(void) {
    if (g_tr.practice) return;
    InterlockedExchange(&g_st_armed, 0); // discard an old Training timer, never replay it after a match
    InterlockedIncrement(&g_bm_gen);  // #59523: blocks / repeats / timer set from now on apply to this match
}
// The boss the Idle hold holds stands still on in his slot's hold (SphTick). IhStop after it leaves his AI alone.
static void IhToSlotHold(int s, uint64_t a, const char* why) {
    AgDrillEnd(why);
    g_ih.owns_ai = 0;  // IhStop must not switch the AI back on
    InterlockedExchange(&g_ih_drill_ai, 0);
    memset(&g_sph[s], 0, sizeof g_sph[0]); g_sph[s].a = a; g_sph[s].t0 = GetTickCount(); g_sph[s].ms = SPH_TRAINING; g_sph[s].phase = 1; g_sph[s].nOff = 1; g_sph[s].sess = 1;
    if (BhAiOn(a) == 1) IhNativeAi(a, 0);
}
static inline int MvCmbHoldSlot(uint32_t chr) { const int s = MvRepStanding(chr) && IhAlive(g_ih.actor) ? SlotOf(g_ih.actor) : -1; return s >= 0 && g_slot_chr[s] == chr ? s + 1 : 0; }
// A combo picked while the session boss stands still (game thread, MvRepTick): only the slot hold can be lifted for a round (moves/move_combo_hold.h).
// Until 12-31 the menu refused it here, and it worked after Shift + 1 twice, which made exactly this change.
static inline int MvCmbTakeHold(uint32_t chr) {
    const int s = MvCmbHoldSlot(chr) - 1;
    if (s < 0) return 0;
    IhToSlotHold(s, g_ih.actor, "combo");
    g_slot_ih[s] = 0; InterlockedExchange(&g_slot_fight[s], 0); InterlockedExchange(&g_slot_rehold[s], 0);
    IhStop("combo: the slot hold keeps him standing still", 0);
    Log("IDLEHOLD combo: session boss (slot %c) stays standing still in the slot hold; each round of the combo lifts it", 'A' + s);
    return 1;
}
// user #14304 (log 20:07:16 'IDLEHOLD stop new summon ... owned 1' -> the session boss got its AI back and attacked with the new one): a summon
// during a Training session hands the Stand-still session boss to the slot hold (SPH_TRAINING) instead of IhStop giving its AI back.
static void IhKeepForSummon(void) {
    // user #14309: after a new summon the session boss is no longer owned by the Idle hold (BossModeEnd stops it): from now on its stance is its
    // own slot's (g_slot_fight / slot hold), like every summoned boss. Idle (or getting idle) -> slot hold; Fight normally -> stays CPU.
    const int idle = g_ih.phase == 2 || (g_ih.phase == 1 && IhIdleStance());
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!g_slot_ih[s]) continue;
        g_slot_ih[s] = 0;
        InterlockedExchange(&g_slot_fight[s], !idle);
        if (!idle) Log("IDLEHOLD new summon: session boss (slot %c) keeps Fight normally (its own stance from now on)", 'A' + s);
    }
    if (!g_tr.active || g_ih.phase != 2 || !g_ih.actor || !IhAlive(g_ih.actor)) {
        if (g_ih.phase == 1 && idle) { const int s = SlotOf(g_ih.actor); if (s >= 0) { g_ih.owns_ai = 0; InterlockedExchange(&g_slot_rehold[s], 1); } }
        return;
    }
    const uint64_t a = g_ih.actor;
    const int s = SlotOf(a);
    if (s >= 0) {
        IhToSlotHold(s, a, "new summon");
        Log("IDLEHOLD new summon: session boss %p (slot %c) stays in the Training idle stance (slot hold until you pick a move / Fight normally)", (void*)a, 'A' + s);
        return;
    }
    Log("IDLEHOLD new summon: session boss %p is in no slot, its Idle hold ends as before", (void*)a);
}
// user #14309: per-boss stance (Boss X page). Returns -2 empty slot, -1 stand still failed, 0 Fight normally (CPU), 1 getting ready to stand
// still, 2 standing still (AI held), 3 standing still but repeating a move (the AI is on only to play the repeat). The session boss before any
// summon is still owned by the Idle hold (+ drill), so its status is GetIdleHold's.
N3T_API int Nioh3Training_GetSlotStance(int s) {
    if (!SlotAlive(s)) return -2;
    if (g_slot_ih[s] && g_tr.active) {
        const int h = Nioh3Training_GetIdleHold();
        return h == 2 ? (MvRepeatId(g_slot_chr[s]) ? 3 : 2) : h;
    }
    if (g_sph[s].phase) return 2;
    if (InterlockedCompareExchange(&g_slot_fight[s], 0, 0)) return 0;
    if (MvRepeatId(g_slot_chr[s])) return 3;
    return InterlockedCompareExchange(&g_slot_rehold[s], 0, 0) ? 1 : 0;
}
// idle 1 = Stand still, 0 = Fight normally (CPU). 1 = done / queued, 0 = empty slot or no Training session for the session boss.
N3T_API int Nioh3Training_SetSlotStance(int s, int idle) {
    if (!SlotAlive(s)) return 0;
    const int route = SessionStanceRoute(g_slot_ih[s], g_tr.active != 0, idle != 0, g_ih.phase);  // slot_hold.h, #98106
    if (route == 1) { Log("STANCE Boss %c (session boss) -> %s", 'A' + s, idle ? "Stand still" : "Fight normally"); return Nioh3Training_SetIdleHold(idle != 0); }
    if (route == 2) {
        // #98106: Stand still on the session boss whose Idle hold is not holding: the slot hold (SphTick, game thread) switches its AI off at
        // once, as for a summoned boss. The Idle hold request is cleared first (IhTick stops it on the game thread; it owns no AI here).
        Nioh3Training_SetIdleHold(0);
        g_slot_ih[s] = 0;
        Log("STANCE Boss %c (session boss) -> Stand still: slot hold (Idle hold phase %d not holding, #98106)", 'A' + s, g_ih.phase);
    }
    InterlockedExchange(&g_slot_fight[s], idle ? 0 : 1);
    if (idle) InterlockedExchange(&g_slot_rehold[s], 1);
    Log("STANCE Boss %c -> %s", 'A' + s, idle ? "Stand still" : "Fight normally");
    return 1;
}
// user #14313: timed switch of ALL Training bosses between Fight normally (CPU) and Stand still. Armed from the menu, fired on the game thread.

N3T_API int Nioh3Training_StanceTimer(int ms, int toIdle) {
    if (ms <= 0) { InterlockedExchange(&g_st_armed, 0); Log("STANCE timer cancelled"); return 0; }
    if (ms > 60000) ms = 60000;
    InterlockedExchange(&g_st_idle, toIdle != 0); InterlockedExchange(&g_st_due, (LONG)(GetTickCount() + (DWORD)ms));
    InterlockedExchange(&g_st_bmgen, MvBossMatch() ? g_bm_gen : 0); InterlockedExchange(&g_st_armed, 1);  // #59523: armed during a Boss Match = fires in it
    Log("STANCE timer: every Training boss -> %s in %d ms", toIdle ? "Stand still" : "Fight normally", ms);
    return 1;
}
// remaining ms (0 = not armed); *toIdle = the stance it switches to
N3T_API int Nioh3Training_GetStanceTimer(int* toIdle) {
    if (toIdle) *toIdle = (int)g_st_idle;
    if (!InterlockedCompareExchange(&g_st_armed, 0, 0)) return 0;
    const int left = (int)((DWORD)g_st_due - GetTickCount());
    return left > 0 ? left : 1;
}
static void StanceTimerTick(void) {
    if (MvBossMatch() && g_st_bmgen != g_bm_gen) { InterlockedExchange(&g_st_armed, 0); return; }  // an old Training timer never fires in a match
    if (!InterlockedCompareExchange(&g_st_armed, 0, 0) || (int)((DWORD)g_st_due - GetTickCount()) > 0) return;
    InterlockedExchange(&g_st_armed, 0);
    const int idle = (int)g_st_idle; int n = 0;
    for (int s = 0; s < N3T_SLOTS; ++s) if (SlotAlive(s)) n += Nioh3Training_SetSlotStance(s, idle) > 0;
    Log("STANCE timer fired: %d boss(es) -> %s", n, idle ? "Stand still" : "Fight normally");
}
static int MvForce(uint32_t id) {
    uint64_t act[KB_MAX]; int n = KbCollect(act, KB_MAX, 0); if (n < 1) { Log("MOVEFORCE: no boss"); return 0; }
    const uint64_t st = ActorCtrl(act[0]); if (!st) { Log("MOVEFORCE: no state"); return 0; }
    uint32_t pend = *(uint32_t*)(st + 0x15C4); int32_t busy = *(int32_t*)(st + 0x788), cur = ((uint32_t (*)(uint64_t))GrFn(0x358528))(st);
    if (pend != 0xFFFF || busy != -1) { Log("MOVEFORCE 0x%X refused: pending 0x%X, +788 %d, current 0x%X", id, pend, busy, cur); return 0; }
    *(uint32_t*)(st + 0x15C8) = 0; *(float*)(st + 0x15CC) = 0.0f; *(uint32_t*)(st + 0x15C4) = id;
    Log("MOVEFORCE 0x%X written (state %p, was current 0x%X)", id, (void*)st, cur); return 1;
}
static __attribute__((noinline)) void KiBreakTick(void) {
    if (!g_cfg_kibreak_log) return;
    {   static int once; if (!once) { once = 1;
            if (HOOK_IF(o_kbA4F, 0xA4F098, "\x40\x53\x48\x83\xEC\x20\x48\x8B\xD9\x48\xB8", 11, 19, (void*)KbSetA4F)) { Log("KIBRK SET hook A4F098: on"); } else { Log("KIBRK SET hook A4F098: bytes differ, off"); PSkip_Off("Training", "KIBRK SET hook A4F098", "KiBreakLog"); }  /* #163749 */
            if (HOOK_IF(o_kb236, 0x236DF4C, "\x40\x53\x48\x83\xEC\x30\x0F\x29\x74\x24\x20\x48\x8B\xD9", 14, 14, (void*)KbSet236)) { Log("KIBRK SET hook 236DF4C: on"); } else { Log("KIBRK SET hook 236DF4C: bytes differ, off"); PSkip_Off("Training", "KIBRK SET hook 236DF4C", "KiBreakLog"); }  /* #163749 */ } }
    uint64_t act[KB_MAX]; uint32_t who[KB_MAX] = {0}; int n = KbCollect(act, KB_MAX, who); DWORD now = GetTickCount();
    for (int k = 0; k < n; ++k) {
        uint64_t a = act[k], st = 0, ai = 0, ctrl = 0, hc = 0, hm = 0;
        if (!Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) continue;
        if (!ActorHp(a, &hc, &hm) || !hm) continue;
        uint64_t addrs[KB_MAX]; uint32_t whos[KB_MAX], seens[KB_MAX];
        for (int i = 0; i < KB_MAX; ++i) { addrs[i] = g_kb[i].a; whos[i] = g_kb[i].who; seens[i] = g_kb[i].seen; }
        int reset = 0, s = KbPickSlot(addrs, whos, seens, KB_MAX, a, who[k], now, 10000, &reset);
        if (s < 0) continue;
        if (reset) { memset(&g_kb[s], 0, sizeof g_kb[s]); memset(&g_kbx[s], 0, sizeof g_kbx[s]); g_kb[s].a = a; g_kb[s].who = who[k]; }
        else if (!g_kb[s].who && who[k]) g_kb[s].who = who[k];
        float kc = 0, km = 0, x5c = 0, x74 = 0, x7c = 0; uint8_t x83 = 0; uint64_t w0 = 0, w1 = 0, wA8 = 0; int s23 = 0, s35 = 0, sB0 = 0, s2C = 0, dead = 0;
        __try {
            kc = *(float*)(st + 0xAC); km = *(float*)(st + 0xB0); x5c = *(float*)(st + 0x98 + 0x5C); x74 = *(float*)(st + 0x98 + 0x74); x7c = *(float*)(st + 0x98 + 0x7C); x83 = *(uint8_t*)(st + 0x98 + 0x83);
            dead = *(int32_t*)(st + 0x48) == 1; w0 = *(uint64_t*)(ctrl + 0x1060); w1 = *(uint64_t*)(ctrl + 0x1068); wA8 = *(uint64_t*)(ctrl + 0xA8);
            s23 = KbState(ai, 0x23); s35 = KbState(ai, 0x35); sB0 = KbState(ai, 0xB0); s2C = KbState(ai, 0x2C);
        } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        int exh = x5c > 0 || x74 > 0 || x7c > 0 || x83, broken = s23 || exh, fin = s35 | (sB0 << 1) | (s2C << 2);
        if (dead) { g_kb[s].seen = now; g_kb[s].hp = hc; g_kb[s].broken = broken; g_kb[s].fin = fin; continue; }
        if (!g_kb[s].valid) { g_kb[s].valid = 1; g_kb[s].hp = hc; g_kb[s].hm = hm; g_kb[s].broken = broken; g_kb[s].fin = fin; g_kb[s].seen = now;
            KbLog("KIBREAK watch boss %p id %u HP %llu/%llu Ki %.0f/%.0f (broken %d, fin %d)", (void*)a, g_kb[s].who, hc, hm, kc, km, broken, fin); continue; }
        g_kb[s].seen = now;
        if (broken && !g_kb[s].broken) {
            g_kb[s].tBreak = now; g_kb[s].dmgBreak = 0; g_kb[s].hitsBreak = 0; g_kb[s].finInBreak = 0; g_kb[s].nBreaks++;
            KbLog("KIBREAK start #%d boss %p: Ki %.1f/%.1f HP %llu/%llu (state23 %d exhausted %d [5C %.2f 74 %.2f 7C %.2f 83 %u]) bits1060 %016llX 1068 %016llX A8 %016llX",
                  g_kb[s].nBreaks, (void*)a, kc, km, hc, hm, s23, exh, x5c, x74, x7c, x83, w0, w1, wA8);
            KbxStart(s, a, ai, ctrl, g_kb[s].nBreaks, kc, hc, hm, s23, exh, w0, wA8);
        }
        KbxTick(s, a, ai, ctrl, now, broken);
        if (fin && !g_kb[s].fin) {
            g_kb[s].tFin = now; int inBreak = broken || g_kb[s].broken || (g_kb[s].tLastWin && now - g_kb[s].tLastWin < 1500);
            if (inBreak) g_kb[s].finInBreak++;
            if (inBreak && hc > 1) InterlockedIncrement(&g_sm_grappleEv);  // human 2026-11-26: a grapple on a Ki-broken boss (not the HP-floor death blow)
            KbLog("KIFINISHER state on boss %p: 35=%d B0=%d 2C=%d, HP %llu/%llu, Ki %.1f/%.1f, %s bits1060 %016llX 1068 %016llX",
                  (void*)a, s35, sB0, s2C, hc, hm, kc, km, hc <= 1 ? "HP floor (death blow)" : inBreak ? "Ki broken -> GRAPPLE (Ki-break finisher)" : "not Ki broken (down/other finisher)", w0, w1);
        }
        if (hc < g_kb[s].hp) {
            uint64_t d = g_kb[s].hp - hc; int win = broken || fin || g_kb[s].broken || g_kb[s].fin || (g_kb[s].tLastWin && now - g_kb[s].tLastWin < 1000);
            if (win || d * 10 >= hm) {  // + any single hit >= 10 % max HP outside a break (finisher signature, live 01:56: 34586 in one hit)
                const char* kind = !win ? "BIG HIT outside a Ki break" : (g_kb[s].hp <= 1 || hc <= 1) ? "FINAL BLOW (HP floor)" : (fin || g_kb[s].fin) ? (broken || g_kb[s].broken || g_kb[s].finInBreak ? "KI-BREAK FINISHER (grapple)" : "finisher-state hit") : "hit on Ki-broken boss";
                if (broken || g_kb[s].broken) { g_kb[s].dmgBreak += d; g_kb[s].hitsBreak++; }
                KbLog("KIFINISHER hit boss %p: %s dmg %llu (%.1f %% max) HP %llu -> %llu/%llu, Ki %.1f/%.1f, 23=%d 35=%d B0=%d 2C=%d, +%lu ms since break, bits1060 %016llX 1068 %016llX",
                      (void*)a, kind, d, 100.0 * (double)d / (double)hm, g_kb[s].hp, hc, hm, kc, km, s23, s35, sB0, s2C, g_kb[s].tBreak ? now - g_kb[s].tBreak : 0, w0, w1);
            }
        }
        if (fin && !broken && g_kb[s].broken) g_kb[s].tLastWin = now;
        if (!fin && g_kb[s].fin) { g_kb[s].tLastWin = now; KbLog("KIFINISHER state off boss %p after %lu ms, HP %llu/%llu", (void*)a, now - g_kb[s].tFin, hc, hm); }
        if (!broken && g_kb[s].broken) {
            g_kb[s].tLastWin = now;
            KbLog("KIBREAK end #%d boss %p after %lu ms: %d hits, %llu dmg (%.1f %% max) during the break, grapple %s, Ki %.1f/%.1f",
                  g_kb[s].nBreaks, (void*)a, now - g_kb[s].tBreak, g_kb[s].hitsBreak, g_kb[s].dmgBreak, 100.0 * (double)g_kb[s].dmgBreak / (double)hm, g_kb[s].finInBreak ? "yes" : "no", kc, km);
        }
        g_kb[s].hp = hc; g_kb[s].hm = hm; g_kb[s].broken = broken; g_kb[s].fin = fin;
    }
}

// ---- #7465 / #7467 [Summon] KiBreakNoFinisher (default 0). notes/ki-break-nofinisher.md.
// (1) No grapple finisher on a watched boss (every boss with an HP/Ki bar + the boss-mode boss): the grapple is gated by StateTest 0x23 ("Ki broken"
//     window = ctrl+0x1060 bit 0x3A with its own timer ctrl+0x1014, set at the break by A4F098, ended by a hit whose attack flags have bit 63 at 32EEDC)
//     on the TARGET in exactly two places:
//       - CanGrapple A5F7F8(self, target): 0x23 on target, or target == self+0xB68 (grab target). Called from the action-condition switch F68D8 (case at
//         F9E3B, target = [actor+0xA90]) = the player's move-table condition that turns the attack input into the grapple. Hooked at its entry: false for
//         a watched boss.
//       - hit filter 117A6D0 (attack box vs victim): grab box (+0x4C bit0|bit7) connects only if victim 0x23 (vcall at 117A9EE) or victim is the grab
//         target; flag +0x48 bit 31 = box hits only 0x23 victims (117AC17); bit 28 = box skips 0x23 victims (117ABF7). For a watched boss: grab box rejected,
//         bit-31 box misses, bit-28 box hits (the normal hit of the attack lands, so the combo goes on).
//     The boss's own break (stagger, Ki state machine 844674, damage-vs-winded multipliers 78CE8C, Ki-damage immunity 2F8884, gauge flash) still reads
//     the real 0x23: no other timing change.
// (2) HP floor: a lethal hit on a boss that needs a death blow goes through 327DEC's cond 0x27 test (329C9F; true -> HP 1 + death-blow pending). For a
//     watched boss the test is reported true (so it never dies on the hit) and every lethal hit stamps the boss's hit time. NfTick: at HP <= 1 the boss
//     is Ki-broken (KiSetCur 2F88D0(K, -max), clamped to the native floor; re-broken if it recovers), its Ki row shows a gold bar draining over
//     KiBreakHp0WindowMs (display only: the Ki snapshot handed to KiRowWidget 235F9A4 at 1D220E3), and when no hit lands for that long: native force
//     kill (ForceKillActorEx, drop per BossLoot). Each hit refills the bar and restarts the window.
// (3) Gold: GoldQuad paints the Ki fill quad (NfIsKiFill) while any watched boss is Ki-broken (0x23 or Ki exhausted) or in the HP-0 window.
#define NF_N 4
#define NF_FLOOR (g_nf_nonlethal ? 2ull : 1ull)  // #9319: HP floor of the HP-0 window (2 with KiBreakHp0NonLethal)
static volatile uint64_t g_nf_act[NF_N], g_nf_ai[NF_N], g_nf_ctrl[NF_N];  // read by the asm stubs (0 = free)
static volatile DWORD g_nf_hitT[NF_N]; static volatile LONG g_nf_hits[NF_N];
static volatile LONG g_nf_cnt_sel, g_nf_cnt_grab, g_nf_cnt_b31, g_nf_cnt_b28, g_nf_cnt_cg; static volatile uint64_t g_nf_cg_tgt;  // + every CanGrapple call / its last target (diag)  // asm stub counters: grapple selection / grab box / bit-31 box / bit-28 box
static struct { volatile uint32_t id; volatile int on; volatile float ratio, w; } g_nf_drain[NF_N];  // w: 1 = gold override, 0..1 = blend back (#9133)
static struct { uint64_t a; uint32_t id; int win, broken, tries; DWORD tWin, tLast, tRebreak, tKill, seen; LONG hits0; int nRebreak, nHits, nSet, kneeled; DWORD tSet; DWORD tFade, tGoldEnd; int goldWas; float fadeFrom; int aiHeld, nAiRe; DWORD tAi, tDiag; DWORD tBare; int nBare; uint32_t brkAct; DWORD tBrk, tSwap, tFixLast; int nFix; } g_nf[NF_N];
static uint32_t g_nf_fbId[NF_N];  // user #23432: the AUTO fallback stagger id last forced on this slot (BareFix waits while it plays, KiBreakAutoHoldMs)
static int g_nf_hooked; static volatile LONG g_nf_lines;
static void NfLog(const char* fmt, ...) { if (InterlockedIncrement(&g_nf_lines) > 800) return; char m[600]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
