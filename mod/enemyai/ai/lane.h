// lane.h - [Flank] Narrow: a corridor, a bridge, a corner (user 2026-12-30 23:41 "review corridor crowding", 2026-12-31 12:16 yes to it). steer.h gives everybody a spot round you; between two walls most of those spots are in the wall,
// whoever got one walked straight at you instead, and six men stood in one heap: they blocked each other and one sweep hit them all.
// Now the ways out from you are looked at, LN_DIRS of them (a wall, no ground: a bridge counts too). Few open ones = narrow, and what is open falls into lanes (one on each side of you in a corridor). In each lane one or two press you
// (three in a corner), whoever attacks counts as one of them; the others stand in rows behind, LN_ROW apart and not in line, so that a sweep reaches the first row and the way in is free. They step to and fro there and move up when a place is free.
// Nobody waits in a queue: a shot, a leap, a reach that gets to you are his own business; only a man with others between him and you takes no attack turn while somebody in front has one (StBlocked, slots.h blk): he could not get to you with it.
// Pure part: tests/ai/lane_test.c. In the game: steer_tick.h (LnLook, StTick).
#pragma once
#include "steer.h"
enum { LN_DIRS = 24, LN_MAX = 10, LN_KEEP = 12, LN_NEAR = 450, LN_ROW = 290, LN_FIRST = 330, LN_ROWS = 5, LN_LANES = 4, LN_MIN = 3 /* so many of them, or there is nothing to sort */ };
typedef struct { float a, off; int w, len; } LnLane;   // where it runs (deg: its longest ways), how far beside you its middle is (cm, you may stand at one wall), how many open ways side by side, how far it goes (cm)
static int LnOpen(const uint8_t* len) { int n = 0; for (int i = 0; i < LN_DIRS; ++i) n += len[i] != 0; return n; }   // len: 0 = shut, else how far it is free, in LN_NEAR
static int LnNarrow(const uint8_t* len, int was) { const int n = LnOpen(len); return n > 0 && n <= (was ? LN_KEEP : LN_MAX); }
static int LnLanes(const uint8_t* len, LnLane* l) {
    int s = -1, k = 0; for (int i = 0; i < LN_DIRS && s < 0; ++i) if (!len[i]) s = i; if (s < 0) return 0;
    const float deg = 360.0f / LN_DIRS;
    for (int i = 1; i <= LN_DIRS; ++i) { if (!len[(s + i) % LN_DIRS]) continue; int w = 0, m = 0, best = 0, sum = 0; const int q0 = s + i;
        for (; len[(s + i) % LN_DIRS]; ++i, ++w) { const int v = len[(s + i) % LN_DIRS]; if (v > m) { m = v; best = sum = 0; } if (v == m) { ++best; sum += w; } }
        if (k < LN_LANES) { const float a = (float)q0 + (float)sum / (float)best; l[k].a = StNorm(a * deg); l[k].off = 270.0f * sinf(((float)q0 + (float)(w - 1) * 0.5f - a) * deg / 57.29578f); l[k].w = w; l[k].len = m * LN_NEAR; ++k; } }
    return k; }
static int LnWide(const LnLane* l) { return l->w >= 6 ? 3 : l->w >= 2 ? 2 : 1; }   // so many side by side
static float LnSide(int k, int of, int row, float r, const LnLane* l) {   // the k-th of a row, off the middle (deg); a row stands in the gaps of the one before
    if (of >= 3) { static const float o[3] = {0, 30, -30}; return o[k % 3] + (row & 1 ? 14.0f : 0); } if (of == 2 && l->w >= 6 && l->len < 900) return (k ? -18.0f : 18.0f) + (row & 1 ? 9.0f : 0);
    const float cm = l->off + (of == 2 ? (k ? -85.0f : 85.0f) + (row & 1 ? 45.0f : 0) : row & 1 ? 55.0f : row ? -55.0f : 0); return atan2f(cm, r) * 57.29578f; }
// jobs in a narrow place. row (in): 1 + his row before, 0 = none; out: nar 1 = go to na / nr, 2 = stay about where he is (the lane bends or ends before his row); blk: others stand between him and you
static void LnPlan(StE* e, int n, const LnLane* l, int nl) {
    if (n > ST_N) n = ST_N; int lane[ST_N], front[LN_LANES] = {0}, cnt[LN_LANES] = {0}, done[ST_N] = {0};
    for (int i = 0; i < n; ++i) { int b = 0; for (int k = 1; k < nl; ++k) if (StDiff(e[i].a, l[k].a) < StDiff(e[i].a, l[b].a)) b = k; lane[i] = b; front[b] += e[i].slot && e[i].d < 520; e[i].job = ST_J_NONE; e[i].spot = -1; e[i].nar = 0; }
    for (int i = 0; i < n; ++i) { e[i].blk = 0; for (int j = 0; j < n && !e[i].blk; ++j) e[i].blk = (uint8_t)(j != i && lane[j] == lane[i] && e[j].d < e[i].d - 120 && e[j].d < 520 && StDiff(e[j].a, e[i].a) < 24.0f); }
    for (;;) { int b = -1, bs = 1 << 30; for (int i = 0; i < n; ++i) { if (done[i] || !e[i].able || e[i].slot || e[i].cls == ST_C_NATIVE) continue; const int s = e[i].row ? (e[i].d + LN_FIRST + LN_ROW * (e[i].row - 1)) / 2 : e[i].d; if (s < bs) { bs = s; b = i; } }
        if (b < 0) break; done[b] = 1; const LnLane* L = &l[lane[b]]; const int of = LnWide(L), at = front[lane[b]] + cnt[lane[b]]++; int row = at / of; if (front[lane[b]] >= of && !row) row = 1; if (row >= LN_ROWS) row = LN_ROWS - 1;
        const int r = LN_FIRST + LN_ROW * row; e[b].row = (uint8_t)(row + 1); e[b].nr = r; e[b].na = StNorm(L->a + LnSide(at % of, of, row, (float)r, L));
        if (r <= L->len - 40) { e[b].nar = 1; e[b].job = ST_J_PRESS; } else if (e[b].d <= r + 350 && e[b].d > LN_FIRST + 150) { e[b].nar = 2; e[b].job = ST_J_PRESS; } else if (e[b].d <= r) { e[b].nar = 1; e[b].nr = L->len - 60 > LN_FIRST ? L->len - 60 : LN_FIRST; e[b].job = ST_J_PRESS; } }   // the last: he is nearer than he should be, back as far as it goes
}
