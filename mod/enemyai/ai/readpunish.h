// readpunish.h - [ReadPunish] REGULAR ENEMIES CATCH A PREDICTABLE PLAYER OUT (2026-12-13, user design). Bosses keep the deflect / perfect evade (deflect_ai.h, BossesOnly 1).
// The same pattern read the bosses use (deflect_read.h: the same attack 3x in 7 s, or a loop of 2..MaxCycle attacks twice in 10 s) arms every regular enemy
// (user 2026-12-21): the nearest DodgeMax within DodgeRangeCm make a QUICK DODGE at the last moment (their own dodge, dodge_moves_gen.h), and
// PokeDelayMs later, while the player is still in his spam move or rotation, go into their FASTEST POKE for that distance. A hit that lands through the dodge
// cancels the poke. Human bosses whose weapon has no real deflect or evade act answer the same way (the scripted fake deflect is gone: it did not work).
// Never touches other bosses, never-touch yokai, enemies in a hit reaction or already attacking (nothing is held back), or an enemy a higher-priority system owns (FrcOwned).
// Pure part: tests/readpunish_test.c. Needs [Deflect]-side tables (DaFirstHitM) and the move learn table; default ON, [ReadPunish] Enable.
#ifndef READPUNISH_H
#define READPUNISH_H
#include <stdint.h>
// does this enemy answer a read with dodge -> poke? Regular enemies: always. Bosses: only humans with no real deflect / perfect-evade act of their own.
static inline int RpnAnswers(int isBoss, int isHuman, int hasRealDefence) { return !isBoss || (isHuman && !hasRealDefence); }
// Move ids are FILE-LOCAL: the same id is a different animation in another enemy's table (flank once forced a bow-aim loop this way), so every forced
// dodge / poke is looked up in the enemy's OWN table first: a poke must have the motion the game's move file has for it, a dodge the id and motion listed
// for his file.
// time (ms after the player's act start) the dodge is due: leadFrames before the first hit frame (clamped at 0)
// a pending dodge survives the player's next attacks (2026-12-21: it used to be cancelled by any new act and never fired); only a hit on the player
// (reaction motion) or a newer read replaces it
static inline int RpnHitDrops(int playerMotion) { return playerMotion >= 30000; }
static inline int RpnDodgeDue(int firstHitFrame, int leadFrames) { const int f = firstHitFrame - leadFrames; return f <= 0 ? 0 : (f * 1000 + 59) / 60; }
enum { RPN_DODGE = 1, RPN_POKE = 2 };
// which dodge of the enemy's own list (dodge_moves_gen.h): a side (3 in 4) or back, never front (into the player's swing) while there is another. Among the same
// direction (one set per weapon stance) the one closest to the act he is in, so he keeps his stance. ok(i) = row i is really in his table. -1 = none
#include "dodge_moves_gen.h"
#include "area_punish.h"
static int RpnDodgeRow(const DmRow* r, int n, uint32_t act, uint32_t rnd, int (*ok)(const DmRow*, void*), void* ctx) {
    const int side = 2 + (int)((rnd >> 8) & 1u), back = (rnd & 3u) == 0; const int ord[4] = {back ? 1 : side, back ? side : 5 - side, back ? 5 - side : 1, 0};
    for (int k = 0; k < 4; ++k) { int b = -1; uint32_t bd = 0xFFFFFFFFu;
        for (int i = 0; i < n; ++i) { if (r[i].dir != ord[k] || !ok(&r[i], ctx)) continue; const uint32_t d = act < 0x1000 ? (rnd * 2654435761u + (uint32_t)i * 40503u) & 0xFFFFu : act > r[i].id ? act - r[i].id : r[i].id - act; if (d < bd) { bd = d; b = i; } }
        if (b >= 0) return b; }
    return -1;
}
#ifndef RX_PURE_ONLY
static int g_am_state;   // ai_master.h
#include "fast_poke_gen.h"
static int g_rpn_on = 1, g_rpn_dlead = 8, g_rpn_drange = 450, g_rpn_dcd = 1500, g_rpn_dpct = 100, g_rpn_dmax = 2, g_rpn_pdelay = 250, g_rpn_prange = 600, g_rpn_obs = 1200, g_rpn_log = 1;
static DrCfg g_rpn_rc = { 3, 7000, 10000, 3 }; static int g_rpn_dmaxa = 4; static uint32_t g_rpn_act = 0xFFFFFFFFu, g_rpn_rng, g_rpn_use, g_rpn_id;   // DodgeMaxArts: how many answer a martial art. use: the one looked at last (seen_tick.h); id: number of the read attack, whoever has it in his memory (SeMan.rd) answers static uint32_t g_rpn_act = 0xFFFFFFFFu, g_rpn_rng;
static struct { int on, fh, dodged, most; ULONGLONG t0; uint32_t act; } g_rpn_p;
static struct { uint64_t chr; ULONGLONG cdD, fT; int kind, f; uint32_t id; } g_rpn_e[32];   // per-enemy cooldowns + the follow-up check
static volatile LONG g_rpn_npun, g_rpn_nhit, g_rpn_nwhiff, g_rpn_nread, g_rpn_ndodge, g_rpn_nnone, g_rpn_nlog;
#define RPNLOG(...) do { if (g_rpn_log && InterlockedIncrement(&g_rpn_nlog) <= 1500) Log(__VA_ARGS__); } while (0)
static int RpnSlot(uint64_t c, ULONGLONG now) {
    int fr = -1, old = 0; for (int i = 0; i < 32; ++i) { if (g_rpn_e[i].chr == c) return i; if (!g_rpn_e[i].chr && fr < 0) fr = i; if (g_rpn_e[i].cdD < g_rpn_e[old].cdD) old = i; }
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
    g_rpn_on = GetPrivateProfileIntA("ReadPunish", "Enable", 1, ini) != 0;
    g_rpn_dlead = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeLeadFrames", 8, ini), 0, 20); g_rpn_drange = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeRangeCm", 450, ini), 100, 1500);
    g_rpn_dcd = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeCooldownMs", 1500, ini), 0, 30000); g_rpn_dpct = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeChancePct", 100, ini), 0, 100);
    g_rpn_pdelay = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "PokeDelayMs", 250, ini), 100, 1000); g_rpn_prange = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "PokeRangeCm", 600, ini), 100, 2000);
    g_rpn_obs = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "ObserveCm", 1200, ini), 100, 3000);
    g_rpn_rc.repeatMin = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "RepeatMin", 3, ini), 1, 8); g_rpn_rc.repeatWinMs = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "WindowMs", 7000, ini), 1000, 30000);
    g_rpn_rc.rotWinMs = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "RotationWindowMs", 10000, ini), 1000, 30000); g_rpn_rc.maxCycle = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "MaxCycle", 3, ini), 2, 6);
    g_rpn_dmax = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeMax", 2, ini), 1, 6); g_rpn_dmaxa = EcClamp((int)GetPrivateProfileIntA("ReadPunish", "DodgeMaxArts", 4, ini), 1, 6);
    { const int gc = GetPrivateProfileIntA("ForceLock", "GrabCommit", 1, ini) != 0; g_frc_commit = gc ? GrabCommitted : 0; Log("FORCELOCK GrabCommit %d: an enemy inside a grab act (%d known grab moves) cannot be cancelled by any forced move", gc, GI_N); }
    g_rpn_log = GetPrivateProfileIntA("ReadPunish", "Log", 1, ini) != 0; memset(&g_rpn_p, 0, sizeof g_rpn_p); memset(g_rpn_e, 0, sizeof g_rpn_e); g_rpn_act = 0xFFFFFFFFu;
    Log("READPUNISH ini: Enable %d - pattern read (same attack %dx in %d ms or a loop of 2..%d in %d ms): up to %d enemies (%d at a martial art) within %d cm DODGE (lead %d frames, cd %d ms, %d%%) then fast POKE %d ms later (within %d cm); regular enemies and human bosses without a deflect / evade act",
        g_rpn_on, g_rpn_rc.repeatMin, g_rpn_rc.repeatWinMs, g_rpn_rc.maxCycle, g_rpn_rc.rotWinMs, g_rpn_dmax, g_rpn_dmaxa, g_rpn_drange, g_rpn_dlead, g_rpn_dcd, g_rpn_dpct, g_rpn_pdelay, g_rpn_prange);
}
// does this live enemy answer a read (0 = never touch / a boss with its own deflect or evade); *f = its move file index
static int RpnEligible(uint64_t c, DWORD now32, int* f) {
    const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; if (!row) return 0;
    const int fi = RxFileOf(c, row, now32); if (f) *f = fi; if (fi < 0 || fi >= RX_NFILES) return 0;
    if (RxSkip(c, now32) || RxHandsOff(c)) return 0;   // mages, and whoever has not noticed the player: RxForce would refuse, the turn goes to somebody else
    uint32_t fk = kRxFileKey[fi]; { const uint32_t pf = DaEvPinned(c); if (pf) fk = pf; }
    return RpnAnswers(DaIsBoss(c), (kSqFlags[fi] & SQF_HUMAN) != 0, DaFindRaiseRow(fk) >= 0 || (g_ev_on && EvHasDodge(fk)));
}
// motion of move id in this enemy's own action table (same walk as FkRowOk); -1 = not in his table / an item row
static int RpnOwnMotion(uint64_t c, uint32_t id) {
    const uint64_t ctrl = RxCtrl(c); uint64_t node = 0, desc = 0, look = 0, nd = 0, rw = 0; uint32_t n = 0, v = 0; uint16_t mo = 0; uint8_t f1d = 1;
    if (!ctrl || !Rd64(ctrl + 0xE8, &node) || !node || !Rd64(node + 0x30, &desc) || !desc) return -1;
    if (!Rd64(desc + 0x1E8, &look) || !look || !RxRd32(desc + 0x1F0, &n) || n > 4000) return -1;
    for (uint32_t i = 0; i < n; ++i) { uint64_t x = 0; if (Rd64(look + (uint64_t)i * 8, &x) && x && RxRd32(x, &v) && (v & 0xFFFF) == (id & 0xFFFF)) { nd = x; break; } }
    if (!nd || !Rd64(nd + 0x20, &rw) || !rw || !RxRd16(rw + 0x20, &mo)) return -1;
    __try { f1d = *(volatile uint8_t*)(rw + 0x1D); } __except (EXCEPTION_EXECUTE_HANDLER) { f1d = 1; }
    return (f1d & 1) ? -1 : (int)mo;
}
// this enemy's dodge: from the full list of his move file (166 files; before 2026-12-22 only the cancel list of 28 types was read, so most enemies "had no dodge"),
// each checked against his own table (id AND motion). His file has none listed (he is read as one of his side files): the standard slots 0x3FA-0x3FD. 0 = no dodge
static int RpnDmOk(const DmRow* r, void* c) { return RpnOwnMotion(*(const uint64_t*)c, r->id) == (int)r->mo; }
static uint32_t RpnDodgePick(uint64_t c, int f, uint32_t rnd) {
    if (f < 0 || f >= RX_NFILES) return 0;
    const uint64_t ctrl = RxCtrl(c); const uint32_t act = ctrl ? ActIdOf(ctrl) : 0; const DmRow* r = &kDm[kDmOff[f]];
    const int b = RpnDodgeRow(r, kDmOff[f + 1] - kDmOff[f], act == 0xFFFFFFFFu ? 0 : act, rnd, RpnDmOk, &c); if (b >= 0) return r[b].id;
    static const DmRow kStd[8] = {{0x3FB,81,1},{0x3FC,82,2},{0x3FD,83,3},{0x3FB,1081,1},{0x3FC,1082,2},{0x3FD,1083,3},{0,0,9},{0,0,9}};
    const int q = RpnDodgeRow(kStd, 6, 0, rnd, RpnDmOk, &c); return q >= 0 ? kStd[q].id : 0;
}
static int RpnFpFrame(uint32_t file, uint32_t id) { for (int i = 0; i < FP_N; ++i) if (kFp[i].file == file && kFp[i].id == id) return kFp[i].fh; return -1; }
// The fastest poke that can reach d cm, out of the FAST_POKE moves of the enemy's file (starting moves only, no middle-of-combo parts). A weapon-set move
// (needs_seen) only after this enemy type has been seen using it; every move only if his own table holds that same move (id + motion). Random among those
// within 4 frames of the fastest. 0 = no safe poke: he only dodges.
static uint32_t RpnFastPoke(uint64_t c, int f, int d) {
    if (f < 0 || f >= RX_NFILES || kRxFileKey[f] == 0x95A50CA1u) return 0;   // the shared human block (odd motions; also what a mis-read human looks like)
    uint32_t cand[64]; int fh[64], n = 0, best = 1000;
    for (int i = 0; i < FP_N && n < 64; ++i) {
        const FpRow* r = &kFp[i];
        if (r->file != kRxFileKey[f]) continue;
        const RxLearn* e = RxLearnFind(&g_rx_lt, f, r->id);
        const int seen = e && e->n;
        if (r->ns && !seen) continue;
        if (seen ? RxMedian(e) + g_rx_tol < d : d > g_rx_reach) continue;
        if (RpnOwnMotion(c, r->id) != (int)r->mo) continue;
        cand[n] = r->id; fh[n] = r->fh; if (fh[n] < best) best = fh[n]; ++n;
    }
    int m = 0; for (int i = 0; i < n; ++i) if (fh[i] <= best + 4) cand[m++] = cand[i];
    return m ? cand[RxRand(&g_rpn_rng) % (uint32_t)m] : 0;
}
static int RpnForce(uint64_t c, uint32_t id) { return RxForce(c, id, "readpunish", 0); }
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
#include "seen_tick.h"
// everybody near enough to see this attack: has he seen it often enough? art: its key, else the weapon attack `act` (his own history: the same RepeatMin times, or a loop). Returns how many have; they are marked with g_rpn_id
static int RpnWho(uint64_t me, uint32_t art, uint32_t act, ULONGLONG now) {
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, g_rpn_obs); int k = 0; ++g_rpn_id;
    for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(l[i], me) || !RpnEligible(l[i], (DWORD)now, 0)) continue; SeMan* const m = SeMine(l[i], now, 1); if (!m) continue; int yes;
        if (art) yes = SeCount(m, art, g_se.use, now, g_rpn_rc.repeatWinMs) >= g_rpn_rc.repeatMin; else { yes = DrCheck(&m->hit, act, (uint32_t)now, &g_rpn_rc).kind != 0; DrPush(&m->hit, act, (uint32_t)now); } if (yes) { m->rd = g_rpn_id; ++k; } }
    return k; }
static void RpnRead(int fh, uint32_t act, int most, ULONGLONG now) { InterlockedIncrement(&g_rpn_nread); g_rpn_p.on = 1; g_rpn_p.fh = fh; g_rpn_p.t0 = now; g_rpn_p.act = act; g_rpn_p.dodged = 0; g_rpn_p.most = most; }
static __attribute__((noinline)) void RpnTick(void) {
    MgTick(GetTickCount64());
    if (!g_rpn_on) return;
    static ULONGLONG last; const ULONGLONG now = GetTickCount64(); if (now - last < 15) return; last = now;
    const DWORD now32 = (DWORD)now; const uint64_t me = PlayerChar(); if (!me) return;
    if (!g_rpn_rng) g_rpn_rng = (uint32_t)now ^ 0xA5C3E1B7u;
    // second half of the answer: PokeDelayMs after the dodge, go into the poke; 500 ms later, log what happened
    for (int i = 0; i < 32; ++i) if (g_rpn_e[i].chr && g_rpn_e[i].fT && now >= g_rpn_e[i].fT) {
        const uint64_t c = g_rpn_e[i].chr; g_rpn_e[i].fT = 0;
        if (!RxAliveEnemy(c, me)) continue;
        uint32_t a; uint16_t m; RpnEnemyMo(c, &a, &m);
        if (g_rpn_e[i].kind == RPN_POKE) { RPNLOG("READPUNISH follow: enemy %p after its poke 0x%X is now act 0x%X motion %u (%s)", (void*)c, g_rpn_e[i].id, a, (unsigned)m, a == g_rpn_e[i].id ? "still in it" : m >= 30000 ? "got hit" : "moved on"); continue; }
        const int ps = PrSlotFind(c); const int hit = ps >= 0 && g_pr[ps].s.lastHit >= g_rpn_e[i].cdD;   // did one of the player's hits land on it since the dodge
        if (hit || RxStateOf(c, now32) == RX_ST_REACT) { InterlockedIncrement(&g_rpn_nhit); RPNLOG("READPUNISH POKE: enemy %p was hit through its dodge - no poke", (void*)c); continue; }
        InterlockedIncrement(&g_rpn_nwhiff);
        const int d = RxDist(c, me); const uint32_t pid = d >= 0 && d <= g_rpn_prange ? RpnFastPoke(c, g_rpn_e[i].f, d) : 0;
        const int turn = !pid || !g_rx_slot || g_rx_slot(c, pid, 0);   // no attack turn free: he does not even turn round
        if (pid && turn) { float pp[4]; if (PlayerPos(pp)) FkTurnTo(c, pp[0], pp[2]); }
        const int ok = pid && turn ? RpnForce(c, pid) : 0;
        if (ok) { FrcClaim(c, FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_rpn_npun); g_rpn_e[i].kind = RPN_POKE; g_rpn_e[i].id = pid; g_rpn_e[i].fT = now + 500; }
        RPNLOG("READPUNISH POKE: enemy %p at %d cm -> poke 0x%X (first hit frame %d, motion %d) %s", (void*)c, d, pid, pid ? RpnFpFrame(kRxFileKey[g_rpn_e[i].f], pid) : -1, pid ? RpnOwnMotion(c, pid) : -1, ok ? "forced" : !turn ? "- not his turn" : pid ? "refused" : "- no verified poke for that distance"); }
    const uint64_t pc = RxCtrl(me); if (!pc) return; const uint32_t a = ActIdOf(pc);
    if (a != 0xFFFFFFFFu && a != g_rpn_act) {   // the player started a new act: a plain attack with a known (or assumed) first hit frame is evidence
        g_rpn_act = a;
        const uint64_t prow = RxRow(pc); uint16_t pmo = 0; if (prow) RxRd16(prow + 0x20, &pmo);
        if (g_rpn_p.on && RpnHitDrops(pmo)) { g_rpn_p.on = 0; RPNLOG("READPUNISH: pending dodge dropped - the player was hit (motion %u)", (unsigned)pmo); }
        // a martial art: one use of it is one attack, however many acts it has. Those that clear a group have their own answer after one (area_tick.h), so have the spins (spin_punish.h, axe_loop.h)
        const GcAct* ma = SeArt(pc, prow, a); const int added = SeAdded(a); if (ma && ma->area && ma->area != SE_ADDED) ma = 0;   // added: not one of the game's own (seen.h), a martial art whatever its motion is
        if (ma && ma->first != GC_NOHIT && g_se.on && g_rpn_use != g_se.use) { g_rpn_use = g_se.use; const int fh = ma->first > ma->off ? ma->first - ma->off : 0, k = RpnWho(me, SeKey(ma), 0, now); if (k) { RpnRead(fh, a, g_rpn_dmaxa, now); RPNLOG("READPUNISH read on martial art %04X (act 0x%X, first hit frame %d): %d enemies have seen it often enough", ma->skill, a, fh, k); } }
        const int fidx = prow ? RxFileOf(me, prow, now32) : -1; uint32_t file = fidx >= 0 ? kRxFileKey[fidx] : 0; int fh = file ? DaFirstHitM(file, a, pmo) : -1;
        if (fh < 0 && file != g_da_pfile) { const int fb = DaFirstHitM(g_da_pfile, a, pmo); if (fb >= 0) fh = fb; }
        if (fh < 0 && g_ev_on && g_ev_defhit > 0 && DaPlayerSwing(pmo)) fh = g_ev_defhit;
        if (!added && fh >= 0 && DaPlayerMoveAllowed(pmo, g_da_mmin, g_da_mmax)) {
            const int k = RpnWho(me, 0, a, now); if (k) { RpnRead(fh, a, g_rpn_dmax, now); RPNLOG("READPUNISH read on player act 0x%X (motion %u, first hit frame %d): %d enemies have seen it often enough", a, (unsigned)pmo, fh, k); }
        }
    }
    if (!g_rpn_p.on) return;
    const ULONGLONG el = now - g_rpn_p.t0; if (el > 2500) { g_rpn_p.on = 0; return; }
    uint64_t list[RX_LIST_GUARD]; int n = 0; static uint64_t cand[32]; static int cd[32], cf[32];
    if (!g_rpn_p.dodged && el >= (ULONGLONG)RpnDodgeDue(g_rpn_p.fh, g_rpn_dlead)) {
        g_rpn_p.dodged = 1; n = RxNear(list, RX_LIST_GUARD, me, g_rpn_drange); int nc = 0;
        for (int i = 0; i < n && nc < 32; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d < 0 || d > g_rpn_drange) continue;
            int f = -1; if (!RpnEligible(c, now32, &f)) continue; const SeMan* const sm = SeMine(c, now, 0); if (!sm || sm->rd != g_rpn_id) continue; const int st = RxStateOf(c, now32); if (st == RX_ST_BUSY || st == RX_ST_REACT) continue;
            const int k = RpnSlot(c, now); if (g_rpn_e[k].cdD && now - g_rpn_e[k].cdD < (ULONGLONG)g_rpn_dcd) continue; if (FrcOwned(c, FRC_PRI_PUNISH, now32)) continue; cand[nc] = c; cd[nc] = d; cf[nc] = f; ++nc; }
        for (int i = 1; i < nc; ++i) for (int j2 = i; j2 > 0 && cd[j2] < cd[j2 - 1]; --j2) { const uint64_t tc = cand[j2]; cand[j2] = cand[j2 - 1]; cand[j2 - 1] = tc; const int td = cd[j2]; cd[j2] = cd[j2 - 1]; cd[j2 - 1] = td; const int tf = cf[j2]; cf[j2] = cf[j2 - 1]; cf[j2 - 1] = tf; }
        int done = 0, skipped = 0;   // first everyone who can dodge (nearest first), then those who only have a fast poke; an enemy with neither never uses up a turn (2026-12-22)
        for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < nc && done < g_rpn_p.most; ++i) {
            if (!cand[i]) continue;
            const uint32_t id = RpnDodgePick(cand[i], cf[i], RxRand(&g_rpn_rng));
            if (!pass && !id) continue;
            if (pass && !RpnFastPoke(cand[i], cf[i], cd[i])) { ++skipped; continue; }
            const uint64_t c = cand[i]; cand[i] = 0;
            if ((int)(RxRand(&g_rpn_rng) % 100u) >= g_rpn_dpct) continue;
            const int ok = id ? RpnForce(c, id) : 0;
            { const int k = RpnSlot(c, now); g_rpn_e[k].cdD = now; g_rpn_e[k].fT = now + g_rpn_pdelay; g_rpn_e[k].kind = RPN_DODGE; g_rpn_e[k].id = id; g_rpn_e[k].f = cf[i]; ++done; }
            if (ok) { FrcClaim(c, FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_rpn_ndodge); }
            else InterlockedIncrement(&g_rpn_nnone);
            RPNLOG("READPUNISH DODGE: enemy %p (file %08X) at %d cm -> step 0x%X (motion %d) %s", (void*)c, kRxFileKey[cf[i]], cd[i], id, id ? RpnOwnMotion(c, id) : -1, ok ? "forced" : id ? "FAULTED" : "- his type has no dodge, fast poke only");
        }
        if (nc && !done) RPNLOG("READPUNISH DODGE: %d enemies free, none answered (%d without dodge and poke)", nc, skipped);
        if (!nc) RPNLOG("READPUNISH DODGE: no enemy free within %d cm", g_rpn_drange);
    }
    if (g_rpn_p.dodged) g_rpn_p.on = 0;
}
#endif
#endif
