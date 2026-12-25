// spin_punish.h - [SpinPunish] the katana's Severing Spin is no opening move (user 2026-12-24 22:07: "It has built in deflect frames at the start but right before the damage comes there is a window where player can be
// knocked out of severing spin. Stronger enemies .. already exploit this gap but I want this to be more common .. it should be a move that players use after the enemy is stunned or on the floor").
// The move: skill AC06, animation 5513 in three acts of the samurai file C36664C0. 6334 = the start with the deflect (a deflected hit turns it into 63F6), 63DA = the rest, from frame 48. Deflect and armour end at frame 65,
// the first of three hits comes at frame 98: a gap of half a second. The controller's frame counter starts at 0 AGAIN in 63DA: frame of the animation = counter + 48 (the first build did not know: its pokes began 0.8 s too
// late, 9 of 9 behind the blow; user 23:34 "Severing spin behaviour is the same"). His log of that evening: 34 spins, 6 knocked out of it, all of them 359-609 ms into 63DA = frame 70 to 85.
// So: while the deflect is up nobody near starts a swing that would land in it, and then up to two of them (three when four or more stand round you) hit you in the gap, each with his own fast poke (readpunish.h), started so
// that it lands there. Who does not poke and stands in the blade's way may dodge out of it (DodgePct). Whoever is stunned, on the floor, out of Ki or busy does nothing: against him the move is what it was. ChancePct for one
// of them, RepeatPct more for each spin of the last 20 s. Bosses with a defence of their own keep it. Pure part: tests/ai/spin_punish_test.c.
#pragma once
#include <stdint.h>
enum { SP_SKILL = 0xAC06, SP_MOTION = 5513, SP_REST = 0x63DA, SP_HAND = 48, SP_OPEN = 68, SP_AIM = 78, SP_CLOSE = 92, SP_BLOW = 98, SP_N = 16, SP_POKE_CM = 500, SP_BLADE_CM = 450 };
static int SpIs(int motion, uint32_t skill) { return motion == SP_MOTION && (skill & 0xFFFFu) == SP_SKILL; }
static int SpMax(int near_) { return near_ >= 4 ? 3 : 2; }
// ms until frame x of the animation. fr: the counter of the act he is in. rest: 0 = the first part, which runs at 1.2 of its speed and ends at frame 48 (660 ms), 1 = after it (the counter began at 0 again)
static int SpEta(int rest, float fr, int x) {
    if (fr < 0) fr = 0; if (rest) return (int)(((float)(x - SP_HAND) - fr) * 1000.0f / 61.0f);
    if (fr > (float)SP_HAND) fr = (float)SP_HAND; return (int)(((float)SP_HAND - fr) * 1000.0f / 72.0f + (float)(x - SP_HAND) * 1000.0f / 61.0f); }
// 1 = start a poke whose first hit comes after fh frames now, 0 = not yet, -1 = too late. k: the second one comes a little later, the third with the second
static int SpNow(int rest, float fr, int fh, int k) { const int hit = fh * 1000 / 60; if (SpEta(rest, fr, SP_CLOSE) < hit) return -1; return SpEta(rest, fr, SP_AIM + 6 * (k > 1 ? 1 : k)) <= hit; }
// nobody starts a swing now: it would land in the deflect (a quick one takes 0.4 s to land)
static int SpHold(int rest, float fr) { return SpEta(rest, fr, SP_OPEN) > 420; }
static int SpDodgeNow(int rest, float fr) { const int e = SpEta(rest, fr, SP_BLOW); return e <= 330 && e >= 120; }
static int SpChance(int pct, int more, int recent) { const int c = pct + more * recent; return pct <= 0 ? 0 : c > 95 ? 95 : c; }
#ifndef RX_PURE_ONLY
static int g_am_state;   // ai_master.h
static int g_sp_on = 1, g_sp_pct = 70, g_sp_more = 20, g_sp_dodge = 60, g_sp_reach = 600;
static struct { int on, rest, done, said; uint32_t rng; ULONGLONG old[8]; int oldw; struct { uint64_t c; int st, dg, why; } e[SP_N]; } g_sp;   // st: 0 = not asked yet, 1 = he will, 2 = he does not, or has; dg the same for the dodge; why: 1 stunned or busy, 2 no poke for the distance, 3 the dice, 4 too late, 5 poked, 6 dodged, 7 the move did not start
static volatile LONG g_sp_n[5];   // spins, pokes, you were hit out of it, spins that ran through, dodges
static void SpLoadIni(const char* ini) {
    g_sp_on = GetPrivateProfileIntA("SpinPunish", "Enable", 1, ini) != 0; g_sp_pct = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "ChancePct", 70, ini), 0, 100); g_sp_more = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "RepeatPct", 20, ini), 0, 100);
    g_sp_dodge = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "DodgePct", 60, ini), 0, 100); g_sp_reach = EcClamp((int)GetPrivateProfileIntA("SpinPunish", "ReachCm", 600, ini), 200, 1500); memset(&g_sp, 0, sizeof g_sp);
    Log("SPINPUNISH ini: Enable %d, Severing Spin: %d %% for each enemy within %d cm to hit you between the deflect and the blow (at most 2, 3 when four or more are near), %d %% more for every spin of the last 20 s; %d %% of the others dodge the blow", g_sp_on, g_sp_pct, g_sp_reach, g_sp_more, g_sp_dodge); }
static int SpAble(uint64_t c, DWORD now32, int* f) {   // on his feet, free, and somebody who answers
    uint16_t mo = 0; const uint64_t r = RxRow(RxCtrl(c)); if (!r || !RxRd16(r + 0x20, &mo)) return 0; const int st = RxStateOf(c, now32); if (st == RX_ST_REACT || (st != RX_ST_FREE && !BkNeutralMotion(mo))) return 0;   // who only holds his guard may
    if (!RpnEligible(c, now32, f) || FrcOwned(c, FRC_PRI_PUNISH, now32)) return 0; uint64_t hp = 1, mx = 0; if (ActorHp(c, &hp, &mx) && mx && !hp) return 0;
    if (kSqFlags[*f] & SQF_HUMAN) { const float ki = PrKi(c); if (ki >= 0.0f && ki < 1.0f) return 0; } return 1; }
static void SpTick(void) {   // after IfTick, before SlotTick
    g_ga_free_c = 0; if (!g_sp_on || !g_am_state) { g_sp.on = 0; return; }
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; uint16_t mo = 0; uint32_t sk = 0; float fr = 0; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now;
    if (!row || !RxRd16(row + 0x20, &mo) || !RxRd32(row + 0xDC, &sk) || !SpIs(mo, sk)) { if (g_sp.on) { g_sp.on = 0; const int hit = mo >= 30000 || (row && RxIsReact(mo)); InterlockedIncrement(&g_sp_n[hit ? 2 : 3]);
            static int nl; int w[8] = {0}; for (int i = 0; i < SP_N; ++i) if (g_sp.e[i].c) ++w[g_sp.e[i].why & 7]; if (nl++ < 300) Log("SPINPUNISH the spin is over: %s | poked %d, dodged %d, stunned or busy %d, no poke for the distance %d, the dice said no %d, too late %d, did not start %d, enough others %d (so far %ld spins, %ld pokes, %ld dodges, %ld times knocked out of it)",
                hit ? "you were knocked out of it" : "nobody stopped it", w[5], w[6], w[1], w[2], w[3], w[4], w[7], w[0], g_sp_n[0], g_sp_n[1], g_sp_n[4], g_sp_n[2]); } return; }
    const int rest = ActIdOf(pc) == SP_REST; RxRdF(pc + 0x78, &fr);
    if (!g_sp.on || (g_sp.rest && !rest)) { memset(g_sp.e, 0, sizeof g_sp.e); g_sp.done = 0; g_sp.on = 1; g_sp.old[g_sp.oldw++ & 7] = now; InterlockedIncrement(&g_sp_n[0]); if (!g_sp.rng) g_sp.rng = (uint32_t)now ^ 0x5E5E1234u; } g_sp.rest = rest;
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, g_sp_reach); if (!n) return; if (SpHold(rest, fr)) g_if_safe = 1;
    if (SpEta(rest, fr, SP_BLOW) < 100) return; int recent = -1; for (int i = 0; i < 8; ++i) recent += g_sp.old[i] && now - g_sp.old[i] < 20000; const int most = SpMax(n), dn = SpDodgeNow(rest, fr); float pp[4]; const int hp = PlayerPos(pp);
    for (int used = 0; used < n; ++used) {   // the nearest first
        int b = -1, bd = 1 << 30; for (int i = 0; i < n; ++i) if (l[i]) { const int d = RxDist(l[i], me); if (d < 0) { l[i] = 0; continue; } if (d < bd) { bd = d; b = i; } } if (b < 0) return; const uint64_t c = l[b]; l[b] = 0; if (!RxAliveEnemy(c, me)) continue;
        int s = -1; for (int i = 0; i < SP_N && s < 0; ++i) if (g_sp.e[i].c == c || !g_sp.e[i].c) s = i; if (s < 0) continue; __typeof__(g_sp.e[0])* e = &g_sp.e[s]; e->c = c; if (e->why >= 5) continue; int f = -1; if (!SpAble(c, now32, &f)) { if (!e->st) e->why = 1; continue; }
        if (e->st != 2 && g_sp.done >= most) e->why = 0;   // enough of them already
        if (e->st != 2 && g_sp.done < most) {
            const uint32_t id = bd <= SP_POKE_CM ? RpnFastPoke(c, f, bd) : 0; const int fh = id ? RpnFpFrame(kRxFileKey[f], id) : -1; const int go = fh < 0 ? 0 : SpNow(rest, fr, fh, g_sp.done); if (fh < 0) e->why = 2;
            if (go < 0) { e->st = 2; e->why = 4; } else if (go) {
                if (!e->st) e->st = (int)(RxRand(&g_sp.rng) % 100u) < SpChance(g_sp_pct, g_sp_more, recent) ? 1 : 2; if (e->st == 2) { e->why = 3; continue; }
                if (hp) FkTurnTo(c, pp[0], pp[2]); g_ga_free_c = c; const int ok = RxForce(c, id, "spin", 0); g_ga_free_c = 0; e->st = 2; if (!ok) { e->why = 7; continue; } e->why = 5; FrcClaim(c, FRC_PRI_PUNISH, now32); ++g_sp.done; InterlockedIncrement(&g_sp_n[1]);
                static int nl; if (nl++ < 300) Log("SPINPUNISH enemy %p at %d cm: poke 0x%X (first hit frame %d), %d ms before your blow, %d spin(s) of the last 20 s before this one", (void*)c, bd, id, fh, SpEta(rest, fr, SP_BLOW), recent); continue; } }
        if (!dn || bd > SP_BLADE_CM || e->dg == 2) continue; e->dg = 2; if ((int)(RxRand(&g_sp.rng) % 100u) >= g_sp_dodge) continue;
        const uint32_t id = RpnDodgePick(c, f, RxRand(&g_sp.rng)); if (!id) continue; g_ga_free_c = c; const int ok = RxForce(c, id, "spin", 0); g_ga_free_c = 0; if (!ok) continue; e->why = 6; FrcClaim(c, FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_sp_n[4]);
        static int nd; if (nd++ < 300) Log("SPINPUNISH enemy %p at %d cm: dodge 0x%X, %d ms before your blow", (void*)c, bd, id, SpEta(rest, fr, SP_BLOW)); } }
#endif
