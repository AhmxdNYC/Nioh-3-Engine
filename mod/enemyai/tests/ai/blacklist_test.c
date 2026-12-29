// blacklist_test.c - blacklist.h: [Spawns] AddBlacklist, and that nobody on it is ever picked. gcc -O1 -I. tests/ai/blacklist_test.c -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/wave_show.h"
static int fails;
#define CK(c) do { if (!(c)) { if (fails < 40) printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
// every row of the character table with the body of the Jailer Oni (read from the game's table 2026-12-23): normal, small, the ones of both DLCs, the summoned and elemental ones
static const uint32_t kJail[21] = {992877, 69830, 924346, 144085, 771222, 629059, 945986, 996710, 107238, 249725, 853881, 953893, 158738, 683482, 751526, 787992, 98853, 79389, 992551, 197884, 382392};
static uint32_t Rn(void* s) { uint32_t* x = (uint32_t*)s; *x ^= *x << 13; *x ^= *x >> 17; *x ^= *x << 5; return *x; }
static int Run(uint32_t seed, int human, uint32_t nat, int* got, const uint32_t* no, int nno) {   // one event for a group of 3 of this kind; -1 = somebody of the list came
    static const uint32_t pool[6] = {158738, 853881, 787992, 683482, 107238, 996710}; uint32_t st = seed * 2654435761u | 1; PlReq r; memset(&r, 0, sizeof r); r.rnd = Rn; r.st = &st; r.human = human; r.size = 3; r.nat[0].key = nat; r.nat[0].n = 3; r.nnat = 1; r.pool = pool; r.np = 6;
    r.n = 2; r.max = 3; r.brute = 1; r.sigPct = 35; r.anyPct = 50; r.dlc = 1; r.wAmbush = r.wRitual = 50; r.base = seed & 1; r.latePct = seed & 2 ? 100 : 0; for (int i = 0; i < EL_NNINJA; ++i) r.nw[i] = 1;
    PlOut o; PlRun(&r, &o); *got += o.n; for (int i = 0; i < o.n; ++i) for (int k = 0; k < nno; ++k) if (o.a[i] == no[k]) return -1; return o.n; }
int main(void) {
    char bad[64]; int was = 0, got = 0; for (uint32_t s = 1; s <= 4000; ++s) was += Run(s, 0, 986563, &got, kJail, 21) < 0; printf("without the list %d of 4000 events bring him\n", was); CK(was > 300);   // without the list he comes all the time
    CK(BlSet(BL_DEFAULT, bad, sizeof bad) >= 14 && !bad[0]); for (int i = 0; i < 21; ++i) CK(AddBlocked(kJail[i]));
    for (int i = 0; i < PL_NTYPE; ++i) { int j = 0; for (int k = 0; k < 21; ++k) j |= kJail[k] == kPlType[i].key; const int gr = !strcmp(kPlName[kPlType[i].name], "Grudge Spirit"); CK(BlHas(kPlType[i].key) == (j || gr) && (!!strstr(kPlName[kPlType[i].name], "Jailer")) == j); }   // he, the Grudge Spirit and nobody else
    CK(AddBlocked(491486) && AddBlocked(466187) && AddBlocked(450193) && AddBlocked(541994) && !AddBlocked(929389));   // a Dweller's body that only grabs; the wind dragon of DLC 1; the Dweller himself stays
    CK(!SpawnDenied(158738) && !ElTypeOk(158738, 0) && ElTypeOk(560912, 0) && !SdOk(158738, 0));   // his own groups still count him
    static const uint32_t nat[4] = {158738, 853881, 924346, 986563}; int none = 0; got = 0; for (int q = 0; q < 4; ++q) for (uint32_t s = 1; s <= 20000; ++s) { const int k = Run(s, 0, nat[q], &got, kJail, 21); CK(k >= 0); none += !k; } CK(!none);   // a group of his gets others, never nobody
    printf("80000 events beside him: %d enemies added, none of them his, %d empty\n", got, none);
    for (int i = 0; i < WS_N; ++i) CK(!WsBlocked(&kWs[i]));   // all 30 fights are left
    for (int i = 0; i < PL_NTYPE; ++i) for (uint32_t r = 0; r < 9; ++r) { if (!(kPlType[i].fl & PL_F_ADD)) continue; const uint32_t o = PlInstead(kPlType[i].key, r); CK(o && o != kPlType[i].key && !AddBlocked(o) && ElTypeOk(o, kPlType[i].human) && ElIsNinja(o) == ElIsNinja(kPlType[i].key)); }   // everybody has a stand-in of his kind
    CK(BlSet(" yoki , Biwa Boku-boku,Nobody ,  560912,", bad, sizeof bad) > 3 && !strcmp(bad, "Nobody")); CK(BlHas(999088) && BlHas(492917) && BlHas(560912) && !BlHas(158738) && !BlHas(530144) && WsBlocked(&kWs[0]) && WsBlocked(&kWs[9]) && !WsBlocked(&kWs[1]));   // Yoki is not Ninja Yoki
    for (int i = 1; i < g_bl_n; ++i) CK(g_bl[i] > g_bl[i - 1]); CK(BlSet("", bad, sizeof bad) == 0 && !bad[0] && !AddBlocked(158738));
    printf("%s, %d failed\n", fails ? "FAILED" : "ALL PASSED", fails); return fails != 0;
}
