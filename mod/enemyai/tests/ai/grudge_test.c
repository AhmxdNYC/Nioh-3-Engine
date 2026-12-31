// grudge_test.c - the real enemyai.c on a stand-in list of placements: the Grudge Spirits of the greater Crucibles (ai/grudge.h).
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../../common/gamerva.h"
static uintptr_t TestRva(uintptr_t rva);
#define Grva TestRva
#define GrFn(r) ((void*)(B + TestRva(r)))
#include "../../enemyai.c"
#undef Grva
static int fails; static uintptr_t TestRva(uintptr_t rva) { (void)rva; return 0; }
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
#define U32(p, o) (*(uint32_t*)((p) + (o)))
#define U64(p, o) (*(uint64_t*)((p) + (o)))
static uint8_t row[0x138], w[0x200], man[0x4000], st[0x100]; static int dead; static void Dead(uint64_t m) { ++dead; U64((uint8_t*)U64((uint8_t*)m, 0x3A0), 0x58) = 0; U32((uint8_t*)U64((uint8_t*)m, 0x3A0), 0x48) = 1; }
static void Put(uint32_t pid, uint16_t fight, int there, float d) { memset(row, 0, sizeof row); memset(w, 0, sizeof w); memset(man, 0, sizeof man); memset(st, 0, sizeof st); U32(row, 0) = pid; U32(row, 4) = GR_WAS; U32(row, 0x64) = 932; *(uint16_t*)(row + 0x1A) = fight; U64(w, 0x18) = (uint64_t)row; U32(w, 0x20) = pid; U32(w, 0x28) = GR_WAS;
    if (there) { U64(w, 0) = (uint64_t)man; U64(man, 0x3A0) = (uint64_t)st; U64(st, 0x50) = U64(st, 0x58) = 1000; *(float*)(man + 0x110) = d; } }
int main(void) {
    int now = 0; for (int i = 0; i < GR_N; ++i) { CK(GrFind(kGrudge[i].pid) == i && (!i || kGrudge[i - 1].pid < kGrudge[i].pid)); if (!kGrudge[i].now) continue; ++now; const int t = PlFind(kGrudge[i].now); CK(t >= 0 && !kPlType[t].human && kGrudge[i].now != GR_WAS); }
    CK(GrFind(1) < 0 && (GR_ALL - GR_N) * 100 >= GR_ALL * 13 && (GR_ALL - GR_N) * 100 <= GR_ALL * 18 && now >= 25); printf("%d of %d stay, %d places get somebody else\n", GR_ALL - GR_N, GR_ALL, now);
    for (int i = 0; i < GH_N; ++i) { const int g = GrFind(kGh[i].pid); CK(g < 0 || kGrudge[g].now); }   // no place of ours stands with somebody who does not come
    const float pp[3] = {0, 0, 0}; const uint64_t W = (uint64_t)w; int none = -1, other = -1; for (int i = 0; i < GR_N; ++i) { if (kGrudge[i].now) other = i; else none = i; } g_gr_dead = Dead;
    Put(kGrudge[none].pid, 0, 0, 0); CK(GrOne(W, pp, 0, 0) == 0 && !w[0x11A] && GrOne(W, pp, 0, 1) == 1 && w[0x11A] == 1 && GrOne(W, pp, 0, 1) == 0 && !dead);   // nobody stands there: he counts as dead. A rest clears it, the next frame sets it
    w[0x11A] = 0; CK(GrOne(W, pp, 0, 1) == 1);
    Put(kGrudge[none].pid, 0, 1, 1000); CK(GrOne(W, pp, 0, 1) == -1 && !dead && !w[0x11A]);   // before your eyes: not now
    CK(GrOne(W, pp, 1, 1) == 2 && dead == 1 && w[0x11A] == 1 && U64(st, 0x58) == 0 && GrOne(W, pp, 1, 1) == 0 && dead == 1);   // behind the loading screen
    Put(kGrudge[none].pid, 0, 1, 9000); CK(GrOne(W, pp, 0, 1) == 2 && dead == 2); Put(kGrudge[none].pid, 16889, 1, 500); CK(GrOne(W, pp, 0, 1) == 2 && dead == 3);   // far away; one of a wave at once
    Put(kGrudge[none].pid, 16889, 1, 500); U64(st, 0x58) = 900; CK(GrOne(W, pp, 0, 1) == 0 && dead == 3);   // you are fighting him
    Put(kGrudge[other].pid, 0, 0, 0); CK(GrOne(W, pp, 0, 1) == 3 && U32(row, 4) == kGrudge[other].now && U32(w, 0x28) == kGrudge[other].now && U32(row, 0x64) == kGrudge[other].act && !w[0x11A] && GrOne(W, pp, 0, 1) == 0);
    CK(GrOne(W, pp, 0, 0) == 3 && U32(row, 4) == GR_WAS && U32(row, 0x64) == 932); Put(kGrudge[other].pid, 0, 1, 9000); CK(GrOne(W, pp, 0, 1) == 0 && U32(row, 4) == GR_WAS && dead == 3);   // off again; he stands there: with the next rest
    Put(5, 0, 0, 0); CK(GrOne(W, pp, 0, 1) == 0 && !w[0x11A]); CK(GrOne(8, pp, 0, 1) == 0 && g_gr_bad == 1);
    printf("%d failed\n", fails); return fails != 0; }
