// spawn_seed.h - spawn codes: the same extra enemies for everybody who enters the same code.
//   World code      W + map version + 8 characters (40 bits) + 2 check characters: decides every group of the game at once ([Spawns] WorldCode; empty = SD_MASTER, the world everybody starts with).
//   Encounter code  E1 + group, placement table, kind, enemies + 2 check characters: this one group; everything else stays as it is.
// A world code is never compared with what happens to stand there: how many enemies a group has and of which kind comes from the game's placement tables
// (spawn_seed_gen.h), and the limits (3 bosses in 100 m, 2 bosses and 5 reinforcements per base, a brute on top) are applied once, in a fixed order. So neither the way you come
// from, nor what you killed on the way, nor your ini changes the answer: the chances below are fixed. What can differ: the exact spots.
// Not in a code: graves (Biwa Boku-boku, revenants) and everything enemies do. Alphabet: digits and letters without I L O U; O reads as 0, I and L as 1.
// Pure logic, no game access; spawn_seed_game.h uses it. Tests: tests/ai/spawn_seed_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "spawn_seed_gen.h"
#include "spawn_plan.h"   // which enemies: the same plans as the live rules
#define SD_MASTER 0x6C95DECF51ull   // WJDJ-AXXK-THXT: the master world: what everybody has who installs the mod (user 2026-12-28 07:54). It decides the elites, the ambushes and which groups get anybody; WHO the adds are is written by hand (world_hand.h), so the seed of map version 16 stays: elites and ambushes where they were (user 2026-12-29 17:59: "The existing elite logic in open field is good"). tools/master_seed.c finds others
#define SD_VER 18            // the map version: raise it when a change to the lists or rules makes a world code give other enemies
#define SD_MAXA 7
#define SD_MAXB 3
#define SD_NOTAB 127
#define SD_BOX 48            // a code as text
static const char kSdAbc[33] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
typedef struct { int owner, tab, kind, na, nb, nl; uint32_t a[SD_MAXA], b[SD_MAXB]; } SdEnc;   // owner = camp, or EL_NCAMP + pocket; tab = index of kSdTable or SD_NOTAB; kind 1 human, 2 yokai (as in persist.h); nl = so many of the last a[] come late (late_wave.h)
// ---- types ----
static int16_t g_sd_ix[1024]; static int g_sd_ixok;
static void SdIndex(void) { if (g_sd_ixok) return; for (int i = 0; i < 1024; ++i) g_sd_ix[i] = -1;
    for (int i = 0; i < SD_NTYPE; ++i) { uint32_t h = kSdType[i].key * 2654435761u >> 22; while (g_sd_ix[h] >= 0) h = (h + 1) & 1023; g_sd_ix[h] = (int16_t)i; } g_sd_ixok = 1; }
static int SdType_(uint32_t key) { SdIndex(); for (uint32_t h = key * 2654435761u >> 22; g_sd_ix[h] >= 0; h = (h + 1) & 1023) if (kSdType[g_sd_ix[h]].key == key) return g_sd_ix[h]; return -1; }
static int SdOk(uint32_t key, int human) { const int i = SdType_(key); return i >= 0 && kSdType[i].kind == human && !AddBlocked(key); }
static int SdDlc(uint32_t key) { return ElIsDlcType(key) || DlcIdx(key) >= 0 || N3ChrDlcMask(key); }
// ---- text ----
static int SdVal(char c) { if (c >= 'a' && c <= 'z') c = (char)(c - 32); if (c == 'O') c = '0'; if (c == 'I' || c == 'L') c = '1'; const char* p = c ? strchr(kSdAbc, c) : 0; return p ? (int)(p - kSdAbc) : -1; }
static unsigned SdCheck(const uint8_t* v, int n) { unsigned c = 0x155; for (int i = 0; i < n; ++i) { c ^= (unsigned)v[i] << 5; for (int k = 0; k < 5; ++k) c = c & 0x200 ? (c << 1 ^ 0x233) & 0x3FF : c << 1 & 0x3FF; } return c; }
static void SdText(uint8_t* v, int n, char* out) { const unsigned c = SdCheck(v, n); v[n++] = (uint8_t)(c >> 5); v[n++] = (uint8_t)(c & 31); int o = 0; for (int i = 0; i < n; ++i) { if (i && i % 4 == 0) out[o++] = '-'; out[o++] = kSdAbc[v[i]]; } out[o] = 0; }
typedef struct { uint8_t* v; int n; uint32_t acc; int bits; } SdW;
static void SdPut(SdW* w, uint32_t x, int bits) { w->acc = w->acc << bits | (x & ((1u << bits) - 1)); w->bits += bits; while (w->bits >= 5) { w->bits -= 5; w->v[w->n++] = (uint8_t)(w->acc >> w->bits & 31); } }
static void SdEnd(SdW* w) { if (w->bits) SdPut(w, 0, 5 - w->bits); }
static void SdWorldText(uint64_t seed, char* out) { uint8_t v[16]; v[0] = (uint8_t)SdVal('W'); v[1] = SD_VER; for (int i = 0; i < 8; ++i) v[2 + i] = (uint8_t)(seed >> (35 - 5 * i) & 31); SdText(v, 10, out); }
static int SdEncText(const SdEnc* e, char* out) {   // 0 = nothing in it that a code can hold (a grave's Biwa Boku-boku is left out)
    uint8_t v[32]; SdW w = {v, 2, 0, 0}; int ta[SD_MAXA], tb[SD_MAXB], na = 0, nb = 0; const int pk = e->owner >= EL_NCAMP, ix = pk ? e->owner - EL_NCAMP : e->owner; out[0] = 0;
    for (int i = 0; i < e->na && na < SD_MAXA; ++i) { const int t = SdType_(e->a[i]); if (t >= 0) ta[na++] = t; } for (int i = 0; i < e->nb && nb < SD_MAXB; ++i) { const int t = SdType_(e->b[i]); if (t >= 0) tb[nb++] = t; }
    if (na + nb < 1 || ix < 0 || ix > 1023) return 0;
    const int nl = e->nl < 0 ? 0 : e->nl > 3 ? 3 : e->nl > na ? na : e->nl; v[0] = (uint8_t)SdVal('E'); v[1] = nl ? 2 : 1;   /* E2 = with late ones; a group without them keeps the E1 form */ SdPut(&w, (uint32_t)pk, 1); SdPut(&w, (uint32_t)ix, 10); SdPut(&w, (uint32_t)(e->tab >= 0 && e->tab < SD_NTABLE ? e->tab : SD_NOTAB), 7); SdPut(&w, e->kind == 2, 1); SdPut(&w, (uint32_t)na, 3); SdPut(&w, (uint32_t)nb, 2); if (nl) SdPut(&w, (uint32_t)nl, 2);
    for (int i = 0; i < na; ++i) SdPut(&w, (uint32_t)ta[i], 9); for (int i = 0; i < nb; ++i) SdPut(&w, (uint32_t)tb[i], 9); SdEnd(&w); SdText(v, w.n, out); return 1;
}
enum { SD_E_OK = 0, SD_E_WORLD = 1, SD_E_ENC = 2, SD_E_NOCODE = -1, SD_E_TYPO = -2, SD_E_VERSION = -3 };
// one code (dashes and case do not matter). Returns SD_E_WORLD (*seed) or SD_E_ENC (*e), below 0 = why not
static int SdRead(const char* s, int len, uint64_t* seed, SdEnc* e) {
    uint8_t v[32]; int n = 0; for (int i = 0; i < len; ++i) { if (s[i] == '-' || s[i] == '_') continue; const int x = SdVal(s[i]); if (x < 0 || n >= 32) return SD_E_NOCODE; v[n++] = (uint8_t)x; }
    if (n < 5 || (kSdAbc[v[0]] != 'W' && kSdAbc[v[0]] != 'E')) return SD_E_NOCODE;
    if (SdCheck(v, n - 2) != ((unsigned)v[n - 2] << 5 | v[n - 1])) return SD_E_TYPO;
    n -= 2;
    if (kSdAbc[v[0]] == 'W') { if (v[1] != SD_VER) return SD_E_VERSION; if (n != 10) return SD_E_TYPO; uint64_t x = 0; for (int i = 0; i < 8; ++i) x = x << 5 | v[2 + i]; *seed = x; return SD_E_WORLD; }
    if (v[1] != 1 && v[1] != 2) return SD_E_VERSION;
    int bit = 0; const int tot = (n - 2) * 5; int bad = 0;
#define SD_GET(k) ({ uint32_t x_ = 0; for (int q_ = 0; q_ < (k); ++q_) { if (bit >= tot) { bad = 1; break; } x_ = x_ << 1 | (v[2 + bit / 5] >> (4 - bit % 5) & 1u); ++bit; } x_; })
    memset(e, 0, sizeof *e); const int pk = (int)SD_GET(1), ix = (int)SD_GET(10); e->tab = (int)SD_GET(7); e->kind = SD_GET(1) ? 2 : 1; e->na = (int)SD_GET(3); e->nb = (int)SD_GET(2); if (v[1] == 2) e->nl = (int)SD_GET(2); if (e->nl > e->na) return SD_E_VERSION;
    e->owner = pk ? EL_NCAMP + ix : ix; if (ix >= (pk ? EL_NPOCKET : EL_NCAMP) || (e->tab != SD_NOTAB && e->tab >= SD_NTABLE) || e->na + e->nb < 1) return SD_E_VERSION;   // a group or list this version does not know
    for (int i = 0; i < e->na + e->nb; ++i) { const int t = (int)SD_GET(9), boss = i >= e->na; if (bad) return SD_E_TYPO; if (t >= SD_NTYPE || (kSdType[t].kind == 2) != boss || (!boss && kSdType[t].kind != (e->kind == 1)) || SpawnDenied(kSdType[t].key)) return SD_E_VERSION;   // never anything the mod would not add itself
        if (boss) e->b[i - e->na] = kSdType[t].key; else e->a[i] = kSdType[t].key; }
#undef SD_GET
    return SD_E_ENC;
}
// "2x Gaki, Enki + Tomoe Gozen", "2x Gaki, later Enki"
static void SdSay(const SdEnc* e, char* out, int cap) {
    int o = 0; out[0] = 0;
    for (int part = 0; part < 2; ++part) { const int a = part ? e->na - e->nl : 0, b = part ? e->na : e->na - e->nl; int first = part;
        for (int i = a; i < b && o < cap - 1; ++i) { const int t = SdType_(e->a[i]); if (t < 0) continue; int n = 0, before = 0; for (int j = a; j < b; ++j) { const int u = SdType_(e->a[j]); if (u >= 0 && !strcmp(kSdType[u].name, kSdType[t].name)) { ++n; before |= j < i; } }
            if (!before) { char num[16] = ""; if (n > 1) snprintf(num, sizeof num, "%dx ", n); o += snprintf(out + o, (size_t)(cap - o), "%s%s%s%s", o ? ", " : "", first ? "later " : "", num, kSdType[t].name); first = 0; } } }
    for (int i = 0; i < e->nb && o < cap - 1; ++i) { const int t = SdType_(e->b[i]); if (t >= 0) o += snprintf(out + o, (size_t)(cap - o), "%s%s", o ? " + " : "", kSdType[t].name); }
}
// ---- a world: every group's answer from one number ----
typedef struct { uint8_t na[2], nb, plan[2], sig[2], nl[2]; uint16_t a[2][SD_MAXA], b[SD_MAXB]; } SdAns;   // [0] while the group is yokai, [1] while a human belongs to it; numbers of kSdType. Bosses only with humans
static uint64_t SdMix(uint64_t z) { z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull; return z ^ z >> 31; }
static uint32_t SdR(uint64_t* s) { *s += 0x9E3779B97F4A7C15ull; return (uint32_t)SdMix(*s); }
static int SdPct(uint64_t* s, int pct) { return (int)(SdR(s) % 100u) < pct; }
static uint64_t SdKey(uint64_t seed, uint32_t table, int owner) { return SdMix(SdMix(seed + 0x5EED0001u) ^ ((uint64_t)table << 16 | (uint64_t)(owner >= EL_NCAMP ? 0x8000 | (owner - EL_NCAMP) : owner)) * 0x9E3779B97F4A7C15ull); }   // stays the same when camps are appended
static void SdPos(int owner, float* x, float* z) { *x = (float)(owner < EL_NCAMP ? kElCamp[owner].cx : kElPocket[owner - EL_NCAMP].cx); *z = (float)(owner < EL_NCAMP ? kElCamp[owner].cz : kElPocket[owner - EL_NCAMP].cz); }
// the kinds the game itself puts within RG_NATIVE of a place, all states of the map together (region.h)
static void SdNative(int map, float x, float z, uint64_t* b) { b[0] = b[1] = 0; for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; if (kSdTabMap[g->tab] != map) continue; float a, c; SdPos(g->owner, &a, &c); if ((a - x) * (a - x) + (c - z) * (c - z) > RG_NATIVE * RG_NATIVE) continue;
        for (int k = 0; k < g->nn; ++k) { const int q = kPlType[kSdNat[g->nat + k].t].name; b[q >> 6] |= 1ull << (q & 63); } } }
static void SdRegion(uint64_t seed, int map, float x, float z, uint8_t* w, uint64_t* b) { SdNative(map, x, z, b); RgWeights(seed, map, x, z, kPlFam, PL_NFAM, PL_NNAME, b, w); w[PN_GAKI] = (uint8_t)(w[PN_GAKI] / 3 + 1); w[PN_THORNED_GAKI] = (uint8_t)(w[PN_THORNED_GAKI] / 3 + 1); }   // the gaki the game itself has are enough (user 2026-12-28 22:55)
// VARIETY (user 2026-12-28 22:55, "way way too many gaki"): the kinds there are enough of around a place. own = the game's own, some 40 % of what its tables list stand there at once (SdSize); c is counted in tenths
enum { SD_GL_OWN = 45, SD_GL_ADD = 20 };   // the game itself puts four or five of a kind within SD_GL_R, or two of ours came within SD_GL_A
#define SD_GL_R 12000.0f
#define SD_GL_A 11000.0f
static void SdOwn(int map, float x, float z, uint16_t* c) { memset(c, 0, PL_NNAME * sizeof *c); for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; if (kSdTabMap[g->tab] != map) continue; float a, b; SdPos(g->owner, &a, &b); if ((a - x) * (a - x) + (b - z) * (b - z) > SD_GL_R * SD_GL_R) continue;
        for (int k = 0; k < g->nn; ++k) { const int q = PlLook(kPlType[kSdNat[g->nat + k].t].name); const int v = c[q] + kSdNat[g->nat + k].n * 4; c[q] = (uint16_t)(v > 60000 ? 60000 : v); } } }
static void SdGlut(const uint16_t* own, const uint16_t* add, uint64_t* g) { g[0] = g[1] = 0; for (int i = 0; i < PL_NNAME; ++i) { const int q = PlLook(i); if ((own && own[q] >= SD_GL_OWN) || (add && add[q] >= SD_GL_ADD)) g[i >> 6] |= 1ull << (i & 63); } }
// the greater Crucibles of the story, by their placement table: Hamamatsu, Mikatagahara, the palace of Heian, Honnoji, Gosho, Edo Castle at the end, Dokanyama, the last one of DLC 2. The enemies who only stand there in a later
// playthrough (names with _H and _HARD) are in the same tables, so the answer for a group is the same in every one of them
static int SdCruTab(int tab) { static const uint32_t k[] = {0xA4D49657u, 0xCBB9C303u, 0x1BD8375Fu, 0x567A351Bu, 0xC7D1C83Fu, 0xC9DA7818u, 0x10E82FC1u, 0x04605ED4u}; if (tab < 0 || tab >= SD_NTABLE) return 0; for (unsigned i = 0; i < sizeof k / sizeof k[0]; ++i) if (kSdTable[tab] == k[i]) return 1; return 0; }
// in there no ambush of ours waits (they need 25 m without a living enemy, and it is full of them: none of the 15 that got ready on 2026-12-29 ever came), but a plan was cut down to its first enemy for them all the same.
// Now: one of ours beside a group, or two when the plan has two kinds for it, never two of a kind
static int SdCruTrim(uint32_t* a, int n, int (*look)(uint32_t)) { int k = n > 0; for (int i = 1; i < n && k < 2; ++i) if (look(a[i]) != look(a[0])) a[k++] = a[i]; return k; }
// beside an ambush (user 2026-12-29 19:23: "two only for small groups"): two of ours where the game has one or two enemies itself, else one. By the size in the tables, so it is the same at every visit
static int SdThinN(int size) { (void)size; return 2; }   // two for everybody again (user 2026-12-31 18:45: "undo enemy adds being lowered, keep ambushes"): 2026-12-28 had two, from that evening on one, from 12-29 on two for small groups only
// the first of the plan stays, he is the idea of it. With him comes, if there is room for two: somebody dangerous if the first one is not, then another kind, then the next in line; a ninja brings a ninja
static int SdThinCut(uint32_t* a, int n, int keep) { if (n <= keep) return n; if (keep < 2) return keep; const int t0 = PlFind(a[0]), calm = t0 >= 0 && !kPlType[t0].human && kPlTier[kPlType[t0].name] < PL_PAIR; int b = 1, bs = -1;
    for (int i = 1; i < n; ++i) { const int t = PlFind(a[i]); int s = 0; if (t < 0) continue; if (ElIsNinja(a[0]) && ElIsNinja(a[i])) s += 8; if (calm && kPlTier[kPlType[t].name] >= PL_PAIR) s += 4; if (t0 >= 0 && PlLook(kPlType[t].name) != PlLook(kPlType[t0].name)) s += 2; if (s > bs) { bs = s; b = i; } }
    a[1] = a[b]; return 2; }
static int SdBase(int owner, int map) { return owner < EL_NCAMP && ElAreaOn(owner, map) >= 2; }   // map: kSdTabMap of the table, or the one you are on
static int SdSize(int placed) { const int n = (placed * 2 + 2) / 5; return n < 1 ? 1 : n; }   // the tables list every state of a place; about 40 % stand there at once (30 groups of the logs)
// who joins a mixed group: whoever is in the majority there, two to one, and a mage alone among yokai leads yokai (2026-12-28: Kamakura warriors, a Takeda soldier and ninjas stood beside every Onmyo mage and his Enki, "still very random")
static int SdHum(const SdGroup* g) { if (!g->h || !g->y) return g->h > 0; if (g->y >= 2 * g->h) return 0; for (int i = 0; i < g->nn; ++i) { const PlType* t = &kPlType[kSdNat[g->nat + i].t]; if (t->human && !ElIsCaster(t->key)) return 1; } return 0; }
typedef struct { int n; uint32_t t[64]; } SdPool;
static void SdFillAt(SdPool* p, float x, float z, int m2, int human) {   // the types of the area, as ElHumPool: add pockets and DLC placements within 150 m (humans) / 600 m, bases within 600 m; nothing there = the nearest add pocket
    const float r = human ? 15000.0f : 60000.0f; p->n = 0;
#define SD_ADD(k) do { const uint32_t t_ = (k); int d_ = !t_ || p->n >= 64 || !SdOk(t_, human); for (int j_ = 0; !d_ && j_ < p->n; ++j_) d_ = p->t[j_] == t_; if (!d_) p->t[p->n++] = t_; } while (0)
    for (int i = 0; i < AD_NPOCKETS; ++i) { const float dx = (float)kAdPocket[i].cx - x, dz = (float)kAdPocket[i].cz - z; if (dx * dx + dz * dz <= r * r) for (int k = 0; k < kAdPocket[i].nadd; ++k) SD_ADD(kAdChar[kAdPocket[i].add0 + k]); }
    for (int c = 0; c < EL_NCAMP; ++c) { if (kElCamp[c].area < 2 || (c >= EL_CAMP2) != m2) continue; const float dx = (float)kElCamp[c].cx - x, dz = (float)kElCamp[c].cz - z; if (dx * dx + dz * dz <= 60000.0f * 60000.0f) for (int k = 0; k < EL_BASETY; ++k) SD_ADD(kElBaseTy[c][k]); }
    for (int i = 0; i < DLC_NPOS; ++i) { const float dx = (float)kDlcPos[i].cx - x, dz = (float)kDlcPos[i].cz - z; if (dx * dx + dz * dz <= r * r) SD_ADD(kDlcPos[i].key); }
    if (!p->n) { int bi = -1; float bd = 1e30f; for (int i = 0; i < AD_NPOCKETS; ++i) { const float dx = (float)kAdPocket[i].cx - x, dz = (float)kAdPocket[i].cz - z, d = dx * dx + dz * dz; int ok = 0; for (int k = 0; d < bd && k < kAdPocket[i].nadd; ++k) ok |= SdOk(kAdChar[kAdPocket[i].add0 + k], human); if (ok) { bd = d; bi = i; } }
        if (bi >= 0) for (int k = 0; k < kAdPocket[bi].nadd; ++k) SD_ADD(kAdChar[kAdPocket[bi].add0 + k]); }
#undef SD_ADD
}
static void SdFill(SdPool* p, int owner, int human) { float x, z; SdPos(owner, &x, &z); SdFillAt(p, x, z, owner >= EL_CAMP2 && owner < EL_NCAMP, human); }
// the number of a base: the same for all its camps (the first one of the list within EL_CL_R), another one in another world
static uint32_t SdTheme(uint64_t seed, int owner, int map) { if (!SdBase(owner, map)) return 0; int c = owner; for (int i = 0; i < owner; ++i) { const float x = (float)(kElCamp[i].cx - kElCamp[owner].cx), z = (float)(kElCamp[i].cz - kElCamp[owner].cz); if (x * x + z * z < EL_CL_R * EL_CL_R && SdBase(i, map)) { c = i; break; } } return (uint32_t)(SdMix(seed ^ (uint64_t)(c + 1) * 0x9E3779B97F4A7C15ull) >> 32) | 1u; }
static uint32_t SdRnd(void* s) { return SdR((uint64_t*)s); }
// n adds of one kind by the plans of spawn_plan.h, with the fixed chances of the codes. nat = who the tables say stands there (kSdNat); none = the group is not in the tables
enum { SD_SIG_PCT = 50, SD_ANY_PCT = 50, SD_W_AMBUSH = 50, SD_W_RITUAL = 50, SD_SQ3_PCT = 35, SD_LATE_PCT = 0, SD_RC_MAX = 33, SD_SIG_MAS = 100, SD_RC_MAS = 80 };
// the master world is made of the designed groups (user 2026-12-28 10:10: "for our master seed we use a lot of interesting compositions, templates are ok"): a recipe or a garrison wherever one fits. Every other world keeps to a third
static int g_sd_try;   // 1 = tools/master_seed.c: every seed is looked at as if it were the master world
static int SdSig(uint64_t seed) { return seed == SD_MASTER || g_sd_try ? SD_SIG_MAS : SD_SIG_PCT; }
static int SdRc(uint64_t seed) { return seed == SD_MASTER || g_sd_try ? SD_RC_MAS : SD_RC_MAX; }
static void SdAdds1(uint64_t* s, const SdPool* P, int human, int base, int n, int max, int size, const SdNat* nat, int nnat, int k, const uint8_t* rw, const uint64_t* here, uint32_t theme, const uint8_t* no, int nno, int may, const uint64_t* glut, int gaunt, SdAns* o) {
    PlReq r; PlOut a; memset(&r, 0, sizeof r); r.rnd = SdRnd; r.st = s; r.human = human; r.base = base; r.size = size; r.pool = P->t; r.np = P->n; r.n = n; r.max = max; memcpy(r.rw, rw, sizeof r.rw); memcpy(r.here, here, sizeof r.here); if (glut) memcpy(r.glut, glut, sizeof r.glut); r.brute = 1; r.sigPct = may; r.anyPct = SD_ANY_PCT; r.dlc = 1; r.theme = theme; r.gaunt = gaunt; for (int i = 0; i < nno && i < PL_NOLD; ++i) r.no[r.nno++] = no[i];
    r.wAmbush = SD_W_AMBUSH; r.wRitual = SD_W_RITUAL; r.sq3Pct = SD_SQ3_PCT; r.latePct = SD_LATE_PCT; for (int i = 0; i < EL_NNINJA; ++i) r.nw[i] = SdOk(kElNinja[i], 1);
    for (int i = 0; i < nnat && r.nnat < PL_NATS; ++i) { const PlType* t = &kPlType[nat[i].t]; if (!human && t->human) continue; r.nat[r.nnat].key = t->key; r.nat[r.nnat].cls = t->cls; r.nat[r.nnat++].n = nat[i].n; }
    PlRun(&r, &a); o->plan[k] = (uint8_t)a.plan; o->sig[k] = (uint8_t)a.sig;
    for (int i = 0; i < a.n && o->na[k] < SD_MAXA; ++i) { const int t = SdType_(a.a[i]); if (t >= 0) { o->a[k][o->na[k]++] = (uint16_t)t; o->nl[k] += i >= a.n - a.late; } } }
// how good a group is (the master world takes the best of SD_TRIES): a designed one, not one that is there often already (by); three kinds at most, ours and the game's; somebody to watch, a pair, somebody behind them; hardly any fillers; the full number of enemies
enum { SD_TRIES = 12, SD_TRY4 = 4 /* every other world, yokai: the best of four, since 2026-12-29. Men: the first one, ninjas come first there */, SD_NBY = 256 };
static int SdWorth(const SdAns* o, int k, const SdNat* nat, int nnat, int size, const uint16_t* by) {
    PlSet nm = {{0, 0}}, own = {{0, 0}}; unsigned cl = 0, tr = 0; int nn = 0, n0 = 0, fresh = 0, fill = 0, copy = 0, three = 0; uint16_t men[SD_MAXA]; int nm_ = 0; for (int i = 0; i < nnat; ++i) { const PlType* q = &kPlType[nat[i].t]; const int l = PlLook(q->name); if (!q->human) tr |= 1u << kPlTier[q->name]; if (!PlHas(&own, l)) { PlPut(&own, l); n0 += !q->human; } } if (n0 > size && size > 0) n0 = size;   /* spawn_plan.h PlSeen */
    for (int i = 0; i < o->na[k]; ++i) { const int t = PlFind(kSdType[o->a[k][i]].key); if (t < 0) continue; const PlType* q = &kPlType[t]; cl |= 1u << (q->fl & PL_F_NINJA ? 5 : q->fl & PL_F_CASTER ? 6 : PlCls(t)); if (q->human) { int d = 0; for (int j = 0; j < nm_; ++j) d |= men[j] == o->a[k][i]; if (!d) { men[nm_++] = o->a[k][i]; ++nn; } continue; } /* soldiers of one name carry different weapons */
        const int l = PlLook(q->name); tr |= 1u << kPlTier[q->name]; fill += kPlTier[q->name] == PL_FILLER; copy += PlHas(&own, l); int c = 0; for (int j = 0; j <= i; ++j) { const int u = PlFind(kSdType[o->a[k][j]].key); c += u >= 0 && PlLook(kPlType[u].name) == l; } three += c > 2; if (!PlHas(&nm, l)) { PlPut(&nm, l); if (!PlHas(&own, l)) ++fresh; } }
    if (o->na[k] && !nm_ && !(tr & (PL_TP | PL_TM))) return 40 * o->na[k] - 80;   // nobody to watch
    int v = 40 * o->na[k]; if (nm_) v += 25 * __builtin_popcount(cl) + 20 * nn - 45 * (o->na[k] - nn);
    else { const int over = n0 + fresh - (n0 > PL_LIM ? n0 : PL_LIM); v += 25 * __builtin_popcount(tr & (PL_TS | PL_TP | PL_TM)) + 15 * (fresh > 0) - 60 * (over > 0 ? over : 0) - 25 * fill - 40 * three - 10 * (copy > 0) - (copy > 1 ? 30 * (copy - 1) : 0); }
    if (o->plan[k] == PL_SIG || o->plan[k] == PL_GARR) { const int b = by ? by[o->sig[k]] * 2 : 0; v += 45 - (b > 90 ? 90 : b); } return v; }
static void SdAdds(uint64_t* s, const SdPool* P, int human, int base, int n, int max, int size, const SdNat* nat, int nnat, int k, const uint8_t* rw, const uint64_t* here, uint32_t theme, const uint8_t* no, int nno, int may, const uint16_t* by, const uint64_t* glut, SdAns* o) {
    SdAns b; int bv = -1000000; for (int t = 0; t < (may == SD_SIG_MAS ? SD_TRIES : human ? 1 : SD_TRY4); ++t) { SdAns a; memset(&a, 0, sizeof a); uint64_t q = SdMix(*s + 0x51ull * (uint64_t)(t + 1)); SdAdds1(&q, P, human, base, n, max, size, nat, nnat, k, rw, here, theme, no, nno, may, glut, 0, &a); const int v = SdWorth(&a, k, nat, nnat, size, by); if (v > bv) { bv = v; b = a; } }
    o->na[k] = b.na[k]; o->nl[k] = b.nl[k]; o->plan[k] = b.plan[k]; o->sig[k] = b.sig[k]; memcpy(o->a[k], b.a[k], sizeof b.a[k]); }
// one group. placed / hum / yok = what the tables put there; roomB / roomNear / roomA = what the limits leave (base bosses, bosses in 100 m, base reinforcements)
static void SdGroupAns(uint64_t seed, uint32_t table, int map, int owner, int placed, int hum, int yok, int roomB, int roomNear, int roomA, const SdNat* nat, int nnat, const SdPool* P, const uint8_t* no, int nno, int may, const uint16_t* by, const uint64_t* glut, SdAns* o) {
    uint64_t s = SdKey(seed, table, owner); const int base = SdBase(owner, map), small = owner < EL_NCAMP ? kElCamp[owner].records < 3 : owner - EL_NCAMP >= EL_POCKET_PAIRS, size = SdSize(placed); memset(o, 0, sizeof *o); (void)yok;
    uint8_t rw[PL_NNAME]; uint64_t here[2]; { float x, z; SdPos(owner, &x, &z); SdRegion(seed, map, x, z, rw, here); }
    uint32_t rg = SdR(&s) | 1; int rows[3] = {0}, nb = 0; const int rb = SdPct(&s, base ? 100 : ElSizePct(size, 50, 40, 30)), r2 = SdPct(&s, 50), r3 = SdPct(&s, 10);
    if (hum >= 2 && !small && rb) { rows[0] = ElPickDistinct(&rg, 1, rows, 0); nb = 1;
        if (base && r2) { rows[1] = ElBaseSecondRow(&rg, 1, rows[0], 70); nb += rows[1] != rows[0] && ElPairOk(rows[0], rows[1], 4); }
        else if (!base && r3) { rows[1] = ElPickDistinct(&rg, 1, rows, 1); nb += rows[1] != rows[0] && ElPairOk(rows[0], rows[1], 4); } }
    if (base && nb > roomB) nb = roomB < 0 ? 0 : roomB; if (nb > roomNear) nb = roomNear < 0 ? 0 : roomNear;
    for (int i = 0; i < nb; ++i) { const int t = SdType_(kEl[rows[i]].chr); if (t >= 0) o->b[o->nb++] = (uint16_t)t; }
    for (int k = 0; k < 2; ++k) { uint64_t q = SdMix(s + 77u + (uint64_t)k); if (k ? hum < 1 && yok > 0 : hum > 0 && yok < 1) continue;   // a group that is never of this kind
        int n; if (base) { n = ElBaseAddCount(size, 75, 6); if (n > roomA) n = roomA; if (n > 0) SdAdds(&q, &P[k], k, 1, n, roomA > SD_MAXA - 1 ? SD_MAXA - 1 : roomA, size, nat, nnat, k, rw, here, base ? SdTheme(seed, owner, map) : 0, no, nno, may, by, glut, o); continue; }
        const int ex = SdPct(&q, map ? 50 : 100); SdAdds(&q, &P[k], k, 0, ElFieldAddCount(size, ex, map ? 5 : 4, map != 0), map ? 5 : 4, size, nat, nnat, k, rw, here, base ? SdTheme(seed, owner, map) : 0, no, nno, may, by, glut, o); }
}
// one event at a place no table knows as a group: a wave of a crucible (crucible.h), a group found while you play (found_groups.h). id = what it is known by, the same for everybody: a placement of the game
static int SdLocal(uint64_t seed, uint32_t id, int map, float x, float z, int human, int n, int max, int size, const PlNat* nat, int nnat, uint32_t* out) {
    static SdPool p; static SdAns o; uint8_t rw[PL_NNAME]; uint64_t here[2], s = SdMix(SdMix(seed + 0x5EED0002u) ^ (uint64_t)id * 0x9E3779B97F4A7C15ull); SdNat q[PL_NATS]; int k = 0; for (int i = 0; i < nnat && k < PL_NATS; ++i) { const int t = PlFind(nat[i].key); if (t >= 0) { q[k].t = (uint16_t)t; q[k++].n = (uint8_t)(nat[i].n > 255 ? 255 : nat[i].n); } }
    SdFillAt(&p, x, z, map == 0xEA, human); SdRegion(seed, map, x, z, rw, here); memset(&o, 0, sizeof o); if (max > SD_MAXA) max = SD_MAXA; uint16_t ow[PL_NNAME]; uint64_t gl[2]; SdOwn(map, x, z, ow); SdGlut(ow, 0, gl); SdAdds(&s, &p, human, 0, n, max, size, q, k, human, rw, here, 0, 0, 0, (int)(SdR(&s) % 100u) < SdRc(seed) ? SdSig(seed) : 0, 0, gl, &o);
    for (int i = 0; i < o.na[human]; ++i) out[i] = kSdType[o.a[human][i]].key; return o.na[human]; }
// ---- the waves of the lesser crucibles and of every other wave fight (crucible.h): all of them at once from the seed and the game's own tables, so neither the order nor the speed in which you play changes anybody
#include "crucible_gen.h"
#include "crucible_hand.h"
typedef struct { uint8_t na, plan, sig, hand; /* hand: number in kCwHand + 1 */ uint16_t a[SD_MAXA]; } SdWave;   // numbers of kSdType
enum { CW_TRIES = 48, CW_MOST = 3 };
static int CwCount(int n, int more) { return n >= 3 && more ? 3 : 2; }   // two beside every wave, three beside half of those with three and more
static int CwFind(int fight, int wave, float x, float z) { int b = -1; float bd = 0; for (int i = 0; i < CW_N; ++i) if (kCw[i].fight == fight && kCw[i].wave == wave) { const float dx = (float)kCw[i].x - x, dz = (float)kCw[i].z - z, d = dx * dx + dz * dz; if (b < 0 || d < bd) { b = i; bd = d; } } return b; }
static int CwFirst(int i) { return !i || kCw[i - 1].fight != kCw[i].fight || kCw[i - 1].wave >= kCw[i].wave; }
// the theme of a crucible (user 2026-12-28 23:50: "judge variety on a wave per wave basis", but no "random shit as the waves progress"): the family most of the game's own enemies of all its waves belong to; among equals the seed decides
static int CwTheme(uint64_t seed, int first) { int c[PL_NFAM] = {0}, b = 0; for (int j = first; j < CW_N && (j == first || !CwFirst(j)); ++j) for (int q = 0; q < kCw[j].nn; ++q) { const PlType* t = &kPlType[kCwNat[kCw[j].nat + q].t]; if (!t->human) for (int f = 0; f < PL_NFAM; ++f) c[f] += (kPlFam[t->name] >> f & 1) * 100; }
    for (int f = 0; f < PL_NFAM; ++f) if (c[f]) c[f] += (int)(SdMix(seed ^ ((uint64_t)kCw[first].fight << 8 | (uint64_t)f) * 0x9E3779B97F4A7C15ull) % 100u); for (int f = 1; f < PL_NFAM; ++f) if (c[f] > c[b]) b = f; return c[b] ? b : -1; }
static int CwBig(const SdAns* a, int k) { for (int i = 0; i < a->na[k]; ++i) { const int t = PlFind(kSdType[a->a[k][i]].key); if (t >= 0 && kPlType[t].hp >= PL_BIG) return 1; } return 0; }
// the character for a name of kCwHand: the one the wave has already, else the strongest that may be added on every map (a web spider: the middle one); equals differ from fight to fight. 0 = on the blacklist
static int CwHandOk(int i, int name) { const PlType* t = &kPlType[i]; return t->name == name && (t->fl & PL_F_ADD) && (t->fl & PL_F_ANY) && SdOk(t->key, 0) && !(name == PN_SPIDER && t->hp > 1000); }
static uint32_t CwHandKey(int name, const CwRow* c) { for (int j = 0; j < c->nn; ++j) { const PlType* t = &kPlType[kCwNat[c->nat + j].t]; if (t->name == name && (t->fl & PL_F_ADD) && SdOk(t->key, 0)) return t->key; }
    int hp = 0, n = 0; for (int i = 0; i < PL_NTYPE; ++i) if (CwHandOk(i, name) && kPlType[i].hp > hp) hp = kPlType[i].hp; for (int i = 0; i < PL_NTYPE; ++i) n += CwHandOk(i, name) && kPlType[i].hp == hp; if (!n) return 0;
    { int b = 0; for (int i = 0; i < PL_NTYPE; ++i) b += CwHandOk(i, name) && kPlType[i].hp == hp && !SdDlc(kPlType[i].key); if (b) { int k = (c->fight + c->wave) % b; for (int i = 0; i < PL_NTYPE; ++i) if (CwHandOk(i, name) && kPlType[i].hp == hp && !SdDlc(kPlType[i].key) && !k--) return kPlType[i].key; } }   // as strong without a DLC: him, so nobody gets a stand-in of another name
    int k = (c->fight + c->wave) % n; for (int i = 0; i < PL_NTYPE; ++i) if (CwHandOk(i, name) && kPlType[i].hp == hp && !k--) return kPlType[i].key; return 0; }
// a DLC the player does not own: the same enemy as the base game has him (Karasu Tengu, Itsumade, Koroka, Mikoshi Nyudo), 0 = only the DLC has him. Yokai only, a soldier of the same name carries another weapon
static uint32_t WhSame(uint32_t key) { if (!DlcShut(key)) return key; const int t = PlFind(key); if (t < 0 || kPlType[t].human) return 0; int b = -1; for (int i = 0; i < PL_NTYPE; ++i) { const PlType* q = &kPlType[i]; if (q->name != kPlType[t].name || q->human || !(q->fl & PL_F_ADD) || !(q->fl & PL_F_ANY) || !SdOk(q->key, 0) || DlcShut(q->key)) continue;
        if (b < 0 || abs(q->hp - kPlType[t].hp) < abs(kPlType[b].hp - kPlType[t].hp)) b = i; } return b < 0 ? 0 : kPlType[b].key; }
// a wave written by hand for somebody without the DLC: only the missing one is replaced, by the same enemy of the base game or by the one in his place in the second row (kCwHandB). 1 = somebody was
static int CwOwn(int fight, int wave, const CwRow* c, uint32_t* a, int n, const char** idea) { int r = 0; for (int i = 0; i < n && i < 3; ++i) { if (!DlcShut(a[i])) continue; const uint32_t s = WhSame(a[i]); if (s) { a[i] = s; continue; }
        for (int h = 0; h < CH_NB; ++h) if (kCwHandB[h].fight == fight && kCwHandB[h].wave == wave && kCwHandB[h].a[i] != CH_NO) { const uint32_t k = WhSame(CwHandKey(kCwHandB[h].a[i], c)); if (k) { a[i] = k; *idea = kCwHandB[h].idea; r = 1; } } } return r; }
// the character for the k-th name of a place of a greater Crucible (greater_hand.h): the one written there (more of the game's own), else the strongest that may be added; ninjas: any that fits everywhere. Equals differ from place to place
static int GhHuman(int name) { for (int i = 0; i < PL_NTYPE; ++i) if (kPlType[i].name == name) return kPlType[i].human; return 0; }
static int GhKeyOk(int i, int name) { const PlType* t = &kPlType[i]; return t->name == name && (t->fl & PL_F_ADD) && (t->fl & PL_F_ANY) && SdOk(t->key, t->human) && !(name == PN_NINJA && (t->key == 317568u || (t->fl & PL_F_DLC))); }
static uint32_t GhKey(const GhRow* r, int k) { const int name = r->a[k]; if (r->key[k]) { const int t = PlFind(r->key[k]); if (t >= 0 && (kPlType[t].fl & PL_F_ADD) && SdOk(r->key[k], kPlType[t].human)) return r->key[k]; }
    int hp = 0, n = 0; if (name != PN_NINJA) for (int i = 0; i < PL_NTYPE; ++i) if (GhKeyOk(i, name) && kPlType[i].hp > hp) hp = kPlType[i].hp; for (int i = 0; i < PL_NTYPE; ++i) n += GhKeyOk(i, name) && kPlType[i].hp >= hp; if (!n) return 0;
    int q = (int)((r->pid * 2654435761u >> 8) + (uint32_t)k) % n; for (int i = 0; i < PL_NTYPE; ++i) if (GhKeyOk(i, name) && kPlType[i].hp >= hp && !q--) return kPlType[i].key; return 0; }
static int CwByHand(const CwRow* c, SdWave* w) { const int h = CwHandFind(c->fight, c->wave); if (h < 0) return 0; w->hand = (uint8_t)(h + 1); w->plan = PL_SIG; for (int i = 0; i < 3 && kCwHand[h].a[i] != CH_NO; ++i) { const int t = SdType_(CwHandKey(kCwHand[h].a[i], c)); if (t >= 0) w->a[w->na++] = (uint16_t)t; } return w->na > 0; }
static int SdWavesOf(uint64_t seed, int only, SdWave* out) {   // only: this fight alone (random spawns: a plan of its own for every visit, crucible.h CrPlan), -1 = all
   
    SdPool* p = (SdPool*)calloc(1, sizeof *p); if (!p) return 0; SdIndex(); uint8_t no[PL_NOLD]; int nno = 0, thm = -1, first = 0; uint16_t by[SD_NBY], own[PL_NNAME], had[PL_NNAME], prev[PL_NNAME]; memset(by, 0, sizeof by); memset(own, 0, sizeof own); memset(had, 0, sizeof had); memset(prev, 0, sizeof prev); memset(out, 0, sizeof *out * CW_N);
    for (int i = 0; i < CW_N; ++i) { const CwRow* c = &kCw[i]; if (only >= 0 && c->fight != only) continue; const int human = c->hum * 2 > c->n; if (CwFirst(i)) { nno = 0; first = i; thm = CwTheme(seed, i); memset(own, 0, sizeof own); memset(had, 0, sizeof had); memset(prev, 0, sizeof prev); for (int j = i; j < CW_N && (j == i || !CwFirst(j)); ++j) for (int q = 0; q < kCw[j].nn; ++q) own[PlLook(kPlType[kCwNat[kCw[j].nat + q].t].name)] += (uint16_t)(kCwNat[kCw[j].nat + q].n * 10); }   /* whom the game itself brings often in this fight: ours are others */
        if (SdSig(seed) == SD_SIG_MAS && CwByHand(c, &out[i])) continue;
        const int last = i + 1 >= CW_N || CwFirst(i + 1), third = i - first >= 2; uint64_t gl[2]; SdGlut(0, own, gl); uint64_t s = SdMix(SdMix(seed + 0x5EED0003u) ^ ((uint64_t)c->fight << 40 | (uint64_t)c->wave << 32 | (uint32_t)c->x) * 0x9E3779B97F4A7C15ull);
        SdNat nat[PL_NATS]; int k = 0; for (int j = 0; j < c->nn && k < PL_NATS; ++j, ++k) { nat[k].t = kCwNat[c->nat + j].t; nat[k].n = kCwNat[c->nat + j].n; }
        if (c->map) SdFillAt(p, (float)c->x, (float)c->z, c->map == 0xEA, human); else { p->n = 0; for (int j = i; j >= 0 && kCw[j].fight == c->fight; --j) for (int q = 0; q < kCw[j].nn && p->n < 64; ++q) { const uint32_t t = kPlType[kCwNat[kCw[j].nat + q].t].key; if (SdOk(t, human)) p->t[p->n++] = t; } }   // a mission: whoever fights there already
        uint8_t rw[PL_NNAME]; uint64_t here[2]; SdRegion(seed, c->map, (float)c->x, (float)c->z, rw, here); if (thm >= 0) for (int q = 0; q < PL_NNAME; ++q) rw[q] = (uint8_t)(kPlFam[q] >> thm & 1 ? rw[q] < 40 ? 40 : rw[q] : rw[q] / 6 + 1);
        int want = CwCount(c->n, SdPct(&s, 50)); if (last && third) want = CW_MOST;   // the last wave of a gauntlet is a full one
        const int mas = SdSig(seed) == SD_SIG_MAS, may = (int)(SdR(&s) % 100u) < SdRc(seed) || mas ? SdSig(seed) : 0; SdAns o; memset(&o, 0, sizeof o); int bv = -1000000;
        // the best of so many: each wave mixed in itself (SdWorth), all of them of one family, the same people not all the time, the big ones at the end; the master world: a recipe wherever one fits, here people practise and compare
        for (int t = 0; t < CW_TRIES; ++t) { SdAns a; memset(&a, 0, sizeof a); uint64_t q = SdMix(s + 0x51ull * (uint64_t)(t + 1)); SdAdds1(&q, p, human, 0, want, want, c->n, nat, k, human, rw, here, 0, no, nno, may, gl, thm + 1, &a); if (a.na[human] > CW_MOST) a.na[human] = CW_MOST; int v = SdWorth(&a, human, nat, k, c->n, by) + (mas && a.sig[human] ? 60 : 0);
            if (!human) { for (int e = 0; e < a.na[0]; ++e) { const int u = PlFind(kSdType[a.a[0][e]].key); if (u < 0) continue; const int nm = kPlType[u].name, l = PlLook(nm); if (thm >= 0) v += kPlFam[nm] >> thm & 1 ? 30 : 0; v -= 12 * had[l] + 12 * prev[l]; } if (i > first || !last) v += CwBig(&a, 0) ? last ? 80 : i == first ? -20 : 0 : 0; }
            if (v > bv) { bv = v; o = a; } }
        SdWave* w = &out[i]; w->na = o.na[human]; w->plan = o.plan[human]; w->sig = o.sig[human]; memcpy(w->a, o.a[human], sizeof w->a); memset(prev, 0, sizeof prev); for (int q = 0; q < w->na; ++q) { const int t = PlFind(kSdType[w->a[q]].key); if (t >= 0 && !kPlType[t].human) { const int l = PlLook(kPlType[t].name); ++had[l]; prev[l] = 1; } }
        if (w->sig) { if (nno < PL_NOLD) no[nno++] = w->sig; ++by[w->sig]; } }   // no recipe twice in one fight
    free(p); return 1; }
static int SdWaves(uint64_t seed, SdWave* out) { return SdWavesOf(seed, -1, out); }
static int SdFind(int tab, int owner) { for (int i = 0; i < SD_NGROUP; ++i) if (kSdGroup[i].tab == tab && kSdGroup[i].owner == owner) return i; return -1; }
static int SdKnown(int owner) { for (int i = 0; i < SD_NGROUP; ++i) if (kSdGroup[i].owner == owner) return 1; return 0; }   // is it in any table at all?
static SdPool* g_sd_pool;   // [owner][kind], built once
static int SdPools(void) { if (g_sd_pool) return 1; SdPool* p = (SdPool*)calloc((size_t)(EL_NCAMP + EL_NPOCKET) * 2, sizeof *p); if (!p) return 0; for (int o = 0; o < EL_NCAMP + EL_NPOCKET; ++o) for (int k = 0; k < 2; ++k) SdFill(&p[o * 2 + k], o, k); g_sd_pool = p; return 1; }
// all groups. Two names of one group: the first one in the list holds the answer, as in the live rules: its bosses count for 40 m around it, its adds for PsSame (30 m, 15 m when it got none)
#define SD_OLD 30000.0f
#define SD_OLD_MAS 15000.0f   // the master world: 150 m, or there are not enough designs that fit a stretch of land
// the master world is written by hand (world_hand.h, user 2026-12-29 17:39): the row of a group instead of what the rules rolled. Who may not come (the player's own list) is left out; nobody left = the rolled answer stays
#include "world_hand.h"
static const WhRow* WhFind(int tab, int owner) { for (int i = 0; i < WH_N; ++i) if (kWh[i].tab == tab && kWh[i].owner == owner) return &kWh[i]; return 0; }
static const char* WhIdea(int tab, int owner) { const WhRow* w = WhFind(tab, owner); return w ? w->idea : kPlPlan[PL_HAND]; }
static int WhPut(const WhRow* w, int k, SdAns* a) { uint16_t t[WH_MEN]; int n = 0; for (int i = 0; i < WH_MEN && i < SD_MAXA && w->k[i]; ++i) { const int q = SdType_(w->k[i]); if (q >= 0 && kSdType[q].kind == k && !AddBlocked(w->k[i])) t[n++] = (uint16_t)q; }
    if (!n) return 0; memset(a->a[k], 0, sizeof a->a[k]); memcpy(a->a[k], t, sizeof t[0] * (size_t)n); a->na[k] = (uint8_t)n; a->nl[k] = 0; a->plan[k] = PL_HAND; a->sig[k] = 0; return 1; }
// somebody of the row is from a DLC the player does not own: the same enemy of the base game, else the one in his place in the second table (kWhB). Everybody else stays, so all worlds are the same but for the missing ones. 1 = somebody was replaced
static const WhRow* WhBack(int tab, int owner) { for (int i = 0; i < WH_NB; ++i) if (kWhB[i].tab == tab && kWhB[i].owner == owner) return &kWhB[i]; return 0; }
static int WhOwn(int tab, int owner, uint32_t* a, int n, const char** idea) { const WhRow* w = 0; int r = 0; for (int i = 0; i < n && i < WH_MEN; ++i) { if (!DlcShut(a[i])) continue; const uint32_t s = WhSame(a[i]); if (s) { a[i] = s; continue; }
        if (!w) w = WhBack(tab, owner); if (w && w->k[i] && !DlcShut(w->k[i]) && !AddBlocked(w->k[i])) { a[i] = w->k[i]; *idea = w->idea; r = 1; } } return r; }
static int SdWorld(uint64_t seed, SdAns* out) {
    if (!SdPools()) return 0; memset(out, 0, sizeof *out * SD_NGROUP);
    const float old = SdRc(seed) == SD_RC_MAS ? SD_OLD_MAS : SD_OLD; static uint8_t held[SD_NGROUP]; memset(held, 0, sizeof held); static uint16_t by[SD_NBY]; memset(by, 0, sizeof by); int nall = 0, nrc = 0;
    for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; float x, z; SdPos(g->owner, &x, &z); const int map = kSdTabMap[g->tab], base = SdBase(g->owner, map); if (i && kSdGroup[i - 1].tab != g->tab) nall = nrc = 0; uint8_t no[PL_NOLD]; uint16_t ow[PL_NNAME], ad[PL_NNAME]; uint64_t gl[2]; SdOwn(map, x, z, ow); memset(ad, 0, sizeof ad); int nno = 0, dupA = 0, dupB = 0, near_ = 0, cb = 0, ca = 0, of = 0;
        for (int j = i - 1; j >= 0 && kSdGroup[j].tab == g->tab; --j) { if (!held[j]) continue; float x2, z2; SdPos(kSdGroup[j].owner, &x2, &z2); const float d = (x2 - x) * (x2 - x) + (z2 - z) * (z2 - z); const SdAns* a = &out[j]; if (d < SD_GL_A * SD_GL_A) { const int m = SdHum(&kSdGroup[j]); if (!m) for (int k = 0; k < a->na[0]; ++k) { const int t = PlFind(kSdType[a->a[0][k]].key); if (t >= 0) ad[PlLook(kPlType[t].name)] += 10; } } if (d < old * old) for (int k = 0; k < 2; ++k) if (a->sig[k] && nno < PL_NOLD) no[nno++] = a->sig[k];   // no recipe twice within a walk
            if (d < EL_CL_R * EL_CL_R) { if (!base) { const int m = a->na[0] > a->na[1] ? a->na[0] : a->na[1]; const float sm = PsSame(m); dupB = 1; dupA |= d < sm * sm || SdBase(kSdGroup[j].owner, map); } else { cb += a->nb; ca += a->na[0] > a->na[1] ? a->na[0] : a->na[1]; } } if (d < EL_BS_R * EL_BS_R) near_ += a->nb; if (d < EL_FA_R * EL_FA_R) of += a->na[0] > a->na[1] ? a->na[0] : a->na[1]; }
        if (dupA && dupB) continue; held[i] = 1; SdGlut(ow, ad, gl); SdGroupAns(seed, kSdTable[g->tab], map, g->owner, g->n, g->h, g->y, EL_CL_BOSS - cb, EL_BS_MAX - near_, EL_CL_ADDS - ca, &kSdNat[g->nat], g->nn, &g_sd_pool[g->owner * 2], no, nno, (nrc + 3) * 100 <= SdRc(seed) * (nall + 9) ? SdSig(seed) : 0, by, gl, &out[i]);   // at most a third (the master world: SD_RC_MAS) of the enemies of a map come by a recipe or a garrison, as in the live rules (elite.h ElRcMay)
        if (!base) for (int k = 0; k < 2; ++k) if (out[i].na[k] > ElFieldRoom(of, map != 0)) { out[i].na[k] = (uint8_t)ElFieldRoom(of, map != 0); out[i].nl[k] = 0; }   // one place, one allowance (EL_FA_MAX)
        if (dupB) out[i].nb = 0; if (dupA) out[i].na[0] = out[i].na[1] = out[i].plan[0] = out[i].plan[1] = out[i].sig[0] = out[i].sig[1] = out[i].nl[0] = out[i].nl[1] = 0;
        const int q = SdHum(&kSdGroup[i]); if (seed == SD_MASTER && out[i].na[q]) { const WhRow* w = WhFind(g->tab, g->owner); if (w) WhPut(w, q, &out[i]); }
        nall += out[i].na[q]; if (out[i].plan[q] == PL_SIG || out[i].plan[q] == PL_GARR) { nrc += out[i].na[q]; ++by[out[i].sig[q]]; } }
    return 1;
}
// no DLC: a fixed enemy of the base game for one that does not load, the same for everybody without it
static uint32_t SdStandIn(uint32_t key, int owner, int k) {
    const int t = SdType_(key); if (t < 0 || kSdType[t].kind == 2 || !SdDlc(key) || !SdPools()) return 0; const SdPool* p = &g_sd_pool[owner * 2 + kSdType[t].kind]; uint32_t c[64]; int n = 0;
    for (int i = 0; i < p->n; ++i) { const int q = PlFind(p->t[i]); if (q >= 0 && (kPlType[q].fl & PL_F_ADD) && !SdDlc(p->t[i]) && !ElIsNinja(p->t[i])) c[n++] = p->t[i]; }   // only who a plan may bring
    return n ? c[SdMix((uint64_t)key << 20 ^ (uint64_t)(owner * 8 + k)) % (uint64_t)n] : 0;
}
