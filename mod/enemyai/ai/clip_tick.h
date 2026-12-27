// clip_tick.h - nobody of ours below the ground, at any time (user 2026-12-24 21:32; 2026-12-26 19:21 "a universal check"). Four times a second everybody of ours within 90 m (adds, garrisons, elites, ambush waves, the Biwa) is
// looked at with the game's own stage line test (scatter.h ScBelow), and who is below the ground is taken away and comes again with the wave entrance (elite.h ElFell). Enemies of the game are never touched. Three cases:
//   CtBelow  no ground under him but some over his head: he is below the world. A second of it; later than CT_FRESH after he came 3 s, and no ground 40 m further down either (a flying one under a bridge, a jump)
//   CtIn     his feet are 60 cm and more in the ground: 2 s; later 5 s in which he has not moved 1 m
//   CtLower  he stands, but 2 m and more under the place he was given, with ground over his head which his place did not have: he fell through onto something below. Only while he is fresh and has not noticed you (nobody jumps down a ledge then)
// Until 2026-12-26 only the first 15 s counted, who was in the ground was only logged, and the next one had to wait for a spot out of your sight. The summon service (enemies_game.h) sees those who drop 6 m at once.
#pragma once
#include "clip.h"
static struct { uint32_t h; int st, k, said, miss; float at[3]; ULONGLONG t, seen; } g_ct[64]; static int g_ct_n[4];
static void CtTick(void) {
    static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (now - t < 250) return; t = now; const uint64_t me = PlayerChar(); float pp[4]; if (!g_sc_fn || !me || !g_am_state || AiLoading() || AiStop() != 0 || !PlayerPos(pp)) return;
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 9000); for (int i = 0; i < n; ++i) { uint32_t h = 0, key = 0; float p[3]; if (!RxRd32(l[i] + 4, &h) || !h || !BxExtraAlive(l[i], me)) continue; int our = 0; for (int q = 0; q < g_ours_n && !our; ++q) our = g_ours_h[q] == h; if (!our) continue;
        int s = -1, o = 0; for (int k = 0; k < 64 && s < 0; ++k) { if (g_ct[k].h == h) s = k; else if (g_ct[k].seen < g_ct[o].seen) o = k; } if (s < 0) { s = o; memset(&g_ct[s], 0, sizeof g_ct[s]); g_ct[s].h = h; g_ct[s].t = now; } __typeof__(g_ct[0])* c = &g_ct[s]; if (now - c->seen > 20000) { c->t = now; c->said = c->miss = 0; } c->seen = now;
        if (now - c->t < 1500 || (g_rx_entering && g_rx_entering(l[i])) || !RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x114, &p[1]) || !RxRdF(l[i] + 0x118, &p[2]) || (p[0] == 0 && p[2] == 0)) { c->st = c->k = 0; continue; }   // he still rises out of the ground, or has no place yet
        RxRd32(l[i], &key); LwNote(l[i], key >> 4);   // has he an entrance?
        struct ElLast* rec = ElLastOf(h); const int fresh = now - c->t < CT_FRESH, aw = RxAwareRead(l[i]) == 1; const int st = CtState(ScGameRay, p, rec && rec->camp < GV_CAMP ? rec->p : 0, fresh, aw);
        if (!st) { c->st = c->k = 0; continue; } if (st != c->st || (st == CT_IN && !fresh && ScD2(p, c->at) > 100.0f * 100.0f)) { c->st = st; c->k = 0; memcpy(c->at, p, 12); } if (++c->k < CtNeed(st, fresh) || c->said) continue;
        static const char* const kSt[4] = {"", "below the ground", "his feet are in the ground", "under the ground beside his place"}; const int ty = PlFind(key >> 4), ok = rec && AiTake(h);
        if (!ok && ++c->miss < 4) { c->k = 0; continue; }   // the service did not give him up: asked again
        ++g_ct_n[st]; Log("CLIP %s 0x%X at %.0f %.0f %.0f, %.1f s after he came: %s%s%s", ty < 0 ? "enemy" : kPlName[kPlType[ty].name], h, p[0], p[1], p[2], (double)(now - c->t) / 1000, kSt[st], aw ? ", he knew about you" : "", ok ? " -> taken away, he comes again" : " and cannot be taken away");
        if (!ok) { c->said = 1; continue; }
        g_el_below = 1; g_el_belowaw = aw && ScD2(p, pp) < 5000.0f * 5000.0f; g_el_belowold = !fresh; ElFell(h); g_el_below = g_el_belowaw = g_el_belowold = 0; memset(c, 0, sizeof *c); } }   // the next one may get the same handle (same owner, same digit): he is looked at anew
