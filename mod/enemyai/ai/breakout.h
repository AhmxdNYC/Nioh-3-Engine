// breakout.h - the answer half of [Pressure]: an enemy you keep hitting looks for a way out of your combo (user 2026-12-22: "if there is a brief gap in the players combo ...
// think fighting game logic when one player drops his combo or the other has a slight frame advantage or even neutral").
// Two windows, both only for an enemy that has heat (3+ hits in one string) and was hit within GapMs:
//   STUN    he has just come out of his hit reaction (you left a gap),
//   NEUTRAL he stands free between your swings (he did not flinch, or he did nothing with the first window); one look per swing of yours, never certain.
// Never during a hit reaction, his own attack, a grab, a dodge that is already running, or (humans) while he is out of Ki: a combo with no gap stays a combo.
// What he does depends on your swing: his poke lands first -> poke or dodge; your swing lands first, or its timing is unknown -> dodge; you are not swinging or
// the swing is over -> dodge (StepOutSharePct) or poke. The dodge is his own (dodge_moves_gen.h), the poke a verified starting move (fast_poke_gen.h). After a
// dodge he pokes FollowMs later if you are still swinging at the spot he left (FollowPct).
// Pure part: tests/breakout_test.c.
#ifndef BREAKOUT_H
#define BREAKOUT_H
#include <stdint.h>
enum { BK_NONE = 0, BK_DODGE = 1, BK_POKE = 2 };
enum { BK_P_OPEN = 0, BK_P_SWING = 1, BK_P_BLIND = 2, BK_P_AFTER = 3 };   // the player: not attacking / hit still to come / attacking, timing unknown or hitting now / past his hit
enum { BK_ACTIVE = 8, BK_MARGIN = 3 };   // frames the hit is assumed to stay out; frames a poke must be ahead
static inline int BkPlayerAttacks(int mo) { return (mo >= 2000 && mo < 5000 && mo % 1000 >= 100) || (mo >= 5000 && mo < 9000); }   // stance attacks, martial arts / skills
static inline int BkPhase(int attacks, int fh, float frame, int* left) {
    *left = -1; if (!attacks) return BK_P_OPEN; if (fh < 0 || frame < 0) return BK_P_BLIND;
    if (frame < (float)fh) { *left = fh - (int)frame; return BK_P_SWING; }
    return frame > (float)(fh + BK_ACTIVE) ? BK_P_AFTER : BK_P_BLIND;
}
// pokeFh = first hit frame of the poke he has for this distance (-1 none)
static inline int BkPick(int phase, int left, int pokeFh, int hasDodge, int roll, int dodgePct) {
    const int poke = pokeFh >= 0, wins = poke && (phase == BK_P_OPEN || phase == BK_P_AFTER || (phase == BK_P_SWING && pokeFh + BK_MARGIN <= left));
    if (wins && (!hasDodge || roll >= dodgePct)) return BK_POKE;
    return hasDodge ? BK_DODGE : BK_NONE;   // no dodge and the poke would lose: he waits for a better gap
}
// may the NEUTRAL window use this animation: standing, walking, holding guard. Not 1000-1999 (attacks in the yokai files), dodges (x20-x23, 80-93), attacks, reactions
static inline int BkNeutralMotion(int mo) {
    if (mo < 0) return 0;
    if (mo < 80) return !(mo >= 20 && mo <= 23);
    if (mo < 2000 || mo >= 5000) return 0;
    const int c = mo % 1000; return c <= 62 && !(c >= 20 && c <= 23);
}
static inline int BkDodgeMotion(int mo) { return (mo >= 80 && mo <= 93) || (mo >= 1080 && mo <= 1083) || (mo >= 1090 && mo <= 1098) || (mo >= 2000 && mo < 5000 && mo % 1000 >= 20 && mo % 1000 <= 23); }
#ifndef RX_PURE_ONLY
static int g_bk_neutral = 1, g_bk_ncd = 2500, g_bk_fpct = 60, g_bk_fms = 250;
static struct { uint32_t act; float frame; int attacks, fh; uint32_t swing; } g_bk_p;   // the player's current move; swing counts its starts
static struct { uint64_t chr; uint64_t t, folT, outT; uint32_t swing, id; int kind, f; uint64_t stunT; } g_bk[PR_N];   // same index as g_pr
static volatile LONG g_bk_nfol, g_bk_nout, g_bk_nhit;
static void BkLoadIni(const char* ini) {
    g_bk_neutral = GetPrivateProfileIntA("Pressure", "NeutralEscape", 1, ini) != 0; g_bk_ncd = EcClamp((int)GetPrivateProfileIntA("Pressure", "NeutralCdMs", 2500, ini), 0, 30000);
    g_bk_fpct = EcClamp((int)GetPrivateProfileIntA("Pressure", "FollowPokePct", 60, ini), 0, 100); g_bk_fms = EcClamp((int)GetPrivateProfileIntA("Pressure", "FollowPokeMs", 250, ini), 100, 1000);
    memset(&g_bk_p, 0, sizeof g_bk_p); g_bk_p.act = 0xFFFFFFFFu; memset(g_bk, 0, sizeof g_bk);
    Log("PRESSURE escape: own dodge or verified fast poke, picked by your swing's timing; between swings %d (cooldown %d ms); poke after the dodge %d%% (%d ms later, only while you still swing)", g_bk_neutral, g_bk_ncd, g_bk_fpct, g_bk_fms);
}
static void BkPlayerTick(uint64_t me, DWORD now32) {
    const uint64_t pc = RxCtrl(me); if (!pc) return; const uint32_t a = ActIdOf(pc); float fr = -1; RxRdF(pc + 0x78, &fr);
    if (a != 0xFFFFFFFFu && (a != g_bk_p.act || fr + 2 < g_bk_p.frame)) {   // a new move, or the same one from the start
        const uint64_t row = RxRow(pc); uint16_t mo = 0; if (row) RxRd16(row + 0x20, &mo);
        const int fx = row ? RxFileOf(me, row, now32) : -1; const uint32_t file = fx >= 0 ? kRxFileKey[fx] : 0; int fh = file ? DaFirstHitM(file, a, mo) : -1;
        if (fh < 0 && file != g_da_pfile) fh = DaFirstHitM(g_da_pfile, a, mo);
        g_bk_p.act = a; g_bk_p.fh = fh; g_bk_p.attacks = fh >= 0 || BkPlayerAttacks(mo); ++g_bk_p.swing;
    }
    g_bk_p.frame = fr;
}
// one look at enemy k of g_pr: 1 = he answered, 0 = no, -1 = his own move table is not back yet (coming out of a hit he is on the shared reaction set for a moment)
static int BkTry(int k, uint64_t me, uint64_t now, int fromStun) {
    static const char* const ph[4] = { "you are not swinging", "your hit is still coming", "your swing's timing is unknown or it is hitting", "your swing is past its hit" };
    const uint64_t c = g_pr[k].chr; const DWORD now32 = (DWORD)now; const int heat = g_pr[k].s.heat;
    const uint64_t ctrl = RxCtrl(c), row = RxRow(ctrl); if (!ctrl || !row) return 0;
    const int f = RxFileOf(c, row, now32), d = RxDist(c, me);
    if (f < 0 || f >= RX_NFILES || d < 0 || d > g_pr_reach || RxHandsOffFile(f)) return 0;
    { uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) return 0; }   // dying
    if (kSqFlags[f] & SQF_HUMAN) { const float ki = PrKi(c); if (ki >= 0.0f && ki < 1.0f) return 0; }   // out of Ki: your reward, no way out
    const uint32_t dod = RpnDodgePick(c, f, RxRand(&g_pr_rng)); uint32_t pok = RpnFastPoke(c, f, d); int pfh = pok ? RpnFpFrame(kRxFileKey[f], pok) : -1;
    if (!dod && !pok && kDmOff[f + 1] > kDmOff[f]) return -1;
    if (pok && g_rx_slot && !g_rx_slot(c, pok, 0)) { pok = 0; pfh = -1; }   // enough of them swing already: he gets out of the way instead
    InterlockedIncrement(&g_pr_n_opp);
    const int guar = fromStun && g_pr_guar > 0 && heat >= g_pr_guar; const int cd = !fromStun ? g_bk_ncd : guar && g_pr_guarcd < g_pr_cd ? g_pr_guarcd : g_pr_cd;
    if (g_pr[k].cdT && now - g_pr[k].cdT < (uint64_t)cd) return 0;
    if (!guar && (int)(RxRand(&g_pr_rng) % 100u) >= PrChance(heat, g_pr_esc0, g_pr_esc, 95)) return 0;
    if (FrcOwned(c, FRC_PRI_PRESSURE, now32)) { PrLog("enemy %p heat %d: skipped (deflect/punish/squad already owns this enemy)", (void*)c, heat); return 0; }
    int left = -1; const int phase = BkPhase(g_bk_p.attacks, g_bk_p.fh, g_bk_p.frame, &left);
    const int what = BkPick(phase, left, pfh, dod != 0, (int)(RxRand(&g_pr_rng) % 100u), g_pr_escshare);
    if (what == BK_NONE) { InterlockedIncrement(&g_pr_n_none); PrLog("enemy %p heat %d at %d cm: no way out (file %08X: no dodge, poke %d frames; %s)", (void*)c, heat, d, kRxFileKey[f], pfh, ph[phase]); return 0; }
    const uint32_t id = what == BK_POKE ? pok : dod; float pp[4];
    if (what == BK_POKE && PlayerPos(pp)) FkTurnTo(c, pp[0], pp[2]);
    const int ok = PrForceId(c, id); g_pr[k].cdT = now;
    if (ok) { FrcClaim(c, FRC_PRI_PRESSURE, now32); g_bk[k].t = now; g_bk[k].outT = now + 700; g_bk[k].folT = what == BK_DODGE ? now + (uint64_t)g_bk_fms : 0; g_bk[k].id = id; g_bk[k].kind = what; g_bk[k].f = f; }
    InterlockedIncrement(what == BK_DODGE ? &g_pr_n_esc : &g_pr_n_rev);
    PrLog("enemy %p heat %d at %d cm, %s: %s 0x%X (motion %d) from file %08X; %s, %d frames left, poke needs %d%s", (void*)c, heat, d, fromStun ? "out of hit-stun" : "between your swings", what == BK_DODGE ? "DODGE OUT" : "REVERSAL", id,
        RpnOwnMotion(c, id), kRxFileKey[f], ph[phase], left, pfh, ok ? "" : " FAULTED");
    return ok;
}
// the poke after the dodge, then what came of it
static void BkFollow(int k, uint64_t me, uint64_t now) {
    const uint64_t c = g_bk[k].chr; const DWORD now32 = (DWORD)now; const int hit = g_pr[k].s.lastHit > g_bk[k].t;
    if (g_bk[k].folT && now >= g_bk[k].folT) {
        g_bk[k].folT = 0; const int d = RxDist(c, me);
        if (!hit && RxStateOf(c, now32) != RX_ST_REACT && g_bk_p.attacks && d >= 0 && d <= g_rpn_prange && (int)(RxRand(&g_pr_rng) % 100u) < g_bk_fpct && !FrcOwned(c, FRC_PRI_SQUAD, now32)) {
            const uint32_t pok = RpnFastPoke(c, g_bk[k].f, d); float pp[4];
            if (pok && (!g_rx_slot || g_rx_slot(c, pok, 0))) { if (PlayerPos(pp)) FkTurnTo(c, pp[0], pp[2]); if (PrForceId(c, pok)) { FrcClaim(c, FRC_PRI_PRESSURE, now32); InterlockedIncrement(&g_bk_nfol);
                PrLog("enemy %p dodged, you are still swinging: poke 0x%X at %d cm (first hit frame %d)", (void*)c, pok, d, RpnFpFrame(kRxFileKey[g_bk[k].f], pok)); } }
        }
    }
    if (g_bk[k].outT && now >= g_bk[k].outT) {
        g_bk[k].outT = 0; InterlockedIncrement(hit ? &g_bk_nhit : &g_bk_nout);
        PrLog("escape result: enemy %p %s 0x%X -> %s (this session: %ld clean, %ld hit)", (void*)c, g_bk[k].kind == BK_DODGE ? "dodge" : "poke", g_bk[k].id, hit ? "hit again within 0.7 s" : "clean", (long)g_bk_nout, (long)g_bk_nhit);
    }
}
// called by PrTick for every enemy with heat; stunEnd = he left his hit reaction on this tick
static void BkEnemy(int k, uint64_t me, uint64_t now, int react, int stunEnd) {
    if (g_bk[k].chr != g_pr[k].chr) { memset(&g_bk[k], 0, sizeof g_bk[k]); g_bk[k].chr = g_pr[k].chr; g_bk[k].swing = g_bk_p.swing; }
    BkFollow(k, me, now);
    if (stunEnd) g_bk[k].stunT = now; else if (react) g_bk[k].stunT = 0;
    stunEnd = g_bk[k].stunT && now - g_bk[k].stunT <= 400;   // the first window stays open until he has been looked at once
    if (react || g_pr[k].s.heat <= 0 || now - g_pr[k].s.lastHit > (uint64_t)g_pr_c.gap + 400) return;
    const int fresh = g_bk[k].swing != g_bk_p.swing; if (!stunEnd && (!fresh || !g_bk_neutral || !g_bk_p.attacks)) return;
    const uint64_t row = RxRow(RxCtrl(g_pr[k].chr)); uint16_t mo = 0; if (!row || !RxRd16(row + 0x20, &mo)) return;
    if (BkDodgeMotion(mo) || RxStateOf(g_pr[k].chr, (DWORD)now) == RX_ST_BUSY || (!stunEnd && !BkNeutralMotion(mo))) return;   // his own dodge or attack is under way: leave him
    if (BkTry(k, me, now, stunEnd) < 0 && stunEnd) return;   // look again next tick
    g_bk[k].swing = g_bk_p.swing; g_bk[k].stunT = 0;
}
#endif
#endif
