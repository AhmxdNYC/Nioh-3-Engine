// spin_punish.h - [SpinPunish] the katana's Severing Spin is no opening move and no move to repeat (user 2026-12-24 22:07: "It has built in deflect frames at the start but right before the damage comes there is a window
// where player can be knocked out of severing spin .. it should be a move that players use after the enemy is stunned or on the floor"; 2026-12-25 08:03: "enemies are no better at responding .. I can just spam it").
// The move: skill AC06, animation 5513 in three acts of the samurai file C36664C0. 6334 = the start with the deflect (a deflected hit turns it into 63F6), 63DA = the rest, from frame 48. The controller's frame counter starts
// at 0 again in 63DA: frame of the animation = counter + 48. Its hits: one WITHOUT damage at frame 28-38 of 6334, a ball of 0.9 m in front of you (it shakes who stands against you), then the three blows at frames 98, 108 and
// 118, 4.5 m round you. Deflect and armour end at frame 65. You are free again at frame 140 and the next deflect comes 0.6 s after that at the earliest.
// What was wrong before (his log of 2026-12-25 00:28, 16 spins, 15 pokes, 3 of them hit you): the pokes began at 3.6 to 5 m with moves the enemies themselves begin at 3 to 3.7 m, so most fell short; who dodged the blow did
// nothing afterwards; everybody else was still in the stun of the last spin when the next one began. Now, for each enemy who is free:
//   1. he stands against you when it begins: he dodges at once, out of the contact hit;
//   2. the gap (frame 68 to 92): he pokes you if a poke of his really reaches from there; after a dodge as soon as that is over;
//   3. the blow: who is in the blade's way dodges it;
//   4. after the last blow you stand still for a quarter of a second: who was not hit hits you now, also from further away.
// 2026-12-28 (a tester: "SS can be spammed against enemies and they do nothing"; user 07:54: the first spin 50 % jump out of its radius before it hits, "any follow up severing spins enemies should definitely jump out of the way
// .. and then punish the player aggressively once damage dealing frames are up"). The logs of 24 spins say why nothing helped: the hit without damage at frame 28 reaches 4.7 m, not 0.9 (28 of 75 enemies were stunned by it,
// 0.67 s each), the blows reach 4.9 m, and a dodge of theirs is 1 to 2 m with no safe frames: 21 of 40 who dodged were hit all the same. So now, before 1 to 4:
//   0. the LEAP: his own step back, carried on (body+170, through the game's collision) until he is SP_OUT_CM away: before the contact hit, once more if he has walked back in before the blow. The first spin LeapPct of
//      them, any other one within 30 s everybody who can still move, out of the stun of the spin before as well. The way is tested first (walls, ledges); no step of his own = he stays.
//   5. the last blow is over: whoever leapt comes back at once, a long attack from there or a dash and a fast poke.
// Whoever is stunned, on the floor, out of Ki or busy does nothing: against him the move is what it was. RepeatPct more on every chance for each spin of the last 30 s. Bosses with a defence of their own keep it.
// Pure part: tests/ai/spin_punish_test.c.
#pragma once
#include <stdint.h>
enum { SP_SKILL = 0xAC06, SP_MOTION = 5513, SP_REST = 0x63DA, SP_HAND = 48, SP_TOUCH = 28, SP_OPEN = 68, SP_AIM = 78, SP_CLOSE = 92, SP_BLOW = 98, SP_DONE = 125, SP_N = 16, SP_TOUCH_CM = 230, SP_BLADE_CM = 450,
    SP_DODGE_MS = 380,   // so long his dodge runs before he may go on from it
    SP_AFTER_MS = 900,   // so long after the move the answer may still begin
    SP_OUT_CM = 550, SP_IN_CM = 510, SP_LAST = 118, SP_AGAIN_MS = 30000 };   // out of the spin / nearer than that is in it (the furthest hit of the logs: 490 cm); the last blow; another spin within this time = a follow-up
static int SpIs(int motion, uint32_t skill) { return motion == SP_MOTION && (skill & 0xFFFFu) == SP_SKILL; }
static int SpMax(int near_) { return near_ >= 4 ? 3 : 2; }
// ms until frame x of the animation. fr: the counter of the act he is in. rest: 0 = the first part, which runs at 1.2 of its speed and ends at frame 48 (660 ms), 1 = after it (the counter began at 0 again)
static int SpEta(int rest, float fr, int x) {
    if (fr < 0) fr = 0; if (rest) return (int)(((float)(x - SP_HAND) - fr) * 1000.0f / 61.0f);
    if (fr > (float)SP_HAND) fr = (float)SP_HAND; if (x <= SP_HAND) return (int)(((float)x - fr) * 1000.0f / 72.0f);
    return (int)(((float)SP_HAND - fr) * 1000.0f / 72.0f + (float)(x - SP_HAND) * 1000.0f / 61.0f); }
// 1 = start a poke whose first hit comes after fh frames now, 0 = not yet, -1 = too late. k: the second one comes a little later, the third with the second
static int SpNow(int rest, float fr, int fh, int k) { const int hit = fh * 1000 / 60; if (SpEta(rest, fr, SP_CLOSE) < hit) return -1; return SpEta(rest, fr, SP_AIM + 6 * (k > 1 ? 1 : k)) <= hit; }
// nobody starts a swing now: it would land in the deflect (a quick one takes 0.4 s to land)
static int SpHold(int rest, float fr) { return SpEta(rest, fr, SP_OPEN) > 420; }
static int SpDuckNow(int rest, float fr) { const int e = SpEta(rest, fr, SP_TOUCH); return !rest && e >= 90 && e <= 300; }   // out of the contact hit
static int SpDodgeNow(int rest, float fr) { const int e = SpEta(rest, fr, SP_BLOW); return e <= 330 && e >= 120; }
static int SpAfterNow(int rest, float fr, int fh) { return rest && SpEta(rest, fr, SP_DONE) <= fh * 1000 / 60; }                // his hit comes when the last blow is over
// the leap: how far this step has to carry him (cm), ms = since it began, all = how long it may take, own = what his own step does in that time. Even speed, over in time
static float SpCarry(float left, int ms, int all, int dt) { if (left <= 0 || ms >= all) return 0; float c = left * (float)dt / (float)(all - ms); if (c > left) c = left; const float most = 28.0f * (float)dt / 16.7f; return c > most ? most : c; }
static int SpLeapPct(int first, int again, int recent) { return recent > 0 ? again : first; }
static int SpLeapNow(int rest, float fr) { return !rest && SpEta(rest, fr, SP_TOUCH) >= 60; }                        // before the contact hit
static int SpLeapBlow(int rest, float fr) { const int e = SpEta(rest, fr, SP_BLOW); return rest && e >= 60 && e <= 420; }   // before the blow, for who is in it (again)
static int SpBack(int rest, float fr) { return rest && fr + (float)SP_HAND >= (float)SP_LAST + 1.0f; }                 // the last blow has passed: back in
static int SpMost(int near_) { return near_ >= 5 ? 4 : near_ >= 3 ? 3 : 2; }                                          // who answers a spin he leapt out of
static int SpChance(int pct, int more, int recent) { const int c = pct + more * recent; return pct <= 0 ? 0 : c > 95 ? 95 : c; }
// does a move reach from d cm? med: from where they begin it themselves (middle of the last n times), 0 = never seen: arm's length
static int SpReach(int med, int n, int d) { return n > 0 ? d <= med + 40 : d <= 250; }
static int SpFits(int med, int n, int d) { return n >= 3 && d <= med + 60 && d >= med - 150; }   // a longer move, only for the distance it is made for

#ifndef RX_PURE_ONLY
#include "scatter.h"
static int g_am_state;   // ai_master.h
static int g_sp_on = 1, g_sp_pct = 70, g_sp_more = 20, g_sp_dodge = 75, g_sp_reach = 900, g_sp_log = 1, g_sp_leap = 50, g_sp_leap2 = 100, g_sp_carry;
enum { SPW_NONE, SPW_BUSY, SPW_FAR, SPW_DICE, SPW_LATE, SPW_POKE, SPW_FAILED, SPW_N };
typedef struct { uint64_t c; int poke, dodge, after, why, duck; ULONGLONG dgT; int leap, tries; ULONGLONG lpT, noT; float dx, dz, left; int all, dash; } SpEn;   /* noT: no free way was found then; leap: 0 not asked, 1 he leaps, 2 no; lpT / dx / dz / left / all: the carry that runs; dash: 1 = he is on his way back in */ //   // poke / dodge / after: 0 = not asked yet, 1 = he will, 2 = he does not, or has. dgT: when his dodge began
static struct { int on, rest, done, afterN, recent, kind; uint32_t rng; ULONGLONG old[8], endT, t0; int oldw; uint64_t hp; SpEn e[SP_N]; struct { uint64_t c; uint32_t act; int st; } tr[SP_N]; } g_sp;
static volatile LONG g_sp_n[9];   // spins, pokes, you were hit out of it, spins that ran through, dodges, answers after the blow, you were hit after the blow
static void SpLoadIni(const char* ini) {
    g_sp_on = GetPrivateProfileIntA("SpinPunish", "Enable", 1, ini) != 0; g_sp_pct = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "ChancePct", 70, ini), 0, 100); g_sp_more = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "RepeatPct", 20, ini), 0, 100);
    g_sp_dodge = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "DodgePct", 75, ini), 0, 100); g_sp_reach = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "SpinReachCm", 900, ini), 200, 1500); g_sp_leap = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "LeapPct", 50, ini), 0, 100); g_sp_leap2 = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "LeapAgainPct", 100, ini), 0, 100); g_sp_log = GetPrivateProfileIntA("SpinPunish", "Log", 1, ini) != 0; memset(&g_sp, 0, sizeof g_sp);
    Log("SPINPUNISH ini: Enable %d, Severing Spin: %d %% for each enemy within %d cm to hit you between the deflect and the blow or right after it (at most 2 each time, 3 when four or more are near), %d %% dodge the contact hit and the blow, %d %% more for every spin of the last 30 s", g_sp_on, g_sp_pct, g_sp_reach, g_sp_dodge, g_sp_more); Log("SPINPUNISH leaps out of the spin: %d %% at the first one, %d %% at every other one within %d s", g_sp_leap, g_sp_leap2, SP_AGAIN_MS / 1000); }
// body+170 = an extra way for the next step of a body, added once through the same collision as walking and then cleared (SOFT_LOCK.md); found by the code that does it
static void SpInstall(void) { static int tried; if (tried) return; tried = 1; AiPat P[1]; P[0].p = "0F 10 87 70 01 00 00 48 8B 07 48 8D 55 90 48 8B CF F3 0F 7F 45 90 FF 50 40 E8 ?? ?? ?? ?? 48 8B CE 0F 28 00 F3 0F 7F 87 70 01 00 00"; AiFind(P, 1); g_sp_carry = P[0].hits == 1; Log("SPINPUNISH the leap %s", g_sp_carry ? "is ready" : "is a plain dodge: the game's way of moving a body was not found"); }
static __attribute__((noinline)) int SpPush(uint64_t c, float dx, float dz, float cm) { const uint64_t ct = RxCtrl(c); uint64_t b = 0; if (!g_sp_carry || !ct) return 0; if (!Rd64(ct + 0xA0, &b) || !b) if (!Rd64(ct + 0x20, &b) || !b) return 0;
    __try { volatile float* const w = (volatile float*)(b + 0x170); if (!(fabsf(w[0]) < 60.0f && fabsf(w[2]) < 60.0f)) return 0; w[0] += dx * cm; w[2] += dz * cm; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { g_sp_carry = 0; return 0; } }
// the free way from him, away from you, else to a side of that: dir and how far (cm, at most need). The step is tested as every place of ours (scatter.h ScTrace): ground without a step or drop, nothing in the way
static float SpWay(const float* p, const float* pp, float need, float* dx, float* dz) {
    float ax = p[0] - pp[0], az = p[2] - pp[2]; const float l = hypotf(ax, az); if (l < 1) { ax = 1; az = 0; } else { ax /= l; az /= l; } static const float kA[7] = {0, 25, -25, 50, -50, 75, -75}; float best = 0; *dx = ax; *dz = az; ScInstall(); if (!g_sc_fn) return need;
    for (int i = 0; i < 7; ++i) { const float s = sinf(kA[i] / 57.29578f), c = cosf(kA[i] / 57.29578f), x = ax * c - az * s, z = az * c + ax * s; const float out = -l * c + sqrtf(l * l * c * c - l * l + (l + need) * (l + need));   /* so far that way until he is l + need from you */
        for (float w = out; w > 80.0f; w -= 120.0f) { float gy; if (!ScTrace(ScGameRay, p, p[0] + x * w, p[2] + z * w, &gy)) continue; const float got = hypotf(p[0] + x * w - pp[0], p[2] + z * w - pp[2]) - l; if (got > best) { best = got; *dx = x * w; *dz = z * w; } break; }
        if (best >= need - 5.0f) break; }
    return best; }
// may he leap? As SpAble, but also out of the stun of the spin before (hard = a follow-up), and out of a swing of his own. Not when out of Ki, dead, in a grab (RxForce), or for a boss with an answer of his own
static int SpLeapable(uint64_t c, ULONGLONG now, int hard, int* f) {
    uint16_t mo = 0; const DWORD now32 = (DWORD)now; const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &mo) || !RpnEligible(c, now32, f) || (g_rx_entering && g_rx_entering(c))) return 0;
    if (RxStateOf(c, now32) == RX_ST_REACT && !hard) return 0; uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) return 0;
    if (kSqFlags[*f] & SQF_HUMAN) { const float ki = PrKi(c); if (ki >= 0.0f && ki < 1.0f) return 0; } return 1; }
static int SpAble(uint64_t c, const SpEn* e, ULONGLONG now, int* f) {   // on his feet, free, and somebody who answers. In a dodge of ours he is free again after SP_DODGE_MS
    uint16_t mo = 0; const DWORD now32 = (DWORD)now; const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &mo)) return 0; const int st = RxStateOf(c, now32); if (st == RX_ST_REACT) return 0;
    if (BkDodgeMotion(mo)) { if (!e->dgT || now - e->dgT < SP_DODGE_MS) return 0; } else if (st != RX_ST_FREE && !BkNeutralMotion(mo)) return 0;   // who only holds his guard may
    if (!RpnEligible(c, now32, f) || (!e->dgT && FrcOwned(c, FRC_PRI_PUNISH, now32))) return 0; uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) return 0;
    if (kSqFlags[*f] & SQF_HUMAN) { const float ki = PrKi(c); if (ki >= 0.0f && ki < 1.0f) return 0; } return 1; }
// the fastest move of his that reaches from d: one of his fast pokes, or (longer = 1) also a longer attack he has been seen beginning from there. Random among those within 5 frames of the fastest. 0 = none
static uint32_t SpMove(uint64_t c, int f, int d, int longer, int* fhOut) {
    if (f < 0 || f >= RX_NFILES || kRxFileKey[f] == 0x95A50CA1u) return 0; const uint32_t key = kRxFileKey[f]; uint32_t id[48]; int fh[48], n = 0, best = 1000;
    for (int i = 0; i < FP_N && n < 48; ++i) { const FpRow* r = &kFp[i]; if (r->file != key) continue; const RxLearn* e = RxLearnFind(&g_rx_lt, f, r->id); const int seen = e ? e->n : 0; if ((r->ns && !seen) || !SpReach(seen ? RxMedian(e) : 0, seen, d) || RpnOwnMotion(c, r->id) != (int)r->mo) continue;
        id[n] = r->id; fh[n] = r->fh; if (fh[n] < best) best = fh[n]; ++n; }
    if (longer && !n) for (int i = 0; i < g_rx_lt.n && n < 48; ++i) { const RxLearn* e = &g_rx_lt.e[i]; if (e->file != f || !SpFits(RxMedian(e), e->n, d)) continue; const int mo = RpnOwnMotion(c, e->id), h = mo > 0 ? DaFirstHitM(key, e->id, (unsigned)mo) : -1; if (h < 8 || h > 45) continue;
        id[n] = e->id; fh[n] = h; if (h < best) best = h; ++n; }
    int m = 0; for (int i = 0; i < n; ++i) if (fh[i] <= best + 5) { id[m] = id[i]; fh[m++] = fh[i]; } if (!m) return 0; const int k = (int)(RxRand(&g_sp.rng) % (uint32_t)m); *fhOut = fh[k]; return id[k]; }
static int SpGo(uint64_t c, uint32_t id, const float* pp, DWORD now32) { if (pp) FkTurnTo(c, pp[0], pp[2]); g_ga_free_c = c; const int ok = RxForce(c, id, "spin", 0); g_ga_free_c = 0; if (ok) FrcClaim(c, FRC_PRI_PUNISH, now32); return ok; }
// he leaps: his own step back (else to a side), turned so that back is the free way, and carried so far that he is SP_OUT_CM from you when `ms` are over
static int SpLeap(uint64_t c, SpEn* e, int f, const float* pp, int bd, int ms, ULONGLONG now, const char* what) {
    float p[3], dx, dz; for (int i = 0; i < 3; ++i) if (!RxRdF(c + 0x110 + 4 * i, &p[i])) return 0; const float need = (float)(SP_OUT_CM - bd); if (need < 40.0f) return 0; const float got = SpWay(p, pp, need, &dx, &dz); if (got < 80.0f && got < need - 40.0f) { e->noT = now; return 0; }
    const float way = hypotf(dx, dz), l = way > 1 ? way : 1; const uint64_t ct = RxCtrl(c); const uint32_t id = BoBack(c, f, ct ? ActIdOf(ct) : 0); if (!id) return 0; const float at[3] = {p[0] - dx / l * 300.0f, p[1], p[2] - dz / l * 300.0f}; if (!SpGo(c, id, at, (DWORD)now)) return 0;
    e->lpT = e->dgT = now; e->dx = dx / l; e->dz = dz / l; e->left = way > 1 ? way : need; e->all = ms < 120 ? 120 : ms > 420 ? 420 : ms; e->leap = 1; e->dash = 0; ++e->tries; InterlockedIncrement(&g_sp_n[7]);
    static int nl; if (nl++ < 400) Log("SPINPUNISH enemy %p at %d cm LEAPS %s: step 0x%X, %.0f cm in %d ms -> %.0f cm from you", (void*)c, bd, what, id, e->left, e->all, (float)bd + got); return 1; }
// the carry of everybody who leaps or dashes, every frame. What his own step does counts: the rest of the way is measured from where he is
static void SpCarryTick(const float* pp, ULONGLONG now) {
    static ULONGLONG was; int dt = was ? (int)(now - was) : 16; was = now; if (dt < 1) return; if (dt > 50) dt = 50;
    for (int i = 0; i < SP_N; ++i) { SpEn* e = &g_sp.e[i]; if (!e->c || !e->lpT || e->left <= 0) continue; const int ms = (int)(now - e->lpT); if (ms > e->all) { e->left = 0; continue; } float x, z; if (!RxAliveEnemy(e->c, 0) || !RxRdF(e->c + 0x110, &x) || !RxRdF(e->c + 0x118, &z)) { e->left = 0; continue; }
        const float d = hypotf(x - pp[0], z - pp[2]), rest = e->dash ? d - 190.0f : (float)SP_OUT_CM - d; if (rest < 5.0f) { e->left = 0; continue; } if (e->dash && d > 1.0f) { e->dx = (pp[0] - x) / d; e->dz = (pp[2] - z) / d; } const float s = SpCarry(rest < e->left ? rest : e->left, ms, e->all, dt); if (s > 0 && SpPush(e->c, e->dx, e->dz, s)) e->left -= s; } }
static int SpRoll(int pct) { return (int)(RxRand(&g_sp.rng) % 100u) < SpChance(pct, g_sp_more, g_sp.recent); }
// what everybody does from the start of a spin to half a second after it, each change once: the only way to see afterwards why nobody answered
static void SpTrace(uint64_t me, ULONGLONG now, float af) {
    static int nl; if (!g_sp_log || nl >= 2500) return; const int ms = (int)(now - g_sp.t0); uint64_t hp = 0, mx = 0; if (ActorHp(me, &hp, &mx)) { if (g_sp.hp && hp < g_sp.hp) { ++nl; Log("SPINTRACE +%d ms, frame %.0f: YOU lost %llu HP", ms, af, (unsigned long long)(g_sp.hp - hp)); } g_sp.hp = hp; }
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 900); for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(l[i], me)) continue; int s = -1; for (int k = 0; k < SP_N && s < 0; ++k) if (g_sp.tr[k].c == l[i] || !g_sp.tr[k].c) s = k; if (s < 0) continue;
        const uint64_t ct = RxCtrl(l[i]), r = RxRow(ct); uint16_t mo = 0; if (!r || !RxRd16(r + 0x20, &mo)) continue; const uint32_t a = ActIdOf(ct); const int st = RxStateOf(l[i], (DWORD)now); if (g_sp.tr[s].c && g_sp.tr[s].act == a && g_sp.tr[s].st == st) continue;
        g_sp.tr[s].c = l[i]; g_sp.tr[s].act = a; g_sp.tr[s].st = st; ++nl; Log("SPINTRACE +%d ms, frame %.0f: enemy %d (%p) at %d cm, act 0x%X motion %u, %s", ms, af, s, (void*)l[i], RxDist(l[i], me), a, mo, st == RX_ST_REACT ? "HIT" : BkDodgeMotion(mo) ? "dodge" : st == RX_ST_FREE ? "free" : "busy"); } }
static void SpOver(uint16_t mo, int react, float af) {   // the move has ended
    const int hit = mo >= 30000 || react, out = hit && af < (float)SP_DONE; g_sp.on = 0; g_sp.kind = hit; InterlockedIncrement(&g_sp_n[out ? 2 : hit ? 6 : 3]); }
static void SpSay(void) {
    static int nl; int w[SPW_N] = {0}, dg = 0, af = 0; for (int i = 0; i < SP_N; ++i) if (g_sp.e[i].c) { ++w[g_sp.e[i].why]; dg += g_sp.e[i].dgT != 0; af += g_sp.e[i].after == 3; }
    if (nl++ < 300) Log("SPINPUNISH the spin is over: %s | poked %d, dodged %d, answered after the blow %d, leaps of all so far %ld, dashes back in %ld | not poked: stunned or busy %d, out of reach %d, the dice said no %d, too late %d, did not start %d, enough others %d (so far %ld spins: %ld pokes, %ld dodges, %ld answers after the blow; you were knocked out of it %ld times, hit after the blow %ld times)",
        g_sp.kind ? "you were hit" : "nobody hit you", w[SPW_POKE], dg, af, g_sp_n[7], g_sp_n[8], w[SPW_BUSY], w[SPW_FAR], w[SPW_DICE], w[SPW_LATE], w[SPW_FAILED], w[SPW_NONE], g_sp_n[0], g_sp_n[1], g_sp_n[4], g_sp_n[5], g_sp_n[2], g_sp_n[6]); }
static void SpTick(void) {   // after IfTick, before SlotTick
    g_ga_free_c = 0; if (!g_sp_on || !g_am_state) { g_sp.on = 0; g_sp.endT = 0; return; }
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; uint16_t mo = 0; uint32_t sk = 0; float fr = 0; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    const int in = row && RxRd16(row + 0x20, &mo) && RxRd32(row + 0xDC, &sk) && SpIs(mo, sk), react = row && !in && (mo >= 30000 || RxIsReact(mo)); static float af;
    if (!in) { if (g_sp.on) { SpOver(mo, react, af); g_sp.endT = now; } if (!g_sp.endT) return; if (react && !g_sp.kind) { g_sp.kind = 1; InterlockedIncrement(&g_sp_n[6]); InterlockedDecrement(&g_sp_n[3]); }
        SpTrace(me, now, af); if (react || now - g_sp.endT > SP_AFTER_MS || !me) { SpSay(); g_sp.endT = 0; return; } if (af < 90.0f) return; fr = 200; }   // he broke it off before the blow: nothing to answer
    const int rest = !in || ActIdOf(pc) == SP_REST; if (in) { RxRdF(pc + 0x78, &fr); af = rest ? fr + SP_HAND : fr; }
    if (in && (!g_sp.on || (g_sp.rest && !rest))) { SpInstall(); if (g_sp.endT || g_sp.on) SpSay(); memset(g_sp.e, 0, sizeof g_sp.e); memset(g_sp.tr, 0, sizeof g_sp.tr); g_sp.done = g_sp.afterN = g_sp.kind = 0; g_sp.hp = 0; g_sp.endT = 0; g_sp.t0 = now; g_sp.on = 1; g_sp.old[g_sp.oldw++ & 7] = now; InterlockedIncrement(&g_sp_n[0]); if (!g_sp.rng) g_sp.rng = (uint32_t)now ^ 0x5E5E1234u;
        g_sp.recent = -1; for (int i = 0; i < 8; ++i) g_sp.recent += g_sp.old[i] && now - g_sp.old[i] < SP_AGAIN_MS; } g_sp.rest = rest; if (in) SpTrace(me, now, af);
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, g_sp_reach); if (!n) return; if (SpHold(rest, fr)) g_if_safe = 1;
    const int most = SpMax(n), toBlow = SpEta(rest, fr, SP_BLOW), duck = SpDuckNow(rest, fr), dn = SpDodgeNow(rest, fr), lp = in && SpLeapNow(rest, fr), lb = in && SpLeapBlow(rest, fr), bk = !in || SpBack(rest, fr); float pp[4]; const int hp = PlayerPos(pp); int ways = 0; if (hp) SpCarryTick(pp, now);
    for (int used = 0; used < n; ++used) {   // the nearest first
        int b = -1, bd = 1 << 30; for (int i = 0; i < n; ++i) if (l[i]) { const int d = RxDist(l[i], me); if (d < 0) { l[i] = 0; continue; } if (d < bd) { bd = d; b = i; } } if (b < 0) return; const uint64_t c = l[b]; l[b] = 0; if (!RxAliveEnemy(c, me)) continue;
        int s = -1; for (int i = 0; i < SP_N && s < 0; ++i) if (g_sp.e[i].c == c || !g_sp.e[i].c) s = i; if (s < 0) continue; SpEn* e = &g_sp.e[s]; e->c = c; int f = -1;
        // 0. out of it: asked once a spin; whoever leapt goes on doing so until the last blow
        if (hp && (lp || lb) && bd < SP_IN_CM && now - e->lpT > 380 && now - e->noT > 150) { const int hard = g_sp.recent > 0; if (!e->leap) { if (SpLeapable(c, now, hard, &f)) e->leap = (int)(RxRand(&g_sp.rng) % 100u) < SpLeapPct(g_sp_leap, g_sp_leap2, g_sp.recent) ? 1 : 2; }
            if (e->leap == 1 && e->tries < 4 && ways >= 2) continue;   // his turn comes in the next frame: the search for a free way costs up to 700 line tests in a narrow place
            if (e->leap == 1 && e->tries < 4 && SpLeapable(c, now, hard || e->tries, &f) && ++ways && SpLeap(c, e, f, pp, bd, SpEta(rest, fr, lp ? SP_TOUCH : SP_BLOW) - 20, now, lp ? "before the contact hit" : "before the blow")) continue; }
        if (e->leap == 1 && !e->tries && !lp) e->leap = 2;   // no step of his own, or no way out: as before
        if (e->leap == 1 && !bk) continue;   // he stays out until the last blow is over
        // 5. back in: a long attack that reaches from there, else a dash with a poke behind it
        if (e->leap == 1 && hp) { if (e->after >= 3 || (g_sp.afterN >= SpMost(n) && e->after < 1)) continue; if (!SpAble(c, e, now, &f)) continue; int fh = -1; const uint32_t id = SpMove(c, f, bd, 1, &fh);
            if (id) { if (SpGo(c, id, pp, now32)) { if (!e->after) ++g_sp.afterN; e->after = 3; e->left = 0; InterlockedIncrement(&g_sp_n[5]); static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm punishes the spin he leapt out of: 0x%X (first hit frame %d)%s", (void*)c, bd, id, fh, e->dash ? ", out of his dash" : ""); } continue; }
            if (e->dash || bd < 220) continue; const uint32_t da = BoDash(c, f, ActIdOf(RxCtrl(c))); if (!da || !SpGo(c, da, pp, now32)) { e->after = 4; continue; } if (!e->after) ++g_sp.afterN; e->after = 1; e->dash = 1; e->dgT = e->lpT = now; e->left = (float)bd; e->all = 330; InterlockedIncrement(&g_sp_n[8]); continue; }
        if (!SpAble(c, e, now, &f)) { if (!e->poke && e->why == SPW_NONE) e->why = SPW_BUSY; continue; }
        if (duck && bd <= SP_TOUCH_CM && !e->duck) { e->duck = 1; if (SpRoll(g_sp_dodge)) { const uint32_t id = RpnDodgePick(c, f, RxRand(&g_sp.rng)); if (id && SpGo(c, id, 0, now32)) { e->dgT = now; InterlockedIncrement(&g_sp_n[4]); static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: dodge 0x%X out of the contact hit", (void*)c, bd, id); continue; } } }
        if (toBlow >= 100 && e->poke != 2) { if (e->why == SPW_BUSY || e->why == SPW_FAR) e->why = SPW_NONE;
            if (g_sp.done < most) { int fh = -1; const uint32_t id = SpMove(c, f, bd, 0, &fh); const int go = id ? SpNow(rest, fr, fh, g_sp.done) : 0; if (!id) e->why = SPW_FAR;
                if (go < 0) { e->poke = 2; e->why = SPW_LATE; } else if (go) {
                    if (!e->poke) { e->poke = SpRoll(g_sp_pct) ? 1 : 2; if (e->poke == 2) e->why = SPW_DICE; }
                    if (e->poke == 1) { e->poke = 2; if (!SpGo(c, id, hp ? pp : 0, now32)) e->why = SPW_FAILED; else { e->why = SPW_POKE; ++g_sp.done; InterlockedIncrement(&g_sp_n[1]);
                        static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: poke 0x%X (first hit frame %d), %d ms before your blow%s, %d spin(s) of the last 30 s before this one", (void*)c, bd, id, fh, toBlow, e->dgT ? ", out of his dodge" : "", g_sp.recent); continue; } } } } }
        if (dn && bd <= SP_BLADE_CM && e->why != SPW_POKE && !e->dodge) { e->dodge = 1; if (SpRoll(g_sp_dodge)) { const uint32_t id = RpnDodgePick(c, f, RxRand(&g_sp.rng)); if (id && SpGo(c, id, 0, now32)) { e->dgT = now; InterlockedIncrement(&g_sp_n[4]);
            static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: dodge 0x%X, %d ms before your blow", (void*)c, bd, id, toBlow); continue; } } }
        if (toBlow < 0 && e->after < 2 && g_sp.afterN < most) { int fh = -1; const uint32_t id = SpMove(c, f, bd, 1, &fh); if (!id || !SpAfterNow(rest, fr, fh)) continue; if (!e->after) e->after = SpRoll(g_sp_pct + 10) ? 1 : 2; if (e->after != 1) continue;
            e->after = 2; if (!SpGo(c, id, hp ? pp : 0, now32)) continue; e->after = 3; ++g_sp.afterN; InterlockedIncrement(&g_sp_n[5]); static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: 0x%X after your blow (first hit frame %d, you are at frame %.0f)%s", (void*)c, bd, id, fh, af, e->dgT ? ", out of his dodge" : ""); } } }
#endif
