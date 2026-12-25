// found_groups_test.c - every enemy belongs to a group, and one that no list reaches gets a group of his own (ai/found_groups.h).
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(void) {
    // every placement the codes know lies in a group of its own side (DLC 2 map / the others)
    int bad = 0; for (int i = 0; i < SD_NPID; ++i) { g_el_map2 = 0; const int a = FgCovered((float)kSdPid[i].x, (float)kSdPid[i].z, 0x96); g_el_map2 = 1; bad += !a && !FgCovered((float)kSdPid[i].x, (float)kSdPid[i].z, 0xEA); } CK(bad == 0);
    // places that had no group until 2026-12-23, one of each kind
    static const int at[][3] = {{304923, 243219, 0} /* gaki pair at the first shrine */, {282796, 222424, 0}, {302374, 234741, 0} /* Raiju */, {279189, 171989, 0} /* a soldier we never add ourselves */, {201450, 206425, 0} /* Heian */,
        {198503, 261451, 0} /* Bakumatsu */, {242501, 124637, 0} /* a mission of DLC 1 */, {61136, 121898, 1} /* a mission of DLC 2 */};
    for (int i = 0; i < 8; ++i) { g_el_map2 = at[i][2]; if (!FgCovered((float)at[i][0], (float)at[i][1], at[i][2] ? 0xEA : 0x96)) printf("no group at %d %d\n", at[i][0], at[i][1]), ++fails; }
    // a found one: counts on its own map only, never twice, and there is an end
    g_el_map2 = 0; CK(!FgCovered(500000, 500000, 0x96)); const int q = FgAdd(500000, 500000, 1, 0x96); CK(q == EL_NPOCKET && q >= EL_POCKET_PAIRS && ElPk(q)->cx == 500000 && ElPk(q)->humans == 1);
    CK(FgCovered(502000, 500000, 0x96) && !FgCovered(503000, 500000, 0x96) && !FgCovered(500000, 500000, 0x35) && ElPkHere(q, 0x96) && !ElPkHere(q, 0x35));
    g_el_map2 = 1; CK(!FgCovered(500000, 500000, 0xEA)); CK(FgAdd(500000, 500000, 0, 0xEA) == EL_NPOCKET + 1 && FgCovered(500000, 500000, 0xEA) && !ElPkHere(0, 0xEA));   // pockets of the lists do not exist on the DLC 2 map, found ones do
    int n = 2; while (FgAdd((float)n * 10000, 0, 0, 1) >= 0) ++n; CK(n == EL_NDYN);
    printf(fails ? "found_groups_test: %d FAILED\n" : "found_groups_test: OK\n", fails); return fails != 0;
}
