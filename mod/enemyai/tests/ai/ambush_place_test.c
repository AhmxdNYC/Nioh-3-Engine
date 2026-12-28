// ambush_place_test.c - in a fixed world the same ambush at the same place (ai/ambush_place.h). Run from mod/enemyai.
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/wave_show.h"
#include "../../ai/ambush_site.h"
#include "../../ai/ambush.h"
#include <math.h>
static int fails, checks;
#define CK(x) do { ++checks; if (!(x)) { ++fails; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
int main(void) {
    static uint8_t st[AB_NZ]; int m = 0, a = -1, b = -1; for (int i = kAbMap[0].first; i < kAbMap[0].first + kAbMap[0].n && a < 0; ++i) for (int j = i + 1; j < kAbMap[0].first + kAbMap[0].n; ++j) { const float d = sqrtf(AbD2(i, j)); if (d > 4000 && d < 9000) { a = i; b = j; break; } } CK(a >= 0);
    st[a] = st[b] = AB_ARMED; const float ax = kAbZone[a][0] * 10.0f, az = kAbZone[a][1] * 10.0f, bx = kAbZone[b][0] * 10.0f, bz = kAbZone[b][1] * 10.0f, r = 12000.0f, mx = (ax + bx) / 2, mz = (az + bz) / 2, ux = (bx - ax) / hypotf(bx - ax, bz - az), uz = (bz - az) / hypotf(bx - ax, bz - az);
    // between two of them: a step to one side or the other decided
    CK(AbWho(7, m, st, mx - ux * 100, mz - uz * 100, r) == a && AbWho(7, m, st, mx + ux * 100, mz + uz * 100, r) == b);
    ApPut(7, m, a, mx - ux * 100, mz - uz * 100); for (int k = -20; k <= 20; ++k) CK(AbWho(7, m, st, mx + ux * 100 * k, mz + uz * 100 * k, r) == a);   // he has met a here: a, 20 m to either side
    CK(AbWho(8, m, st, mx + ux * 100, mz + uz * 100, r) == b && AbWho(0, m, st, mx + ux * 100, mz + uz * 100, r) == b);   // another world, random spawns: as before
    st[a] = AB_SPENT; CK(AbWho(7, m, st, mx, mz, r) == b); st[a] = AB_ARMED;   // it is over: the next one
    // a belongs to that place: 60 m on b comes although a is nearer; with b gone, a after all
    { const float x = ax - ux * 6000, z = az - uz * 6000; CK(hypotf(x - mx, z - mz) > AP_SAME); if (hypotf(x - bx, z - bz) < 20000) CK(AbWho(7, m, st, x, z, 20000) == b); st[b] = AB_OFF; CK(AbWho(7, m, st, x, z, 20000) == a); st[b] = AB_ARMED; }
    CK(AbWho(7, -1, st, mx, mz, r) < 0); memset(st, 0, sizeof st); CK(AbWho(7, m, st, mx, mz, r) < 0);
    CK(ApHas(7, m, a) == 0 && ApHas(7, m, b) < 0 && ApHas(8, m, a) < 0); for (int i = 0; i < AP_N + 5; ++i) ApPut(9, 1, i, 0, 0); CK(g_ap_n == AP_N && ApHas(7, m, a) < 0 && ApHas(9, 1, AP_N + 4) >= 0);   // full: the oldest goes
    printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
