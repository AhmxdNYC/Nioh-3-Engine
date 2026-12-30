// greater_test.c - the places of the eight greater Crucibles, written by hand (ai/greater_hand.h, ai/greater.h).
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "greater_nat.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static int Kinds(const uint8_t* a, int k) { int c = 0; for (int i = 0; i < k; ++i) { int d = 0; for (int j = 0; j < i; ++j) d |= PlLook(a[j]) == PlLook(a[i]); c += !d; } return c; }
int main(void) {
    int tabs = 0, all = 0, copy = 0, fill = 0, last = -1; int per[SD_NTABLE] = {0}, pl[SD_NTABLE] = {0};
    for (int i = 0; i < GH_N; ++i) { const GhRow* r = &kGh[i]; const GhNat* q = &kGhNat[i]; CK(SdCruTab(r->tab)); if (r->tab != last) { CK(!pl[r->tab]); ++tabs; last = r->tab; } ++pl[r->tab]; CK(q->pid == r->pid && strlen(r->idea) > 5 && strlen(r->where) > 3);
        { int k = -1; for (int j = 0; j < SD_NPID; ++j) if (kSdPid[j].pid == r->pid) k = j; if (k >= 0) CK(kSdPid[k].tab == r->tab && abs(kSdPid[k].x - r->x) < 100 && abs(kSdPid[k].z - r->z) < 100); }   // the game's own place
        for (int j = 0; j < i; ++j) CK(kGh[j].pid != r->pid);
        const float at[3] = {(float)r->x, (float)r->y, (float)r->z}, up[3] = {at[0], at[1] + 600, at[2]}; CK(GhNear(r, at) && !GhNear(r, up));   // the floor above is another place
        CK(r->a[0] != CH_NO); int threat = 0, own3 = 0; for (int m = 1; m <= 2; ++m) { uint8_t k[32]; int c = 0; for (int j = 0; j < q->n; ++j) if (q->m[j] & m) k[c++] = q->a[j]; const int own = Kinds(k, c), lim = own > PL_LIM ? own : PL_LIM; own3 |= own > PL_LIM;
            for (int j = 0; j < GH_N; ++j) { if (kGh[j].tab != r->tab) continue; const float b[3] = {(float)kGh[j].x, (float)kGh[j].y, (float)kGh[j].z}; if (!GhNear(r, b)) continue; for (int e = 0; e < 3 && kGh[j].a[e] != CH_NO; ++e) if (c < 32) k[c++] = kGh[j].a[e]; }
            if (Kinds(k, c) > lim) { printf("  %s: %d kinds\n", r->idea, Kinds(k, c)); CK(Kinds(k, c) <= lim); } }
        for (int j = 0; j < q->n; ++j) threat |= kPlTier[q->a[j]] != PL_FILLER && q->a[j] != PN_GRUDGE_SPIRIT;
        const int hum = GhHuman(r->a[0]); for (int e = 0; e < 3; ++e) { if (r->a[e] == CH_NO) { CK(!r->key[e] && (e == 2 || r->a[e + 1] == CH_NO)); continue; } const uint32_t c = GhKey(r, e); const int t = PlFind(c); CK(c && t >= 0 && kPlType[t].name == r->a[e] && (kPlType[t].fl & PL_F_ADD) && !AddBlocked(c) && GhHuman(r->a[e]) == hum); CK(GhKey(r, e) == c); if (r->key[e] && c != r->key[e]) printf("  %s: %u is not added, %u comes\n", r->idea, r->key[e], c);
            ++all; ++per[r->tab]; int cp = 0; for (int j = 0; j < q->n; ++j) cp |= q->a[j] == r->a[e]; copy += cp; fill += kPlTier[r->a[e]] == PL_FILLER; threat |= hum || kPlTier[r->a[e]] != PL_FILLER; } if (!threat) printf("  %s, %s: %s\n", r->where, r->idea, kPlName[r->a[0]]); CK(threat); }
    for (int t = 0; t < SD_NTABLE; ++t) if (pl[t]) { printf("table %d: %d places, %d of ours\n", t, pl[t], per[t]); CK(pl[t] >= 15 && per[t] >= 20 && per[t] <= 40); }
    printf("%d greater Crucibles, %d places, %d of ours, %d %% more of the game's own, %d fillers\n", tabs, GH_N, all, copy * 100 / all, fill); CK(tabs == 8 && copy * 100 <= all * 25 && fill * 10 <= all);
    // the places are groups of their own, there only in their Crucible; found groups are silent in one
    { const int q = EL_NGH0 + 3; g_el_map2 = 0; g_gh_tab = -1; const int f = FgAdd(500000, 500000, 0, 0x96); CK(!ElPkHere(q, 0x96) && ElPkHere(f, 0x96)); g_gh_tab = kGh[3].tab; CK(ElPkHere(q, 0x96) && !ElPkHere(f, 0x96) && !ElPkHere(EL_NPK - 1, 0x96)); g_gh_tab = -1;
      CK(GhOf(EL_NCAMP + q) == &kGh[3] && !GhOf(EL_NCAMP + EL_NGH0 - 1) && !GhOf(EL_NCAMP + EL_NPK) && !GhOf(5) && !GhOf(-1) && ElPk(q)->cx == kGh[3].x); }
    // the shrine on another floor does not push a place away
    { int k = 0; while (kAbKeep[k].r != 35) ++k; const float x = kAbKeep[k].x * 10.0f, z = kAbKeep[k].z * 10.0f; CK(PpShrine(kAbKeep[k].map, x, z, PP_SHRINE, 0)); g_pp_st = 1; CK(!PpShrine(kAbKeep[k].map, x, z, PP_SHRINE, 0)); g_pp_st = 0; }
    printf("%d checks, %d failed\n", n, fails); return fails != 0; }
