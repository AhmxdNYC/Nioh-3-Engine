// wave_show_test.c - the table of the wave tests and when the next wave comes (ai/wave_show.h).
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/wave_show.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    for (int i = 0; i < WS_N; ++i) { const WsShow* s = &kWs[i]; const int w = WsWaves(s); CK(w >= 2 && w <= 5 && WsCount(s, -1) <= WS_MEN); for (int k = 0; k < w; ++k) CK(WsCount(s, k) >= 1);
        for (int k = 0; k < WS_P; ++k) { if (!s->p[k].n) continue; if (s->p[k].chr == WS_BOSS) { CK(s->p[k].wave && s->p[k].n == 1 && s->p[k].dist >= 1800); continue; } const int t = PlFind(s->p[k].chr); if (t < 0 || !(kPlType[t].fl & PL_F_ADD) || SpawnDenied(s->p[k].chr)) { printf("test %d: character %u may not be added\n", i + 1, s->p[k].chr); ++fails; continue; }
            CK(s->p[k].wave < w && (s->p[k].dist >= 500 || (s->p[k].dist == 0 && s->p[k].wave))); CK(!kPlType[t].human || !s->p[k].wave || s->p[k].dist >= 1800); printf("%2d %-18s wave %d: %dx %s, %d HP\n", i + 1, s->name, s->p[k].wave + 1, s->p[k].n, kPlName[kPlType[t].name], kPlType[t].hp); } }
    CK(!WsDue(WS_HALF, 0, 4, 1, 0, 4, 0, 0) && WsDue(WS_HALF, 0, 4, 2, 0, 4, 0, 0) && WsDue(WS_HALF, 0, 3, 2, 0, 3, 0, 0) && !WsDue(WS_HALF, 0, 1, 0, 0, 1, 0, 0) && !WsDue(WS_HALF, 0, 6, 3, 0, 3, 0, 0) && WsDue(WS_HALF, 0, 6, 5, 0, 3, 0, 0));   // third wave: one of the six is left
    CK(!WsDue(WS_ALL, 0, 2, 1, 0, 1, 0, 0) && WsDue(WS_ALL, 0, 1, 1, 0, 1, 0, 0) && !WsDue(WS_HURT, 35, 1, 0, 36, 1, 0, 0) && WsDue(WS_HURT, 35, 1, 0, 35, 1, 0, 0) && WsDue(WS_HURT, 35, 1, 1, 0, 1, 0, 0));
    CK(WsMost(&kWs[0]) == 1 && WsMost(&kWs[1]) == 5 && WsMost(&kWs[2]) == 2 && WsMost(&kWs[3]) == 7 && WsMost(&kWs[4]) == 4); for (int i = 0; i < WS_N; ++i) CK(WsMost(&kWs[i]) <= 7);
    CK(WsDue(WS_HALF, 0, 3, 0, 0, 3, 10, 10000) && !WsDue(WS_HALF, 0, 3, 0, 0, 3, 10, 9999) && !WsDue(WS_ALL, 0, 3, 0, 0, 3, 0, 999999) && !WsDue(WS_HALF, 0, 0, 0, 0, 3, 10, 20000));   // in time, whatever is left; 0 = never by time
    for (int i = 0; i < WS_N; ++i) for (int w = 0; w < 4; ++w) CK(!kWs[i].tr[w].trig ? !kWs[i].tr[w].sec && (w == 3 || !kWs[i].tr[w + 1].trig) : kWs[i].tr[w].trig == WS_TIME ? kWs[i].tr[w].sec == 8 : kWs[i].tr[w].trig == WS_ALL ? !kWs[i].tr[w].sec : kWs[i].tr[w].sec >= 10 && kWs[i].tr[w].sec <= 40);
    CK(!WsDue(WS_TIME, 0, 3, 3, 0, 3, 8, 7999) && WsDue(WS_TIME, 0, 3, 0, 0, 3, 8, 8000) && WsDue(WS_TIME, 0, 3, 3, 0, 3, 8, 0) && !WsDue(WS_TIME, 0, 3, 2, 0, 3, 8, 0));   // by the clock alone; nobody of the wave ever stood: at once
    CK(WsWaves(&kWs[37]) == 5 && WsCount(&kWs[37], -1) == 14 && WsMost(&kWs[37]) == WS_LIVE);
    for (int n = 1; n <= 6; ++n) for (int k = 0; k < n; ++k) { float a, d, a0 = 0; WsFront(k, n, 0, 600, &a, &d); CK(fabsf(a) <= 40.0f && d >= 700 && d <= 1400); if (k) { WsFront(k - 1, n, 0, 600, &a0, &d); CK(a - a0 >= 14.0f); } WsFront(k, n, 1, 1800, &a, &d); CK(d == 1500.0f); WsFront(k, n, 1, 1400, &a, &d); CK(d == 1700.0f); }   // the first wave: all of them in the picture
    CK(WsWhich("TEST 1") == 1 && WsWhich("test11") == 11 && WsWhich(" Test 7 ") == 7 && WsWhich("TEST 0") == 0 && WsWhich("TEST") == -1 && WsWhich("TEST 70") == 70 && WsWhich("TEST 71") == -1 && WsWhich("TEST 1x") == -1 && WsWhich("W1RJ-HS34-6ADR") == -1 && WsWhich("") == -1);
    { int n[3] = {0}, kappa = 0; for (int i = 0; i < WS_N; ++i) { const int v = WsSorts()[i]; ++n[v & 3]; if (v & 4) { ++kappa; printf("round Kappa: %s\n", kWs[i].name); } for (int q = 0; q < i; ++q) CK(strcmp(kWs[i].name, kWs[q].name)); }
      printf("humans alone %d, humans and yokai %d, yokai alone %d, round Kappa %d\n", n[0], n[1], n[2], kappa); CK(n[WS_S_MEN] >= 18 && n[WS_S_MIX] >= 20 && n[WS_S_YOKAI] >= 25 && kappa >= 2 && kappa <= 4); }
    for (int i = 0; i < WS_N; ++i) { uint32_t c[WS_P]; int m = 0; for (int k = 0; k < WS_P; ++k) if (kWs[i].p[k].n) { int d = 0; for (int q = 0; q < m; ++q) d |= c[q] == kWs[i].p[k].chr; if (!d) c[m++] = kWs[i].p[k].chr; } CK(m <= 8); }   // all of them can be loaded ahead (N3_EN_PRELOAD)
    { int c[3] = {0}; for (uint32_t r = 0; r < 1000; ++r) ++c[WsSortFor(r)]; CK(c[0] == 400 && c[1] == 350 && c[2] == 250); }
    printf(fails ? "wave_show_test: %d FAILED\n" : "wave_show_test: OK\n", fails); return fails != 0;
}
