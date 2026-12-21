// readpunish.h - [ReadPunish] REGULAR ENEMIES CATCH A PREDICTABLE PLAYER OUT (2026-12-13, user design). Bosses keep the deflect / perfect evade (deflect_ai.h, BossesOnly 1).
// The same pattern read the bosses use (deflect_read.h: the same attack 3x in 7 s, or a loop of 2..MaxCycle attacks twice in 10 s) now also arms every regular enemy:
//   DODGE class   (yokai and guard-less soldiers = humans whose move file has no guard raise acts): the nearest one within DodgeRangeCm steps out of the way at the last
//                 moment (its own step / dodge cancel act, SqCancelPick - the same pick the pressure step-out uses), so the repeated attack whiffs.
//   COUNTER class (every other regular enemy = samurai-weapon and ninja-weapon humans, who are NOT given the boss deflect / evade): after CounterDelayMs of the repeated move
//                 (it is in its recovery) up to CounterMax of them within CounterRangeCm are forced into a reversal poke (RxChooseMove = the punish engine's pick).
// Never touches bosses, never-touch yokai, enemies in a hit reaction or already attacking (nothing is held back), or an enemy a higher-priority system owns (FrcOwned).
// Pure part: tests/readpunish_test.c. Needs [Deflect]-side tables (DaFirstHitM) and the move learn table; default ON, [ReadPunish] Enable.
#ifndef READPUNISH_H
#define READPUNISH_H
#include <stdint.h>
enum { RPN_NONE = 0, RPN_DODGE = 1, RPN_COUNTER = 2 };
// class of an enemy: boss -> none (deflect/evade handle it); non-human yokai -> dodge; human with guard raise acts or a ninja dodge file -> counter; other (guard-less) human -> dodge
static inline int RpnClass(int isBoss, int isHuman, int hasRaise, int hasNinjaEvade) {
    if (isBoss) return RPN_NONE;
    if (!isHuman) return RPN_DODGE;
    return (hasRaise || hasNinjaEvade) ? RPN_COUNTER : RPN_DODGE;
}
// time (ms after the player's act start) the dodge is due: leadFrames before the first hit frame (clamped at 0)
static inline int RpnDodgeDue(int firstHitFrame, int leadFrames) { const int f = firstHitFrame - leadFrames; return f <= 0 ? 0 : (f * 1000 + 59) / 60; }
// time the counter is due: delayMs after the act start, but never before the dodge point and never later than the move's own length guess (firstHit + 40 frames)
static inline int RpnCounterDue(int firstHitFrame, int delayMs) { const int lo = RpnDodgeDue(firstHitFrame, 0), hi = lo + 700; int d = delayMs < lo ? lo : delayMs; return d > hi ? hi : d; }
#ifndef RX_PURE_ONLY
static int g_rpn_on = 1, g_rpn_dodge = 1, g_rpn_counter = 1, g_rpn_dlead = 8, g_rpn_drange = 450, g_rpn_dcd = 1500, g_rpn_dpct = 100, g_rpn_cdelay = 300, g_rpn_crange = 600, g_rpn_cmax = 2, g_rpn_ccd = 4000, g_rpn_cpct = 100, g_rpn_dmax = 2, g_rpn_dpun = 1, g_rpn_obs = 800, g_rpn_log = 1;
static DrCfg g_rpn_rc = { 3, 7000, 10000, 3 }; static DrHist g_rpn_hist; static uint32_t g_rpn_act = 0xFFFFFFFFu, g_rpn_rng;
static struct { int on, fh, dodged, countered; ULONGLONG t0; uint32_t act; } g_rpn_p;
static struct { uint64_t chr; ULONGLONG cdD, cdC, fT; int kind, f; uint32_t id; } g_rpn_e[32];   // per-enemy cooldowns + the follow-up check
static volatile LONG g_rpn_npun, g_rpn_nhit, g_rpn_nwhiff, g_rpn_nread, g_rpn_ndodge, g_rpn_ncount, g_rpn_nnone, g_rpn_nlog;
#define RPNLOG(...) do { if (g_rpn_log && InterlockedIncrement(&g_rpn_nlog) <= 400) Log(__VA_ARGS__); } while (0)
static int RpnSlot(uint64_t c, ULONGLONG now) {
    int fr = -1, old = 0; for (int i = 0; i < 32; ++i) { if (g_rpn_e[i].chr == c) return i; if (!g_rpn_e[i].chr && fr < 0) fr = i; if (g_rpn_e[i].cdD + g_rpn_e[i].cdC < g_rpn_e[old].cdD + g_rpn_e[old].cdC) old = i; }
    const int k = fr >= 0 ? fr : old; memset(&g_rpn_e[k], 0, sizeof g_rpn_e[k]); g_rpn_e[k].chr = c; (void)now; return k;
}
// 2026-12-13 (user: "if an enemy initiates a grab I need them to commit to that grab"): an enemy whose current act is a grab initiator or its throw (grab_init_gen.h) is never forced into another move
static volatile LONG g_rpn_ngrab;
static int GrabCommitted(uint64_t c) {
    const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; if (!row) return 0;
    const uint32_t act = ActIdOf(ctrl); if (act == 0xFFFFFFFFu) return 0;
    const int f = RxFileOf(c, row, GetTickCount()); if (f < 0 || f >= RX_NFILES) return 0; const uint32_t fk = kRxFileKey[f];
    for (int i = 0; i < GI_N; ++i) if (kGi[i].file == fk && (kGi[i].init == act || kGi[i].thr == act)) { if (InterlockedIncrement(&g_rpn_ngrab) <= 60) Log("GRABCOMMIT: enemy %p (file %08X) is in grab act 0x%X - no forced move allowed until it ends", (void*)c, fk, act); return 1; }
    return 0;
}
static void MgLoadIni(const char* ini);
static void RpnLoadIni(const char* ini) {
    MgLoadIni(ini);
    g_rpn_on = GetPrivateProfileIntA("ReadPunish", "Enable", 1, ini) != 0; g_rpn_dodge = GetPrivateProfileIntA("ReadPunish", "Dodge", 1, ini) != 0; g_rpn_counter = GetPrivateProfileIntA("ReadPunish", "Counter", 1, ini) != 0;
    g_rpn_dlead = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeLeadFrames", 8, ini), 0, 20); g_rpn_drange = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeRangeCm", 450, ini), 100, 1500);
    g_rpn_dcd = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeCooldownMs", 1500, ini), 0, 30000); g_rpn_dpct = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeChancePct", 100, ini), 0, 100);
    g_rpn_cdelay = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "CounterDelayMs", 300, ini), 0, 1500); g_rpn_crange = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "CounterRangeCm", 600, ini), 100, 2000);
    g_rpn_cmax = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "CounterMax", 2, ini), 1, 6); g_rpn_ccd = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "CounterCooldownMs", 4000, ini), 0, 30000);
    g_rpn_cpct = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "CounterChancePct", 100, ini), 0, 100); g_rpn_obs = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "ObserveCm", 800, ini), 100, 3000);
    g_rpn_rc.repeatMin = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "RepeatMin", 3, ini), 1, 8); g_rpn_rc.repeatWinMs = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "WindowMs", 7000, ini), 1000, 30000);
    g_rpn_rc.rotWinMs = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "RotationWindowMs", 10000, ini), 1000, 30000); g_rpn_rc.maxCycle = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "MaxCycle", 3, ini), 2, 6);
    g_rpn_dmax = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeMax", 2, ini), 1, 6); g_rpn_dpun = GetPrivateProfileIntA("ReadPunish", "DodgePunish", 1, ini) != 0;
    { const int gc = GetPrivateProfileIntA("ForceLock", "GrabCommit", 1, ini) != 0; g_frc_commit = gc ? GrabCommitted : 0; Log("FORCELOCK GrabCommit %d: an enemy inside a grab act (%d known grab moves) cannot be cancelled by any forced move", gc, GI_N); }
    g_rpn_log = GetPrivateProfileIntA("ReadPunish", "Log", 1, ini) != 0; memset(&g_rpn_hist, 0, sizeof g_rpn_hist); memset(&g_rpn_p, 0, sizeof g_rpn_p); memset(g_rpn_e, 0, sizeof g_rpn_e); g_rpn_act = 0xFFFFFFFFu;
    Log("READPUNISH ini: Enable %d - pattern read (same attack %dx in %d ms or a loop of 2..%d in %d ms): yokai + guard-less soldiers DODGE %s (%d cm, lead %d frames, cd %d ms, %d%%), samurai/ninja-weapon humans COUNTER %s (after %d ms, %d cm, max %d, cd %d ms, %d%%); bosses keep deflect/evade",
        g_rpn_on, g_rpn_rc.repeatMin, g_rpn_rc.repeatWinMs, g_rpn_rc.maxCycle, g_rpn_rc.rotWinMs, g_rpn_dodge ? "ON" : "off", g_rpn_drange, g_rpn_dlead, g_rpn_dcd, g_rpn_dpct, g_rpn_counter ? "ON" : "off", g_rpn_cdelay, g_rpn_crange, g_rpn_cmax, g_rpn_ccd, g_rpn_cpct);
}
// class of a live enemy right now (0 = never touch / boss); *f = its move file index
static int RpnClassOf(uint64_t c, DWORD now32, int* f) {
    if (DaIsBoss(c)) return RPN_NONE;
    const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; if (!row) return RPN_NONE;
    const int fi = RxFileOf(c, row, now32); if (f) *f = fi; if (fi < 0 || fi >= RX_NFILES) return RPN_NONE;
    if (RxSkip(c, now32)) return RPN_NONE;
    uint32_t fk = kRxFileKey[fi]; { const uint32_t pf = DaEvPinned(c); if (pf) fk = pf; }
    return RpnClass(0, (kSqFlags[fi] & SQF_HUMAN) != 0, DaFindRaiseRow(fk) >= 0, g_ev_on && EvHasDodge(fk));
}
static int RpnForce(uint64_t c, uint32_t id) { const uint64_t ctrl = RxCtrl(c); if (!ctrl || !id) return 0; int ok = 1; __try { MV_FORCE(ctrl, id); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } return ok; }
static void RpnEnemyMo(uint64_t c, uint32_t* act, uint16_t* mo) { const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; *act = ctrl ? ActIdOf(ctrl) : 0; *mo = 0; if (row) RxRd16(row + 0x20, mo); }
// ---- MAGE PROD (2026-12-14, user: a human mage buffed himself then held back and idled the whole fight; mages normally shoot or summon). A human ranged-role enemy (mages A2356ED4 / A2975C9B,
// any SQF_HUMAN + SQF_RANGEDROLE file) that is in range, free (neutral, not busy / reacting) and has not attacked for MageIdleMs is forced into a learned attack for its distance
// (RxChooseMove: the ranged / summon moves seen in this session's learning table). Cooldown per enemy. No learned move for that distance = nothing happens (logged). Bosses never.
static int g_mg_on = 0, g_mg_idle = 2500, g_mg_cd = 5000, g_mg_range = 2500, g_mg_reach = 2500, g_mg_log = 1; static volatile LONG g_mg_nforce, g_mg_nnone, g_mg_nlog;
static struct { uint64_t chr; ULONGLONG freeSince, lastForce; } g_mg_s[24]; static uint32_t g_mg_rng;
#define MGLOG(...) do { if (g_mg_log && InterlockedIncrement(&g_mg_nlog) <= 80) Log(__VA_ARGS__); } while (0)
static void MgLoadIni(const char* ini) {
    g_mg_on = GetPrivateProfileIntA("MageProd", "Enable", 0, ini) != 0;   /* d154: off by default (user 2026-12-21: it never found a move for real mages) */ g_mg_idle = EcClamp((int)GetPrivateProfileIntA("MageProd", "IdleMs", 2500, ini), 500, 20000);
    g_mg_cd = EcClamp((int)GetPrivateProfileIntA("MageProd", "CooldownMs", 5000, ini), 1000, 60000); g_mg_range = EcClamp((int)GetPrivateProfileIntA("MageProd", "RangeCm", 2500, ini), 300, 6000);
    g_mg_reach = EcClamp((int)GetPrivateProfileIntA("MageProd", "ReachCm", 2500, ini), 300, 6000); g_mg_log = GetPrivateProfileIntA("MageProd", "Log", 1, ini) != 0; memset(g_mg_s, 0, sizeof g_mg_s);
    Log("MAGEPROD ini: Enable %d - a free human ranged enemy (mage) idle for %d ms within %d cm is forced into a learned attack for its distance (cooldown %d ms, reach %d cm)", g_mg_on, g_mg_idle, g_mg_range, g_mg_cd, g_mg_reach);
}
static int MgSlot(uint64_t c) { int fr = -1; for (int i = 0; i < 24; ++i) { if (g_mg_s[i].chr == c) return i; if (fr < 0 && !g_mg_s[i].chr) fr = i; } if (fr < 0) fr = 0; memset(&g_mg_s[fr], 0, sizeof g_mg_s[fr]); g_mg_s[fr].chr = c; return fr; }
static __attribute__((noinline)) void MgTick(ULONGLONG now) {
    if (!g_mg_on) return; static ULONGLONG last; if (now - last < 250) return; last = now;
    const DWORD now32 = (DWORD)now; const uint64_t me = PlayerChar(); if (!me) return; if (!g_mg_rng) g_mg_rng = (uint32_t)now ^ 0x5EED1234u;
    for (int i = 0; i < SQ_SLOTS; ++i) { SqEnemy* e = &g_sq_e[i];
        if (!e->chr || !e->alive || now - e->seenT > 800 || e->file < 0 || e->file >= RX_NFILES) continue;
        const uint32_t fl = kSqFlags[e->file]; const uint32_t key = kRxFileKey[e->file];
        if (!(((fl & SQF_HUMAN) && (fl & SQF_RANGEDROLE)) || key == 0xA2356ED4u || key == 0xA2975C9Bu)) continue;
        if (DaIsBoss(e->chr)) continue;
        const int sl = MgSlot(e->chr); const int d = RxDist(e->chr, me);
        if (d < 0 || d > g_mg_range || !SqFree(e->chr, now32) || FrcOwned(e->chr, FRC_PRI_PRESSURE, now32)) { g_mg_s[sl].freeSince = 0; continue; }
        if (!g_mg_s[sl].freeSince) { g_mg_s[sl].freeSince = now; continue; }
        if (now - g_mg_s[sl].freeSince < (ULONGLONG)g_mg_idle || now - g_mg_s[sl].lastForce < (ULONGLONG)g_mg_cd) continue;
        int why = 0; const uint32_t id = RxChooseMove(&g_rx_lt, e->file, d, g_mg_reach, g_rx_tol, &g_mg_rng, &why); g_mg_s[sl].lastForce = now;
        if (!id) { InterlockedIncrement(&g_mg_nnone); MGLOG("MAGEPROD: mage %p (file %08X) idle %llu ms at %d cm: no learned attack for that distance - left alone", (void*)e->chr, key, (unsigned long long)(now - g_mg_s[sl].freeSince), d); continue; }
        const int ok = RpnForce(e->chr, id); if (ok) { FrcClaim(e->chr, FRC_PRI_PRESSURE, now32); InterlockedIncrement(&g_mg_nforce); }
        MGLOG("MAGEPROD: mage %p (file %08X) idle %llu ms at %d cm -> forced attack 0x%X %s (total forced %ld)", (void*)e->chr, key, (unsigned long long)(now - g_mg_s[sl].freeSince), d, id, ok ? "OK" : "FAULTED", (long)g_mg_nforce);
        g_mg_s[sl].freeSince = 0; }
}
static __attribute__((noinline)) void RpnTick(void) {
    MgTick(GetTickCount64());
    if (!g_rpn_on) return;
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 15) return; last = now;
    const DWORD now32 = (DWORD)now; const uint64_t me = PlayerChar(); if (!me) return;
    if (!g_rpn_rng) g_rpn_rng = (uint32_t)now ^ 0xA5C3E1B7u;
    // follow-ups: what did the enemy do ~350 ms after the forced move
    for (int i = 0; i < 32; ++i) if (g_rpn_e[i].chr && g_rpn_e[i].fT && now >= g_rpn_e[i].fT) { uint32_t a; uint16_t m; RpnEnemyMo(g_rpn_e[i].chr, &a, &m);
        const int ps = PrSlotFind(g_rpn_e[i].chr); const int hit = ps >= 0 && g_pr[ps].s.lastHit + 1 >= g_rpn_e[i].fT - 350;   // did one of the player's hits land on it since the forced move
        if (g_rpn_e[i].kind == RPN_DODGE) { if (hit) InterlockedIncrement(&g_rpn_nhit); else InterlockedIncrement(&g_rpn_nwhiff); }
        RPNLOG("READPUNISH follow: enemy %p after its forced %s 0x%X is now act 0x%X motion %u (%s) -> %s", (void*)g_rpn_e[i].chr, g_rpn_e[i].kind == RPN_DODGE ? "DODGE" : "COUNTER", g_rpn_e[i].id, a, (unsigned)m, a == g_rpn_e[i].id ? "still in it" : "moved on",
            g_rpn_e[i].kind == RPN_DODGE ? (hit ? "player's hit LANDED anyway" : "no player hit landed = WHIFFED") : (m >= 30000 ? "enemy got hit" : "enemy not hit")); if (g_rpn_e[i].kind == RPN_DODGE && !hit && g_rpn_dpun && RxStateOf(g_rpn_e[i].chr, now32) != RX_ST_REACT) {   // it dodged and the player's attack whiffed: hit back out of the dodge
            const int d = RxDist(g_rpn_e[i].chr, me); int why = 0; const uint32_t pid = d >= 0 && d <= g_rpn_crange ? RxChooseMove(&g_rx_lt, g_rpn_e[i].f, d, g_rx_reach, g_rx_tol, &g_rpn_rng, &why) : 0;
            const int ok = pid ? RpnForce(g_rpn_e[i].chr, pid) : 0; if (ok) { FrcClaim(g_rpn_e[i].chr, FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_rpn_npun); }
            RPNLOG("READPUNISH DODGE-PUNISH: enemy %p at %d cm answers the whiff with reversal 0x%X %s", (void*)g_rpn_e[i].chr, d, pid, ok ? "forced" : pid ? "FAULTED" : "- no reversal for that distance"); }
        g_rpn_e[i].fT = 0; }
    const uint64_t pc = RxCtrl(me); if (!pc) return; const uint32_t a = ActIdOf(pc);
    if (a != 0xFFFFFFFFu && a != g_rpn_act) {   // the player started a new act: a plain attack with a known (or assumed) first hit frame is evidence
        g_rpn_act = a; g_rpn_p.on = 0;
        const uint64_t prow = RxRow(pc); uint16_t pmo = 0; if (prow) RxRd16(prow + 0x20, &pmo);
        const int fidx = prow ? RxFileOf(me, prow, now32) : -1; uint32_t file = fidx >= 0 ? kRxFileKey[fidx] : 0; int fh = file ? DaFirstHitM(file, a, pmo) : -1;
        if (fh < 0 && file != g_da_pfile) { const int fb = DaFirstHitM(g_da_pfile, a, pmo); if (fb >= 0) fh = fb; }
        if (fh < 0 && g_ev_on && g_ev_defhit > 0 && (int)pmo >= 2100 && (int)pmo < 5000) fh = g_ev_defhit;
        if (fh >= 0 && DaPlayerMoveAllowed(pmo, g_da_mmin, g_da_mmax)) {
            int nearE = 0; uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
            for (int i = 0; i < n && !nearE; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d >= 0 && d <= g_rpn_obs && RpnClassOf(c, now32, 0) != RPN_NONE) nearE = 1; }
            if (nearE) {
                const DrRead rd = DrCheck(&g_rpn_hist, a, now32, &g_rpn_rc); DrPush(&g_rpn_hist, a, now32);
                if (rd.kind) { InterlockedIncrement(&g_rpn_nread); g_rpn_p.on = 1; g_rpn_p.fh = fh; g_rpn_p.t0 = now; g_rpn_p.act = a; g_rpn_p.dodged = !g_rpn_dodge; g_rpn_p.countered = !g_rpn_counter;
                    RPNLOG("READPUNISH read on player act 0x%X (motion %u, first hit frame %d): %s", a, (unsigned)pmo, fh, rd.kind == DR_REPEAT ? "same attack repeated" : "loop of attacks"); }
            }
        }
    }
    if (!g_rpn_p.on) return;
    const ULONGLONG el = now - g_rpn_p.t0; if (el > 2500) { g_rpn_p.on = 0; return; }
    uint64_t list[RX_LIST_GUARD]; int n = 0; static uint64_t cand[32]; static int cd[32], cf[32];
    if (!g_rpn_p.dodged && el >= (ULONGLONG)RpnDodgeDue(g_rpn_p.fh, g_rpn_dlead)) {
        g_rpn_p.dodged = 1; n = RxList(list, RX_LIST_GUARD); int nc = 0;
        for (int i = 0; i < n && nc < 32; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d < 0 || d > g_rpn_drange) continue;
            int f = -1; if (RpnClassOf(c, now32, &f) != RPN_DODGE) continue; const int st = RxStateOf(c, now32); if (st == RX_ST_BUSY || st == RX_ST_REACT) continue;
            const int k = RpnSlot(c, now); if (g_rpn_e[k].cdD && now - g_rpn_e[k].cdD < (ULONGLONG)g_rpn_dcd) continue; if (FrcOwned(c, FRC_PRI_PUNISH, now32)) continue; cand[nc] = c; cd[nc] = d; cf[nc] = f; ++nc; }
        for (int i = 1; i < nc; ++i) for (int j2 = i; j2 > 0 && cd[j2] < cd[j2 - 1]; --j2) { const uint64_t tc = cand[j2]; cand[j2] = cand[j2 - 1]; cand[j2 - 1] = tc; const int td = cd[j2]; cd[j2] = cd[j2 - 1]; cd[j2 - 1] = td; const int tf = cf[j2]; cf[j2] = cf[j2 - 1]; cf[j2 - 1] = tf; }
        int done = 0;
        for (int i = 0; i < nc && done < g_rpn_dmax; ++i) {
            if ((int)(RxRand(&g_rpn_rng) % 100u) >= g_rpn_dpct) continue;
            const uint32_t id = SqCancelPick(cf[i], RxRand(&g_rpn_rng)); const int ok = id ? RpnForce(cand[i], id) : 0;
            if (ok) { const int k = RpnSlot(cand[i], now); g_rpn_e[k].cdD = now; g_rpn_e[k].fT = now + 350; g_rpn_e[k].kind = RPN_DODGE; g_rpn_e[k].id = id; g_rpn_e[k].f = cf[i]; FrcClaim(cand[i], FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_rpn_ndodge); ++done; }
            else InterlockedIncrement(&g_rpn_nnone);
            RPNLOG("READPUNISH DODGE: enemy %p (file %08X) at %d cm -> step 0x%X %s", (void*)cand[i], kRxFileKey[cf[i]], cd[i], id, ok ? "forced" : id ? "FAULTED" : "- no step in its file");
        }
        if (!nc) RPNLOG("READPUNISH DODGE: no dodge-class enemy free within %d cm", g_rpn_drange);
    }
    if (!g_rpn_p.countered && el >= (ULONGLONG)RpnCounterDue(g_rpn_p.fh, g_rpn_cdelay)) {
        g_rpn_p.countered = 1; n = RxList(list, RX_LIST_GUARD); int nc = 0;
        for (int i = 0; i < n && nc < 32; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d < 0 || d > g_rpn_crange) continue;
            int f = -1; if (RpnClassOf(c, now32, &f) != RPN_COUNTER) continue; const int st = RxStateOf(c, now32); if (st == RX_ST_BUSY || st == RX_ST_REACT) continue;
            const int k = RpnSlot(c, now); if (g_rpn_e[k].cdC && now - g_rpn_e[k].cdC < (ULONGLONG)g_rpn_ccd) continue; if (FrcOwned(c, FRC_PRI_PUNISH, now32)) continue; cand[nc] = c; cd[nc] = d; cf[nc] = f; ++nc; }
        for (int i = 1; i < nc; ++i) for (int j = i; j > 0 && cd[j] < cd[j - 1]; --j) { const uint64_t tc = cand[j]; cand[j] = cand[j - 1]; cand[j - 1] = tc; const int td = cd[j]; cd[j] = cd[j - 1]; cd[j - 1] = td; const int tf = cf[j]; cf[j] = cf[j - 1]; cf[j - 1] = tf; }
        int done = 0;
        for (int i = 0; i < nc && done < g_rpn_cmax; ++i) {
            if ((int)(RxRand(&g_rpn_rng) % 100u) >= g_rpn_cpct) continue;
            int why = 0; const uint32_t id = RxChooseMove(&g_rx_lt, cf[i], cd[i], g_rx_reach, g_rx_tol, &g_rpn_rng, &why);
            if (!id) { InterlockedIncrement(&g_rpn_nnone); RPNLOG("READPUNISH COUNTER: enemy %p (file %08X) at %d cm - no reversal move for that distance", (void*)cand[i], kRxFileKey[cf[i]], cd[i]); continue; }
            const int ok = RpnForce(cand[i], id);
            if (ok) { const int k = RpnSlot(cand[i], now); g_rpn_e[k].cdC = now; g_rpn_e[k].fT = now + 350; g_rpn_e[k].kind = RPN_COUNTER; g_rpn_e[k].id = id; FrcClaim(cand[i], FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_rpn_ncount); ++done; }
            RPNLOG("READPUNISH COUNTER: enemy %p (file %08X) at %d cm -> reversal 0x%X %s", (void*)cand[i], kRxFileKey[cf[i]], cd[i], id, ok ? "forced" : "FAULTED");
        }
        if (!nc) RPNLOG("READPUNISH COUNTER: no counter-class enemy free within %d cm", g_rpn_crange);
    }
    if (g_rpn_p.dodged && g_rpn_p.countered) g_rpn_p.on = 0;
}
#endif
#endif
