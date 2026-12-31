// axe_loop.h - [LoopPunish] the axe's Tornado Edge is no answer to everything (user 2026-12-29 11:38; the players: "you just have to spam Tornado Edge. You can jump into a pack of 5 mobs and spin your way into victory").
// The move (file 9721535F, skill DD8A, animations 5310 start, 5311 loop, 5312 end; acts 63BD / 63BE / 63BF, the stronger ones 63FD / 63FE / 63FF): the usual start begins at frame 40 of its animation, armour from there on (event type 14A),
// first hit at frame 66, 0.6 s after it began. The loop has armour all the time, hits every 16 frames and has no end of its own. The end: blades at frame 16 to 32, armour to 34, he may act again at 40. Armour takes no damage away: a hit costs him HP,
// it does not stop him. Only the stronger start begins at frame 0: 0.44 s without armour. For the answers to a repeated move (readpunish.h, repeat_esc.h) one long spin is one attack, so nobody answered it.
// So, for each enemy who is free, with the leap, the carry and the stabs of spin_punish.h:
//   1. out of it: his own step back, carried on to 5.5 m. At the first one he has seen within 12 s LeapPct of them before the first hit, all of them once it has run for 0.9 s; at every other one all of them at once, out of the stun as well;
//   2. nobody begins a swing into the armour, for HoldMs at the most: after that everybody may trade blows with you as before (constant pressure);
//   3. whoever has a shot of his own shoots, one after the other, as long as it lasts;
//   4. the stronger start: who is near enough hits before the armour;
//   5. the end: the first is back in when the blades are over and hits at frame 40, the next ones 4 frames later each (two of two, three of three and more, four of five and more). Broken off (a seal, a crouch, a Ki break): at once.
// The axe's Mad Spinner (5001 to 5003) and the spear's Windmill (5010 to 5012) are the same kind of move and get the same answer (user 12:07; [LoopPunish] Others 0 = not). Their armour lasts to the very end: the first one hits when the blades are
// over and costs you HP, the others when it ends.
// 2026-12-31 (user 09:57): each enemy has his own memory (seen.h) and keeps one for 12 s, not 30; each of the three moves for itself.
// The move itself is not touched. How far the axe reaches is not in the data (its hit hangs on the weapon): it starts with ReachCm and learns from every enemy it hits. Pure part: tests/ai/axe_loop_test.c.
#pragma once
#include <stdint.h>
typedef struct { uint16_t skill, mo, reach; uint8_t first, last, free_, other; const char* name; } AlRow;   // mo: the start, +1 the loop, +2 the end; first: frame of the first hit; last: of the last one, at the end; free_: he may act again
static const AlRow kAl[] = {
    {0xDD8A, 5310, 330, 66, 32, 40, 0, "Tornado Edge"},
    {0xCE12, 5001, 360, 20, 50, 65, 1, "Mad Spinner"}, {0x809B, 5001, 360, 20, 50, 65, 1, "Mad Spinner II"}, {0xD789, 25001, 360, 20, 50, 65, 1, "Mad Spinner: Wind"},
    {0x9EDC, 5010, 330, 22, 45, 87, 1, "Windmill"}, {0xD72B, 5010, 330, 22, 45, 87, 1, "Windmill II"}, {0x1A2B, 5015, 330, 22, 45, 87, 1, "Windmill: Wind"} };
enum { AL_N = sizeof kAl / sizeof kAl[0], AL_START = 0, AL_LOOP = 1, AL_END = 2, AL_AGAIN = 12000, AL_ALL_MS = 900, AL_ARMOUR = 40, AL_REACH_MAX = 480, AL_AFTER = 900, AL_SHOT_EACH = 1600, AL_SHOT_GAP = 350, AL_NEXT = 4 };
static int AlFind(int motion, uint32_t skill, int others, int* part) { for (int i = 0; i < AL_N; ++i) if (kAl[i].skill == skill && motion >= kAl[i].mo && motion <= kAl[i].mo + 2 && (others || !kAl[i].other)) { *part = motion - kAl[i].mo; return i; } return -1; }
// where in its animation an act begins (the transition into it says so), and whether the game's counter (+0x78) counts from there or from 0: told by what it shows first
static int AlOff(uint32_t act) { return act == 0x63BD ? 40 : act == 0x63BF ? 8 : act == 0x63BE ? 16 : 0; }
static float AlFrame(uint32_t act, float first, float cnt) { const int o = AlOff(act); return o && first < (float)o * 0.6f ? cnt + (float)o : cnt; }
static int AlEta(float fr, int x, int pct) { const float ms = ((float)x - fr) * 100000.0f / 60.0f / (float)(pct < 20 || pct > 400 ? 100 : pct); return ms < -9999 ? -9999 : (int)ms; }   // ms until frame x
static int AlLand(const AlRow* r, int k) { const int a = r->last + 8, b = r->free_ > a + AL_NEXT ? r->free_ : a + AL_NEXT; return k <= 0 ? a : b + AL_NEXT * (k > 3 ? 2 : k - 1); }   // the k-th answer lands here: the first when the blades are over, the others when he may act again
static int AlPct(int pct, int from, int len) { return pct >= 20 && pct <= 400 && from == 0 && len < 0 ? pct : 100; }   // the speed of an act (+0xA0: percent, from, how long), only when it is one speed all the way
static int AlReach(int now, int hitAt) { const int w = hitAt + 20; return hitAt > 700 || w <= now ? now : w > AL_REACH_MAX ? AL_REACH_MAX : w; }   // learnt: somebody was hit from so far away
static int AlOut(int part, int runs, int recent, int roll) { return recent > 0 || part != AL_START || runs >= AL_ALL_MS ? (recent > 0 || runs >= AL_ALL_MS) : roll; }   // does he leave it now? roll: his dice at the first one
#ifndef RX_PURE_ONLY
static int g_al_on = 1, g_al_others = 1, g_al_hold = 2500, g_al_leap = 50, g_al_reach0 = 330;
static struct { int on, row, part, recent, done, kind, roll[SP_N], tries[SP_N], st[SP_N], hits, far_, shots, leaps, early; uint32_t act, use; float first; ULONGLONG t0, endT, old[8], shotT, shot[SP_N]; int oldw; } g_al; static int g_al_reach[AL_N]; static volatile LONG g_al_n[6];   // spins, leaps, shots, answers, hits before the armour, you were thrown out of it
static void AlLoadIni(const char* ini) {
    g_al_on = GetPrivateProfileIntA("LoopPunish", "Enable", 1, ini) != 0; g_al_others = GetPrivateProfileIntA("LoopPunish", "Others", 1, ini) != 0; g_al_hold = EcClamp((int)GetPrivateProfileIntA("LoopPunish", "HoldMs", 2500, ini), 0, 10000); g_al_leap = EcClamp((int)GetPrivateProfileIntA("LoopPunish", "LeapPct", 50, ini), 0, 100);
    g_al_reach0 = EcClamp((int)GetPrivateProfileIntA("LoopPunish", "ReachCm", 330, ini), 150, AL_REACH_MAX); memset(&g_al, 0, sizeof g_al); for (int i = 0; i < AL_N; ++i) g_al_reach[i] = i ? kAl[i].reach : g_al_reach0;
    Log("LOOPPUNISH ini: Enable %d (Tornado Edge%s): out of its reach, %d ms without a swing into the armour, shots, then everybody when it ends", g_al_on, g_al_others ? ", Mad Spinner, Windmill" : "", g_al_hold); }
static void AlSay(ULONGLONG now) { static int nl; if (nl++ < 300) Log("LOOPPUNISH %s is over after %d ms: %s | %d leaps, %d shots, %d hits before the armour, %d answers at the end | it hit an enemy %d times, the furthest %d cm away (reach %d) | the last one looked at had seen %d before it in 12 s; so far %ld spins, %ld answers, %ld times thrown out of it",
    kAl[g_al.row].name, (int)(now - g_al.t0), g_al.kind ? "you were hit" : "nobody hit you", g_al.leaps, g_al.shots, g_al.early, g_al.done, g_al.hits, g_al.far_, g_al_reach[g_al.row], g_al.recent, g_al_n[0], g_al_n[3], g_al_n[5]); }
static void AlTick(void) {   // after SpTick (which moves everybody who is carried), before SlotTick
    if (!g_al_on || !g_sp_on || !g_am_state) { g_al.on = 0; g_al.endT = 0; return; } if (g_sp.on) { g_al.on = 0; g_al.endT = 0; return; }
    const uint64_t me = PlayerChar(), pc = me ? RxCtrl(me) : 0, row = pc ? RxRow(pc) : 0; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now; uint16_t mo = 0, pct = 100; uint32_t sk = 0; int part = 0;
    const int at = row && RxRd16(row + 0x20, &mo) && RxRd32(row + 0xDC, &sk) ? AlFind(mo, sk & 0xFFFF, g_al_others, &part) : -1, react = row && at < 0 && (mo >= 30000 || RxIsReact(mo));
    if (at < 0) { if (g_al.on) { g_al.on = 0; g_al.endT = now; g_al.kind = react; if (react) InterlockedIncrement(&g_al_n[5]); } if (!g_al.endT) return; if (react || !me || now - g_al.endT > AL_AFTER) { AlSay(now); g_al.endT = 0; return; } }
    float fr = 0; if (at >= 0) { const uint32_t act = ActIdOf(pc); RxRdF(pc + 0x78, &fr);
        if (!g_al.on || at != g_al.row || (part == AL_START && g_al.part != AL_START)) { if (g_al.endT || g_al.on) AlSay(now); SpInstall(); memset(g_sp.e, 0, sizeof g_sp.e); g_sp.endT = 0; if (!g_sp.rng) g_sp.rng = (uint32_t)now ^ 0x5E5E1234u; const int w = g_al.oldw; ULONGLONG o[8]; memcpy(o, g_al.old, sizeof o); memset(&g_al, 0, sizeof g_al); memcpy(g_al.old, o, sizeof o);
            g_al.on = 1; g_al.use = g_se.use; g_al.row = at; g_al.t0 = now; g_al.oldw = w + 1; g_al.old[w & 7] = now; InterlockedIncrement(&g_al_n[0]); }
        if (act != g_al.act || part != g_al.part) { g_al.act = act; g_al.first = fr; } g_al.part = part; fr = AlFrame(act, g_al.first, fr); { uint16_t p = 0, b = 1, n = 0; if (RxRd16(row + 0xA0, &p) && RxRd16(row + 0xA2, &b) && RxRd16(row + 0xA4, &n)) pct = (uint16_t)AlPct(p, (int16_t)b, (int16_t)n); } }
    const AlRow* const R = &kAl[g_al.row]; const int in = at >= 0, runs = (int)(now - g_al.t0), end = !in || part == AL_END, reach = g_al_reach[g_al.row];
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 1300); if (!n) return; int boss = 0; for (int i = 0; i < n; ++i) boss |= RxHasBossBar(l[i]);
    if (in && !boss && (end ? AlEta(fr, AlLand(R, 0), pct) > 260 : runs < g_al_hold)) g_if_safe = 1;   // a boss in his own fight goes on as he likes
    float pp[4]; if (!PlayerPos(pp)) return; int ways = 0; const int bare = in && part == AL_START && g_al.act == 0x63FD && fr < (float)AL_ARMOUR;
    for (int used = 0; used < n; ++used) {   // the nearest first
        int b = -1, bd = 1 << 30; for (int i = 0; i < n; ++i) if (l[i]) { const int d = RxDist(l[i], me); if (d < 0) { l[i] = 0; continue; } if (d < bd) { bd = d; b = i; } } if (b < 0) return; const uint64_t c = l[b]; l[b] = 0; if (!RxAliveEnemy(c, me)) continue;
        int s = -1; for (int i = 0; i < SP_N && s < 0; ++i) if (g_sp.e[i].c == c || !g_sp.e[i].c) s = i; if (s < 0) continue; SpEn* e = &g_sp.e[s]; if (!e->c) { e->c = c; g_al.roll[s] = (int)(RxRand(&g_sp.rng) % 100u) < g_al_leap; } int f = -1; g_al.recent = SePrior(c, SeOwn(kAl[g_al.row].skill), g_al.use, now, AL_AGAIN);   // how many of them he has seen himself
        const int hit = RxStateOf(c, now32) == RX_ST_REACT; if (in && hit && !g_al.st[s]) { ++g_al.hits; if (bd > g_al.far_ && bd < 700) g_al.far_ = bd; g_al_reach[g_al.row] = AlReach(reach, bd); } g_al.st[s] = hit;
        // 4. the stronger start, before the armour
        if (bare && !hit && g_al.early < 2 && e->stab != 3 && bd <= 420 && SpAble(c, e, now, &f)) { int fh = 0, br = 0; const uint32_t id = SpStabOf(c, f, AlEta(fr, AL_ARMOUR - 1, pct) * 60 / 1000, 0, &fh, &br); e->at = SpAtOf(c, br);
            if (id && SpGets(c, pp, bd, fh, e->at) && SpGo(c, id, pp, now32)) { e->stab = 3; ++g_al.early; InterlockedIncrement(&g_al_n[4]); SpIn(c, e, pp, bd, fh * 1000 / 60 - 20, 1, now); static int nl; if (nl++ < 200) Log("LOOPPUNISH enemy %p at %d cm: 0x%X before the armour (first hit frame %d)", (void*)c, bd, id, fh); continue; } }
        // 1. out of it
        if (in && !end && e->stab != 3 && bd < reach + 60 && now - e->lpT > 380 && now - e->noT > 150 && ways < 2 && (runs < g_al_hold || RxStateOf(c, now32) == RX_ST_FREE) && AlOut(part, runs, g_al.recent, g_al.roll[s]) && g_al.tries[s] < 12 && SpLeapable(c, now, g_al.recent > 0, &f)) { ++ways;
            const int ms = part == AL_START ? AlEta(fr, R->first, pct) - 20 : 300; e->left = 0; if (SpLeap(c, e, f, pp, bd, ms, now, "out of the axe")) { ++g_al.tries[s]; ++g_al.leaps; InterlockedIncrement(&g_al_n[1]); continue; } }
        // 3. a shot
        if (in && !end && !hit && bd >= 400 && now >= g_al.shotT && now >= g_al.shot[s] && SpAble(c, e, now, &f)) { const uint32_t id = SpShotOf(c, f); g_al.shot[s] = now + (id ? AL_SHOT_EACH : 5000); if (id && SpGo(c, id, pp, now32)) { g_al.shotT = now + AL_SHOT_GAP; e->left = 0; ++g_al.shots; InterlockedIncrement(&g_al_n[2]); static int nl; if (nl++ < 300) Log("LOOPPUNISH enemy %p at %d cm shoots into the spin: 0x%X", (void*)c, bd, id); continue; } }
        // 5. it ends
        if (!end || hit || e->after || g_al.done >= SpMost(n) || !SpAble(c, e, now, &f)) continue;
        if (!e->mv) { e->mv = SpStabOf(c, f, 45, 0, &e->fh, &e->brk); if (!e->mv) { e->after = 2; continue; } e->at = SpAtOf(c, e->brk); }
        if (in && AlEta(fr, AlLand(R, g_al.done), pct) > e->fh * 1000 / 60) continue;
        if (e->brk > 0 && e->at < SP_AT_CM && !SpGets(c, pp, bd, e->fh, e->at)) e->at = SP_AT_CM; if (!SpGets(c, pp, bd, e->fh, e->at) || !SpGo(c, e->mv, pp, now32)) { e->after = 2; continue; }
        e->after = 3; ++g_al.done; InterlockedIncrement(&g_al_n[3]); SpIn(c, e, pp, bd, e->fh * 1000 / 60 - 20, 1, now); static int nl; if (nl++ < 300) Log("LOOPPUNISH enemy %p at %d cm: 0x%X when it ends (first hit frame %d, you are at frame %.0f, carried %.0f cm)", (void*)c, bd, e->mv, e->fh, in ? fr : -1.0f, e->left);
    } }
#endif
