// spawn_seed_test.c - spawn_seed.h: spawn codes. gcc -O1 -I. tests/ai/spawn_seed_test.c -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static SdAns A[SD_NGROUP], C[SD_NGROUP];
static uint64_t Hash(const SdAns* a) { uint64_t h = 1; const uint8_t* p = (const uint8_t*)a; for (size_t i = 0; i < sizeof(SdAns) * SD_NGROUP; ++i) h = (h ^ p[i]) * 1099511628211ull; return SdMix(h); }
static int Same(const SdEnc* a, const SdEnc* b) { return a->owner == b->owner && a->tab == b->tab && a->kind == b->kind && a->na == b->na && a->nb == b->nb && a->nl == b->nl && !memcmp(a->a, b->a, 4 * (size_t)a->na) && !memcmp(a->b, b->b, 4 * (size_t)a->nb); }
// at most PL_LIM kinds of yokai at a group, the group's own that can stand there at once counted
static int NamesOk(const SdGroup* g, const SdAns* a) { PlSet s = {{0, 0}}; int own = 0, n = 0; for (int i = 0; i < g->nn; ++i) { const PlType* t = &kPlType[kSdNat[g->nat + i].t]; if (!t->human && !PlHas(&s, PlLook(t->name))) { PlPut(&s, PlLook(t->name)); ++own; } } if (own > SdSize(g->n)) own = SdSize(g->n);
    for (int i = 0; i < a->na[0]; ++i) { const int q = PlLook(kPlType[PlFind(kSdType[a->a[0][i]].key)].name); if (!PlHas(&s, q)) { PlPut(&s, q); ++n; } } return own + n <= (own > PL_LIM ? own : PL_LIM); }
static int CastOk(const SdGroup* g, const SdAns* a) { int have = 0, c = 0; for (int i = 0; i < g->nn; ++i) have |= ElIsCaster(kPlType[kSdNat[g->nat + i].t].key); for (int i = 0; i < a->na[1]; ++i) c += ElIsCaster(kSdType[a->a[1][i]].key); return c <= (have ? 0 : 1); }
static int SdLookT(uint32_t chr) { const int t = PlFind(chr); return t < 0 ? -1 : PlLook(kPlType[t].name); }
int main(void) { BlSet(BL_DEFAULT, 0, 0);   // as the map comes: the blacklist counts for world codes too
   
    char t[SD_BOX], u[SD_BOX]; uint64_t s = 0, r = 12345; SdEnc e, d;
    // the data: every type may be added, no Biwa, all numbers in range
    for (int i = 0; i < SD_NTYPE; ++i) { CK(SdType_(kSdType[i].key) == i && kSdType[i].name[0]); CK((kSdType[i].kind == 2) == (ElFindChr(kSdType[i].key) >= 0)); }
    CK(SdType_(492917) < 0 && SdType_(58874) < 0 && SdType_(26273) < 0 && SdType_(1) < 0);
    for (int i = 0; i < SD_NGROUP; ++i) CK(kSdGroup[i].owner < EL_NCAMP + EL_NPOCKET && kSdGroup[i].tab < SD_NTABLE && kSdGroup[i].n >= 1 && kSdGroup[i].h + kSdGroup[i].y <= kSdGroup[i].n);
    for (int i = 1; i < SD_NPID; ++i) CK(kSdPid[i].pid > kSdPid[i - 1].pid);
    // world codes: there and back, dashes, case and look-alike letters do not matter
    for (int i = 0; i < 20000; ++i) { s = SdMix(r += 7) & 0xFFFFFFFFFFull; uint64_t q = 0; SdWorldText(s, t); CK(strlen(t) == 14 && t[0] == 'W' && SdRead(t, 14, &q, &e) == SD_E_WORLD && q == s); }
    { uint64_t q = 0; char v[SD_BOX]; int k = 0; for (int i = 0; t[i]; ++i) if (t[i] != '-') v[k++] = t[i] == '0' ? 'o' : t[i] == '1' ? 'l' : (char)(t[i] >= 'A' ? t[i] + 32 : t[i]); CK(SdRead(v, k, &q, &e) == SD_E_WORLD && q == s); }
    // a typo never gives another world: one wrong character, two swapped ones
    int miss = 0, tried = 0; for (int i = 0; i < 400; ++i) { SdWorldText(SdMix(r += 7) & 0xFFFFFFFFFFull, t); for (int p = 0; t[p]; ++p) { if (t[p] == '-') continue; uint64_t q; const char o = t[p];
            for (int c = 0; c < 32; ++c) if (kSdAbc[c] != o) { t[p] = kSdAbc[c]; ++tried; miss += SdRead(t, 14, &q, &e) > 0; } t[p] = o;
            const int p2 = t[p + 1] == '-' ? p + 2 : p + 1; if (t[p2] && t[p2] != o) { t[p] = t[p2]; t[p2] = o; ++tried; miss += SdRead(t, 14, &q, &e) > 0; t[p2] = t[p]; t[p] = o; } } }
    CK(tried > 100000 && miss == 0);
    CK(SdRead("hello", 5, &s, &e) == SD_E_NOCODE && SdRead("", 0, &s, &e) == SD_E_NOCODE && SdRead("W1", 2, &s, &e) == SD_E_NOCODE && SdRead("U1K7QM2XRD5F", 12, &s, &e) == SD_E_NOCODE);
    { uint8_t v[16] = {28, SD_VER + 1, 1, 2, 3, 4, 5, 6, 7, 8}; SdText(v, 10, t); CK(SdRead(t, (int)strlen(t), &s, &e) == SD_E_VERSION); }
    // encounter codes: there and back, any content; the longest one fits
    for (int i = 0; i < 50000; ++i) { memset(&e, 0, sizeof e); r = SdMix(r + 3); e.owner = (int)(r % (EL_NCAMP + EL_NPOCKET)); e.tab = r >> 20 & 1 ? SD_NOTAB : (int)((r >> 24) % SD_NTABLE); e.kind = r >> 40 & 1 ? 1 : 2; e.na = (int)(r >> 41 & 7); e.nb = (int)(r >> 44 & 3); if (e.na + e.nb < 1) e.na = 1;
        for (int k = 0; k < e.na; ++k) { int q; do q = (int)(SdMix(r += 11) % SD_NTYPE); while (kSdType[q].kind != (e.kind == 1) || SpawnDenied(kSdType[q].key)); e.a[k] = kSdType[q].key; } for (int k = 0; k < e.nb; ++k) { int q; do q = (int)(SdMix(r += 11) % SD_NTYPE); while (kSdType[q].kind != 2); e.b[k] = kSdType[q].key; }
        e.nl = (int)(r >> 50 & 3); if (e.nl > e.na) e.nl = e.na;   /* late ones: an E2 code; none: the old E1 form */
        CK(SdEncText(&e, t) && strlen(t) < SD_BOX && t[1] == (e.nl ? '2' : '1') && SdRead(t, (int)strlen(t), &s, &d) == SD_E_ENC && Same(&e, &d)); }
    memset(&e, 0, sizeof e); e.owner = 222; e.tab = 3; e.kind = 2; e.na = 2; e.a[0] = e.a[1] = 986563; CK(SdEncText(&e, t)); { char w[80]; SdSay(&e, w, sizeof w); CK(!strcmp(w, "2x Gaki")); e.a[1] = 109203; e.nb = 1; e.b[0] = 586715; SdSay(&e, w, sizeof w); CK(!strcmp(w, "Gaki, Enki + Tomoe Gozen")); SdSay(&e, w, 10); CK(strlen(w) < 10); }
    // a code cannot name what the mod would not add: a denied type, a yokai among human adds, an ally
    e.na = 1; e.nb = 0; e.a[0] = 492917; CK(!SdEncText(&e, t)); e.a[0] = 986563; e.kind = 1; CK(SdEncText(&e, t) && SdRead(t, (int)strlen(t), &s, &d) == SD_E_VERSION);
    // random text never gets through as a code more often than the check allows
    { int hit = 0; for (int i = 0; i < 200000; ++i) { char x[13]; for (int k = 0; k < 12; ++k) x[k] = kSdAbc[SdMix(r += 5) & 31]; x[0] = i & 1 ? 'W' : 'E'; x[1] = '1'; x[12] = 0; hit += SdRead(x, 12, &s, &e) > 0; } CK(hit < 500); }
    // worlds
    CK(SdWorld(12345, A)); CK(SdWorld(12345, C) && !memcmp(A, C, sizeof A)); CK(SdWorld(12346, C) && memcmp(A, C, sizeof A));
    printf("world 12345: %016llX\n", (unsigned long long)Hash(A));
    CK(Hash(A) == 0xE640DA390B3F06EDull);   // FAILS = world codes now give other enemies than the released map version: raise SD_VER and put the new number here
    long adds = 0, bosses = 0, some = 0, hum = 0, sq = 0, cas = 0, dlc = 0, worlds = 40;
    for (int w = 0; w < worlds; ++w) { CK(SdWorld(SdMix((uint64_t)w), A));
        for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; const SdAns* a = &A[i]; const int map = kSdTabMap[g->tab], base = SdBase(g->owner, map); some += a->na[0] || a->na[1] || a->nb;
            CK(a->nb <= 2 && (a->nb == 0 || g->h >= 2));                                    // a human boss only where at least two humans belong
            CK(!(g->h && !g->y && a->na[0]) && !(g->y && !g->h && a->na[1]));                            // never human adds in a group of only yokai, nor the other way round
            for (int k = 0; k < 2; ++k) { CK(a->na[k] <= (base ? 6 : kSdTabMap[g->tab] ? 5 : 4) + !k && a->na[k] <= SD_MAXA && a->nl[k] <= LW_ADDS && a->nl[k] <= a->na[k] && !(base && a->nl[k])); CK((a->na[k] > 0) == (a->plan[k] > 0));   /* a brute, or the last one of a signature group, on top */ int nin = 0; for (int q = 0; q < a->na[k]; ++q) { const uint32_t t_ = kSdType[a->a[k][q]].key; CK(kSdType[a->a[k][q]].kind == k); nin += ElIsNinja(t_); cas += ElIsCaster(t_); dlc += SdDlc(t_); } CK(nin != 1 || a->na[k] == 1); if (!k && a->na[0]) CK(NamesOk(g, a)); if (k && a->na[1]) CK(CastOk(g, a)); sq += nin > 1; hum += k && a->na[k]; adds += a->na[k]; }
            if (!base) { float x1, z1; SdPos(g->owner, &x1, &z1); int of = 0; for (int j = i - 1; j >= 0 && kSdGroup[j].tab == g->tab; --j) { float x2, z2; SdPos(kSdGroup[j].owner, &x2, &z2); if ((x1 - x2) * (x1 - x2) + (z1 - z2) * (z1 - z2) < EL_FA_R * EL_FA_R) of += A[j].na[0] > A[j].na[1] ? A[j].na[0] : A[j].na[1]; } { const int f = kSdTabMap[g->tab] != 0; CK(a->na[0] <= ElFieldRoom(of, f) && a->na[1] <= ElFieldRoom(of, f)); } }   // one place, one allowance
            for (int q = 0; q < a->nb; ++q) CK(kSdType[a->b[q]].kind == 2); bosses += a->nb;
            float x, z; SdPos(g->owner, &x, &z); int near_ = a->nb, clB = a->nb, clA = a->na[0] > a->na[1] ? a->na[0] : a->na[1];
            for (int j = 0; j < SD_NGROUP; ++j) { if (j == i || kSdGroup[j].tab != g->tab) continue; float x2, z2; SdPos(kSdGroup[j].owner, &x2, &z2); const float d2 = (x - x2) * (x - x2) + (z - z2) * (z - z2); if (j < i && d2 < EL_BS_R * EL_BS_R) near_ += A[j].nb;
                if (d2 < EL_CL_R * EL_CL_R && !base && !SdBase(kSdGroup[j].owner, map)) { CK(!a->nb || !A[j].nb); const float sm = PsSame(1); CK(d2 >= sm * sm || !(a->na[0] + a->na[1]) || !(A[j].na[0] + A[j].na[1])); }   // one group, two names: bosses from one of them within 40 m, adds from one within 30 m
                if (base && j < i && d2 < EL_CL_R * EL_CL_R && SdBase(kSdGroup[j].owner, map)) { clB += A[j].nb; clA += A[j].na[0] > A[j].na[1] ? A[j].na[0] : A[j].na[1]; } }
            CK(!a->nb || near_ <= EL_BS_MAX); CK(!base || !a->nb || clB <= EL_CL_BOSS); CK(!base || !clA || clA <= EL_CL_ADDS + 1 || !(a->na[0] + a->na[1])); } }
    printf("average world: %ld of %d groups get something, %ld adds, %ld bosses | human events %ld, ninja squads %ld %%, casters %ld, DLC types %ld %% of the adds\n", some / worlds, SD_NGROUP, adds / worlds, bosses / worlds, hum / worlds, sq * 100 / hum, cas / worlds, dlc * 100 / adds);
    CK(sq * 100 / hum >= 18 && sq * 100 / hum <= 42 && cas * 100 / worlds / (hum / worlds) >= 15 && cas * 100 / worlds / (hum / worlds) <= 45 && dlc * 100 / adds >= 8);
    // stand-ins: a base game enemy of the same kind, always the same one
    { int st = 0; for (int o = 0; o < EL_NCAMP; o += 7) for (int i = 0; i < SD_NTYPE; ++i) { const uint32_t k = kSdType[i].key, x = SdStandIn(k, o, 1); if (kSdType[i].kind == 2 || !SdDlc(k)) { CK(!x); continue; } if (x) { ++st; CK(PlFind(x) >= 0 && (kPlType[PlFind(x)].fl & PL_F_ADD) && !SdDlc(x) && kSdType[SdType_(x)].kind == kSdType[i].kind && x == SdStandIn(k, o, 1)); } } CK(st > 1000); }
    // the master world (2026-12-28): made of designed groups, nobody of the blacklist in it, few groups whose added enemies are all alike; the same every time
    { static SdAns M[SD_NGROUP]; CK(SdWorld(SD_MASTER, M)); CK(SdWorld(SD_MASTER, A) && !memcmp(M, A, sizeof M)); int g = 0, des = 0, alike = 0; for (int i = 0; i < SD_NGROUP; ++i) { const int k = kSdGroup[i].h > 0; const SdAns* a = &M[i]; if (!a->na[k]) continue; ++g; des += a->plan[k] == PL_SIG || a->plan[k] == PL_GARR || a->plan[k] == PL_HAND; int same = a->na[k] > 2;   /* a pair is a design */
            for (int q = 0; q < a->na[k]; ++q) { const int t = PlFind(kSdType[a->a[k][q]].key), t0 = PlFind(kSdType[a->a[k][0]].key); CK(t >= 0 && !AddBlocked(kSdType[a->a[k][q]].key)); same &= kPlType[t].human ? t == t0 : kPlType[t].name == kPlType[t0].name; } alike += same; }
      printf("master world: %d groups, %d %% designed, %d %% all alike\n", g, des * 100 / g, alike * 100 / g); CK(des * 100 >= 50 * g && alike * 100 <= 6 * g); }
    {   // the greater Crucibles: their tables, and who is left of a plan there: one, or two of different kinds
        int c = 0, g = 0, two = 0; for (int t = -1; t <= SD_NTABLE; ++t) c += SdCruTab(t); CK(c == 8 && SdCruTab(52) && SdCruTab(81) && !SdCruTab(30) && !SdCruTab(SD_NOTAB)); static SdAns M[SD_NGROUP]; SdWorld(SD_MASTER, M);
        for (int i = 0; i < SD_NGROUP; ++i) { if (!SdCruTab(kSdGroup[i].tab)) continue; const int k = SdHum(&kSdGroup[i]); uint32_t a[SD_MAXA], z[SD_MAXA]; int m = M[i].na[k]; for (int q = 0; q < m; ++q) z[q] = a[q] = kSdType[M[i].a[k][q]].key; const int r = SdCruTrim(a, m, SdLookT); CK(r <= 2 && (r > 0) == (m > 0) && (!r || a[0] == z[0]) && (r < 2 || SdLookT(a[0]) != SdLookT(a[1]))); g += r > 0; two += r == 2; }
        printf("greater crucibles: %d groups with somebody of ours, %d of them with two\n", g, two); CK(g > 100 && two > 20); }
    printf("%d checks, %d failed\n", n, fails); return fails != 0;
}
