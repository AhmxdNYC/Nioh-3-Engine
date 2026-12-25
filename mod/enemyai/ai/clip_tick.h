// clip_tick.h - nobody of ours below the ground (user 2026-12-24 21:32). Four times a second everybody of ours within 60 m is looked at with the game's own stage line test (scatter.h ScBelow). Is there no ground under him
// but some over his head for a second, he is below the world: within CT_FRESH of his arrival he is taken away and comes again on another spot (elite.h ElFell), later it is only logged. The summon service sees only those who drop 6 m.
#pragma once
#define CT_FRESH 15000u
static struct { uint32_t h; int below, in, said; ULONGLONG t, seen; } g_ct[48]; static int g_ct_n[2];
static void CtTick(void) {
    static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (now - t < 250) return; t = now; const uint64_t me = PlayerChar(); float pp[4]; if (!g_sc_fn || !me || !g_am_state || AiLoading() || AiStop() != 0 || !PlayerPos(pp)) return;
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, me, 6000); for (int i = 0; i < n; ++i) { uint32_t h = 0, key = 0; float p[3]; if (!RxRd32(l[i] + 4, &h) || !h || !BxExtraAlive(l[i], me)) continue; int our = 0; for (int q = 0; q < g_ours_n && !our; ++q) our = g_ours_h[q] == h; if (!our) continue;
        int s = -1, o = 0; for (int k = 0; k < 48 && s < 0; ++k) { if (g_ct[k].h == h) s = k; else if (g_ct[k].seen < g_ct[o].seen) o = k; } if (s < 0) { s = o; memset(&g_ct[s], 0, sizeof g_ct[s]); g_ct[s].h = h; g_ct[s].t = now; } __typeof__(g_ct[0])* c = &g_ct[s]; if (now - c->seen > 20000) { c->t = now; c->said = 0; } c->seen = now;
        if (now - c->t < 1500 || (g_rx_entering && g_rx_entering(l[i])) || !RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x114, &p[1]) || !RxRdF(l[i] + 0x118, &p[2]) || (p[0] == 0 && p[2] == 0)) { c->below = c->in = 0; continue; }   // he still rises out of the ground, or has no place yet
        const int b = ScBelow(ScGameRay, p); c->below = b == 2 ? c->below + 1 : 0; c->in = b == 1 ? c->in + 1 : 0; if (c->said || (c->below < 4 && c->in < 8)) continue; c->said = 1; ++g_ct_n[c->below < 4]; RxRd32(l[i], &key); const int ty = PlFind(key >> 4), back = c->below >= 4 && now - c->t < CT_FRESH;
        Log("CLIP %s 0x%X at %.0f %.0f %.0f, %.1f s after he came: %s%s", ty < 0 ? "enemy" : kPlName[kPlType[ty].name], h, p[0], p[1], p[2], (double)(now - c->t) / 1000, c->below >= 4 ? "below the ground" : "his feet are in the ground", back ? " -> another spot" : "");
        if (back && AiTake(h)) ElFell(h); } }
