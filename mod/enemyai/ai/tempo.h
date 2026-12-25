// tempo.h - [Tempo] LULL BREAKER + PASSIVITY PUNISHER (2026-12-13, user: "look into 1 and 2"). Aggression only ever goes UP.
// Research basis: Doom 2016 token stealing ("enemies in front of the player do not stand idle") and Doom Eternal ("play peek-a-boo and the AI moves in to finish you off").
//   1. LULL BREAKER: engaged enemies are within RangeCm but NOBODY is in an attack move for LullMs -> every engaged enemy's attack countdown runs LullPct %
//      faster until someone attacks (the AggMeter 'gap' numbers: coverage was 25-47 %, mean gap 0.6 s). Needs no new veto rule: it only shortens the wait for the next 'want'.
//   2. PASSIVITY PUNISHER: the player has neither started an attack nor landed a hit for PassiveAfterMs while enemies are engaged (kiting, turtling, peeking) ->
//      (not with PassiveCrowd or more around you, 2026-12-23) +PassivePct attack speed per level, one level per PassiveStepMs after that, max PassiveMaxLevel, gone the moment the player attacks or hits.
// Both ride on the combo-pressure attack-speed hook (pressure.h PrAggFor adds TpAggNow(); needs [Pressure] Enable 1 and [GroupAI] Enable 1), are capped by [Pressure] AggMax and
// never touch the attack slots. Pure part: tests/tempo_test.c.
#ifndef TEMPO_H
#define TEMPO_H
#include <stdint.h>
// ---- pure ----
// extra attack-speed percent from a lull: lullMs = how long nobody has been attacking while enemies are engaged (0 = no lull)
static inline int TpLullPct(uint32_t lullMs, int afterMs, int pct) { return lullMs > 0 && lullMs >= (uint32_t)afterMs && pct > 0 ? pct : 0; }
// passivity level after idleMs without a player attack / hit: 0 until afterMs, then 1, +1 every stepMs, capped
static inline int TpPassiveLevel(uint32_t idleMs, int afterMs, int stepMs, int maxLevel) {
    if (maxLevel <= 0 || idleMs < (uint32_t)afterMs) return 0;
    const int l = 1 + (int)((idleMs - (uint32_t)afterMs) / (uint32_t)(stepMs > 0 ? stepMs : 1));
    return l > maxLevel ? maxLevel : l;
}
#ifndef RX_PURE_ONLY
static int g_tp_solo = 1, g_tp_soloMax = 2, g_tp_soloPct = 60, g_tp_soloLullMs = 300;   // d92: small-fight boost
static int g_tp_on, g_tp_lull = 1, g_tp_pas = 1, g_tp_lullMs = 600, g_tp_lullPct = 60, g_tp_pasAfter = 4000, g_tp_pasStep = 2000, g_tp_pasMax = 3, g_tp_pasPct = 20, g_tp_pasCrowd = 5, g_tp_range = 1200;
static volatile LONG g_tp_ext;   // current extra attack-speed percent for every engaged enemy (written by TpTick, read by the countdown hook)
static ULONGLONG g_tp_lullSince, g_tp_engSince, g_tp_active; static uint32_t g_tp_act = 0xFFFFFFFFu;
static int g_tp_lvl; static volatile LONG g_tp_nlull, g_tp_nlog, g_tp_nprobe; static ULONGLONG g_tp_lullMsSum, g_tp_sumT; static int g_tp_maxLvl;
static int TpAggNow(void) { return g_tp_on ? (int)g_tp_ext : 0; }
static void TpLoadIni(const char* ini) {
    g_tp_on = GetPrivateProfileIntA("Tempo", "Enable", 0, ini) != 0;
    g_tp_lull = GetPrivateProfileIntA("Tempo", "Lull", 1, ini) != 0; g_tp_pas = GetPrivateProfileIntA("Tempo", "Passive", 1, ini) != 0;
    g_tp_lullMs = (int)GetPrivateProfileIntA("Tempo", "LullMs", 600, ini); g_tp_lullPct = (int)GetPrivateProfileIntA("Tempo", "LullPct", 60, ini);
    g_tp_pasAfter = (int)GetPrivateProfileIntA("Tempo", "PassiveAfterMs", 4000, ini); g_tp_pasStep = (int)GetPrivateProfileIntA("Tempo", "PassiveStepMs", 2000, ini);
    g_tp_pasMax = (int)GetPrivateProfileIntA("Tempo", "PassiveMaxLevel", 3, ini); g_tp_pasPct = (int)GetPrivateProfileIntA("Tempo", "PassivePctPerLevel", 20, ini);
    g_tp_pasCrowd = (int)GetPrivateProfileIntA("Tempo", "PassiveCrowd", 5, ini);
    g_tp_range = (int)GetPrivateProfileIntA("Tempo", "RangeCm", 1200, ini);
    g_tp_solo = GetPrivateProfileIntA("Tempo", "Solo", 1, ini) != 0; g_tp_soloMax = (int)GetPrivateProfileIntA("Tempo", "SoloMax", 2, ini);
    g_tp_soloPct = (int)GetPrivateProfileIntA("Tempo", "SoloPct", 60, ini); g_tp_soloLullMs = (int)GetPrivateProfileIntA("Tempo", "SoloLullMs", 300, ini);
    if (g_tp_soloMax < 1) g_tp_soloMax = 1; if (g_tp_soloMax > 4) g_tp_soloMax = 4; if (g_tp_soloPct < 0) g_tp_soloPct = 0; if (g_tp_soloPct > 150) g_tp_soloPct = 150;
    if (g_tp_soloLullMs < 150) g_tp_soloLullMs = 150; if (g_tp_soloLullMs > 2000) g_tp_soloLullMs = 2000;
    Log("TEMPO solo boost: %s (%d or fewer enemies in range: +%d%% attack speed, lull breaker after %d ms instead of the normal wait; still capped by [Pressure] AggMax)", g_tp_solo ? "ON" : "off", g_tp_soloMax, g_tp_soloPct, g_tp_soloLullMs);
    if (g_tp_lullMs < 200) g_tp_lullMs = 200; if (g_tp_lullPct < 0) g_tp_lullPct = 0; if (g_tp_lullPct > 200) g_tp_lullPct = 200;
    if (g_tp_pasAfter < 1500) g_tp_pasAfter = 1500; if (g_tp_pasStep < 500) g_tp_pasStep = 500; if (g_tp_pasMax < 0) g_tp_pasMax = 0; if (g_tp_pasMax > 6) g_tp_pasMax = 6;
    if (g_tp_pasPct < 0) g_tp_pasPct = 0; if (g_tp_pasPct > 100) g_tp_pasPct = 100; if (g_tp_range < 300) g_tp_range = 300; if (g_tp_range > 3000) g_tp_range = 3000;
    g_tp_ext = 0; g_tp_lullSince = g_tp_engSince = g_tp_active = 0; g_tp_act = 0xFFFFFFFFu; g_tp_lvl = 0;
    Log("TEMPO ini: Enable %d (needs [Pressure] + [GroupAI] Enable 1), lull breaker %s (nobody attacking %d ms within %d cm -> +%d%% attack speed), passivity punisher %s (no player attack or hit for %d ms -> +%d%% per level, a level every %d ms, max %d)",
        g_tp_on, g_tp_lull ? "ON" : "off", g_tp_lullMs, g_tp_range, g_tp_lullPct, g_tp_pas ? "ON" : "off", g_tp_pasAfter, g_tp_pasPct, g_tp_pasStep, g_tp_pasMax);
}
// game thread, every frame: measure the lull and the player's idle time, publish the extra percent
static __attribute__((noinline)) void TpTick(void) {
    if (!g_tp_on) { g_tp_ext = 0; return; }
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 50) return; last = now;
    const uint64_t me = PlayerChar(); if (!me) { g_tp_ext = 0; return; }
    const DWORD now32 = (DWORD)now;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxNear(list, RX_LIST_GUARD, me, g_tp_range); int n = 0, anyBusy = 0; int pd[8], ps[8];
    for (int i = 0; i < cnt; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me) || RxSkip(c, now32)) continue; const int d = RxDist(c, me); if (d < 0 || d > g_tp_range || !RxAware(c, now32)) continue;   // sneaking up is not being passive
        const int st = RxStateOf(c, now32); if (n < 8) { pd[n] = d; ps[n] = st; }
        ++n; if (st == RX_ST_BUSY) anyBusy = 1;
    }
    if (n == 0) { g_tp_lullSince = 0; g_tp_engSince = 0; g_tp_lvl = 0; g_tp_ext = 0; return; }
    if (!g_tp_engSince) { g_tp_engSince = now; if (g_tp_active < now) g_tp_active = now; }   // a fight just began: the idle clock starts now, not at the last fight
    // player activity: a new attack act, or a landed hit (combo pressure's per-enemy state)
    const uint64_t pc = RxCtrl(me);
    if (pc) { const uint32_t a = ActIdOf(pc);
        if (a != 0xFFFFFFFFu && a != g_tp_act) { g_tp_act = a; const uint64_t prow = RxRow(pc);
            if (prow) { uint16_t mo = 0; RxRd16(prow + 0x20, &mo); const int f = RxFileOf(me, prow, now32); const uint32_t file = f >= 0 ? kRxFileKey[f] : 0;
                if ((file && DaFirstHitM(file, a, mo) >= 0) || ((int)mo >= 2100 && (int)mo < 5000)) g_tp_active = now; } } }
    for (int i = 0; i < PR_N; ++i) if (g_pr[i].chr && g_pr[i].s.lastHit > g_tp_active) g_tp_active = g_pr[i].s.lastHit;
    int ext = 0;
    const int soloFight = g_tp_solo && n <= g_tp_soloMax;   // 1v1 / 1v2: nobody else to take the turn, so the lull is the whole downtime
    const int lullMs = soloFight && g_tp_soloLullMs < g_tp_lullMs ? g_tp_soloLullMs : g_tp_lullMs;
    if (g_tp_lull) {
        if (anyBusy) { if (g_tp_lullSince && now - g_tp_lullSince >= (ULONGLONG)lullMs) { g_tp_lullMsSum += now - g_tp_lullSince; } g_tp_lullSince = 0; }
        else if (!g_tp_lullSince) g_tp_lullSince = now;
        const uint32_t lm = g_tp_lullSince ? (uint32_t)(now - g_tp_lullSince) : 0;
        const int lp = TpLullPct(lm, lullMs, g_tp_lullPct);
        if (lp > 0 && lm - (uint32_t)0 >= (uint32_t)lullMs && lm < (uint32_t)lullMs + 60) { InterlockedIncrement(&g_tp_nlull);
            if (InterlockedIncrement(&g_tp_nprobe) <= 60) { char b[200]; int o = 0; for (int k = 0; k < n && k < 8 && o < 180; ++k) o += snprintf(b + o, sizeof b - o, " %dcm/%s", pd[k], ps[k] == RX_ST_FREE ? "free" : ps[k] == RX_ST_TAIL ? "tail" : ps[k] == RX_ST_REACT ? "react" : "busy"); Log("TEMPO lull probe: %d engaged, nobody attacking for %u ms:%s", n, (unsigned)lm, b); } }
        ext += lp;
    }
    if (g_tp_pas) {
        if (g_if_ms > 700) g_tp_active = now;   // held by a grab, or in a grapple: he cannot act, that is not passive (his log 2026-12-23: 11 of 79 levels, +75 % while a Konaki-Jiji sat on him)
        const uint32_t idle = now > g_tp_active ? (uint32_t)(now - g_tp_active) : 0;
        const int lvl = g_tp_pasCrowd > 0 && n >= g_tp_pasCrowd ? 0 : TpPassiveLevel(idle, g_tp_pasAfter, g_tp_pasStep, g_tp_pasMax);   // a crowd: running from it must not make it faster (21 Dec: at the top level all the time, he could only run)
        if (lvl > g_tp_lvl && InterlockedIncrement(&g_tp_nlog) <= 80) Log("TEMPO passive: player idle %u ms with %d enemies engaged -> level %d (+%d%% attack speed)", idle, n, lvl, lvl * g_tp_pasPct);
        if (lvl > g_tp_maxLvl) g_tp_maxLvl = lvl;
        g_tp_lvl = lvl; ext += lvl * g_tp_pasPct;
    }
    if (soloFight) ext += g_tp_soloPct;
    g_tp_ext = ext;
    if (now - g_tp_sumT >= 30000) { if (g_tp_sumT && (g_tp_nlull || g_tp_maxLvl)) Log("TEMPO 30 s: lulls long enough to boost %ld (%.1f s total), highest passivity level %d", g_tp_nlull, (double)g_tp_lullMsSum / 1000.0, g_tp_maxLvl); g_tp_sumT = now; g_tp_nlull = 0; g_tp_lullMsSum = 0; g_tp_maxLvl = 0; }
}
#endif
#endif
