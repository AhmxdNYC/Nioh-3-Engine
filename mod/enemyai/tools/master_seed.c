// master_seed.c - chooses SD_MASTER (ai/spawn_seed.h), the world everybody has who installs the mod (user 2026-12-28 07:54: "make it a bit more interesting with good template use for adds and on the high end"; 10:10: "a lot of
// interesting compositions, templates are ok").
//   master_seed.exe waves   what comes with every wave of the lesser crucibles in the master world
//   master_seed.exe [how many seeds] [old = by the rules of every other world]   prints the best ones; run it again when SD_VER or a rule changes and put the best into SD_MASTER
// A world is worth: groups that are a designed one (recipe, garrison) and many different ones of those, as evenly as can be; adds who do different things (classes) and are not all of one name; no neighbour within 100 m with the
// same idea or the same first man; then many enemies, field bosses and both DLCs. The waves of the lesser crucibles are written by hand (ai/crucible_hand.h), the same in every world.
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../ai/elite.h"
static SdAns A[SD_NGROUP]; static SdWave V[CW_N]; static float X[SD_NGROUP], Z[SD_NGROUP];
typedef struct { uint64_t seed; double v, kinds, cls, names, folk; long who[PL_NNAME]; int g, sig, dull, used; long adds, boss, dlc, same, sameSig, pair; int by[256], w, wsig, wdull; } Sc;
static Sc Score(uint64_t seed) { Sc s; memset(&s, 0, sizeof s); s.seed = seed; SdWorld(seed, A);
    for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; const int k = SdHum(g); const SdAns* a = &A[i]; s.boss += a->nb; if (!a->na[k]) continue; ++s.g; s.adds += a->na[k];
        const int des = a->plan[k] == PL_SIG || a->plan[k] == PL_GARR; s.sig += des; if (des) ++s.by[a->sig[k]]; PlSet nm = {{0, 0}}; unsigned cl = 0; int nn = 0, n0 = -1;
        for (int q = 0; q < a->na[k]; ++q) { const uint32_t key = kSdType[a->a[k][q]].key; const int t = PlFind(key); s.dlc += SdDlc(key); if (t < 0) continue; ++s.who[PlLook(kPlType[t].name)]; const int c = kPlType[t].fl & PL_F_NINJA ? 5 : kPlType[t].fl & PL_F_CASTER ? 6 : PlCls(t); cl |= 1u << c; if (!q) n0 = kPlType[t].name; if (kPlType[t].human) { int d = 0; for (int j = 0; j < q; ++j) d |= a->a[k][j] == a->a[k][q]; nn += !d; } else if (!PlHas(&nm, kPlType[t].name)) { PlPut(&nm, kPlType[t].name); ++nn; } }
        const int nc = __builtin_popcount(cl); s.cls += nc; s.names += nn; s.dull += a->na[k] > 2 && nn < 2;   /* a pair is a design (user 2026-12-29), three alike are not */
        for (int j = i - 1; j >= 0 && kSdGroup[j].tab == g->tab; --j) { const int m = SdHum(&kSdGroup[j]); if (!A[j].na[m] || hypotf(X[i] - X[j], Z[i] - Z[j]) > 10000.0f) continue; ++s.pair; s.same += kPlType[PlFind(kSdType[A[j].a[m][0]].key)].name == n0; s.sameSig += des && A[j].sig[m] == a->sig[k]; } }
    SdWaves(seed, V); for (int i = 0; i < CW_N; ++i) if (kCw[i].hell && V[i].na) { ++s.w; s.wsig += V[i].sig || V[i].hand; int same = V[i].na > 2; for (int q = 1; q < V[i].na; ++q) same &= !strcmp(kSdType[V[i].a[q]].name, kSdType[V[i].a[0]].name); s.wdull += same; }
    double h = 0; for (int i = 0; i < 256; ++i) if (s.by[i]) { ++s.used; const double p = (double)s.by[i] / s.sig; h -= p * log(p); } s.kinds = exp(h);   // so many designed groups, if all came equally often
    h = 0; for (int i = 0; i < PL_NNAME; ++i) if (s.who[i]) { const double p = (double)s.who[i] / s.adds; h -= p * log(p); } s.folk = exp(h);   // the same for the kinds of enemies (user 2026-12-28 22:55: "way way too many gaki")
    s.v = 1000.0 * s.sig / s.g + 12.0 * s.kinds + 12.0 * s.folk + 400.0 * s.cls / s.g + 300.0 * s.names / s.g - 1500.0 * s.dull / s.g - 1500.0 * s.same / (s.pair + 1) + 0.15 * (double)s.adds + 1.5 * s.boss + 0.1 * s.dlc + 400.0 * (s.wsig - s.wdull) / (s.w + 1); return s; }
static int Cmp(const void* a, const void* b) { const double d = ((const Sc*)b)->v - ((const Sc*)a)->v; return d > 0 ? 1 : d < 0 ? -1 : 0; }
static void Say(const Sc* s) { char t[SD_BOX]; SdWorldText(s->seed, t); printf("0x%010llXull  %s  value %.0f: %d groups, enemies as varied as %.1f kinds equally often, %.1f %% designed (%d different ones, as good as %.0f equally often), %.2f roles and %.2f kinds a group, all alike %.1f %%, %ld adds, %ld field bosses, %ld from the DLCs; within 100 m the same first man %.1f %%, the same design %.1f %%; %d waves of crucibles, %d designed, %d all alike\n",
    (unsigned long long)s->seed, t, s->v, s->g, s->folk, 100.0 * s->sig / s->g, s->used, s->kinds, s->cls / s->g, s->names / s->g, 100.0 * s->dull / s->g, s->adds, s->boss, s->dlc, 100.0 * s->same / s->pair, 100.0 * s->sameSig / s->pair, s->w, s->wsig, s->wdull); }
static void Waves(void) { SdWaves(SD_MASTER, V); for (int i = 0; i < CW_N; ++i) { const CwRow* c = &kCw[i]; if (!c->hell) continue; char who[256] = "", ours[256] = ""; int a = 0, b = 0; for (int q = 0; q < c->nn; ++q) a += snprintf(who + a, sizeof who - (size_t)a, "%s%dx %s", q ? ", " : "", kCwNat[c->nat + q].n, kPlName[kPlType[kCwNat[c->nat + q].t].name]);
        for (int q = 0; q < V[i].na; ++q) b += snprintf(ours + b, sizeof ours - (size_t)b, "%s%s", q ? ", " : "", kSdType[V[i].a[q]].name); printf("%s%5d wave %d (map %X, %d): %-70s + %-60s %s\n", CwFirst(i) ? "\n" : "", c->fight, c->wave, c->map, c->n, who, ours, V[i].hand ? kCwHand[V[i].hand - 1].idea : V[i].sig ? PlSigName(V[i].sig) : kPlPlan[V[i].plan]); } }
int main(int c, char** v) { BlSet(BL_DEFAULT, 0, 0); /* as in the game: whom we never add */ if (c > 1 && !strcmp(v[1], "waves")) { Waves(); return 0; } const int n = c > 1 ? atoi(v[1]) : 500; g_sd_try = c < 3; Sc* L = calloc((size_t)n, sizeof *L); for (int i = 0; i < SD_NGROUP; ++i) SdPos(kSdGroup[i].owner, &X[i], &Z[i]); double sum = 0;
    for (int i = 0; i < n; ++i) { L[i] = Score(SdMix((uint64_t)i + 20261228u) & 0xFFFFFFFFFFull); sum += L[i].v; } qsort(L, (size_t)n, sizeof *L, Cmp);
    printf("%d worlds, average value %.0f\n", n, sum / n); for (int i = 0; i < 6 && i < n; ++i) Say(&L[i]); printf("the last: "); Say(&L[n - 1]); const Sc m = Score(SD_MASTER); printf("now:      "); Say(&m);
    printf("designs of the best: "); for (int i = 1; i < 256; ++i) if (L[0].by[i]) printf("%s %d, ", i <= PL_NSIG ? kPlSig[i - 1].name : kPlBand[i - PL_NSIG - 1].name, L[0].by[i]); printf("\n"); return 0; }
