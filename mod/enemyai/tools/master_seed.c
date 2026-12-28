// master_seed.c - chooses SD_MASTER (ai/spawn_seed.h), the world everybody has who installs the mod (user 2026-12-28 07:54: "make it a bit more interesting with good template use for adds and on the high end").
//   master_seed.exe [how many seeds]   prints the best ones; run it again when SD_VER changes and put the best into SD_MASTER
// A world is worth: many enemies (the whole game, every state of the map), field bosses, recipes and garrisons, both DLCs, and that you do not meet the same kind again in the next groups along the way.
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../ai/elite.h"
static SdAns A[SD_NGROUP]; static float X[SD_NGROUP], Z[SD_NGROUP];
typedef struct { uint64_t seed; double v; long adds, boss, rc, dlc, same, pair; } Sc;
static Sc Score(uint64_t seed) { Sc s = {seed, 0, 0, 0, 0, 0, 0, 0}; SdWorld(seed, A);
    for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; const int k = g->h > 0; const SdAns* a = &A[i]; s.adds += a->na[k]; s.boss += a->nb; if (a->plan[k] == PL_SIG || a->plan[k] == PL_GARR) s.rc += a->na[k]; for (int q = 0; q < a->na[k]; ++q) s.dlc += SdDlc(kSdType[a->a[k][q]].key);
        if (!a->na[k]) continue; const int n0 = kPlType[PlFind(kSdType[a->a[k][0]].key)].name; for (int j = i - 1; j >= 0 && kSdGroup[j].tab == g->tab; --j) { const int m = kSdGroup[j].h > 0; if (!A[j].na[m] || hypotf(X[i] - X[j], Z[i] - Z[j]) > 10000.0f) continue; ++s.pair; s.same += kPlType[PlFind(kSdType[A[j].a[m][0]].key)].name == n0; } }
    s.v = (double)s.adds + 6.0 * s.boss + 0.5 * s.rc + 0.4 * s.dlc - 1500.0 * s.same / (s.pair + 1); return s; }
static int Cmp(const void* a, const void* b) { const double d = ((const Sc*)b)->v - ((const Sc*)a)->v; return d > 0 ? 1 : d < 0 ? -1 : 0; }
int main(int c, char** v) { const int n = c > 1 ? atoi(v[1]) : 500; Sc* L = calloc((size_t)n, sizeof *L); for (int i = 0; i < SD_NGROUP; ++i) SdPos(kSdGroup[i].owner, &X[i], &Z[i]); double sum = 0;
    for (int i = 0; i < n; ++i) { L[i] = Score(SdMix((uint64_t)i + 20261228u) & 0xFFFFFFFFFFull); sum += L[i].v; } qsort(L, (size_t)n, sizeof *L, Cmp);
    printf("%d worlds, average value %.0f\n", n, sum / n); for (int i = 0; i < 6 && i < n; ++i) { char t[SD_BOX]; SdWorldText(L[i].seed, t); printf("0x%010llXull  %s  value %.0f: %ld adds, %ld field bosses, %ld by recipes and garrisons, %ld from the DLCs, same kind as a neighbour %.1f %%\n", (unsigned long long)L[i].seed, t, L[i].v, L[i].adds, L[i].boss, L[i].rc, L[i].dlc, 100.0 * L[i].same / L[i].pair); }
    printf("the last: %ld adds, %ld field bosses\n", L[n - 1].adds, L[n - 1].boss); return 0; }
