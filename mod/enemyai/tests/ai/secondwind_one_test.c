// secondwind_one_test: [SecondWind] AlwaysOne (ai/secondwind_one.h): off = the chance as before; on = one of every group, passed on when he dies too early, never two. The groups here are played with the same steps as SwTick.
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../../ai/secondwind_one.h"
static int bad;
#define CK(c) do { if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
enum { N = 48 };
static SwOneE e[N]; static int pos[N], has[N], low[N], hp[N], turned, grp, rolls;   // has = has an entry; pos in m on a line; a group = 30 m
static void New(int n, int step) { memset(e, 0, sizeof e); memset(has, 0, sizeof has); memset(low, 0, sizeof low); memset(hp, 0, sizeof hp); turned = rolls = 0; for (int i = 0; i < n; ++i) { hp[i] = 100; pos[i] = i * step; } }
static int Near(int a, int b) { const int d = pos[a] - pos[b]; return d <= 30 && d >= -30; }
static void Table(int c) { for (int i = 0; i < N; ++i) { if (!has[i]) memset(&e[i], 0, sizeof e[i]); e[i].live = has[i] && hp[i] > 0; e[i].near_ = has[i] && c >= 0 && i != c && Near(i, c); } }
static void Tick(int one, int pct, uint32_t r) {
    Table(-1); if (one) { int open[N]; for (int i = 0; i < N; ++i) open[i] = has[i] && SwOneOpen(e, N, i); for (int i = 0; i < N; ++i) if (open[i]) has[i] = 0; }
    for (int i = 0; i < N; ++i) { if (hp[i] <= 0) continue;
        if (!has[i] && low[i]) { if (one) { int done; Table(i); const int g = SwOneJoin(e, N, &done); if (g) { has[i] = 1; e[i].st = 4; e[i].grp = g; e[i].done = done; continue; } }
            ++grp; ++rolls; const int won = SwWon(one, 0, r, pct); for (int j = 0; j < N; ++j) if (j == i || (!has[j] && hp[j] > 0 && Near(i, j))) { has[j] = 1; memset(&e[j], 0, sizeof e[j]); e[j].grp = grp; e[j].st = j == i && won ? 5 : 4; } }
        if (has[i] && e[i].st == 5 && low[i]) e[i].st = 1; } }
static int Chosen(void) { int w = -1, n = 0; for (int i = 0; i < N; ++i) if (has[i] && hp[i] > 0 && (e[i].st == 1 || e[i].st == 5)) { w = i; ++n; } CK(n <= 1); return w; }
static void Turn(int k) { for (int q = 0; q < N; ++q) if (has[q] && e[q].grp == e[k].grp) e[q].done = 1; e[k].st = 2; ++turned; low[k] = 0; }
int main(void) {
    for (uint32_t r = 0; r < 300; ++r) for (int p = 0; p <= 100; p += 10) { CK(SwWon(0, 0, r, p) == ((int)(r % 100u) < p)); CK(SwWon(1, 0, r, p) && SwWon(0, 1, r, p)); }
    // off: a lost roll stays lost, a dead winner is not replaced
    New(4, 5); low[0] = 1; Tick(0, 50, 70); CK(Chosen() < 0 && rolls == 1); low[1] = low[2] = 1; for (int i = 0; i < 5; ++i) Tick(0, 50, 0); CK(Chosen() < 0 && rolls == 1);
    New(4, 5); low[0] = 1; Tick(0, 50, 10); CK(Chosen() == 0); hp[0] = 0; low[1] = 1; for (int i = 0; i < 5; ++i) Tick(0, 50, 0); CK(Chosen() < 0 && rolls == 1);
    // on: always, whatever the chance
    New(4, 5); low[2] = 1; Tick(1, 0, 99); CK(Chosen() == 2); low[0] = low[1] = low[3] = 1; for (int i = 0; i < 5; ++i) { Tick(1, 0, 99); CK(Chosen() == 2); }
    // he dies too early: the next, and the next
    hp[2] = 0; Tick(1, 0, 99); CK(Chosen() == 0); hp[0] = 0; Tick(1, 0, 99); CK(Chosen() == 1); Turn(1);
    for (int i = 0; i < 9; ++i) { Tick(1, 0, 99); CK(Chosen() < 0); } hp[1] = 0; for (int i = 0; i < 9; ++i) { Tick(1, 0, 99); CK(Chosen() < 0); } CK(turned == 1);   // one has turned, and he is dead: nobody else
    // the next one is not wounded yet: it waits for him
    New(3, 5); low[0] = 1; Tick(1, 0, 0); hp[0] = 0; Tick(1, 0, 0); CK(Chosen() < 0); low[2] = 1; Tick(1, 0, 0); CK(Chosen() == 2);
    // somebody joins: beside the chosen one he waits, beside a group that had its one he gets nothing
    New(3, 5); hp[2] = 0; low[0] = 1; Tick(1, 0, 0); hp[2] = 100; low[2] = 1; Tick(1, 0, 0); CK(Chosen() == 0); hp[0] = 0; Tick(1, 0, 0); CK(Chosen() == 2);
    New(3, 5); hp[2] = 0; low[0] = 1; Tick(1, 0, 0); Turn(0); hp[2] = 100; low[2] = 1; Tick(1, 0, 0); CK(Chosen() < 0 && rolls == 1);
    // two groups 100 m apart: one each
    New(2, 100); low[0] = 1; Tick(1, 0, 0); CK(Chosen() == 0); Turn(0); low[1] = 1; Tick(1, 0, 0); CK(Chosen() == 1);
    // switched on in the middle of a group that lost its roll by chance: open again; one that had its one stays done
    New(3, 5); low[0] = 1; Tick(0, 50, 99); CK(Chosen() < 0); Tick(1, 50, 99); CK(Chosen() == 0); Turn(0); Tick(0, 50, 0); low[1] = 1; Tick(1, 50, 0); CK(Chosen() < 0);
    // by chance, many times over: never two of one group, and somebody turns whenever one lives through it
    { uint32_t x = 12345; for (int t = 0; t < 3000; ++t) { New(6, 5); for (int s = 0; s < 60; ++s) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; const int i = (int)(x >> 8) % 6, w0 = Chosen(); if (x & 1) low[i] = 1; else if (!(x & 6) && low[i]) hp[i] = 0; Tick(1, 0, x); const int w = Chosen(); if (w >= 0 && w == w0 && !(x & 0x70)) Turn(w); CK(turned <= 1); } } }
    if (!bad) puts("secondwind_one_test: ok"); return bad != 0; }
