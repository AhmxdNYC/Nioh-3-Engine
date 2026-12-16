// pressure.h - [Pressure]: combo pressure, the game's answer to martial-arts spam (user 2026-12-04).
// The longer you string hits on ONE enemy (human bosses included) the 'hotter' it gets. Heat escalates with the hits of the current string and
// decays slowly, so strings that follow each other keep the heat up. A hot enemy
//   1. is faster to attack      (its GroupAI countdown runs x(100 + AggPerHeat * heat)%, capped at AggMax; this enemy only),
//   2. gets out of trouble      (the moment it leaves its hit reaction while you are late / dropped the string: a forced step-out
//                                (its own dodge / stance step, cancel data of rule 15b / 16) or a quick reversal poke),
//   3. raises every punish / squad-rule chance by BonusPerHeat points for as long as it is hot (global, so the whole squad reads it).
// 'Advantage frames' = the enemy is actionable again (no longer in a hit reaction) while heat > 0 and the last hit was < GapMs ago:
// any gap in your string, however small, is the window it uses. A string that never leaves a gap never gives it one, so spam
// itself is not punished directly: it makes the enemy faster, and the first drop is paid for.
// Source of hits: the HP-damage hook (HpDmgHookInstall, attacker = the player, victim = a live enemy), the same hit apply the style meter reads.
// Everything off by default ([Pressure] Enable = 0). Pure part: tests/pressure_test.c.
#ifndef PRESSURE_H
#define PRESSURE_H
#include <stdint.h>
#include <string.h>
#include "force_lock.h"   // FrcOwned/FrcClaim - shared priority lock vs deflect/punish/squad (2026-12-07)
// ---- pure ----
typedef struct { int hits, heat; uint64_t lastHit, heatT; } PrState;
typedef struct { int gap, start, step, maxHeat, decayMs, hold; } PrCfg;   // gap = string gap (new string after it); hold = heat is kept this long after the last hit, then falls 1 per decayMs
// one hit of the player on this enemy
static void PrHitPure(PrState* s, const PrCfg* c, uint64_t now) {
    if (s->hits && now - s->lastHit > (uint64_t)c->gap) s->hits = 0;   // a new string
    s->hits++; s->lastHit = now;
    int h = s->hits >= c->start ? 1 + (s->hits - c->start) / (c->step > 0 ? c->step : 1) : 0;
    if (h > c->maxHeat) h = c->maxHeat;
    if (h > s->heat) { s->heat = h; s->heatT = now; }
    else if (s->heat) s->heatT = now;   // a hit keeps the heat fresh
}
// time passes: heat drops by 1 every decayMs after the enemy has not been hit for hold ms (default 5000)
static void PrDecayPure(PrState* s, const PrCfg* c, uint64_t now) {
    if (!s->heat) return;
    if (now - s->lastHit <= (uint64_t)(c->hold > c->gap ? c->hold : c->gap)) return;
    if (now - s->heatT >= (uint64_t)c->decayMs) { s->heat--; s->heatT = now; if (!s->heat) s->hits = 0; }
}
static int PrAggPct(int heat, int perHeat, int maxPct) { int p = 100 + heat * perHeat; return p > maxPct ? maxPct : p < 25 ? 25 : p; }
static int PrStagPct(int heat, int cutPer, int minPct) { int p = 100 - heat * cutPer; if (minPct < 10) minPct = 10; return p < minPct ? minPct : p > 100 ? 100 : p; }   // 2026-12-15 heat extra: percent of GroupAI StaggerMs left at this heat (100 = none)
static int PrChance(int heat, int base, int perHeat, int cap) { if (heat <= 0) return 0; int p = base + heat * perHeat; return p > cap ? cap : p < 0 ? 0 : p; }
static int PrBonusPts(int heat, int perHeat, int cap) { int p = heat * perHeat; return p > cap ? cap : p < 0 ? 0 : p; }
// move trace (deflect research, 2026-12-04 eve): while 'pr hitlog 1' is on, one log line each time a character's move changes. Enemies only
// within maxCm of the player; the player always. A deflect that does 0 damage never reaches the HP hook, so the trace is what shows it.
static int PrTraceWant(int dist, int maxCm, uint32_t last, uint32_t act) { return act != 0xFFFFFFFFu && act != last && dist >= 0 && dist <= maxCm; }
// slot for a character in a small trace table: the same chr, else a free slot, else the one not seen for longest (lastSeen[])
static int PrTraceSlot(const uint64_t* chr, const uint64_t* lastSeen, int n, uint64_t c) {
    int fr = -1, old = 0;
    for (int i = 0; i < n; ++i) { if (chr[i] == c) return i; if (!chr[i] && fr < 0) fr = i; if (lastSeen[i] < lastSeen[old]) old = i; }
    return fr >= 0 ? fr : old;
}
#ifndef RX_PURE_ONLY
// ---- game side ----
static int g_pr_on = 0, g_pr_boss = 1, g_pr_log = 0, g_pr_hitlog = 0;
static PrCfg g_pr_c = {2500, 3, 2, 6, 1800, 5000};
static int g_pr_agg = 25, g_pr_aggmax = 300, g_pr_esc0 = 15, g_pr_esc = 12, g_pr_escshare = 60, g_pr_cd = 3500, g_pr_bpt = 3, g_pr_bcap = 25, g_pr_reach = 1500;
enum { PR_N = 48 };
static struct { uint64_t chr; PrState s; int wasReact; uint64_t cdT, seenT; int n, hot; } g_pr[PR_N];
static uint32_t g_pr_rng; static int g_pr_nlog, g_pr_nhit, g_pr_ntr, g_pr_tracecm = 500;
enum { PR_TN = 16 };
static uint64_t g_pr_tr_chr[PR_TN], g_pr_tr_seen[PR_TN], g_pr_tr_t[PR_TN]; static uint32_t g_pr_tr_act[PR_TN]; static uint32_t g_pr_tr_pact = 0xFFFFFFFFu; static uint64_t g_pr_tr_pt;
static void PrTraceReset(void) { memset(g_pr_tr_chr, 0, sizeof g_pr_tr_chr); memset(g_pr_tr_seen, 0, sizeof g_pr_tr_seen); memset(g_pr_tr_t, 0, sizeof g_pr_tr_t); memset(g_pr_tr_act, 0xFF, sizeof g_pr_tr_act); g_pr_tr_pact = 0xFFFFFFFFu; g_pr_tr_pt = 0; g_pr_ntr = 0; } static volatile LONG g_pr_n_hits, g_pr_n_opp, g_pr_n_esc, g_pr_n_rev, g_pr_n_none;
static void PrLog(const char* fmt, ...) { if (!g_pr_log || g_pr_nlog >= 1500) return; ++g_pr_nlog; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("PRESSURE %s", m); }
static int PrSlot(uint64_t chr, uint64_t now) {
    int fr = -1, old = 0;
    for (int i = 0; i < PR_N; ++i) { if (g_pr[i].chr == chr) { g_pr[i].seenT = now; return i; } if (!g_pr[i].chr && fr < 0) fr = i; if (g_pr[i].seenT < g_pr[old].seenT) old = i; }
    const int k = fr >= 0 ? fr : old; memset(&g_pr[k], 0, sizeof g_pr[k]); g_pr[k].chr = chr; g_pr[k].seenT = now; return k;
}
static int PrSlotFind(uint64_t chr) { for (int i = 0; i < PR_N; ++i) if (g_pr[i].chr == chr) return i; return -1; }
static int g_pr_capheat = 3, g_pr_capplus = 1, g_pr_guar = 4, g_pr_guarcd = 1200;   // 2026-12-07 heat extras: +CapPlus attackers at heat >= CapHeat; a step-out/reversal is certain at heat >= GuaranteeHeat (cooldown GuaranteeCdMs)
static int g_pr_grp = 1, g_pr_grpcm = 1200, g_pr_grpheat; static volatile LONG g_pr_n_grp;   // 2026-12-07 group-wide heat: every engaged enemy near you uses the highest heat of the fight (the one you hit is in hit-stun and cannot attack)
static int g_pr_stagcut = 0, g_pr_stagmin = 40, g_pr_kihot = 0, g_pr_kihotmax = 40;   // 2026-12-15 [Pressure] StaggerCutPerHeat / StaggerMinPct (shorter stagger while hot), KiRegenPerHeat / KiRegenHotMax (extra human Ki regen while hot)
static int g_pr_baseheat = 0;   // 2026-12-08 [Pressure] BaseHeat: a floor under every enemy's heat, with or without a hit yet - "heat level N is the default for everyone", not something you have to earn by stringing hits. Only moves the aggression% (PrAggFor) and the group-wide chance bonus / cap bump (PrTick's maxHeat); it does NOT make an untouched enemy do a step-out/reversal (PrOpportunity only fires for an enemy that was actually hit and just left a hit reaction - there is no such moment for one that was never hit).
static int PrSkip(uint64_t c, DWORD now32);
static int TpAggNow(void);   // tempo.h (2026-12-13): lull breaker + passivity punisher extra attack-speed percent
static int ReAggNow(void);   // repeat_esc.h (2026-12-12): extra attack-speed percent while the player repeats himself
static int PrFightHeat(void) { int h = g_pr_grpheat; if (h < g_pr_baseheat) h = g_pr_baseheat; return h; }
static int PrStagNow(void) { return g_pr_on && g_pr_stagcut > 0 ? PrStagPct(PrFightHeat(), g_pr_stagcut, g_pr_stagmin) : 100; }   // GroupAI stagger percent from the fight's heat
static int PrKiHotNow(void) { return g_pr_on && g_pr_kihot > 0 ? PrBonusPts(PrFightHeat(), g_pr_kihot, g_pr_kihotmax) : 0; }   // extra KiRegen percent points while hot
static int PrAggFor(uint64_t chr) {   // GroupAI countdown percent for this enemy (100 = none)
    if (!g_pr_on) return 100;
    const int i = PrSlotFind(chr); int heat = i >= 0 ? g_pr[i].s.heat : 0;
    if (g_pr_grp && g_pr_grpheat > heat) {
        const uint64_t me = PlayerChar(); const int d = me ? RxDist(chr, me) : -1;
        if (d >= 0 && d <= g_pr_grpcm && RxAliveEnemy(chr, me) && !PrSkip(chr, GetTickCount())) { heat = g_pr_grpheat; InterlockedIncrement(&g_pr_n_grp); }
    }
    if (heat < g_pr_baseheat) heat = g_pr_baseheat;
    int pct = heat <= 0 ? 100 : PrAggPct(heat, g_pr_agg, g_pr_aggmax);
    const int re = ReAggNow() + TpAggNow();   // repetition escalation: engaged enemies only, same eligibility as the group heat, never above AggMax
    if (re > 0) { const uint64_t me = PlayerChar(); const int d = me ? RxDist(chr, me) : -1;
        if (d >= 0 && d <= g_pr_grpcm && RxAliveEnemy(chr, me) && !PrSkip(chr, GetTickCount())) { pct += re; if (pct > g_pr_aggmax) pct = g_pr_aggmax; } }
    return pct;
}
// victim of a hit apply: the live character whose HP struct ([chr+0x3A0] + 0x38) is hp
static __attribute__((noinline)) uint64_t PrVictim(uint64_t hp) {
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { uint64_t st = 0; if (Rd64(list[i] + 0x3A0, &st) && st && st + 0x38 == hp) return list[i]; }
    return 0;
}
static int PrSkip(uint64_t c, DWORD now32) {   // never-touch yokai and yokai boss fights are out; human bosses in when [Pressure] Bosses = 1
    const uint64_t ctrl = RxCtrl(c), row = RxRow(ctrl); if (!ctrl || !row) return 1;
    const int f = RxFileOf(c, row, now32), ex = RxExcl(f);
    if (ex == RX_EX_NEVER) return 1;
    if (ex == RX_EX_BOSS && RxHasBossBar(c)) return 1;
    if (!g_pr_boss && RxHasBossBar(c)) return 1;
    return 0;
}
static float PrKi(uint64_t c) { uint64_t st = 0; float k = -1.0f; if (c && Rd64(c + 0x3A0, &st) && st) RxRdF(st + 0xAC, &k); return k; }   // Ki = [chr+0x3A0]+0xAC (frame meter read)
static const char* PrKind(uint16_t mo) { int dir = -1; const int k = SqMotionKind(mo, &dir); return k == SQ_MK_GUARD ? "GUARD" : k == SQ_MK_DODGE ? "dodge" : mo >= RX_REACT_MOTION ? "reaction" : "other"; }
// the move trace itself (game thread, from PrTick; every ~15 ms; at most 6000 lines per 'pr hitlog 1')
static __attribute__((noinline)) void PrTrace(void) {
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 15) return; last = now;
    if (g_pr_ntr >= 6000) return;
    const uint64_t me = PlayerChar(); if (!me) return;
    const DWORD now32 = (DWORD)now;
    const uint64_t pc = RxCtrl(me);
    if (pc) {
        const uint32_t a = ActIdOf(pc);
        if (PrTraceWant(0, 0, g_pr_tr_pact, a)) {
            uint16_t mo = 0; const uint64_t row = RxRow(pc); if (row) RxRd16(row + 0x20, &mo);
            ++g_pr_ntr; Log("PRESSURE trace: PLAYER act 0x%X -> 0x%X motion %u (%s) prev ran %llu ms | Ki %.0f", g_pr_tr_pact, a, mo, PrKind(mo), g_pr_tr_pt ? (unsigned long long)(now - g_pr_tr_pt) : 0ull, PrKi(me));
            g_pr_tr_pact = a; g_pr_tr_pt = now;
        }
    }
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue;
        const int d = RxDist(c, me); if (d < 0 || d > g_pr_tracecm) continue;
        const uint64_t ctrl = RxCtrl(c), row = RxRow(ctrl); uint16_t id = 0, mo = 0;
        if (!ctrl || !row || !RxRd16(row + 0x0C, &id)) continue;
        RxRd16(row + 0x20, &mo);
        const int k = PrTraceSlot(g_pr_tr_chr, g_pr_tr_seen, PR_TN, c);
        if (g_pr_tr_chr[k] != c) { g_pr_tr_chr[k] = c; g_pr_tr_act[k] = 0xFFFFFFFFu; g_pr_tr_t[k] = 0; }
        g_pr_tr_seen[k] = now;
        if (!PrTraceWant(d, g_pr_tracecm, g_pr_tr_act[k], id)) continue;
        const int f = RxFileOf(c, row, now32);
        ++g_pr_ntr; Log("PRESSURE trace: enemy %p file %08X act 0x%X -> 0x%X motion %u (%s) at %d cm, prev ran %llu ms | enemy Ki %.0f, player act 0x%X Ki %.0f",
            (void*)c, f >= 0 ? kRxFileKey[f] : 0, g_pr_tr_act[k], id, mo, PrKind(mo), d, g_pr_tr_t[k] ? (unsigned long long)(now - g_pr_tr_t[k]) : 0ull, PrKi(c), g_pr_tr_pact, PrKi(me));
        g_pr_tr_act[k] = id; g_pr_tr_t[k] = now;
    }
}
// called from NfHpDamage (game thread, every HP change). raw = damage before our own scaling.
static __attribute__((noinline)) void PrOnHit(uint64_t hp, int raw, uint64_t hit) {
    if ((!g_pr_on && !g_pr_hitlog) || raw < 0 || (raw == 0 && !g_pr_hitlog) || !hp || !hit || !g_pst_atk_ok) return;   // raw 0 only for the hit log (a nullified hit, if the game sends one)
    const uint64_t me = PlayerChar(); if (!me) return;
    uint64_t atk = 0; __try { atk = ((uint64_t (*)(uint64_t))(B + Grva(0x325F40)))(hit); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (atk != me) return;
    const uint64_t v = PrVictim(hp); if (!v || v == me) return;
    const uint64_t now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    if (g_pr_hitlog && g_pr_nhit < 2000) {   // data for 'can human enemies deflect': what was the enemy doing when the hit landed (log only)
        const uint64_t row = RxRow(RxCtrl(v)); uint16_t mo = 0, id = 0; if (row) { RxRd16(row + 0x20, &mo); RxRd16(row + 0x0C, &id); }
        int dir = -1; const char* k = SqMotionKind(mo, &dir) == SQ_MK_GUARD ? "GUARD" : SqMotionKind(mo, &dir) == SQ_MK_DODGE ? "dodge" : mo >= RX_REACT_MOTION ? "reaction" : "other";
        ++g_pr_nhit; Log("PRESSURE hitlog: enemy %p file %08X act 0x%X motion %u (%s) dmg %d%s | enemy Ki %.0f, player Ki %.0f", (void*)v, RxFileOf(v, row, now32) >= 0 ? kRxFileKey[RxFileOf(v, row, now32)] : 0, id, mo, k, raw, raw == 0 ? " NULLIFIED" : "", PrKi(v), PrKi(me));
    }
    if (!g_pr_on || raw <= 0 || PrSkip(v, now32)) return;
    const int k = PrSlot(v, now); const int before = g_pr[k].s.heat;
    PrHitPure(&g_pr[k].s, &g_pr_c, now); ++g_pr[k].n; InterlockedIncrement(&g_pr_n_hits);
    if (g_pr[k].s.heat != before) PrLog("enemy %p: %d hits in this string, heat %d -> %d (aggression x%d%%)", (void*)v, g_pr[k].s.hits, before, g_pr[k].s.heat, PrAggPct(g_pr[k].s.heat, g_pr_agg, g_pr_aggmax));
}
static __attribute__((noinline)) int PrForceId(uint64_t c, uint32_t id) {
    const uint64_t ctrl = RxCtrl(c); if (!ctrl || !id) return 0;
    int ok = 1; MV_PREFORCE(ctrl);
    __try { MV_FORCE(ctrl, id); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    return ok;
}
// the enemy is actionable while the string has a hole: step out or hit back
static void PrOpportunity(int k, uint64_t me, uint64_t now) {
    const uint64_t c = g_pr[k].chr; const DWORD now32 = (DWORD)now; const int heat = g_pr[k].s.heat;
    InterlockedIncrement(&g_pr_n_opp);
    const int guar = g_pr_guar > 0 && heat >= g_pr_guar;
    if (g_pr[k].cdT && now - g_pr[k].cdT < (uint64_t)(guar && g_pr_guarcd < g_pr_cd ? g_pr_guarcd : g_pr_cd)) return;
    if ((int)(RxRand(&g_pr_rng) % 100u) >= PrChance(heat, g_pr_esc0, g_pr_esc, 95) && !guar) return;
    const uint64_t ctrl = RxCtrl(c), row = RxRow(ctrl); if (!ctrl || !row) return;
    if (FrcOwned(c, FRC_PRI_PRESSURE, now32)) { PrLog("enemy %p heat %d: skipped (deflect/punish/squad already owns this enemy)", (void*)c, heat); return; }
    const int f = RxFileOf(c, row, now32), d = RxDist(c, me);
    if (d < 0 || d > g_pr_reach) return;
    uint32_t id = 0; int esc = (int)(RxRand(&g_pr_rng) % 100u) < g_pr_escshare;
    for (int pass = 0; pass < 2 && !id; ++pass, esc = !esc) {
        if (esc) id = SqCancelPick(f, RxRand(&g_pr_rng));
        else { int why = 0; id = RxChooseMove(&g_rx_lt, f, d, g_rx_reach, g_rx_tol, &g_pr_rng, &why); }
        if (!id) continue;
        const int ok = PrForceId(c, id); g_pr[k].cdT = now;
        if (ok) FrcClaim(c, FRC_PRI_PRESSURE, now32);
        InterlockedIncrement(esc ? &g_pr_n_esc : &g_pr_n_rev);
        PrLog("enemy %p heat %d at %d cm: %s 0x%X from file %08X%s", (void*)c, heat, d, esc ? "STEP OUT" : "REVERSAL", id, f >= 0 ? kRxFileKey[f] : 0, ok ? "" : " FAULTED");
        return;
    }
    InterlockedIncrement(&g_pr_n_none); PrLog("enemy %p heat %d at %d cm: no step-out / reversal move in file %08X", (void*)c, heat, d, f >= 0 ? kRxFileKey[f] : 0);
}
static void PrTick(void) {
    if (g_pr_hitlog) PrTrace();   // deflect research: move trace while the hit log is on (independent of Enable)
    if (!g_pr_on) { g_pr_bonus = 0; InterlockedExchange(&g_ga_heat_cap, 0); return; }
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 40) return; last = now;
    if (!g_pr_rng) g_pr_rng = (uint32_t)now ^ 0x51ED270Bu;
    const uint64_t me = PlayerChar(); if (!me) return;
    const DWORD now32 = (DWORD)now; int maxHeat = 0;
    for (int i = 0; i < PR_N; ++i) {
        if (!g_pr[i].chr) continue;
        const uint64_t c = g_pr[i].chr;
        if (!RxAliveEnemy(c, me) || now - g_pr[i].seenT > 60000) { memset(&g_pr[i], 0, sizeof g_pr[i]); continue; }
        PrDecayPure(&g_pr[i].s, &g_pr_c, now);
        const int react = RxStateOf(c, now32) == RX_ST_REACT;
        if (g_pr[i].wasReact && !react && g_pr[i].s.heat > 0 && now - g_pr[i].s.lastHit <= (uint64_t)g_pr_c.gap + 400) PrOpportunity(i, me, now);
        g_pr[i].wasReact = react;
        const int d = RxDist(c, me); if (d >= 0 && d <= 1500 && g_pr[i].s.heat > maxHeat) maxHeat = g_pr[i].s.heat;
    }
    if (maxHeat < g_pr_baseheat) maxHeat = g_pr_baseheat;
    g_pr_grpheat = maxHeat;
    InterlockedExchange(&g_ga_heat_cap, g_pr_capheat > 0 && maxHeat >= g_pr_capheat ? g_pr_capplus : 0);
    g_pr_bonus = PrBonusPts(maxHeat, g_pr_bpt, g_pr_bcap);
}
static void PrApply(void) { g_ga_pr_pct = PrAggFor; g_ga_pr_stag = PrStagNow; g_kr_hot_pct = PrKiHotNow; g_ga_pr_on = g_pr_on && g_pr_agg > 0; if (g_pr_on) { HpDmgHookInstall("combo pressure"); if (g_ga_pr_on && g_ga_enable) GaInstallTick(); } else g_pr_bonus = 0; }
static void PrLoadIni(const char* ini) {
    g_pr_on = GetPrivateProfileIntA("Pressure", "Enable", 0, ini) != 0;
    g_pr_boss = GetPrivateProfileIntA("Pressure", "Bosses", 1, ini) != 0;
    g_pr_log = GetPrivateProfileIntA("Pressure", "Log", 1, ini) != 0;
    g_pr_c.gap = (int)GetPrivateProfileIntA("Pressure", "GapMs", 2500, ini); g_pr_c.start = (int)GetPrivateProfileIntA("Pressure", "StartHits", 3, ini);
    g_pr_c.step = (int)GetPrivateProfileIntA("Pressure", "HitsPerHeat", 2, ini); g_pr_c.maxHeat = (int)GetPrivateProfileIntA("Pressure", "MaxHeat", 6, ini);
    g_pr_c.decayMs = (int)GetPrivateProfileIntA("Pressure", "DecayMs", 1800, ini); g_pr_c.hold = (int)GetPrivateProfileIntA("Pressure", "HoldMs", 5000, ini);
    g_pr_agg = (int)GetPrivateProfileIntA("Pressure", "AggPerHeat", 25, ini); g_pr_aggmax = (int)GetPrivateProfileIntA("Pressure", "AggMax", 300, ini);
    g_pr_esc0 = (int)GetPrivateProfileIntA("Pressure", "EscapeBasePct", 15, ini); g_pr_esc = (int)GetPrivateProfileIntA("Pressure", "EscapePerHeat", 12, ini);
    g_pr_escshare = (int)GetPrivateProfileIntA("Pressure", "StepOutSharePct", 60, ini); g_pr_cd = (int)GetPrivateProfileIntA("Pressure", "EscapeCooldownMs", 3500, ini);
    g_pr_bpt = (int)GetPrivateProfileIntA("Pressure", "ChanceBonusPerHeat", 3, ini); g_pr_bcap = (int)GetPrivateProfileIntA("Pressure", "ChanceBonusMax", 25, ini);
    g_pr_reach = (int)GetPrivateProfileIntA("Pressure", "ReachCm", 1500, ini) ;
    g_pr_capheat = (int)GetPrivateProfileIntA("Pressure", "CapHeat", 3, ini); g_pr_capplus = (int)GetPrivateProfileIntA("Pressure", "CapPlus", 1, ini); if (g_pr_capplus < 0) g_pr_capplus = 0; if (g_pr_capplus > 2) g_pr_capplus = 2;
    g_pr_guar = (int)GetPrivateProfileIntA("Pressure", "GuaranteeHeat", 4, ini); g_pr_guarcd = (int)GetPrivateProfileIntA("Pressure", "GuaranteeCdMs", 1200, ini); if (g_pr_guarcd < 0) g_pr_guarcd = 0;
    g_pr_grp = GetPrivateProfileIntA("Pressure", "GroupHeat", 1, ini) != 0; g_pr_grpcm = (int)GetPrivateProfileIntA("Pressure", "GroupHeatCm", 1200, ini); if (g_pr_grpcm < 300) g_pr_grpcm = 300;
    g_pr_baseheat = (int)GetPrivateProfileIntA("Pressure", "BaseHeat", 0, ini);
    g_pr_stagcut = EcClamp((int)GetPrivateProfileIntA("Pressure", "StaggerCutPerHeat", 0, ini), 0, 20); g_pr_stagmin = EcClamp((int)GetPrivateProfileIntA("Pressure", "StaggerMinPct", 40, ini), 10, 100);
    g_pr_kihot = EcClamp((int)GetPrivateProfileIntA("Pressure", "KiRegenPerHeat", 0, ini), 0, 30); g_pr_kihotmax = EcClamp((int)GetPrivateProfileIntA("Pressure", "KiRegenHotMax", 40, ini), 0, 150);
    Log("PRESSURE heat extras: stagger -%d%% per heat (floor %d%% of StaggerMs), human Ki regen +%d pts per heat (max +%d)", g_pr_stagcut, g_pr_stagmin, g_pr_kihot, g_pr_kihotmax);
    if (g_pr_c.gap < 300) g_pr_c.gap = 300; if (g_pr_c.start < 1) g_pr_c.start = 1; if (g_pr_c.step < 1) g_pr_c.step = 1; if (g_pr_c.maxHeat < 1) g_pr_c.maxHeat = 1; if (g_pr_c.maxHeat > 12) g_pr_c.maxHeat = 12;
    if (g_pr_baseheat < 0) g_pr_baseheat = 0; if (g_pr_baseheat > g_pr_c.maxHeat) g_pr_baseheat = g_pr_c.maxHeat;
    if (g_pr_c.decayMs < 200) g_pr_c.decayMs = 200; if (g_pr_c.hold < 0) g_pr_c.hold = 0; if (g_pr_c.hold > 60000) g_pr_c.hold = 60000; if (g_pr_agg < 0) g_pr_agg = 0; if (g_pr_aggmax < 100) g_pr_aggmax = 100; if (g_pr_aggmax > 600) g_pr_aggmax = 600;
    if (g_pr_esc0 < 0) g_pr_esc0 = 0; if (g_pr_esc < 0) g_pr_esc = 0; if (g_pr_escshare < 0) g_pr_escshare = 0; if (g_pr_escshare > 100) g_pr_escshare = 100;
    if (g_pr_cd < 0) g_pr_cd = 0; if (g_pr_bpt < 0) g_pr_bpt = 0; if (g_pr_bcap < 0) g_pr_bcap = 0; if (g_pr_bcap > 60) g_pr_bcap = 60; if (g_pr_reach < 300) g_pr_reach = 300;
    Log("PRESSURE ini: Enable %d, Bosses %d, string gap %d ms, heat from %d hits (+1 per %d, max %d, -1 per %d ms after %d ms without a hit) | aggression +%d%% per heat (max %d%%) | escape %d%% +%d%% per heat (%d%% step-out, rest reversal, %d ms cooldown, reach %d cm) | punish / rule chance +%d points per heat (max %d) | BaseHeat %d (floor under aggression %% and chance bonus for every engaged enemy, hit or not)%s",
        g_pr_on, g_pr_boss, g_pr_c.gap, g_pr_c.start, g_pr_c.step, g_pr_c.maxHeat, g_pr_c.decayMs, g_pr_c.hold, g_pr_agg, g_pr_aggmax, g_pr_esc0, g_pr_esc, g_pr_escshare, g_pr_cd, g_pr_reach, g_pr_bpt, g_pr_bcap, g_pr_baseheat, g_pr_on ? "" : " - off");
    PrApply();
}
// command: pr <key> <value>; keys: on boss log hitlog tracecm gap start step max decay agg aggmax esc0 esc share cd bpt bcap reach base reset
static void PrCmd(const char* key, int v) {
    if (!strcmp(key, "on")) g_pr_on = v != 0; else if (!strcmp(key, "boss")) g_pr_boss = v != 0; else if (!strcmp(key, "log")) g_pr_log = v != 0; else if (!strcmp(key, "hitlog")) { g_pr_hitlog = v != 0; g_pr_nhit = 0; PrTraceReset(); if (g_pr_hitlog) { HpDmgHookInstall("pressure hitlog"); Log("PRESSURE trace on: every move change of the player and of enemies within %d cm (pr tracecm), hits incl. 0 damage", g_pr_tracecm); } }
    else if (!strcmp(key, "tracecm")) g_pr_tracecm = v < 100 ? 100 : v > 3000 ? 3000 : v;
    else if (!strcmp(key, "gap")) g_pr_c.gap = v < 300 ? 300 : v; else if (!strcmp(key, "start")) g_pr_c.start = v < 1 ? 1 : v; else if (!strcmp(key, "step")) g_pr_c.step = v < 1 ? 1 : v;
    else if (!strcmp(key, "max")) g_pr_c.maxHeat = v < 1 ? 1 : v > 12 ? 12 : v; else if (!strcmp(key, "decay")) g_pr_c.decayMs = v < 200 ? 200 : v; else if (!strcmp(key, "hold")) g_pr_c.hold = v < 0 ? 0 : v > 60000 ? 60000 : v;
    else if (!strcmp(key, "agg")) g_pr_agg = v < 0 ? 0 : v; else if (!strcmp(key, "aggmax")) g_pr_aggmax = v < 100 ? 100 : v > 600 ? 600 : v;
    else if (!strcmp(key, "esc0")) g_pr_esc0 = v < 0 ? 0 : v; else if (!strcmp(key, "esc")) g_pr_esc = v < 0 ? 0 : v; else if (!strcmp(key, "share")) g_pr_escshare = v < 0 ? 0 : v > 100 ? 100 : v;
    else if (!strcmp(key, "cd")) g_pr_cd = v < 0 ? 0 : v; else if (!strcmp(key, "bpt")) g_pr_bpt = v < 0 ? 0 : v; else if (!strcmp(key, "bcap")) g_pr_bcap = v < 0 ? 0 : v > 60 ? 60 : v; else if (!strcmp(key, "reach")) g_pr_reach = v < 300 ? 300 : v; else if (!strcmp(key, "capheat")) g_pr_capheat = v; else if (!strcmp(key, "capplus")) g_pr_capplus = v < 0 ? 0 : v > 2 ? 2 : v; else if (!strcmp(key, "guar")) g_pr_guar = v; else if (!strcmp(key, "guarcd")) g_pr_guarcd = v < 0 ? 0 : v; else if (!strcmp(key, "grp")) g_pr_grp = v != 0; else if (!strcmp(key, "grpcm")) g_pr_grpcm = v < 300 ? 300 : v;
    else if (!strcmp(key, "base")) g_pr_baseheat = v < 0 ? 0 : v > g_pr_c.maxHeat ? g_pr_c.maxHeat : v;
    else if (!strcmp(key, "reset")) { memset(g_pr, 0, sizeof g_pr); g_pr_bonus = 0; g_pr_grpheat = 0; InterlockedExchange(&g_ga_heat_cap, 0); }
    else { Log("CMD pr: unknown key '%s'", key); return; }
    PrApply();
    Log("CMD pr %s %d -> on %d, gap %d, start %d, step %d, max %d, decay %d, agg %d/%d, esc %d+%d, share %d, cd %d, bonus %d (max %d), base %d; hits %ld, opportunities %ld, step-outs %ld, reversals %ld, no move %ld",
        key, v, g_pr_on, g_pr_c.gap, g_pr_c.start, g_pr_c.step, g_pr_c.maxHeat, g_pr_c.decayMs, g_pr_agg, g_pr_aggmax, g_pr_esc0, g_pr_esc, g_pr_escshare, g_pr_cd, g_pr_bpt, g_pr_bcap, g_pr_baseheat,
        (long)g_pr_n_hits, (long)g_pr_n_opp, (long)g_pr_n_esc, (long)g_pr_n_rev, (long)g_pr_n_none);
}
#endif  // RX_PURE_ONLY
#endif  // PRESSURE_H
