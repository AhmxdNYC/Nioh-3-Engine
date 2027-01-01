// user 2026-12-25 v2: combo mode of Repeat move (moves/move_combo.h), offline. Real move_toggle.h; a small model of Rodrigo's own AI
// built from his script (plan table /9A/DF58.., move file /C8/4046..) replays the own-AI combos logged 2026-12-25 and the test checks
// that combo mode reproduces them exactly: same pieces, same order, the same piece lengths (every hand-over is the model AI's own pick),
// no forced action for a head his AI picks itself, his own loop pick (0x5605 > 0x5605) passes, and the 'Combo n/N' verdict.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG // Zig -O2 defines it; harness assertions must execute, including API calls.
#include <assert.h>
#include <stdarg.h>
#define TrIniPath(o) snprintf((o), MAX_PATH, "%s\\Nioh3Training.ini", g_dir)
static uint32_t MlpMenuChr(void) { return 0; }
#define N3T_API
static uintptr_t B;
static uintptr_t Grva(uintptr_t rva) { return rva; }  // AOB build: identity in the fixture
static char g_dir[MAX_PATH];
static struct { int active, practice; uint32_t chr; } g_tr;
static struct { int active; uint32_t id; uint64_t actor; } g_bm;
// bridge 12666 summon slots (none in this fixture) and the pump-side natives move_toggle.h now uses
static int g_nsp; static uint64_t g_sp_actor[2]; static uint32_t g_sp_chr[2];
static uint32_t Nioh3Training_SlotChr(int slot) { (void)slot; return 0; }
static uint32_t cur_act = 0xFFFFFFFFu, forced_id, forced_n;  // user #14423: the boss's live action and the forced-transition stand-in
static uint32_t ActIdOf(uint64_t st) { (void)st; return cur_act; }
static DWORD fake_now = 1;
#define GetTickCount() (fake_now)
#define MV_FORCE(st, id) (forced_id = (uint32_t)(id), ++forced_n, cur_act = (uint32_t)(id))
static int standing;  // drill.h MvRepStanding stand-in

static int read_ok = 1, hook_calls;
static uint64_t player = 0x4000, actor = 0x1000;
// user 2026-12-25 16:2x: his AI controller for the plan-level start (algo = [ai+0x50]; DLC2 layout: recast ptr +0x1520, count +0x2080, plan +0x1436)
typedef struct { uint32_t plan, count, wait; } AiPlanOff;  // ai_offsets.h
static const AiPlanOff* AiOffPlans(void) { static const AiPlanOff o = {0x1436, 0x2080, 0x1520}; return &o; }
static __declspec(align(8)) uint8_t algo_buf[0x2100]; static float rec_buf[256]; static int plan_on;
static uint64_t ActorByHandle(uint32_t id) { return id == 7 ? actor : 0; }
static uint64_t PlayerChar(void) { return player; }
static int Rd64(uintptr_t address, uint64_t* out) {
    if (!read_ok) return 0;
    if (address == 0x13B0) { *out = 0x2000; return 1; }
    if (address == 0x2008) { *out = 0x3000; return 1; }
    if (address == 0x2050 && plan_on) { *out = (uint64_t)(uintptr_t)algo_buf; return 1; }
    return 0;
}
static char lastlog[512], comboline[512]; static int ncombo;
static void Log(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(lastlog, sizeof lastlog, fmt, ap); va_end(ap);
    if (!strncmp(lastlog, "COMBO REPEAT", 12)) { memcpy(comboline, lastlog, sizeof comboline); ++ncombo; } }
static uint32_t committed, selection_calls;
static uint32_t q[64]; static int qn, qi;  // the model AI's answers to o_mvsel, in order (the last one repeats)
static uint32_t Select(uint64_t st, uint64_t tr) { (void)st; (void)tr; ++selection_calls; const uint32_t r = q[qi < qn ? qi : qn - 1]; if (qi < qn) ++qi; return r; }
static void Ai(int n, ...) { va_list ap; va_start(ap, n); qn = n; qi = 0; for (int k = 0; k < n; ++k) q[k] = va_arg(ap, uint32_t); va_end(ap); }
static uint64_t Commit(uint64_t st, uint32_t id, uint64_t tbl, int layer, uint64_t slot) {
    (void)st; (void)tbl; (void)layer; (void)slot;
    committed = id; return id != 0xFFFF;
}
static void* Hook(uintptr_t rva, int ncopy, void* detour) {
    (void)ncopy; (void)detour; ++hook_calls;
    return rva == 0x35EF04 ? (void*)Select : (void*)Commit;
}
static uint32_t IhSelect(uint64_t st, uint32_t id) { (void)st; return id; }
#define HOOK_SET(dst,rva,n,detour) (dst = (void*)Hook(rva,n,detour))
#define N3T_SLOTS 2
static uint64_t g_slot_act[2]; static uint32_t g_slot_native[2], g_slot_chr[2];
static int native_live;
static int SlotAlive(int s) { return native_live && s == 0; }
static int NativeSlotsActive(void) { return native_live; }
static int held_ai;  // user 2026-12-25: training_gate.h MvCmbAiHeld stand-in (slot hold keeps the AI off)
static inline int MvCmbAiHeld(uint32_t chr) { (void)chr; return held_ai; }
static int lift_calls, restore_calls;  // user 2026-12-25 16:0x: training_gate.h MvCmbLiftHold / MvCmbRestoreHold stand-ins
static int take_calls, in_slot = 1;  // training_ki_break.h stand-ins: the Idle hold hands the session boss to the slot hold
static inline int MvCmbHoldSlot(uint32_t chr) { (void)chr; return standing && in_slot ? 1 : 0; }
static inline int MvCmbTakeHold(uint32_t chr) { (void)chr; standing = 0; held_ai = 1; ++take_calls; return 1; }
static inline int MvCmbLiftHold(uint32_t chr) { (void)chr; if (!held_ai) return 0; held_ai = 0; ++lift_calls; return 1; }
static inline void MvCmbRestoreHold(int s1) { (void)s1; held_ai = 1; ++restore_calls; }
#include "../../training/moves/move_toggle.h"

static inline int MvRepStanding(uint32_t chr) { (void)chr; return standing; }
static const uint32_t ROD = 478923;
// one pick by the game: the model AI answers raw (+ re-asks from q); returns what the hook gave the game, which then plays it
static uint32_t GamePick(void) { const uint32_t r = h_mvsel(0x3000, 0); if (r != MV_KEEP && r != 0xFFFF) cur_act = r; return r; }
static void Pump(DWORD ms) { for (DWORD k = 0; k < ms; ++k) { ++fake_now; MvComboTick(0, fake_now); } }
static void ArmF(const BossCombo* c, int force) {
    memset(g_cmb, 0, sizeof g_cmb);
    g_rep_chr[0] = (LONG)ROD; g_rep_id[0] = (LONG)c->ids[0]; g_rep_bmgen[0] = MvBossMatch() ? g_bm_gen : 0;
    uint32_t ids[6]; DWORD own[6]; for (int k = 0; k < c->n; ++k) { ids[k] = c->ids[k]; own[k] = c->ms[k]; }
    assert(MvComboArm(0, ids, own, c->hits, c->n, force, c->name) == c->n);
}
static void Arm(const BossCombo* c) { ArmF(c, BossComboForce(c)); }  // as the menu / Shift + 2 arm it
// user 2026-12-25 17:0x: the whole repeat pump (MvRepTick: Stand still round mode + combo tick) for ms milliseconds
static void PumpR(DWORD ms) { for (DWORD k = 0; k < ms; ++k) { ++fake_now; MvRepTick(); } }
// one pick while Stand still round mode runs (the game's pick hook, as the game calls it)
static uint32_t PickR(uint32_t raw) { Ai(1, raw); return GamePick(); }
static const BossCombo* Find(uint32_t head, int n) { for (int k = 0; k < BOSS_COMBO_N; ++k) if (kBossCombos[k].ids[0] == head && kBossCombos[k].n == n) return &kBossCombos[k]; return 0; }
// own-AI log excerpts (Nioh3Training.log 2026-12-25): "<piece> ran <ms> -> <next>"
typedef struct { uint32_t id; DWORD ms; } Piece;
static int Parse(const char* const* lines, int n, Piece* out) {
    int m = 0;
    for (int k = 0; k < n; ++k) { unsigned a, b; unsigned long ms; const char* p = strstr(lines[k], "MOVE chr 478923 0x");
        assert(p && sscanf(p, "MOVE chr 478923 0x%X %*c ran %lu ms (typ 0) -> 0x%X", &a, &ms, &b) == 3);
        if (m && out[m - 1].id == a) out[m - 1].ms = ms; else { out[m].id = a; out[m].ms = ms; ++m; }
        if (k == n - 1) { (void)b; } }
    return m;
}
// the model of his own AI / move file playing one combo: the head chosen by his AI at a rest pick (after `wrong` other answers), then at each
// piece's own hand-over time the game's pick of the next piece (AI follow-up plan or the move file's automatic transition), extra picks the
// game makes (the same-frame confirmation, a piece's own loop), and the last piece back into rest 0x2
static void PlayOwn(const Piece* p, int n, int wrong, int loopPiece) {
    cur_act = 2; Pump(5);
    if (wrong) { Ai(wrong + 1, 0x5212u, 0x52DAu, 0x5DC0u, 0x521Cu, 0x61A8u, 0x4E58u, 0x5302u, 0x5230u, p[0].id); qn = wrong + 1; q[wrong] = p[0].id; }
    else Ai(1, p[0].id);
    assert(GamePick() == p[0].id && cur_act == p[0].id);
    for (int k = 0; k < n; ++k) {
        Ai(1, cur_act); assert(GamePick() == cur_act);                 // the same-frame pick of the piece that just started passes
        if (k == loopPiece) { Pump(p[k].ms / 2); Ai(1, cur_act); assert(GamePick() == p[k].id); Pump(p[k].ms - p[k].ms / 2); }  // its own loop
        else Pump(p[k].ms);
        Ai(1, k + 1 < n ? p[k + 1].id : 2u); GamePick();               // his own hand-over pick (or back to rest)
    }
    Pump(40);
}
static void CheckSame(const Piece* p, int n, const char* verdict) {
    const MvCombo* c = &g_cmb[0];
    assert(ncombo == 1); ncombo = 0;
    assert(strstr(comboline, verdict));
    assert(!strstr(comboline, "DIFFERS"));
    (void)c; (void)p; (void)n;
}
int main(void) {
    g_tr.practice = 1; g_tr.active = g_bm.active = 1; g_bm.id = 7; g_tr.chr = ROD;
    o_mvsel = Select; o_mvcom = Commit;
    assert(MvBossChr(0x3000) == ROD);
    // the table: the 6-hit fire combo is plans 20 > 21 > 22, the 0x5604 one is the move file's automatic chain
    const BossCombo* six = Find(0x55F0, 3); assert(six && !six->autoChain && !six->force && BossComboHits(six, 3, 0) == 6);
    const BossCombo* fa = Find(0x5604, 3); assert(fa && fa->autoChain && !fa->force && BossComboForce(fa));  // move-file chain: head forced from rest
    assert(!BossComboForce(six));                                                                         // AI-plan combo: his own plan
    const BossCombo* fb = Find(0x5607, 3); assert(fb && fb->force);
    const BossCombo* nine = Find(0x5212, 3); assert(nine && BossComboHits(nine, 3, 0) == 9);
    { const uint32_t a[3] = {0x55F0, 0x55F1, 0x55F2}; assert(BossComboMatch(ROD, a, 3) == six && !BossComboMatch(ROD, a, 2)); }
    { char v[64]; const uint32_t w[3] = {0x55F0, 0x55F1, 0x55F2}, p[2] = {0x55F0, 0x55F2};
      BossComboVerdict(w, 3, w, 3, v, sizeof v); assert(!strcmp(v, "3/3"));
      BossComboVerdict(w, 3, p, 2, v, sizeof v); assert(!strcmp(v, "2/3: 0x55F1 skipped")); }
    puts("PASS combo table + verdict");

    // 1. 6-hit fire combo, own 13:59:12-13:59:20 (AIDEC plan 20 > 21 > 22)
    static const char* const L6[] = {
        "[13:59:14.714] MOVE chr 478923 0x55F0 A ran 1891 ms (typ 0) -> 0x55F1 \"attack (game data)\"",
        "[13:59:16.347] MOVE chr 478923 0x55F1 A ran 1641 ms (typ 0) -> 0x55F2 \"attack (game data)\"",
        "[13:59:20.006] MOVE chr 478923 0x55F2 A ran 3656 ms (typ 0) -> 0x2 \"attack (game data)\"" };
    Piece p6[3]; assert(Parse(L6, 3, p6) == 3);
    Arm(six); forced_n = 0; selection_calls = 0;
    PlayOwn(p6, 3, 3, -1);
    assert(forced_n == 0);                                            // nothing forced: his AI chose the head (after 3 re-asks)
    assert(g_cmb[0].headNative && g_cmb[0].np == 0);
    CheckSame(p6, 3, "= 3/3 pieces");
    assert(strstr(comboline, "0x55F0 (1891 ms) > 0x55F1 (1641 ms) > 0x55F2 (3656 ms)"));  // exactly the logged lengths
    assert(strstr(comboline, "planned hits 6") && strstr(comboline, "head his own AI pick"));
    puts("PASS 6-hit fire combo replays 0x55F0 (1891) > 0x55F1 (1641) > 0x55F2 (3656) = his own 13:59 combo, no force");

    // 1b. his follow-up tree first answers another follow-up (0x5726, also in 0x55F0's transitions): asked again, his own 0x55F1 comes
    Pump(3000); cur_act = 2; Pump(5); Ai(1, 0x55F0u); assert(GamePick() == 0x55F0);
    Ai(1, 0x55F0u); GamePick(); Pump(1891);
    Ai(3, 0x5726u, 0x5726u, 0x55F1u); assert(GamePick() == 0x55F1);
    Ai(1, 0x55F1u); GamePick(); Pump(1641); Ai(1, 0x55F2u); assert(GamePick() == 0x55F2); Ai(1, 0x55F2u); GamePick(); Pump(3656); Ai(1, 2u); GamePick(); Pump(40);
    CheckSame(p6, 3, "= 3/3 pieces");
    // 1c. his AI never gives 0x55F1: the piece plays on (MV_KEEP), nothing is invented, the round reports what really played
    Pump(3000); cur_act = 2; Pump(5); Ai(1, 0x55F0u); GamePick(); Ai(1, 0x55F0u); GamePick(); Pump(1891);
    Ai(1, 0x5726u); assert(GamePick() == MV_KEEP && cur_act == 0x55F0);
    Pump(2281); Ai(1, 2u); GamePick(); Pump(40);
    assert(ncombo == 1 && strstr(comboline, "1/3: 0x55F1, 0x55F2 skipped")); ncombo = 0;
    puts("PASS a different follow-up is asked again (his own choice); none = the piece plays on and the check says 1/3");

    // 2. fire combo A (automatic chain), own 14:28:57-14:29:00, with 0x5605's own loop pick (condition 108) passing
    static const char* const LA[] = {
        "[14:28:58.904] MOVE chr 478923 0x5604 A ran 1625 ms (typ 0) -> 0x5605 \"attack (game data)\"",
        "[14:29:00.384] MOVE chr 478923 0x5605 A ran 1469 ms (typ 0) -> 0x5606 \"attack (game data)\"",
        "[14:29:03.962] MOVE chr 478923 0x5606 A ran 3578 ms (typ 0) -> 0x3FB \"attack (game data)\"" };
    Piece pa[3]; assert(Parse(LA, 3, pa) == 3);
    Arm(fa); forced_n = 0; Pump(10);
    PlayOwn(pa, 3, 0, 1);
    assert(forced_n == 0);
    CheckSame(pa, 3, "= 3/3 pieces");
    assert(strstr(comboline, "0x5604 (1625 ms) > 0x5605 (1469 ms) > 0x5606 (3578 ms)"));
    puts("PASS fire combo A replays 0x5604 (1625) > 0x5605 (1469, own loop pick passed) > 0x5606 = his own 14:28:57 combo");

    // 2b. the gap after a combo: his attack picks are held in rest, steps pass; then the head again only from his own pick
    Ai(1, 0x5212u); assert(GamePick() == 2);
    Ai(1, 0x3FBu); assert(GamePick() == 0x3FB);
    puts("PASS gap: attacks held in rest, steps pass");

    // 3. fire combo B: 0x5607 is only in his follow-up tree, so it is forced from rest (its pieces are the move file's automatic chain)
    Arm(fb); forced_n = 0; cur_act = 2; Ai(1, 0x3FBu); GamePick(); cur_act = 2; Pump(400);
    assert(forced_n == 1 && forced_id == 0x5607 && cur_act == 0x5607);
    Ai(1, 0x5608u); Pump(719); assert(GamePick() == 0x5608); Pump(1546); Ai(1, 0x5609u); assert(GamePick() == 0x5609); Pump(3563); Ai(1, 2u); GamePick(); Pump(40);
    assert(ncombo == 1 && strstr(comboline, "= 3/3 pieces") && strstr(comboline, "forced from rest")); ncombo = 0;
    puts("PASS fire combo B: head forced from rest (his AI never picks it fresh), automatic pieces pass");

    // 4. Stand still: combo mode stays out (the AI is held)
    Arm(six); standing = 1; uint32_t o = 0; assert(MvComboPick(0x3000, 0, 0x5212, &o) == 0); standing = 0;
    // 4b. user 2026-12-25 15:17: Shift + 1 Stand still (slot hold, AI off) then Shift + 2 on his combo: combo mode must not wait for his own
    // picks (none come); the ordinary repeat takes the pick (MvComboPick hands over)
    Arm(six); held_ai = 1; o = 0; assert(MvComboPick(0x3000, 0, 2, &o) == 0 && MvComboPick(0x3000, 0, 0x5212, &o) == 0); held_ai = 0;
    puts("PASS Stand still (AI held): combo mode hands every pick to the ordinary repeat (no stall)");
    // 4c. never a stall: his AI keeps picking other attacks (no head in 16 re-asks): held in rest at most MV_CMB_PASS, then his own pick passes
    // (he keeps fighting) and the head is still asked for at each later pick
    Arm(six); forced_n = 0; cur_act = 2; Pump(5);
    Ai(1, 0x5212u); assert(GamePick() == 2);                          // inside MV_CMB_PASS: held in rest
    Pump(1000); cur_act = 2; Ai(1, 0x5212u); assert(GamePick() == 2);
    Pump(MV_CMB_PASS); cur_act = 2; Ai(1, 0x5212u); assert(GamePick() == 0x5212);  // past MV_CMB_PASS: his own pick passes
    assert(strstr(lastlog, "passes, the combo is tried again"));
    cur_act = 2; Ai(1, 0x521Cu); assert(GamePick() == 0x521C);         // and keeps passing: he fights normally
    cur_act = 2; Ai(3, 0x5212u, 0x5212u, 0x55F0u); assert(GamePick() == 0x55F0);  // his AI picks the head again: the combo runs
    assert(forced_n == 0 && g_cmb[0].headNative);
    puts("PASS no stall: after MV_CMB_PASS his own picks pass, the combo starts at his next own head pick");
    // 4d. user 2026-12-25 17:0x (option 2): Stand still round mode. Logs 11:55-16:46: the middle piece's own loop needs his AI ON
    // (0x5608 forced under Stand still 74 of 74 cut to 703-906 ms; forced with his AI on 27 of 27 full, 1438-1766 ms, e.g. 16:44:28-16:44:35
    // 0x5607 1609 > 0x5608 1641 > 0x5609 3609). So under Stand still each round: the hold is lifted, the head is forced from rest with his
    // AI on, every piece / loop is his own, the round ends -> Stand still for the gap (he can not walk off), then the next round.
    static const char* const LB[] = {
        "[16:44:30.526] MOVE chr 478923 0x5607 A ran 1609 ms (typ 0) -> 0x5608 \"movement / other (game data)\"",
        "[16:44:32.161] MOVE chr 478923 0x5608 A ran 1641 ms (typ 0) -> 0x5609 \"attack (game data)\"",
        "[16:44:35.776] MOVE chr 478923 0x5609 A ran 3609 ms (typ 0) -> 0x2 \"attack (game data)\"" };
    Piece pb[3]; assert(Parse(LB, 3, pb) == 3);
    Arm(fb); held_ai = 1; g_cmb[0].st = 0x3000; lift_calls = restore_calls = 0; forced_n = 0; cur_act = 2; ncombo = 0;
    PumpR(1);
    assert(g_cmb[0].ss && lift_calls == 1 && g_cmb[0].lift == 1 && !held_ai && forced_n == 0);  // round mode, lifted first, not forced yet
    PumpR(MV_CMB_SS_FORCE + 5);
    assert(forced_n == 1 && forced_id == 0x5607 && !held_ai);                                   // head forced with his AI on
    for (int r = 0; r < 2; ++r) {
        for (int k = 0; k < 3; ++k) {
            assert(cur_act == pb[k].id);
            assert(PickR(cur_act) == pb[k].id);                                        // same-frame confirm
            if (k == 1) { PumpR(pb[k].ms / 2); assert(PickR(cur_act) == pb[k].id); PumpR(pb[k].ms - pb[k].ms / 2); }  // 0x5608's own loop pick
            else PumpR(pb[k].ms);
            const uint32_t nx = k + 1 < 3 ? pb[k + 1].id : 2u; PickR(nx);              // his own hand-over / back to rest
        }
        PumpR(5);
        assert(ncombo == 1 && strstr(comboline, "= 3/3 pieces") && strstr(comboline, "> 0x5608 (1641 ms) > 0x5609 (3609 ms)")); ncombo = 0;  // the forced head plays from the force frame (a few ms more)
        assert(held_ai && restore_calls == r + 1 && !g_cmb[0].lift);                 // round over: Stand still for the gap
        assert(PickR(0x5212) == 2 && PickR(0x3FB) == 0x3FB);                          // held gap: no attack; rest / steps his own
        cur_act = 2;                                                                   // the step ends back in rest
        const uint32_t f0 = forced_n; PumpR(MvGapEff(0, ROD) / 2); assert(forced_n == f0 && held_ai);  // never forced into a held AI
        PumpR(MvGapEff(0, ROD) / 2 + MV_CMB_SS_FORCE + 20);
        assert(lift_calls == r + 2 && forced_n == f0 + 1 && !held_ai);              // next round: lifted, head forced
    }
    MvComboClear(0); assert(!g_cmb[0].on && held_ai == 1 && !g_cmb[0].lift && !g_cmb[0].ss);  // repeat off: Stand still stays
    puts("PASS Stand still round mode: lift -> head forced with his AI on -> 0x5607 (1609) > 0x5608 (1641, own loop) > 0x5609 = 16:44:28; Stand still in the gap; x2");
    // 4e. Shift + 1 by the user wins: Fight normally in the gap leaves round mode; Stand still during a round takes the hold back
    Arm(fb); held_ai = 1; g_cmb[0].st = 0x3000; cur_act = 2; PumpR(1); assert(g_cmb[0].lift);
    held_ai = 1; PumpR(1); assert(!g_cmb[0].lift && g_cmb[0].ss && g_cmb[0].phase == 2 && strstr(lastlog, "the hold is yours"));  // user Stand still while lifted: his hold, round ends
    held_ai = 0; PumpR(1); assert(!g_cmb[0].ss);                                                    // user Fight normally: round mode off
    MvComboClear(0);
    // 4f. an AI-plan combo (6-hit fire, plans 20 > 21 > 22) under Stand still: lifted, he does not start the head in MV_CMB_SS_WAIT -> Stand
    // still again (no wandering), tried again after the gap; nothing forced (a forced 0x55F0 never chains, 13:59:38-13:59:52)
    Arm(six); held_ai = 1; g_cmb[0].st = 0x3000; cur_act = 2; forced_n = 0; lift_calls = restore_calls = 0;
    PumpR(1); assert(g_cmb[0].ss && g_cmb[0].lift && !held_ai);
    PumpR(MV_CMB_SS_WAIT + 5); assert(held_ai && restore_calls == 1 && g_cmb[0].phase == 2 && forced_n == 0);
    PumpR(MvGapEff(0, ROD) + 10); assert(lift_calls == 2 && !held_ai && forced_n == 0);
    MvComboClear(0); held_ai = 0;
    puts("PASS Stand still round mode, AI-plan combo: no head in MV_CMB_SS_WAIT -> Stand still again, retried after the gap, never forced");
    // 4g. 12-31: picked while the Training session's own boss stands still in the Idle hold: refused with "set Behavior to Fight normally first" until
    // now, though it worked after Shift + 1. The slot hold takes him over without his AI ever coming on, and the first round starts.
    g_rep_chr[0] = (LONG)ROD; g_rep_id[0] = (LONG)fb->ids[0]; memset(g_cmb, 0, sizeof g_cmb);
    int kb = 0; for (const BossCombo* p = kBossCombos; p != fb; ++p) kb += p->chr == ROD;
    standing = 1; in_slot = 0; assert(Nioh3Training_SetRepeatCombo(ROD, kb) == -2 && !g_cmb[0].on);   // no slot can take him: said, as before
    in_slot = 1; take_calls = lift_calls = restore_calls = 0; forced_n = 0; cur_act = 2;
    assert(Nioh3Training_SetRepeatCombo(ROD, kb) == 3 && g_cmb[0].on && !take_calls);                  // the menu's thread changes no hold
    g_cmb[0].st = 0x3000; PumpR(1);
    assert(take_calls == 1 && !standing && g_cmb[0].ss && lift_calls == 1 && forced_n == 0);           // taken over, this round lifted
    PumpR(MV_CMB_SS_FORCE + 5); assert(forced_n == 1 && forced_id == 0x5607 && take_calls == 1);
    MvComboClear(0); assert(held_ai && !standing); held_ai = 0;                                         // repeat off: he stands still
    puts("PASS a combo picked while he stands still starts directly, he stands still in the gaps and afterwards");
    // 6. user 2026-12-25 16:23-16:24 live: his AI decides plans (AIDEC 20, 72, 13, 8 ...) and the old combo mode refused every non-head action
    // (37840 re-asks in 8 s): each refused plan ran out in rest, he stood idle. Plan-level start: his other attack plans' recast timers are held,
    // so his own weighted pick (skips recast > 0) gives the head plan; picks pass untouched, nothing forced, no re-ask storm.
    {
        plan_on = 1; memset(algo_buf, 0, sizeof algo_buf); memset(rec_buf, 0, sizeof rec_buf);
        const uint64_t rp = (uint64_t)(uintptr_t)rec_buf; memcpy(algo_buf + 0x1520, &rp, 8); algo_buf[0x2080] = 81;
        MvPlanMap* pm = MvPmFor(ROD, 1); assert(pm);
        static const int cand[] = {72, 13, 8, 20}; static const int w[] = {30, 40, 10, 30};
        #define PLANPICK(cands, ws, nc) ({ int b_ = -1, bw_ = 0; for (int k_ = 0; k_ < (nc); ++k_) if (!(rec_buf[(cands)[k_]] > 0.f) && (ws)[k_] > bw_) { bw_ = (ws)[k_]; b_ = (cands)[k_]; } b_; })
        assert(PLANPICK(cand, w, 4) == 13);                                   // stock: his planner gives 0x5208 (plan 13), not the head
        Arm(six); forced_n = 0; cur_act = 2; Ai(1, 2u); GamePick(); Pump(2);   // first pick gives the AI state, the pump holds the plans
        assert(g_cmb[0].planOk && g_cmb[0].headPlan == 20 && strstr(lastlog, "= his plan 20"));
        assert(rec_buf[13] >= MV_PLAN_HOLD_S && rec_buf[72] >= MV_PLAN_HOLD_S && rec_buf[20] == 0.f && rec_buf[8] == 0.f);
        const uint32_t calls0 = selection_calls;
        const int pl = PLANPICK(cand, w, 4); assert(pl == 20);                // his own weighted pick: the head plan
        *(short*)(algo_buf + 0x1436) = (short)pl;
        Ai(1, (uint32_t)pm->act[pl]); assert(GamePick() == 0x55F0 && g_cmb[0].headNative);
        assert(selection_calls - calls0 == 1 && forced_n == 0);               // one game pick, no re-ask, nothing forced
        Pump(2); assert(g_cmb[0].phase == 1 && rec_buf[13] == 0.f && !MvPhAny(&g_cmb[0].hold));  // round plays: every plan free (follow-ups 21 / 22)
        // the rest of his own combo (plans 21 > 22 are his follow-ups)
        Ai(1, 0x55F0u); GamePick(); Pump(1891); Ai(1, 0x55F1u); assert(GamePick() == 0x55F1); Ai(1, 0x55F1u); GamePick();
        Pump(1641); Ai(1, 0x55F2u); assert(GamePick() == 0x55F2); Ai(1, 0x55F2u); GamePick(); Pump(3656); Ai(1, 2u); GamePick(); Pump(40);
        assert(ncombo == 1 && strstr(comboline, "= 3/3 pieces")); ncombo = 0;
        Pump(5); assert(g_cmb[0].phase == 2 && rec_buf[20] >= MV_PLAN_HOLD_S && rec_buf[13] >= MV_PLAN_HOLD_S && rec_buf[8] == 0.f);  // gap: all attack plans wait
        Pump(MvGapEff(0, ROD) + 5); assert(g_cmb[0].phase == 0 && rec_buf[20] == 0.f && rec_buf[13] >= MV_PLAN_HOLD_S);  // next round: head free again
        MvComboClear(0); assert(rec_buf[13] == 0.f && rec_buf[72] == 0.f);  // repeat off: his timers back
        puts("PASS plan-level start: other attack plans wait, his own planner picks the head plan 20, no re-asks / force; free while the round plays");
        // 6b. his tree does not offer the head plan (fire combo A, plan 24): he keeps moving (step plan passes), after MV_CMB_PLAN_WAIT one free
        // decision of his own (he fights normally), then the other plans wait again
        static const int cand2[] = {72, 13, 8}; static const int w2[] = {30, 40, 10};
        memset(rec_buf, 0, sizeof rec_buf);
        ArmF(fa, 0); cur_act = 2; Ai(1, 2u); GamePick(); Pump(2);  // as an AI-plan start (the plan-hold mechanism itself)
        assert(g_cmb[0].headPlan == 24 && rec_buf[13] >= MV_PLAN_HOLD_S);
        int pk = PLANPICK(cand2, w2, 3); assert(pk == 8); Ai(1, 0x3FBu); assert(GamePick() == 0x3FB);  // a step: he moves, never idle
        cur_act = 2; Pump(MV_CMB_PLAN_WAIT + 2); assert(strstr(lastlog, "one free decision") && rec_buf[13] == 0.f);
        pk = PLANPICK(cand2, w2, 3); assert(pk == 13); *(short*)(algo_buf + 0x1436) = (short)pk;
        Ai(1, 0x5208u); assert(GamePick() == 0x5208 && forced_n == 0);     // his own attack passes untouched
        Pump(150); assert(rec_buf[13] >= MV_PLAN_HOLD_S);                    // his decision made: the plans wait again
        MvComboClear(0); plan_on = 0; memset(g_cmb, 0, sizeof g_cmb);
        puts("PASS plan-level start: no head plan offered -> he keeps moving, one free decision after MV_CMB_PLAN_WAIT, then held again; never idle");
    }
    // 5. stopping the repeat clears combo mode
    MvComboClear(0); assert(!g_cmb[0].on);
    puts("combo_mode_test: ok");
    return 0;
}
