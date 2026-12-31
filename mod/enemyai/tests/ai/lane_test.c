// lane_test.c - narrow places (ai/lane.h): what is one, the lanes, the rows, who is behind somebody
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../ai/lane.h"
static int fails;
#define CK(c) do { if (!(c)) { if (++fails < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint8_t L[LN_DIRS]; static StE E[ST_N];
// a corridor of that width in the direction ang, you off its middle by off; endF / endB = where it ends
static void Cor(float ang, float width, float off, float endF, float endB) { for (int k = 0; k < LN_DIRS; ++k) { const float a = (StNorm((float)k * 15.0f - ang)) * 0.0174533f, s = sinf(a), c = cosf(a); int q = 0;
        for (; q < 3; ++q) { const float r = (float)(LN_NEAR * (q + 1)), x = s * r + off, z = c * r; if (fabsf(x) > width / 2 || z > endF || z < -endB) break; } L[k] = (uint8_t)q; } }
static void Mk(int i, float a, int d, int cls, int slot) { memset(&E[i], 0, sizeof E[i]); E[i].c = (uint64_t)i + 1; E[i].a = StNorm(a); E[i].d = d; E[i].cls = (uint8_t)cls; E[i].able = 1; E[i].slot = (uint8_t)slot; E[i].spot = -1; }
int main(void) {
    LnLane l[LN_LANES]; memset(L, 3, sizeof L); CK(!LnNarrow(L, 0) && !LnNarrow(L, 1)); memset(L, 0, sizeof L); CK(!LnNarrow(L, 0));   // open ground; nothing known
    for (int ang = 0; ang < 180; ang += 5) for (int w = 250; w <= 450; w += 50) for (int off = -w / 2 + 70; off <= w / 2 - 70; off += 35) { Cor((float)ang, (float)w, (float)off, 5000, 5000); CK(LnNarrow(L, 0)); const int n = LnLanes(L, l); CK(n == 2); if (n == 2) { CK(StDiff(l[0].a, l[1].a) > 140 && l[0].len >= 450 && (StDiff(l[0].a, (float)ang) < 24 || StDiff(l[0].a, (float)ang + 180) < 24)); } }
    Cor(20, 900, 0, 5000, 5000); CK(!LnNarrow(L, 0)); Cor(0, 1400, 0, 5000, 100); CK(!LnNarrow(L, 0));   // 9 m wide; your back to one wall of a room
    // six from one side, the seventh from the other, a shooter
    Cor(0, 300, 0, 5000, 5000); int nl = LnLanes(L, l); for (int i = 0; i < 6; ++i) Mk(i, (float)(i * 7 % 13) - 6, 260 + 60 * i, ST_C_FRONT, 0); Mk(6, 178, 500, ST_C_QUICK, 0); Mk(7, 2, 900, ST_C_NATIVE, 0); LnPlan(E, 8, l, nl);
    { int r0 = 0, r1 = 0, r2 = 0; for (int i = 0; i < 6; ++i) { CK(E[i].job == ST_J_PRESS && E[i].nar == 1 && StDiff(E[i].na, 0) < 25); r0 += E[i].row == 1; r1 += E[i].row == 2; r2 += E[i].row == 3; } CK(r0 == LnWide(&l[0]) && r0 <= 2 && r1 == r0 && r2 == r0); CK(E[6].row == 1 && StDiff(E[6].na, 180) < 25 && !E[7].job && !E[0].blk && !E[6].blk && E[5].blk && E[4].blk); }
    for (int i = 0; i < 6; ++i) for (int j = i + 1; j < 6; ++j) { const float ax = sinf(E[i].na / 57.29578f) * E[i].nr, az = cosf(E[i].na / 57.29578f) * E[i].nr, bx = sinf(E[j].na / 57.29578f) * E[j].nr, bz = cosf(E[j].na / 57.29578f) * E[j].nr; CK(hypotf(ax - bx, az - bz) > 130); CK(fabsf(ax) < 140); }   // apart, and inside the walls
    // two of them attack: they are the first row
    Mk(0, 0, 200, ST_C_FRONT, 1); Mk(1, 5, 260, ST_C_FRONT, 1); for (int i = 2; i < 5; ++i) Mk(i, 0, 300 + 80 * i, ST_C_FRONT, 0); LnPlan(E, 5, l, nl); CK(!E[0].job && !E[1].job && E[2].row >= 2 && E[3].row >= 2 && E[4].row >= 2 && E[2].blk);
    // the row stays his while two change places by a step
    for (int i = 0; i < 6; ++i) Mk(i, 0, 300 + 100 * i, ST_C_FRONT, 0); LnPlan(E, 6, l, nl); { int r[6]; for (int i = 0; i < 6; ++i) r[i] = E[i].row; E[1].d += 110; E[2].d -= 20; for (int i = 0; i < 6; ++i) { E[i].job = 0; } LnPlan(E, 6, l, nl); for (int i = 0; i < 6; ++i) CK(E[i].row == r[i]); }
    // it bends after 5 m: whoever is farther back stays there, nobody is sent into the wall
    Cor(0, 300, 0, 500, 5000); nl = LnLanes(L, l); for (int i = 0; i < 6; ++i) Mk(i, 0, 300 + 110 * i, ST_C_FRONT, 0); LnPlan(E, 6, l, nl); for (int i = 0; i < 6; ++i) CK(E[i].nar == 2 ? E[i].d > 450 : !E[i].job || E[i].nr <= 450);
    srand(5); for (int t = 0; t < 20000; ++t) { for (int k = 0; k < LN_DIRS; ++k) L[k] = (uint8_t)(rand() % 3 ? 0 : rand() % 4); if (!LnNarrow(L, 1)) continue; nl = LnLanes(L, l); CK(nl >= 1 && nl <= LN_LANES); const int n = 1 + rand() % 24; for (int i = 0; i < n; ++i) { Mk(i, (float)(rand() % 360), 100 + rand() % 2000, rand() % 3, rand() % 5 == 0); E[i].row = (uint8_t)(rand() % 6); } LnPlan(E, n, l, nl); for (int i = 0; i < n; ++i) if (E[i].job) CK(E[i].able && !E[i].slot && E[i].cls && E[i].nar && E[i].row >= 1 && E[i].row <= LN_ROWS && E[i].nr >= LN_FIRST - 1); }
    printf("lane_test: %d failed\n", fails); return fails != 0; }
