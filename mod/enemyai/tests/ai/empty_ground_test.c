// empty_ground_test.c - ai/empty_ground.h: is the ground of the table empty (every Journey, every state, our bosses, the ambushes), who stands there, and the coming and going on a stand-in world and summon service.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
#include "../../../shared/abi/summon_abi.h"
#include "../../../shared/abi/bosses_abi.h"
#include "../../ai/boss_places_gen.h"
#include "../../ai/field_boss_gen.h"
#include "../../ai/ambush_zones_gen.h"
#include "../../ai/arena_zones_gen.h"
#include "../../ai/solo_spots_gen.h"
#include "../../ai/deny_keys.h"
#include "../../ai/spawn_seed_gen.h"
#include "empty_ground_near_gen.h"
static ULONGLONG T = 100000; static ULONGLONG TestNow(void) { return T; }
#define GetTickCount64 TestNow
#define RX_LIST_GUARD 64
static float P[4]; static int s_world, s_load, s_mode, s_rest, s_block, s_ground = 1, s_hold, s_wet, s_noadd; static int g_am_state = 1, g_ps_known = 1; static uint64_t g_ps_place, s_aware; static int RxAwareRead(uint64_t a) { return a == s_aware; } static struct { int on; } g_on;
static void Log(const char* f, ...) { (void)f; } static int AiSession(void) { return s_mode; } static int AiLoading(void) { return s_load; } static int ElNoAddMode(void) { return s_noadd; } static int MrHold(ULONGLONG n) { (void)n; return s_hold; }
static int CurWorld(void) { return s_world; } static int PlayerPos(float* p) { memcpy(p, P, 16); return 1; } static int RestNew(int* n) { if (*n == s_rest) return 0; *n = s_rest; return 1; } static int BlHas(uint32_t c) { return s_block && c == (uint32_t)s_block; }
static int n_ours; static void DaForget(uint32_t h) { (void)h; } static void AdNoteOurs(uint32_t h) { (void)h; ++n_ours; } static int AsWet(const float* p) { (void)p; return s_wet; } static int FbGround(const float* a, float* y) { *y = a[1]; return s_ground; }
typedef struct { float x, y, z; } Body; static struct { N3EnemyReq r; int id, state, live; Body b; } S[64]; static int nS, s_no, n_calls; static Body s_other; static int s_there, s_team = 9;
static uint64_t PlayerChar(void) { return 1; } static int RxList(uint64_t* o, int c) { (void)c; if (!s_there) return 0; o[0] = (uint64_t)&s_other; return 1; } static int RxAliveEnemy(uint64_t a, uint64_t me) { (void)me; return a != 1; } static int ActorTeam(uint64_t a) { return a == 1 ? 1 : s_team; }
static int RxRdF(uint64_t a, float* f) { const Body* b[65]; int n = 0; b[n++] = &s_other; for (int i = 0; i < nS; ++i) b[n++] = &S[i].b; for (int i = 0; i < n; ++i) for (int k = 0; k < 3; ++k) if (a == (uint64_t)b[i] + 0x110 + 4u * (unsigned)k) { *f = k == 0 ? b[i]->x : k == 1 ? b[i]->y : b[i]->z; return 1; } return 0; }
static int Queue(const N3EnemyReq* r, int n, int* ids) { ++n_calls; if (s_no) return 0; for (int i = 0; i < n; ++i) { CK(nS < 64 && r[i].size == sizeof *r && !strcmp(r[i].owner, "EmptyGround") && r[i].group && (r[i].flags & N3_EF_FLOOR)); S[nS].r = r[i]; S[nS].id = ids[i] = nS + 1; S[nS].state = N3_BS_LOADING; S[nS].live = 1; S[nS].b = (Body){r[i].pos[0], r[i].pos[1], r[i].pos[2]}; ++nS; } return n; }
static int Info(int id, N3EnemyInfo* o) { if (id < 1 || id > nS || !S[id - 1].live) return 0; o->id = id; o->state = S[id - 1].state; o->handle = o->state == N3_BS_LOADING ? 0 : (uint32_t)id; o->actor = o->handle ? (uint64_t)&S[id - 1].b : 0; return 1; }
static int Out(const char* t, uint32_t g) { int n = 0; CK(!strcmp(t, "EmptyGround")); for (int i = 0; i < nS; ++i) if (S[i].live && (!g || S[i].r.group == g)) { S[i].live = 0; ++n; } return n; } static int Why(char* o, int c) { snprintf(o, (size_t)c, "no"); return 2; }
static N3SummonApi g_api; static const N3SummonApi* AiSummon(void) { return &g_api; }
#include "../../ai/empty_ground.h"
static int Live(void) { int n = 0; for (int i = 0; i < nS; ++i) n += S[i].live && S[i].state != N3_BS_DEAD; return n; } static void Alive(void) { for (int i = 0; i < nS; ++i) if (S[i].state == N3_BS_LOADING) S[i].state = N3_BS_ALIVE; }
static void Go(int ms) { for (int k = 0; k < ms; k += 300) { T += 300; EgTick(); } } static void At(int i, float m) { P[0] = kEg[i].mid[0] + m * 100; P[1] = kEg[i].mid[1]; P[2] = kEg[i].mid[2]; }
static float D(const EgRow* r, float x, float z) { const float a[3] = {x, 0, z}; return EgD(r->mid, a); }
static void Table(void) {
    CK(EG_N == 31);
    for (int i = 0; i < EG_N; ++i) { const EgRow* r = &kEg[i]; const int old = i < EG_OLD; const float blank = old ? EG_BLANK : EG_BLANK2; CK(r->no == i + 1 && r->n >= 1 && r->n <= EG_MAX && r->m >= 40 && r->shrine[0] && r->where[0]);
        // the rule: nobody of the game within 40 m of the middle and 36 m of each of ours, in any Journey: 1, 2, 3, 4 and 5 are asked one by one, then the rows of no Journey (quests, special states)
        for (int j = 0; j <= 5; ++j) for (int k = 0; k < EG_NNEAR; ++k) { if (kEgNear[k].no != r->no || (j < 5 && !(kEgNear[k].journeys >> j & 1))) continue; const float x = (float)kEgNear[k].x, z = (float)kEgNear[k].z; const float a[3] = {x, 0, z}; if (D(r, x, z) < blank) printf("place %d: %s\n", r->no, kEgNear[k].what); CK(D(r, x, z) >= blank); for (int q = 0; q < r->n; ++q) CK(EgD(r->at[q], a) >= (old ? 3600 : 3100)); }
        // the bosses: of the game, swapped, ours with their company, and the arenas
        for (int k = 0; k < FB_N; ++k) if (kFb[k].map == r->map) for (int q = 0; q < 4; ++q) CK(EgD(r->mid, kFb[k].at[q]) >= (old ? 6000 : 4500));
        for (int k = 0; k < FB_NSWAP; ++k) if (kFbSwap[k].map == r->map) CK(EgD(r->mid, kFbSwap[k].at) >= (old ? 6000 : 4500));
        for (int k = 0; k < AZ_N; ++k) if (!kArenaZone[k].world || kArenaZone[k].world == r->map) CK(D(r, kArenaZone[k].x, kArenaZone[k].z) >= (old ? 4000 : 2000) + fmaxf(kArenaZone[k].hx, kArenaZone[k].hz));
        // shrines, NPCs, bosses and crucibles as the ambushes know them
        for (int k = 0; k < AB_NKEEP; ++k) if (kAbKeep[k].map == r->map) CK(D(r, kAbKeep[k].x * 10.0f, kAbKeep[k].z * 10.0f) >= (kAbKeep[k].r == 35 ? 4000 : !old && kAbKeep[k].r == 60 ? 4500 : !old && kAbKeep[k].r >= 40 && kAbKeep[k].r != 45 ? 3500 : kAbKeep[k].r * 100.0f));
        // the groups the overhaul adds to: whom the game places there, out of its own table for this map
        for (int k = 0; k < SD_NPID; ++k) if (kSdTabMap[kSdPid[k].tab] == r->map) { if (D(r, (float)kSdPid[k].x, (float)kSdPid[k].z) < blank) printf("place %d: placement %u, %.0f m\n", r->no, kSdPid[k].pid, D(r, (float)kSdPid[k].x, (float)kSdPid[k].z) / 100); CK(D(r, (float)kSdPid[k].x, (float)kSdPid[k].z) >= blank); }
        // no place of an ambush within 80 m, no lone enemy who may be the bait of one within 60 m
        int amb = 0; for (int m = 0; m < AB_NMAP; ++m) if (kAbMap[m].map == r->map) for (int k = kAbMap[m].first; k < kAbMap[m].first + kAbMap[m].n; ++k) amb |= D(r, kAbZone[k][0] * 10.0f, kAbZone[k][1] * 10.0f) < EG_AMBUSH; CK(!amb || !old);
        for (int k = 0; k < SO_NS; ++k) if (kSoSpot[k].map == r->map) CK(D(r, (float)kSoSpot[k].x, (float)kSoSpot[k].z) >= (old ? 6000 : 3000));
        // regular enemies the overhaul adds anywhere, of the base game: no boss, no NPC, nobody of the shipped blacklist; not all of them heavy
        for (int q = 0; q < r->n; ++q) { int f = 0; CK(!DenyKey(r->chr[q])); for (int k = 0; k < PL_NTYPE; ++k) if (kPlType[k].key == r->chr[q]) { f = 1; CK((kPlType[k].fl & 3) == 3 && !(kPlType[k].fl & 16) && kPlType[k].hp <= 4000 && (!kPlType[k].human || !old)); } CK(f); CK(strcmp(r->name[q], "Jailer Oni") && strcmp(r->name[q], "Grudge Spirit") && strcmp(r->name[q], "Ichimokuren")); CK(EgD(r->at[q], r->mid) <= 500); }
        for (int q = 0; q < r->n; ++q) for (int k = 0; k < q; ++k) CK(EgD(r->at[q], r->at[k]) > 350 && fabsf(r->at[q][1] - r->at[k][1]) < 100);
        for (int k = 0; k < i; ++k) CK(r->map != kEg[k].map || EgD(r->mid, kEg[k].mid) > (old && k < EG_OLD ? 9000 : 4500)); }
}
int main(void) {
    g_api.enemy_queue = Queue; g_api.enemy_info = Info; g_api.enemy_group_remove = Out; g_api.last_why = Why; Table();
    // which places count: with Ambushes on or off all the same; never in a mission, on another map, while the mission is not known
    for (int i = 0; i < EG_N; ++i) { const EgRow* r = &kEg[i]; const int w = r->map; CK(EgCounts(r, 1, w, 1, 0) && !EgCounts(r, 0, w, 1, 0) && !EgCounts(r, 1, w + 1, 1, 0) && !EgCounts(r, 1, w, 0, 0) && !EgCounts(r, 1, w, 1, 5)); }
    const int i = 0; s_world = kEg[i].map; At(i, 60); Go(9000); CK(!nS); g_eg_on = 1; 
    At(i, 90); Go(9000); CK(!nS); At(i, 30); Go(9000); CK(!nS); At(i, 60); s_hold = 1; Go(9000); CK(!nS); s_hold = 0; s_ground = 0; Go(9000); CK(!nS); s_ground = 1; s_wet = 1; Go(9000); CK(!nS); s_wet = 0;
    // somebody stands there after all: nobody comes; a friend, or one 50 m away, does not matter
    s_there = 1; s_other = (Body){kEg[i].mid[0] - 3000, kEg[i].mid[1], kEg[i].mid[2]}; Go(9000); CK(!nS); s_team = 2; Go(6000); CK(nS == 2 && Live() == 2 && S[0].r.chr == kEg[i].chr[0] && S[1].r.chr == kEg[i].chr[1]); s_team = 9; Alive(); Go(9000); CK(nS == 2 && n_ours == 2);   // once they stand there he takes nobody away
    s_other.x -= 2000;
    // you go: away at 130 m, back when you come; led off: away only when you have left him
    At(i, 120); Go(9000); CK(Live() == 2); At(i, 135); Go(900); CK(!Live()); At(i, 60); Go(9000); CK(nS == 4 && Live() == 2); Alive(); Go(600); S[2].b.x += 4500; P[0] = S[2].b.x + 1000; Go(20000); CK(Live() == 2); P[0] = S[2].b.x + 4500; Go(6000); CK(Live() == 2); Go(4000); CK(!Live());
    // one killed: he stays dead when the other comes again; both killed: nobody until the rest, then both; the same after a load
    At(i, 60); Go(9000); CK(nS == 6 && Live() == 2); Alive(); Go(600); S[4].state = N3_BS_DEAD; Go(600); At(i, 135); Go(900); At(i, 60); Go(9000); CK(nS == 7 && S[6].r.chr == kEg[i].chr[1]); Alive(); Go(600); S[6].state = N3_BS_DEAD; Go(20000); CK(nS == 7 && !Live()); At(i, 135); Go(900); At(i, 60); Go(9000); CK(nS == 7);
    ++s_rest; Go(9000); CK(nS == 9 && Live() == 2); Alive(); Go(600); S[7].state = S[8].state = N3_BS_DEAD; Go(600); s_load = 1; Go(600); s_load = 0; Go(9000); CK(nS == 11 && Live() == 2); Alive(); Go(600);
    // the row, the overhaul, a mode, co-op, Ambushes, a mission, a scroll, another map: gone at once, and back
    #define OFF(on, off) do { on; Go(600); CK(!Live()); off; Go(9000); CK(Live() == 2); Alive(); Go(600); } while (0)
    OFF(g_eg_on = 0, g_eg_on = 1); OFF(g_am_state = 0, g_am_state = 1); OFF(s_mode = 1, s_mode = 0); OFF(g_on.on = 1, g_on.on = 0); OFF(g_ps_place = 9, g_ps_place = 0); OFF(s_noadd = 1, s_noadd = 0); OFF(s_world = 1, s_world = kEg[i].map);
    // an ambush takes no notice of one of ours, until he has noticed you; everybody else counts, and he too once his group is gone
    { Go(600); int n = 0; for (int q = 0; q < nS; ++q) if (S[q].live && S[q].state == N3_BS_ALIVE) { ++n; CK(EgHidden((uint64_t)&S[q].b)); s_aware = (uint64_t)&S[q].b; CK(!EgHidden((uint64_t)&S[q].b)); s_aware = 0; } CK(n == 2 && !EgHidden((uint64_t)&s_other)); const uint64_t b = (uint64_t)&S[nS - 1].b; g_eg_on = 0; Go(600); CK(!EgHidden(b)); }
    g_eg_on = 1;
    // the blacklist takes one out; a refusal costs no try; one who cannot stay: three tries, then not before the rest
    nS = 0; s_block = (int)kEg[i].chr[0]; Go(9000); CK(nS == 1 && S[0].r.chr == kEg[i].chr[1]); s_block = 0; ++s_rest; s_no = 1; { const int c = n_calls; Go(20000); CK(n_calls > c && !g_eg[i].fails); } s_no = 0; nS = 0; for (int k = 0; k < 10; ++k) { Go(6000); for (int q = 0; q < nS; ++q) if (S[q].state == N3_BS_LOADING) S[q].state = N3_BS_FAILED; } CK(g_eg[i].fails >= EG_TRIES && nS <= 6); { const int c = nS; ++s_rest; Go(9000); CK(nS == c + 2); }
    // every place gives its own enemies, one group at a time
    for (int k = 0; k < EG_N; ++k) { ++s_rest; Go(600); nS = 0; s_world = kEg[k].map; At(k, 60); Go(9000); int n = 0; for (int q = 0; q < nS; ++q) if (S[q].r.group == (uint32_t)k + 1) { CK(n < kEg[k].n && S[q].r.chr == kEg[k].chr[n]); ++n; } CK(n == kEg[k].n); }   // a neighbour 96 m off may come too
    if (!fails) puts("empty_ground_test: ok"); return fails != 0;
}
