// crucible_test.c - the waves of a crucible (ai/crucible.h), somebody else for the Jailer Oni (ai/jailer.h), roofs (ai/scatter.h ScIsle), the master world and events of their own (ai/spawn_seed.h).
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
#include "../../ai/crucible.h"
#include "../../ai/jailer.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
// worlds: 0 a plain; 1 a house of 12 x 12 m, 6 m high, on it; 2 the same with stairs at its west side; 3 a bridge of 3 m over a gorge of 10 m; 4 a corridor in a plain
static int world; static float Top(float x, float z) { return world == 1 || world == 2 ? fabsf(x) < 600 && fabsf(z) < 600 ? 600.0f : world == 2 && x >= -1800 && x <= -600 && fabsf(z) < 200 ? (x + 1800) * 0.5f : 0.0f : world == 3 ? fabsf(z) < 900 ? fabsf(x) < 150 ? 0.0f : -1000.0f : 0.0f : 0.0f; }
static float Low(float x, float z) { return (world == 1 || world == 2) && Top(x, z) > 100 ? 0.0f : world == 3 && fabsf(z) < 900 && fabsf(x) < 150 ? -1000.0f : -1e9f; }   // the floor under a floor
static int Ray(const float a[3], const float b[3], int wide, float h[3], float m[3]) { (void)wide; if (fabsf(a[0] - b[0]) > 1 || fabsf(a[2] - b[2]) > 1) return 0; const float lo = b[1] < a[1] ? b[1] : a[1], hi = b[1] < a[1] ? a[1] : b[1], t = Top(a[0], a[2]), l = Low(a[0], a[2]); h[0] = a[0]; h[2] = a[2]; m[0] = m[2] = 0; m[1] = 1; if (t <= hi && t >= lo) { h[1] = t; return 1; } if (l <= hi && l >= lo) { h[1] = l; return 1; } return 0; }
static int Roof(int w, float x, float y, float z, int* steps) { static ScIsle j; world = w; const float p[3] = {x, y, z}; ScIsleStart(&j, p); int r; *steps = 0; while ((r = ScIsleStep(&j, Ray, 24)) < 0 && ++*steps < 1000) {} return r; }
int main(void) {
    int s; CK(Roof(0, 0, 0, 0, &s) == 0 && s <= 1); CK(Roof(1, 0, 600, 0, &s) == 1 && s < 20); CK(Roof(1, 2000, 0, 0, &s) == 0); CK(Roof(2, 0, 600, 0, &s) == 0); CK(Roof(3, 0, 0, 0, &s) == 0); CK(Roof(1, 500, 600, 500, &s) == 1);   // a plain, a roof, beside the house, a roof with stairs, a bridge, the edge of the roof
    { ScIsle j; const float p[3] = {0, 0, 0}; ScIsleStart(&j, p); CK(ScIsleStep(&j, 0, 24) == 0); }
    // a wave: complete 0.9 s after the last one came; nobody counts twice; each wave once, whoever is still there and in whatever order they are seen
    { static CrState c; const float p[3] = {100, 5, 200}, q[3] = {300, 5, 400}; memset(&c, 0, sizeof c); CK(!CrDue(&c, 5000) && CrSee(&c, 1297, 1, 70, 11, 0, p, 1000) && CrSee(&c, 1297, 1, 60, 12, 1, q, 1500) && !CrSee(&c, 1297, 1, 70, 11, 0, p, 1600));
      CK(!CrDue(&c, 2300)); CrWave* w = CrDue(&c, 2400); CK(w && w->wave == 1 && w->n == 2 && w->hum == 1 && w->x == 400); if (w) w->st = CR_DONE; CK(!CrDue(&c, 9000) && !CrSee(&c, 1297, 1, 71, 11, 0, p, 3000) && !CrDue(&c, 9000));   // a late one of a wave that has had ours
      CK(CrSee(&c, 1297, 3, 90, 11, 0, p, 4000) && CrSee(&c, 1297, 2, 80, 11, 0, p, 4100) && CrSee(&c, 5837, 2, 99, 11, 0, p, 4100)); w = CrDue(&c, 5100); CK(w && w->wave == 2 && w->fight == 1297); if (w) w->st = CR_DONE; w = CrDue(&c, 5100); CK(w && w->fight == 5837); if (w) w->st = CR_DONE; w = CrDue(&c, 5100); CK(w && w->wave == 3); if (w) w->st = CR_DONE;
      for (uint64_t t = 5200; t < 30000; t += 1000) CK(!CrSee(&c, 1297, 1, 70, 11, 0, p, t)); CK(!CrDue(&c, 40000));   // he is alive all the time: the same fight
      CK(CrSee(&c, 1297, 1, 170, 11, 0, p, 60000) && (w = CrDue(&c, 61000)) && w->wave == 1 && !CrFind(&c, 1297, 2) && CrFind(&c, 5837, 2));   // you come back and it begins anew, with other placements
      for (int i = 0; i < 100; ++i) CrSee(&c, 2000 + i, 1, 7, 7, 0, p, 70000 + i); for (int i = 0; i < 60; ++i) CrSee(&c, 2099, 1, 500 + i, 7, 0, p, 70200); w = CrFind(&c, 2099, 1); CK(w && w->n == CR_WAVE); }
    CK(CwCount(1, 0) == 2 && CwCount(2, 1) == 2 && CwCount(3, 0) == 2 && CwCount(5, 1) == 3);
    // the table: every wave has two or three, the same every time, no recipe twice in a fight, enough designed ones in the crucibles; both sets of a crucible are one wave
    { static SdWave A[CW_N], B[CW_N], C[CW_N]; CK(SdWaves(SD_MASTER, A) && SdWaves(77, C) && SdWaves(SD_MASTER, B) && !memcmp(A, B, sizeof A)); int hell = 0, sig = 0, dif = 0, few = 0; for (int i = 0; i < CW_N; ++i) { const CwRow* r = &kCw[i]; few += A[i].na < 2; CK(A[i].na >= 1 && A[i].na <= 3 && C[i].na >= 1); dif += memcmp(&A[i], &C[i], sizeof A[i]) != 0; hell += r->hell; sig += r->hell && A[i].sig;
          CK(CwFind(r->fight, r->wave, (float)r->x + 900, (float)r->z - 900) == i); for (int k = 0; k < A[i].na; ++k) CK(!AddBlocked(kSdType[A[i].a[k]].key) && kSdType[A[i].a[k]].kind == (r->hum * 2 > r->n)); if (A[i].sig) for (int j = i - 1; j >= 0 && kCw[j].fight == r->fight && !CwFirst(j + 1); --j) CK(A[j].sig != A[i].sig); }
      printf("%d waves, %d of crucibles, %d of them designed, %d with one only, %d others in another world\n", CW_N, hell, sig, few, dif); CK(hell > 90 && sig * 100 >= hell * 75 && few <= 4 && dif > CW_N / 2 && CwFind(1, 1, 0, 0) < 0); }
    // a crucible has a theme (user 2026-12-28 23:50): most of ours in all its waves are of one family, in every world; within a wave nobody twice but in a swarm recipe, never the wave's own kind; the last of three and more waves is a full one
    for (int m = 0; m < 3; ++m) { static SdWave A[CW_N]; const uint64_t sd = m ? 77u * (uint64_t)m : SD_MASTER; CK(SdWaves(sd, A)); int all = 0, in = 0, two = 0, own = 0, first = 0; for (int i = 0; i < CW_N; ++i) { if (CwFirst(i)) first = i; const CwRow* r = &kCw[i]; if (!r->hell || r->hum * 2 > r->n) continue; const int f = CwTheme(sd, first); CK(f >= 0 && f == CwTheme(sd, first)); if (i - first >= 2 && CwFirst(i + 1)) CK(A[i].na == CW_MOST);
          for (int q = 0; q < A[i].na; ++q) { const int l = PlFind(kSdType[A[i].a[q]].key), k = PlLook(kPlType[l].name); ++all; in += kPlFam[kPlType[l].name] >> f & 1; for (int j = 0; j < q; ++j) two += PlLook(kPlType[PlFind(kSdType[A[i].a[j]].key)].name) == k; for (int j = 0; j < r->nn; ++j) own += PlLook(kPlType[kCwNat[r->nat + j].t].name) == k; } }
      printf("crucibles of world %d: %d added yokai, %d %% of the theme, %d a second of a kind, %d of the wave's own kind\n", m, all, in * 100 / all, two, own); CK(in * 100 >= all * 75 && two * 50 <= all && own * 100 <= all); }
    // the Jailer Oni: sorted, always somebody else, a yokai who may be added, about as strong; back again
    { int k = 0; double r = 0; for (int i = 0; i < JO_N; ++i) { const JoRow* o = &kJo[i]; if (i) CK(kJo[i - 1].pid < o->pid); const int a = PlFind(o->was), b = PlFind(o->now); CK(a >= 0 && b >= 0 && a != b && !strcmp(kPlName[kPlType[a].name], "Jailer Oni") && strcmp(kPlName[kPlType[b].name], "Jailer Oni") && !kPlType[b].human && (kPlType[b].fl & PL_F_ADD)); r += (double)kPlType[b].hp / kPlType[a].hp; k += JoFind(o->pid) == i;
        CK(JoWant(o, o->was, 1) == o->now && !JoWant(o, o->now, 1) && JoWant(o, o->now, 0) == o->was && !JoWant(o, o->was, 0) && !JoWant(o, 5, 1) && !JoWant(o, 5, 0)); } CK(k == JO_N && JoFind(5) < 0 && JO_N > 400); printf("Jailer Oni: %d placements, base HP of who comes %.2f of his on average\n", JO_N, r / JO_N); CK(r / JO_N > 0.8 && r / JO_N < 1.4); }
    // an event at a place no table knows: the same for the same seed, somebody for every wave, humans for humans
    { PlNat y[2] = {{986563, 2, 0}, {109203, 1, 0}}; uint32_t a[8], b[8]; int dif = 0, got = 0; for (uint32_t i = 0; i < 400; ++i) { const int k = SdLocal(77, 1000 + i, 0x96, 283740, 239702, 0, 3, 3, 3, y, 2, a), m = SdLocal(77, 1000 + i, 0x96, 283740, 239702, 0, 3, 3, 3, y, 2, b); CK(k == m && !memcmp(a, b, sizeof *a * (size_t)k)); got += k >= 2; for (int q = 0; q < k; ++q) CK(ElKindOf(a[q]) == 0); const int o = SdLocal(78, 1000 + i, 0x96, 283740, 239702, 0, 3, 3, 3, y, 2, b); dif += o != k || memcmp(a, b, sizeof *a * (size_t)k); } CK(got >= 396 && dif > 300); }
    // the master world: every group gets somebody, except the second name of a group
    { static SdAns A[SD_NGROUP]; CK(SdWorld(SD_MASTER, A)); int no = 0, two = 0; for (int i = 0; i < SD_NGROUP; ++i) { const int m = A[i].na[0] > A[i].na[1] ? A[i].na[0] : A[i].na[1]; two += m > 0 && m < 2; if (m || (!kSdGroup[i].h && !kSdGroup[i].y)) continue; float x, z; SdPos(kSdGroup[i].owner, &x, &z); int by = 0; for (int j = 0; j < SD_NGROUP && !by; ++j) { if (j == i || kSdGroup[j].tab != kSdGroup[i].tab || !(A[j].na[0] + A[j].na[1])) continue; float u, v; SdPos(kSdGroup[j].owner, &u, &v); by = hypotf(u - x, v - z) < EL_CL_R; } no += !by; }
      printf("the master world: %d groups without anybody and without a neighbour who has, %d with one only\n", no, two); CK(no * 100 < SD_NGROUP * 2 && two * 100 < SD_NGROUP * 14); }
    printf("%d checks, %d failed\n", n, fails); return fails != 0;
}
