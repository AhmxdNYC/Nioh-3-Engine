// boss_limit_test.c - how many of ours near a boss, and where (the pure part of ai/boss_limit.h)
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/boss_limit.h"
#include "../../ai/boss_swap.h"
#define CK(c) do { if (!(c)) { printf("boss_limit_test: line %d: %s (%d)\n", __LINE__, #c, i); return 1; } } while (0)
int main(void) {
    int i = 0, three = 0; const float R = 5000.0f;
    // the table: sorted, every place of boss_swap.h is in it and is no quest boss
    for (i = 0; i < NB_N; ++i) { CK(!i || kNb[i - 1].pid < kNb[i].pid); CK(NbFind(kNb[i].pid) == i && kNb[i].where[0] && kNb[i].who[0]); }
    for (i = 0; i < BS_N; ++i) { const int r = NbFind(kBs[i].pid); if (kBs[i].field == BS_WAVE) CK(r < 0); else CK(r >= 0 && !kNb[r].quest); }
    i = NbFind(176866); CK(i >= 0 && !kNb[i].quest); CK(NbFind(1) < 0 && NbFind(4294967295u) < 0);
    // two, three at about one in three, always the same answer
    for (i = 0; i < NB_N; ++i) { const int a = NbAllow(kNb[i].pid, 2, 33); CK(a == 2 || a == 3); CK(a == NbAllow(kNb[i].pid, 2, 33)); CK(NbAllow(kNb[i].pid, 2, 0) == 2 && NbAllow(kNb[i].pid, 2, 100) == 3 && NbAllow(kNb[i].pid, 0, 0) == 0); three += a == 3; }
    CK(three * 100 > NB_N * 24 && three * 100 < NB_N * 42);
    { int s = 0; for (i = 0; i < BS_N; ++i) s += kBs[i].field != BS_WAVE && NbAllow(kBs[i].pid, 2, 33) == 3; CK(s >= 2 && s <= 8); }
    // near: inside the circle, on the same level; radius 0 = off
    i = NbFind(48926); const float x = (float)kNb[i].x, y = (float)kNb[i].y, z = (float)kNb[i].z;
    { const float in[3] = {x + 4990, y, z}, out[3] = {x + 5010, y, z}, up[3] = {x, y + 2600, z}, dn[3] = {x, y - 2400, z}, diag[3] = {x + 3600, y, z + 3600}; CK(NbNear(i, in, R) && !NbNear(i, out, R) && !NbNear(i, up, R) && NbNear(i, dn, R) && !NbNear(i, diag, R) && !NbNear(i, in, 0));
    // what was sent counts by where he was wanted or where he came out, once
      NbOne l[4]; memset(l, 0, sizeof l); CK(NbSent(l, 4, i, R) == 0); l[0].on = 1; memcpy(l[0].a, in, 12); memcpy(l[0].b, out, 12); l[1].on = 1; memcpy(l[1].a, out, 12); memcpy(l[1].b, in, 12); l[2].on = 1; memcpy(l[2].a, in, 12); memcpy(l[2].b, in, 12); CK(NbSent(l, 4, i, R) == 3); l[3].on = 1; memcpy(l[3].a, out, 12); memcpy(l[3].b, out, 12); CK(NbSent(l, 4, i, R) == 3); l[2].on = 0; CK(NbSent(l, 4, i, R) == 2); }
    // room: the dead count, and those from before a warp; never below 0
    CK(NbRoom(2, 0, 0, 0) == 2 && NbRoom(2, 1, 1, 0) == 1 && NbRoom(2, 2, 0, 0) == 0 && NbRoom(2, 0, 2, 0) == 0 && NbRoom(3, 1, 0, 1) == 1 && NbRoom(2, 5, 7, 3) == 0);
    { int a = 4, b = 1; NbTrim(3, &a, &b); CK(a == 3 && b == 0); a = 1; b = 2; NbTrim(2, &a, &b); CK(a == 1 && b == 1); a = 3; b = 1; NbTrim(0, &a, &b); CK(!a && !b); a = 1; b = 0; NbTrim(3, &a, &b); CK(a == 1 && !b); }
    CK(NbFirst(1, 9, 2, 1) && !NbFirst(2, 1, 1, 9) && NbFirst(1, 1, 1, 2) && !NbFirst(1, 2, 1, 1) && !NbFirst(1, 1, 1, 1));
    // the places: the same every time, 4.5 to 7.5 m from the middle, apart from each other
    for (i = 0; i < 1500; ++i) { float p[3][2], q[2]; for (int k = 0; k < 3; ++k) { NbSpot(i, k, 1000, 2000, &p[k][0], &p[k][1]); NbSpot(i, k, 1000, 2000, &q[0], &q[1]); CK(p[k][0] == q[0] && p[k][1] == q[1]); const float d = hypotf(q[0] - 1000, q[1] - 2000); CK(d >= 445 && d <= 755); }
        CK(hypotf(p[0][0] - p[1][0], p[0][1] - p[1][1]) > 350 && hypotf(p[1][0] - p[2][0], p[1][1] - p[2][1]) > 350 && hypotf(p[0][0] - p[2][0], p[0][1] - p[2][1]) > 350); }
    puts("boss_limit_test: ok"); return 0;
}
