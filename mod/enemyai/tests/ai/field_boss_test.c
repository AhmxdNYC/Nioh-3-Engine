// field_boss_test.c - ai/field_boss.h: the tables of the 25 field and 24 mission bosses in every state of the DLCs, and his coming and going on a stand-in world and summon service.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
#include "../../../shared/abi/summon_abi.h"
#include "../../../shared/abi/bosses_abi.h"
#include "../../ai/boss_places_gen.h"
#include "../../ai/ambush_zones_gen.h"
#define RX_PURE_ONLY 1
#include "../../ai/boss_swap.h"
#undef RX_PURE_ONLY
static ULONGLONG T = 100000; static ULONGLONG TestNow(void) { return T; }
#define GetTickCount64 TestNow
// the world around it
static float P[4]; static int s_world = 0x96, s_load, s_mode, s_place, s_rest, s_own = 3, s_block, s_ground = 1, s_hold; static int g_am_state = 1, g_ps_known = 1, g_fr_latch, g_sc_on = 1; static uint64_t g_ps_place; static struct { int on; } g_on;
static int n_still; static void Log(const char* f, ...) { if (strstr(f, "aware %d")) ++n_still; } static int AiSession(void) { return s_mode; } static int AiLoading(void) { return s_load; } static int ElNoAddMode(void) { return 0; } static int MrHold(ULONGLONG n) { (void)n; return s_hold; }
static int N3OwnsDlcBit(int b) { return s_own >> (b - 8) & 1; } static int Has(uint32_t c) { return c != 0; } static int (*g_bs_has)(uint32_t) = Has; static int CurWorld(void) { return s_world; } static int PlayerPos(float* p) { memcpy(p, P, 16); return 1; }
static int RestNew(int* n) { if (*n == s_rest) return 0; *n = s_rest; return 1; } static int g_bs_on; static uint32_t s_man; static uint64_t BsMan(uint32_t pid, uint32_t chr) { return pid == 155072 && s_man == chr; } static int BlHas(uint32_t c) { return s_block && c == (uint32_t)s_block; } static int DlcShut(uint32_t c) { (void)c; return 0; }
static int s_aware = 1; static int Rd64(uint64_t a, uint64_t* o) { (void)a; (void)o; return 0; } static int RxAwareRead(uint64_t a) { (void)a; return s_aware; } static uint64_t RxCtrl(uint64_t a) { (void)a; return 0; } static uint32_t ActIdOf(uint64_t c) { (void)c; return 0; }
static int n_boss, n_ours; static void DaForget(uint32_t h) { (void)h; } static void AdNoteOurs(uint32_t h) { (void)h; ++n_ours; } static void DaRegBoss(uint32_t h) { (void)h; ++n_boss; }
typedef int (*ScRay)(const float*, const float*, int, float*, float*); static ScRay g_sc_fn = (ScRay)1; static int ScGameRay(const float* a, const float* b, int c, float* d, float* e) { (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
static int ScGround(ScRay r, float x, float y, float z, float* g) { (void)r; (void)x; (void)z; *g = y; return s_ground; }
typedef struct { float x, y, z; uint64_t hp, max; } Body; static struct { N3EnemyReq r; int id, state, live; Body b; } S[64]; static int nS, s_no, n_calls;
static int RxRdF(uint64_t a, float* f) { const Body* b = (const Body*)(a & ~0xFFFull); (void)b; for (int i = 0; i < nS; ++i) { const uint64_t at = (uint64_t)&S[i].b; if (a == at + 0x110) { *f = S[i].b.x; return 1; } if (a == at + 0x114) { *f = S[i].b.y; return 1; } if (a == at + 0x118) { *f = S[i].b.z; return 1; } } return 0; }
static int ActorHp(uint64_t a, uint64_t* c, uint64_t* m) { *c = ((Body*)a)->hp; *m = ((Body*)a)->max; return 1; }
static Body s_me = {0, 0, 0, 1000, 1000}; static uint64_t PlayerChar(void) { return (uint64_t)&s_me; } static uint64_t g_rx_bar[8]; static int g_rx_nbar;
static int Queue(const N3EnemyReq* r, int n, int* ids) { ++n_calls; if (s_no) return 0; for (int i = 0; i < n; ++i) { CK(nS < 64 && r[i].size == sizeof *r && !strcmp(r[i].owner, "FieldBoss") && r[i].group && (r[i].flags & N3_EF_FLOOR)); S[nS].r = r[i]; S[nS].id = ids[i] = nS + 1; S[nS].state = N3_BS_LOADING; S[nS].live = 1; S[nS].b = (Body){r[i].pos[0], r[i].pos[1], r[i].pos[2], 1000, 1000}; ++nS; } return n; }
static int Info(int id, N3EnemyInfo* o) { if (id < 1 || id > nS || !S[id - 1].live) return 0; o->id = id; o->state = S[id - 1].state; o->handle = o->state == N3_BS_LOADING ? 0 : (uint32_t)id; o->actor = o->handle ? (uint64_t)&S[id - 1].b : 0; return 1; }
static int Out(const char* t, uint32_t g) { int n = 0; CK(!strcmp(t, "FieldBoss")); for (int i = 0; i < nS; ++i) if (S[i].live && (!g || S[i].r.group == g)) { S[i].live = 0; ++n; } return n; } static int Why(char* o, int c) { snprintf(o, (size_t)c, "no"); return 2; }
static N3SummonApi g_api; static const N3SummonApi* AiSummon(void) { return &g_api; }
static int n_see, n_fresh; static void BcSee(uint8_t* st, uint64_t a, const char* kind, int no, const char* name) { CK(st && a && kind && no && name); ++n_see; if (!*st) { *st = 1; ++n_fresh; } }
#include "../../ai/field_boss.h"
#include "../../ai/hazard_gen.h"
#include "mission_crowd_gen.h"
#include "../../ai/crucible_gen.h"
static int Live(void) { int n = 0; for (int i = 0; i < nS; ++i) n += S[i].live; return n; } static void Alive(void) { for (int i = 0; i < nS; ++i) if (S[i].state == N3_BS_LOADING) S[i].state = N3_BS_ALIVE; }
static void Go(int ms) { for (int k = 0; k < ms; k += 300) { T += 300; FbTick(); } } static void At(int i, float m) { P[0] = FbR(i)->at[0][0] + m * 100; P[1] = FbR(i)->at[0][1]; P[2] = FbR(i)->at[0][2]; }
static int Ix(int no) { for (int i = 0; i < FB_N; ++i) if (kFb[i].no == no) return i; return -1; }
// user 2026-12-30: an added boss stands where the player can go, easy to reach, in the open, not in a corner or at an edge of the map. Ground to stand on proves nothing: it goes on behind the walls. So every place is measured on the
// game's own walk map (tools/boss_reach.tsv, mission_reach.tsv): it is on it, a way leads there from a shrine, and there is room. Yoshitsune (18) stands close to a wall, but he has been fought there. Hino-enma in Heian (7) has a little less room than the others: the quietest place near a shrine there
static void Reach(void) {
    CK(sizeof kReach / sizeof *kReach == FB_N && sizeof kMReach / sizeof *kMReach == MB_N);
    for (int i = 0; i < FB_N; ++i) { const FbRow* r = &kFb[i]; int k = -1; for (int j = 0; j < FB_N; ++j) if (kReach[j].no == r->no && kReach[j].x == (int)r->at[0][0] && kReach[j].z == (int)r->at[0][2]) k = j; CK(k >= 0); if (k < 0) continue;   // measured for this very place
        const int ok = kReach[k].walk > 0 && kReach[k].walk <= 120 && kReach[k].m <= 75 && kReach[k].rim >= (r->no == 18 ? 3.0f : 3.5f) && kReach[k].open >= (r->no == 7 ? 40 : 50); if (!ok) printf("place %d: %d m from a shrine, %d m on foot, rim %.1f m, %d %% open\n", r->no, kReach[k].m, kReach[k].walk, kReach[k].rim, kReach[k].open); CK(ok);
        static const uint32_t leaps[] = {114325, 269750, 311642, 816820, 829576, 83953}; for (int w = 0; w < 3; ++w) for (int q = 0; q < 6; ++q) CK(r->who[w].chr != leaps[q] || kReach[k].fall <= 1); }
    for (int i = 0; i < MB_N; ++i) { const FbRow* r = &kMb[i]; int k = -1; for (int j = 0; j < MB_N; ++j) if (kMReach[j].no == r->no && kMReach[j].x == (int)r->at[0][0] && kMReach[j].z == (int)r->at[0][2]) k = j; CK(k >= 0); if (k < 0) continue;
        const int ok = kMReach[k].walk > 0 && kMReach[k].walk <= 170 && kMReach[k].rim >= 3.4f && kMReach[k].open >= 20; if (!ok) printf("mission place %d: %d m on foot, rim %.1f m, %d %% open\n", r->no, kMReach[k].walk, kMReach[k].rim, kMReach[k].open); CK(ok); }
    // where the testing teleport puts you: 10 to 21 m from him, on his level, not on his company, not in the ground of a boss of the mission; the three spots are different ones
    int none = 0; for (int i = 0; i < FB_ALL + FB_NSWAP + MB_NSWAP; ++i) { const int j = i - FB_ALL; const FbRow* r = i < FB_ALL ? FbR(i) : 0; const float* at = r ? r->at[0] : j < FB_NSWAP ? kFbSwap[j].at : kMbSwap[j - FB_NSWAP].at; none += !kFbLand[i].n; CK(!r || kFbLand[i].n >= 2);
        for (int k = 0; k < kFbLand[i].n; ++k) { const float* p = kFbLand[i].at[k]; const float d = FbD(p, at); CK(d > 1000 && d < 2100 && fabsf(p[1] - at[1]) < 400); if (r) { for (int a = 1; a < 4; ++a) CK(FbD(p, r->at[a]) > 500); CK(!FbKeep(r, p)); } for (int q = 0; q < k; ++q) CK(FbD(p, kFbLand[i].at[q]) > 500); } } CK(none <= 2);   // a swapped boss in Bakumatsu whose arena the walk map leaves out, and one in Edo who stands in lava
    // no ground that hurts (user 2026-12-31: Mezuki stood in lava): nobody of ours in or beside it, nor his company if he has one, and the teleport 3 m from it at least. The places that did fail
    for (int i = 0; i < FB_ALL; ++i) { const FbRow* r = FbR(i); const float d = HzNear(r->map, r->mission, r->at[0], 1e9f); if (d < 450) printf("place %d: %.1f m from ground that hurts\n", r->no, d / 100); CK(d >= 450); int n = 0; for (int w = 0; w < 3; ++w) if (r->who[w].n > n) n = r->who[w].n; for (int a = 1; a <= n; ++a) CK(HzNear(r->map, r->mission, r->at[a], 1e9f) >= 300); }
    for (int i = 0; i < FB_ALL + FB_NSWAP + MB_NSWAP; ++i) { const int j = i - FB_ALL; const int map = i < FB_ALL ? FbR(i)->map : j < FB_NSWAP ? kFbSwap[j].map : 0; const uint32_t mis = i < FB_ALL ? FbR(i)->mission : j < FB_NSWAP ? 0 : kMbSwap[j - FB_NSWAP].mission; for (int k = 0; k < kFbLand[i].n; ++k) CK(HzNear(map, mis, kFbLand[i].at[k], 1e9f) >= 295); }
    const float bad[3][3] = {{162600, 18156, 142800}, {163899, 18112, 143550}, {159000, 10064, 175200}}, was[3] = {173684, 14416, 176927}; CK(HzNear(0x96, 0xF7F, bad[0], 1e9f) == 0 && HzNear(0x96, 0xF7F, bad[1], 1e9f) == 0 && HzNear(0, 0x4A21, bad[2], 1e9f) == 0 && HzNear(0x96, 0, bad[0], 1e9f) > 1000 && HzNear(0x96, 0xF7F, was, 1e9f) > 1000); }
// no two of ours near each other, and the ground of one never touches that of the other
static void Near(void) {
    for (int i = 0; i < FB_N; ++i) { CK(kFb[i].leash == 6000); for (int j = 0; j < i; ++j) if (kFb[i].map == kFb[j].map) CK(FbD(kFb[i].at[0], kFb[j].at[0]) > 8000); }
    const FbRow* t = &kFb[Ix(8)]; CK(t->map == 0xB1 && t->who[0].chr == 114325 && t->who[0].dlc == 2 && !strcmp(t->shrine, "Rajomon: Suzaku Avenue"));
        for (int z = 0; z < AB_NZ; ++z) if (z >= kAbMap[1].first && z < kAbMap[1].first + kAbMap[1].n) { const float q[3] = {(float)kAbZone[z][0] * 10.0f, 0, (float)kAbZone[z][1] * 10.0f}; CK(FbD(q, t->at[0]) > 5000); } CK(kAbMap[1].map == 0xB1); }   // Tatarimokke in Heian (user)
// the testing teleport puts you 15 m from his place: he comes all the same, but only he and only for a moment. Otherwise nobody appears so near
static void Called(void) {
    const int a = Ix(8), b = FB_N; g_mb_on = 1; g_fb_on = 1; s_own = 3; g_ps_place = 0; s_world = 0xB1; nS = 0; ++s_rest; At(a, 15); Go(9000); CK(!nS); g_fb_call = a + 1; g_fb_call_t = T; Go(9000); CK(!nS); g_fb_call = a; g_fb_call_t = T; Go(600); CK(nS == 1 && S[0].r.chr == 114325); Alive(); Go(900); CK(Live() == 1);
    nS = 0; ++s_rest; g_fb_call_t = T - FB_CALL_MS - 1; Go(9000); CK(!nS);
    g_ps_place = FbR(b)->mission; At(b, 15); Go(9000); CK(!nS); g_fb_call = b; g_fb_call_t = T; Go(900); CK(nS >= 1 && S[0].r.chr == FbR(b)->who[0].chr);   // in a mission
    nS = 0; g_fb_call = -1; g_ps_place = 0; g_mb_on = g_fb_on = 0; ++s_rest; Go(600);
    const float* c = kFbWith[0].r.at[0]; int k = -1; for (int i = 0; i < FB_NSWAP; ++i) if (kFbSwap[i].pid == kFbWith[0].pid) k = i; g_bs_on = 1; s_man = 311642; P[0] = c[0] + 1500; P[1] = c[1]; P[2] = c[2]; Go(9000); CK(!nS && k >= 0); g_fb_call = FB_ALL + k; g_fb_call_t = T; Go(9000); CK(nS == 2);   // the two Enki of Nue
    g_fb_call = -1; g_bs_on = 0; s_man = 0; nS = 0; ++s_rest; Go(600); }
// a swapped boss with company: Nue on the bridge in Heian. They come only while he stands there as Nue, go when you leave, killed ones stay dead until the rest
static void Company(void) {
    CK(FB_NWITH == 1 && kFbWith[0].pid == 155072 && kFbWith[0].r.who[0].chr == 311642 && kFbWith[0].r.who[0].n == 2 /* user 2026-12-31: "only 2 adds with him" */); { const int b = BsFind(155072); CK(b >= 0 && kBs[b].now == 311642); } for (int a = 0; a < 4; ++a) for (int b = a + 1; b < 4; ++b) CK(FbD(kFbWith[0].r.at[a], kFbWith[0].r.at[b]) > 400);
    const float* a = kFbWith[0].r.at[0]; g_fb_on = g_mb_on = 0; g_bs_on = 1; s_own = 3; s_block = 0; g_ps_place = 0; s_world = 0xB1; nS = 0; ++s_rest; P[1] = a[1]; P[2] = a[2]; P[0] = a[0] + 5000; Go(9000); CK(!nS); s_man = 947280; Go(9000); CK(!nS); s_man = 311642; P[0] = a[0] + 1000; Go(9000); CK(!nS); P[0] = a[0] + 5000; Go(9000);
    CK(nS == 2 && Live() == 2 && S[0].r.chr == 109203 && S[1].r.chr == 109203 && S[0].r.group == FB_ALL + 1); Alive(); Go(9000); CK(nS == 2 && n_boss >= 0); S[1].state = N3_BS_DEAD; Go(600); P[0] = a[0] + 12500; Go(6000); CK(!Live()); P[0] = a[0] + 5000; Go(9000); CK(nS == 3 && Live() == 1); Alive(); s_man = 0; Go(9000); CK(Live() == 1);   // he is beaten: they stay until you go
    P[0] = a[0] + 12500; Go(6000); P[0] = a[0] + 5000; Go(20000); CK(!Live() && nS == 3); s_man = 311642; ++s_rest; Go(9000); CK(nS == 5 && Live() == 2); g_bs_on = 0; Go(600); CK(!Live()); g_bs_on = 1; Go(9000); CK(Live() == 2); s_mode = 1; Go(600); CK(!Live()); s_mode = 0; g_bs_on = 0; s_man = 0; Go(600); }
// he falls off a cliff and dies: not beaten, he comes again. Down stairs, or killed on the ground: as ever
static void Fall(void) {
    const int a = Ix(8); g_mb_on = 0; g_fb_on = 1; s_own = 3; g_ps_place = 0; s_world = 0xB1; nS = 0; g_fr_latch = 0; ++s_rest; At(a, 50); Go(9000); CK(nS == 1 && S[0].r.chr == 114325); Alive(); Go(900); for (int k = 0; k < 5; ++k) { S[0].b.y -= 300; Go(300); } S[0].state = N3_BS_DEAD; Go(300); CK(!g_fb[a].beaten && !Live()); Go(9000); CK(nS == 2 && Live() == 1);
    Alive(); Go(900); for (int k = 0; k < 12; ++k) { S[1].b.y -= 100; Go(300); } S[1].state = N3_BS_DEAD; Go(300); CK(g_fb[a].beaten); ++s_rest; g_fr_latch = 1; Go(300); ++s_rest; nS = 0; Go(9000); CK(Live() == 1); Alive(); Go(600); S[0].b.y += 900; Go(300); S[0].b.y -= 900; Go(300); S[0].state = N3_BS_DEAD; Go(300); CK(g_fb[a].beaten); g_fr_latch = 0; g_fb_on = 0; Go(600); }   // up and down again in his own dive
// user 2026-12-31: Yatsu-no-Kami in Mountain Keep in the Storm's Eye hung at a fence 10 m from his place, unhurt, without having seen anybody. He stands where the user stood; you start 24.6 m from there, so he has to come from there too; and who is stuck is put back
static void Stuck(void) {
    int y = -1; for (int i = 0; i < MB_N; ++i) if (kMb[i].no == 25) y = FB_N + i; CK(y >= 0); if (y < 0) return; const FbRow* r = FbR(y); CK(r->mission == 0xB3FE && r->at[0][0] == 231195 && r->at[0][1] == 11991 && r->at[0][2] == 121289 && r->who[0].chr == 358668);
    for (int i = 0; i < FB_ALL; ++i) { const float m = FbMin(FbR(i)); CK(m >= FB_NEAR && m <= FB_MIN && (FbR(i)->m < 29 || m == FB_MIN)); }
    nS = 0; s_own = 3; g_fb_on = 0; g_mb_on = 1; g_ps_place = (uint64_t)0x35 << 32 | 0xB3FE; ++s_rest; P[0] = 228800; P[1] = 11957; P[2] = 120712; Go(9000); CK(nS == 1 && Live() == 1); Alive(); Go(900);
    P[0] = 231195; P[2] = 121289; s_aware = 0; S[0].b.x = 231797; S[0].b.z = 120264; Go(20000); CK(Live() == 1);   // not while you stand on his place
    P[0] = 230195; Go(900); CK(!Live()); Go(9000); CK(nS == 2 && Live() == 1 && S[1].r.pos[0] == 231195); Alive(); Go(40000); CK(nS == 2 && Live() == 1);   // back, 10 m from you; on his place he may stand as long as he likes
    S[1].b.x += 700; for (int k = 0; k < 20; ++k) { S[1].b.x += k & 1 ? 60 : -60; Go(3000); } CK(Live() == 1);   // he walks about
    s_aware = 1; Go(40000); CK(Live() == 1); s_aware = -1; Go(40000); CK(Live() == 1); s_aware = 0; S[1].b.hp = 900; Go(40000); CK(Live() == 1);   // he fights, cannot be read, is hurt
    S[1].b.hp = 1000; Go(12000); CK(Live() == 1); Go(4500); CK(!Live()); Go(9000); CK(nS == 3 && Live() == 1); s_aware = 1; g_ps_place = 0; Go(600); CK(!Live()); g_mb_on = 0; nS = 0; ++s_rest; Go(600); }
// the missions: 24 places in 17 missions (17, Mezuki in A Fiery Invasion, is gone: user 2026-12-31; eight more wait for a place, kind hold in tools/mission_bosses.tsv), away from their bosses, nobody twice in a region, the field and the swapped bosses counted too
static int Region(int i) { static const uint8_t m[34] = {0, 0x96, 0x96, 0x96, 0x96, 0xB1, 0xB1, 0xB1, 0xB1, 0xD8, 0xD8, 0xE0, 0x35, 0xEA, 0xEA, 0xEA, 0x96, 0x96, 0x96, 0xB1, 0xD8, 0xDF /* the Edo of the finale */, 0xE0, 0xE0, 0x35, 0x35, 0xEA, 0xEA, 0xB1, 0xE0, 0xE0, 0xDF, 0xEA, 0xEA}; return i < FB_N ? kFb[i].map : m[kMb[i - FB_N].no]; }
static int Mx(int no) { for (int i = 0; i < MB_N; ++i) if (kMb[i].no == no) return i; return 0; }
static int SwapRegion(uint32_t pid) { switch (pid) { case 48926: case 52214: case 52245: case 74751: return 0x96; case 155072: return 0xB1; case 595179: return 0xD8; case 8022607: case 8058636: return 0x35; case 9088577: return 0xEA; case 572806: case 574585: case 575072: case 575149: case 576933: case 577003: case 577977: case 579330: return 0x59; default: return 0xE0; } }
static int Shut(int reg, uint32_t own) { return (reg == 0x35 && !(own & 1)) || (reg == 0xEA && !(own & 2)); }   // a region of a DLC
// user 2026-12-29: none of them where enemies already stand, the first fifteen neither. Populated = in any one Journey more than two enemies of the game within 30 m (as far as he can go) and 8 m up or down, or one nearer than 12 m
static void Crowd(void) {
    const int nof = (int)(sizeof kMcOf / sizeof *kMcOf); CK(nof == MB_N);
    for (int i = 0; i < MB_N; ++i) { const FbRow* r = &kMb[i]; const float* a = r->at[0]; int of = 0, most = 0; for (int k = 0; k < nof; ++k) of |= kMcOf[k].no == r->no && kMcOf[k].x == (int)a[0] && kMcOf[k].y == (int)a[1] && kMcOf[k].z == (int)a[2]; CK(of);   // the list was made for this very place
        for (int j = 0; j < 5; ++j) { int n = 0; for (int k = 0; k < (int)(sizeof kMc / sizeof *kMc); ++k) { if (kMc[k].no != r->no || !(kMc[k].journeys >> j & 1) || abs(kMc[k].y - (int)a[1]) >= 800) continue; const float p[3] = {(float)kMc[k].x, (float)kMc[k].y, (float)kMc[k].z}; const float d = FbD(p, a); CK(d >= 1200); n += d < 3000; } if (n > most) most = n; }
        if (most > 2) printf("mission place %d: %d enemies around it\n", r->no, most); CK(most <= 2); }
    // user 2026-12-31, the busy ones moved: 10 to 13 of the game stood within 50 m of Ibaraki Doji, Nuribotoke and Kasha, now two at most, 15 m up or down
    static const int quiet[3][2] = {{4, 2}, {6, 0}, {16, 0}}; for (int q = 0; q < 3; ++q) { const float* a = kMb[Mx(quiet[q][0])].at[0]; for (int j = 0; j < 5; ++j) { int n = 0; for (int k = 0; k < (int)(sizeof kMc / sizeof *kMc); ++k) { const float p[3] = {(float)kMc[k].x, (float)kMc[k].y, (float)kMc[k].z}; n += kMc[k].no == quiet[q][0] && (kMc[k].journeys >> j & 1) && FbD(p, a) < 5000; } if (n > quiet[q][1]) printf("mission place %d: %d enemies within 50 m\n", quiet[q][0], n); CK(n <= quiet[q][1]); } } }
// the same for the open field (2026-12-31): Yoshioka stood among five enemies who come from the 2nd Journey on, the search had left those out. The places that did fail are not used again. The fifth: Tatarimokke in the base Kyoten Village (16 enemies within 30 m), whose names the search had taken for people who do not fight
static int FieldMost(const float* a, int no, float* near1, float reach) {
    int most = 0; for (int j = 0; j < 5; ++j) { int n = 0; for (int k = 0; k < (int)(sizeof kFc / sizeof *kFc); ++k) { if (kFc[k].no != no || !(kFc[k].journeys >> j & 1) || abs(kFc[k].y - (int)a[1]) >= 800) continue; const float p[3] = {(float)kFc[k].x, (float)kFc[k].y, (float)kFc[k].z}; const float d = FbD(p, a); if (d < *near1) *near1 = d; n += d < reach; } if (n > most) most = n; } return most; }
static void FieldCrowd(void) {
    int seen = 0; for (int k = 0; k < (int)(sizeof kFc / sizeof *kFc); ++k) { const int no = kFc[k].no; int i = 0; while (i < FB_N && kFb[i].no != no) ++i; CK(i < FB_N); if (i < FB_N) { const float p[3] = {(float)kFc[k].x, (float)kFc[k].y, (float)kFc[k].z}; CK(FbD(p, kFb[i].at[0]) <= 6002); } seen |= 1 << no; }   // the list was made for these places
    CK(seen);
    for (int i = 0; i < FB_N; ++i) { float d = 1e9f; if (kFb[i].no == 18) continue;   // Yoshitsune: five enemies, but the user fought him there and wants him to stay (2026-12-31)
        const int m = FieldMost(kFb[i].at[0], kFb[i].no, &d, 3000); if (m > 2 || d < 1200) printf("place %d: %d enemies around him, the nearest %.0f m\n", kFb[i].no, m, d / 100); CK(m <= 2 && d >= 1200); }
    static const float was[7][2] = {{182100, 225900}, {182700, 236100}, {131700, 207000}, {232800, 197800}, {235500, 248700}, {186900, 240150}, {218100, 197700}}; for (int i = 0; i < FB_N; ++i) for (int q = 0; q < 7; ++q) CK(kFb[i].at[0][0] != was[q][0] || kFb[i].at[0][2] != was[q][1]);
    // user 2026-12-31: "in general find spots with no enemies or barely any": Tsuchigumo, Hino-enma (Heian) and Fabricated Warrior had 10 to 18 within 50 m, now 4 at most, and next to no ambush ground (none for 7 and 20, one zone for 6). The same day the user had the busy ones moved too: Hanbei, Great Tengu, Gozuki
    static const int quiet[6][3] = {{6, 0, 1}, {7, 4, 0}, {20, 4, 0}, {5, 0, 0}, {11, 4, 1}, {12, 2, 1}}; for (int q = 0; q < 6; ++q) { const int i = Ix(quiet[q][0]); float d = 1e9f; const int m = FieldMost(kFb[i].at[0], quiet[q][0], &d, 5000); int nz = 0; for (int j = 0; j < (int)(sizeof kAbMap / sizeof *kAbMap); ++j) if (kAbMap[j].map == kFb[i].map) for (int z = kAbMap[j].first; z < kAbMap[j].first + kAbMap[j].n; ++z) { const float p[3] = {(float)kAbZone[z][0] * 10.0f, 0, (float)kAbZone[z][1] * 10.0f}; nz += FbD(p, kFb[i].at[0]) < 5000; }
        if (m > quiet[q][1] || nz > quiet[q][2]) printf("place %d: %d enemies, %d ambush zones within 50 m\n", quiet[q][0], m, nz); CK(m <= quiet[q][1] && nz <= quiet[q][2]); } }
// who may stand twice in a region, by the list the user approved (2026-12-29), and only without a DLC (bit n = state n of the DLCs): Kasha at place 1 for Hino-enma, Onryoki for Shuten Doji and for Tatarimokke
static int Again(uint32_t own, uint32_t chr, int reg) { static const struct { uint32_t owns, chr; int reg; } a[] = {{1u << 0 | 1u << 2, 829576, 0x96}, {1u << 0 | 1u << 1, 264763, 0xB1}, {1u << 0, 264763, 0xE0}}; for (int i = 0; i < 3; ++i) if ((a[i].owns >> own & 1) && a[i].chr == chr && a[i].reg == reg) return 1; return 0; }
static void Missions(void) {
    const int one[3] = {1, 1, 1}; CK(MB_N == 24 && MB_NSWAP == 6); { int fi = 0; for (int i = 0; i < MB_N; ++i) { CK(kMb[i].no != 17); if (kMb[i].mission == 0xF7F) { ++fi; CK(kMb[i].who[0].chr == 392871); } } CK(fi == 1); } int nsw = 0; for (int i = 0; i < BS_N; ++i) nsw += !kBs[i].field; CK(nsw == MB_NSWAP);
    for (int i = 0; i < MB_NSWAP; ++i) { int k = -1; for (int j = 0; j < NB_N; ++j) if (kNb[j].pid == kMbSwap[i].pid) k = j; const int b = BsFind(kMbSwap[i].pid); CK(k >= 0 && b >= 0 && !kBs[b].field && kMbSwap[i].mission && fabsf((float)kNb[k].x - kMbSwap[i].at[0]) < 2 && fabsf((float)kNb[k].z - kMbSwap[i].at[2]) < 2); }
    for (int i = 0; i < MB_N; ++i) { const FbRow* r = &kMb[i]; CK(r->no > (i ? kMb[i - 1].no : 0) && r->no <= 33 && r->mission && r->m > 0 && r->shrine[0] && r->where[0] && r->leash >= 2500 && r->leash <= 3000 && r->nkeep <= 4); int nb = 0;
        for (int k = 0; k < r->nkeep; ++k) { const float d = FbD(r->keep[k], r->at[0]); ++nb; CK(d >= 6400 && d - r->leash >= FB_ARENA - 100); for (int a = 0; a < 4; ++a) CK(FbD(r->keep[k], r->at[a]) > 6000); } CK(nb || r->no <= 4 || r->no == 8 || r->no == 10 || r->no == 16 || r->no == 33 || r->mission == 0xC12 || r->mission == 0x401E);   // these: the boss of the mission is farther than 200 m, or on another floor more than 30 m up or down
       
        for (int a = 0; a < 4; ++a) for (int b = a + 1; b < 4; ++b) { const float d = FbD(r->at[a], r->at[b]); CK(d > 400 && d < 1700 && fabsf(r->at[a][1] - r->at[b][1]) < 200); } for (int j = 0; j < i; ++j) CK(r->mission != kMb[j].mission || FbD(r->at[0], kMb[j].at[0]) > r->leash + kMb[j].leash + 200); }   // two of ours in one mission: the ground of one never touches that of the other
    Crowd();
    // user 2026-12-29: nobody of the open field walks into a lesser crucible. He may go 60 m
    for (int i = 0; i < FB_N; ++i) for (int k = 0; k < CW_N; ++k) { if (!kCw[k].hell || kCw[k].map != kFb[i].map) continue; const float p[3] = {(float)kCw[k].x, (float)kCw[k].y, (float)kCw[k].z}; const float d = FbD(p, kFb[i].at[0]); CK(d > ((kFb[i].no == 10 || kFb[i].no == 25) ? 10000 : kFb[i].no == 20 ? 6400 : 7000)); }   // 20: 65 m, he is taken away at 60 m
    for (uint32_t own = 0; own < 4; ++own) { uint32_t c[FB_ALL]; for (int i = 0; i < FB_ALL; ++i) { c[i] = 0; if (Shut(Region(i), own)) continue; const int w = FbPick(FbR(i), own, one); if (i < FB_N && kFb[i].no == 25 && !(own & 2)) { CK(w == -1); continue; } CK(w >= 0); if (w < 0) return; const FbWho* b = &FbR(i)->who[w]; c[i] = b->chr; CK(!b->dlc || (own & b->dlc)); CK(b->chr != 767905); }
        for (int i = FB_N; i < FB_ALL; ++i) { if (!c[i]) continue; for (int j = 0; j < i; ++j) if (c[j] == c[i] && Region(i) == Region(j) && !Again(own, c[i], Region(i))) { printf("dlc %u: %u twice in region %X\n", own, c[i], Region(i)); CK(0); }
            for (int j = 0; j < BS_N; ++j) { int why; if (SwapRegion(kBs[j].pid) != Region(i) || BsWant(&kBs[j], 1, own, 1, 1, &why) != c[i]) continue;
                printf("dlc %u: %u is a swapped boss of region %X too\n", own, c[i], Region(i)); CK(0); } }
        for (int a = 0; a < BS_N; ++a) for (int b = 0; b < a; ++b) { int why; if (kBs[a].field == BS_WAVE && kBs[b].field == BS_WAVE) continue; /* two Journeys of one mission: boss_swap_test */ const uint32_t x = BsWant(&kBs[a], 1, own, 1, 1, &why), y = BsWant(&kBs[b], 1, own, 1, 1, &why); if (x == y && SwapRegion(kBs[a].pid) == SwapRegion(kBs[b].pid) && !Shut(SwapRegion(kBs[a].pid), own)) { printf("dlc %u: swap %u and %u are both %u\n", own, kBs[a].pid, kBs[b].pid, x); CK(!own && x == 451004); } } }   // Ryomen Sukuna twice in Bakumatsu without any DLC: known
    // the field bosses against the swapped ones of their region: no repeat at all (user 2026-12-29)
    for (uint32_t own = 0; own < 4; ++own) for (int i = 0; i < FB_N; ++i) { const int w = FbPick(&kFb[i], own, one); if (w < 0 || Shut(kFb[i].map, own)) continue; for (int j = 0; j < BS_N; ++j) { int why; CK(SwapRegion(kBs[j].pid) != kFb[i].map || BsWant(&kBs[j], 1, own, 1, 1, &why) != kFb[i].who[w].chr); } }
    // user 2026-12-29: Nue always with three at least (the one on the bridge in Heian, kFbWith, with two since 2026-12-31); Gozuki and Mezuki with two or three Oni-bi; in every row, stand-ins too
    // user 2026-12-29: most stand alone; only the weak ones have others with them, stand-ins too. Nue always three at least; Gozuki and Mezuki two or three Oni-bi. Whoever is not in this list: nobody
    for (int i = 0; i < FB_ALL; ++i) for (int k = 0; k < 3; ++k) { static const uint32_t weak[] = {264763 /* Onryoki */, 96976 /* Joro-gumo */, 665148 /* Gozuki */, 492278 /* Mezuki */, 311642 /* Nue */, 816820 /* Kamaitachi */, 200413 /* Fabricated Warrior */};
        const FbWho* b = &FbR(i)->who[k]; int in = 0; for (int q = 0; q < 7; ++q) in |= b->chr == weak[q]; if (!in) { CK(!b->n && !b->add && !b->aname[0]); continue; }
        CK(b->n >= 2 && b->n <= 3 && b->add && b->add != b->chr && b->aname[0]); if (b->chr == 311642) CK(b->n == 3); if (b->chr == 665148 || b->chr == 492278) CK(b->add == 939474); }
    // the whole open field, our 25 and the 9 swapped ones: how often somebody stands there who stood there before (user 2026-12-29: "only a few repeats at most"). Without a DLC there are fewer to choose from
    for (uint32_t own = 0; own < 4; ++own) { static const int most[4] = {9, 11, 4, 6 /* Hino-enma at place 1, approved */}; uint32_t c[FB_N + BS_N]; int n = 0, again = 0;
        for (int i = 0; i < FB_N; ++i) { const int w = Shut(kFb[i].map, own) ? -1 : FbPick(&kFb[i], own, one); if (w >= 0) c[n++] = kFb[i].who[w].chr; }
        for (int j = 0; j < BS_N; ++j) { int why; if (kBs[j].field == 1 && !Shut(SwapRegion(kBs[j].pid), own)) c[n++] = BsWant(&kBs[j], 1, own, 1, 1, &why); }
        for (int i = 0; i < n; ++i) for (int j = 0; j < i; ++j) if (c[i] == c[j]) { ++again; break; } if (again > most[own]) printf("dlc %u: %d repeats in the open field\n", own, again); CK(again <= most[own]); }
    { const int b = BsFind(52245); int why; for (uint32_t own = 0; own < 4; ++own) CK(BsWant(&kBs[b], 1, own, 1, 1, &why) == (own & 2 ? 747770 : 894462)); CK(kFb[0].who[0].chr == 83953 && kFb[0].who[0].dlc == 1 && kFb[0].who[1].chr == 829576 && !kFb[0].who[2].chr); }
    { const int b = BsFind(4043625); int why; CK(BsWant(&kBs[b], 1, 1, 1, 1, &why) == 210803 && BsWant(&kBs[b], 1, 2, 1, 1, &why) == 451004); }
    // the coming and going: only in his mission, whatever the map says; not with the row off, in the field, in another mission
    const int f = FB_N; nS = 0; s_own = 3; s_block = 0; g_fb_on = 1; g_mb_on = 0; s_world = 0x96; g_fr_latch = 0; ++s_rest; Go(600); g_ps_place = (uint64_t)0x96 << 32 | 0x34; At(f, -50) /* the far side from Kasha: only the first of the two */; Go(9000); CK(!nS); g_mb_on = 1; g_fb_on = 0; g_ps_place = (uint64_t)0x96 << 32; Go(9000); CK(!nS); g_ps_place |= 0x1C7C; Go(9000); CK(!nS);
    g_ps_place = (uint64_t)0x96 << 32 | 0x34; g_ps_known = 0; Go(9000); CK(!nS); g_ps_known = 1; s_mode = 1; Go(9000); CK(!nS); s_mode = 0; g_on.on = 1; Go(9000); CK(!nS); g_on.on = 0; Go(9000); CK(nS == 1 && Live() == 1 && S[0].r.chr == 14625 && S[0].r.group == FB_N + 1); Alive(); Go(600);
    // another boss shows his health bar: gone, and not back before it is over; his own bar does not count
    g_rx_bar[0] = (uint64_t)&S[0].b; g_rx_nbar = 1; Go(3000); CK(Live() == 1); g_rx_bar[0] = 0x12345; Go(600); CK(!Live()); Go(20000); CK(!Live()); g_rx_nbar = 0; Go(9000); CK(Live() == 1); Alive(); Go(600);
    // you die: gone after 2 s, not back while you lie there
    s_me.hp = 0; Go(900); CK(Live() == 1); Go(2400); CK(!Live()); Go(20000); CK(!Live()); s_me.hp = 1000; Go(9000); CK(Live() == 1); Alive(); Go(600);
    // beaten: away over a rest; "Field bosses return": back with the next; and back when the mission is started again
    for (int k = 0; k < nS; ++k) if (S[k].live && S[k].r.chr == 14625) S[k].state = N3_BS_DEAD; Go(600); CK(g_fb[f].beaten); ++s_rest; Go(9000); CK(!Live()); g_fr_latch = 1; ++s_rest; Go(9000); CK(Live() == 1); Alive(); Go(600); g_fr_latch = 0;
    for (int k = 0; k < nS; ++k) if (S[k].live && S[k].r.chr == 14625) S[k].state = N3_BS_DEAD; Go(600); CK(g_fb[f].beaten); g_ps_place = (uint64_t)0x96 << 32; Go(600); CK(!Live() && !g_fb[f].beaten); g_ps_place |= 0x34; Go(9000); CK(Live() == 1); g_ps_place = (uint64_t)0x96 << 32; Go(600); CK(!Live());
    // the place of a boss of the mission: nobody comes while you are there, and he goes when you walk up to it
    const int mi = Mx(30), m = FB_N + mi; nS = 0; g_ps_place = (uint64_t)0xE0 << 32 | 0x401E; { const float* k = kMb[mi].keep[0]; const float* a = kMb[mi].at[0]; const float d = FbD(k, a); P[1] = a[1]; P[0] = a[0] + (k[0] - a[0]) * 3500 / d; P[2] = a[2] + (k[2] - a[2]) * 3500 / d; Go(9000); CK(!nS && FbKeep(&kMb[mi], P)); P[0] = a[0] + (k[0] - a[0]) * 2600 / d; P[2] = a[2] + (k[2] - a[2]) * 2600 / d; Go(9000); CK(nS == 1 && S[0].r.chr == 488671); Alive(); Go(9000); CK(Live() == 1);
        P[0] = a[0] + (k[0] - a[0]) * 3500 / d; P[2] = a[2] + (k[2] - a[2]) * 3500 / d; Go(1500); CK(!Live()); At(m, -26); Go(9000); CK(Live() == 1); Alive(); Go(600); S[1].b.x += 3300; Go(6000); CK(!S[1].live); }
    // the weak ones have their company in missions too: Onryoki with two Yoki
    g_ps_place = (uint64_t)0xD8 << 32 | 0x3513; Go(600); nS = 0; At(FB_N + Mx(9), 50); Go(9000); CK(nS == 3 && Live() == 3 && S[0].r.chr == 264763 && S[1].r.chr == 999088 && S[2].r.chr == 999088); Alive(); Go(600);
    g_ps_place = 0; Go(600); CK(!Live()); g_mb_on = 0; g_fb_on = 1; }
int main(void) {
    g_api.enemy_queue = Queue; g_api.enemy_info = Info; g_api.enemy_group_remove = Out; g_api.last_why = Why;
    // the table: 25 places, everybody somebody in every state of the DLCs (Nue at 25 only with DLC 2), nobody twice in a region or more than twice in all (user 2026-12-29: few repeats), no adds on top of each other, the bosses apart
    CK(FB_N == 25); const int one[3] = {1, 1, 1};
    for (uint32_t own = 0; own < 4; ++own) { uint32_t c[FB_N]; for (int i = 0; i < FB_N; ++i) { if (kFb[i].map == 0x35 && !(own & 1)) { c[i] = 0; continue; } if (kFb[i].map == 0xEA && !(own & 2)) { c[i] = 0; continue; } const int w = FbPick(&kFb[i], own, one); if (kFb[i].no == 25 && !(own & 2)) { CK(w == -1); c[i] = 0; continue; } CK(w >= 0); if (w < 0) return 1; const FbWho* b = &kFb[i].who[w]; c[i] = b->chr; CK(!b->dlc || (own & b->dlc)); CK(b->name[0]); CK(b->chr != 767905); }
        for (int i = 0; i < FB_N; ++i) { int all = 0; for (int j = 0; j < FB_N; ++j) { all += c[i] && c[j] == c[i]; if (j != i && c[i] && c[i] == c[j]) { if (kFb[i].map == kFb[j].map) printf("dlc %u: %u twice in %s\n", own, c[i], kFb[i].where); CK(kFb[i].map != kFb[j].map); } } if (all > 2) printf("dlc %u: %u stands %d times\n", own, c[i], all); CK(all <= (c[i] == 311642 ? 3 : 2)); } }
    for (int i = 0; i < FB_N; ++i) { CK(kFb[i].no == i + 1 && kFb[i].m > 0 && kFb[i].shrine[0]); for (int a = 0; a < 4; ++a) for (int b = a + 1; b < 4; ++b) { const float d = FbD(kFb[i].at[a], kFb[i].at[b]); CK(d > 400 && d < 1700 && fabsf(kFb[i].at[a][1] - kFb[i].at[b][1]) < 200); } for (int j = 0; j < i; ++j) CK(kFb[i].map != kFb[j].map || FbD(kFb[i].at[0], kFb[j].at[0]) > 5000); }
    CK(FB_NSWAP == 9); for (int i = 0; i < FB_NSWAP; ++i) { int k = -1; for (int j = 0; j < NB_N; ++j) if (kNb[j].pid == kFbSwap[i].pid) k = j; CK(k >= 0 && fabsf((float)kNb[k].x - kFbSwap[i].at[0]) < 2 && fabsf((float)kNb[k].z - kFbSwap[i].at[2]) < 2); }
    { const int no[3] = {0, 1, 1}, ask[3] = {-1, 1, 1}, none[3] = {0, 0, 0}; const FbRow* r = &kFb[Ix(17)]; CK(FbPick(r, 3, one) == 0 && FbPick(r, 1, one) == 0 && r->who[0].chr == 428785); CK(FbPick(r, 2, one) == 1 && r->who[1].chr == 269750); CK(FbPick(r, 0, one) == 2 && r->who[2].chr == 264763); CK(FbPick(r, 3, no) == 1 && FbPick(r, 3, ask) == -2 && FbPick(r, 3, none) == -1); }
    // off: nothing. on: he comes from 60 m, not from 24, once, with his two
    const int i = Ix(2); At(i, 50); Go(9000); CK(!nS); g_fb_on = 1; At(i, 80); Go(9000); CK(!nS); At(i, 20); Go(9000); CK(!nS); s_world = 0x35; At(i, 50); Go(9000); CK(!nS); s_world = 0x96; g_ps_place = 5; Go(9000); CK(!nS); g_ps_place = 0; s_hold = 1; Go(3000); CK(!nS); s_hold = 0;
    s_ground = 0; Go(3000); CK(!nS); s_ground = 1; Go(600); CK(nS == 3 && S[0].r.chr == 264763 && S[1].r.chr == 999088 && S[2].r.chr == 999088 && S[0].r.yaw == kFb[i].yaw && S[0].r.pos[0] == kFb[i].at[0][0]); Alive(); Go(20000); CK(nS == 3 && Live() == 3 && n_boss == 1 && n_ours == 3);
    // you go: far away he goes; he comes again at his place
    At(i, 110); Go(6000); CK(Live() == 3); At(i, 125); Go(6000); CK(!Live()); At(i, 50); Go(9000); CK(Live() == 3 && nS == 6); Alive(); Go(600);
    // hurt and left behind: away after 8 s, then back with full HP; hurt with you beside him: he stays
    S[3].b.hp = 500; Go(20000); CK(Live() == 3); At(i, 70); Go(6000); CK(Live() == 3); Go(4000); CK(!Live()); At(i, 50); Go(9000); CK(Live() == 3 && S[6].b.hp == 1000); Alive(); Go(600);
    // led 65 m away, or fallen below his place: he goes back by coming anew
    S[6].b.x += 6500; P[0] = S[6].b.x; Go(6000); CK(!Live()); At(i, 50); Go(9000); CK(Live() == 3); Alive(); Go(600); S[9].b.y -= 2500; Go(6000); CK(!S[9].live); Go(9000); CK(Live() == 3); Alive(); Go(600);
    // an add dies: he stays dead when the group comes again, until the rest
    S[13].state = N3_BS_DEAD; Go(600); At(i, 130); Go(6000); At(i, 50); Go(9000); CK(nS == 17 && Live() == 2); Alive(); Go(600); ++s_rest; Go(600); CK(!Live() || nS > 17); Go(9000); CK(nS == 20 && Live() == 3); Alive(); Go(600);
    // beaten: not again after a walk, a rest, a load; with "Field bosses return" after the next rest
    S[17].state = N3_BS_DEAD; Go(600); CK(g_fb[i].beaten); At(i, 130); Go(6000); CK(!Live()); At(i, 50); Go(9000); CK(nS == 20); ++s_rest; Go(9000); CK(nS == 20); s_load = 1; Go(600); s_load = 0; Go(9000); CK(nS == 20); g_fr_latch = 1; Go(9000); CK(nS == 20); ++s_rest; Go(9000); CK(nS == 23 && Live() == 3); Alive(); Go(600);
    // he stands beside you and does nothing: one line after 10 s, then one every 30 s, four at most; who fights gets one; farther than 30 m none
    CK(!FbTell(9999, 0, 0) && FbTell(10000, 0, 0) && FbTell(10000, 0, 1) && !FbTell(39999, 1, 0) && FbTell(40000, 1, 0) && !FbTell(40000, 1, 1) && !FbTell(4000000, FB_STILL_N, 0));
    n_still = 0; At(i, 50); Go(20000); CK(!n_still); s_aware = 0; At(i, 15); Go(9000); CK(!n_still); Go(3000); CK(n_still == 1); Go(300000); CK(n_still == FB_STILL_N && Live() == 3); s_aware = 1; At(i, 50);
    // a mode, co-op, the overhaul or the row off, a mission: everybody goes at once
    s_mode = 1; Go(600); CK(!Live()); s_mode = 0; Go(9000); CK(Live() == 3); g_on.on = 1; Go(600); CK(!Live()); g_on.on = 0; Go(9000); CK(Live() == 3); g_fb_on = 0; Go(600); CK(!Live()); g_fb_on = 1; Go(9000); CK(Live() == 3); g_ps_place = 9; Go(600); CK(!Live()); g_ps_place = 0;
    // one the game cannot place: five tries, then not before the next rest; a refusal costs no try
    int from = n_calls; s_no = 1; Go(30000); CK(n_calls > from && g_fb[i].fails == 0); s_no = 0; At(i, 38); for (int k = 0; k < 12; ++k) { Go(6000); for (int q = 0; q < nS; ++q) if (S[q].state == N3_BS_LOADING) S[q].state = N3_BS_FAILED; if (nS > 55) break; } CK(g_fb[i].fails == FB_TRIES); from = n_calls; Go(30000); CK(n_calls == from); nS = 0; ++s_rest; Go(9000); CK(n_calls == from + 1);
    // without the DLC the stand-in with his own company
    g_fb_on = 0; Go(600); nS = 0; s_own = 0; g_fb_on = 1; s_world = 0xE0; At(Ix(17), 50); Go(9000); CK(nS == 3 && S[0].r.chr == 264763 && S[1].r.chr == 999088); s_block = 999088; g_fb_on = 0; Go(600); g_fb_on = 1; nS = 0; Go(9000); CK(nS == 1);
    // who stands alone: Kasha for Tatarimokke in Heian. He comes, he goes when you leave, he comes again, beaten he stays away until the rest
    s_block = 0; g_fb_on = 0; Go(600); g_fb_on = 1; nS = 0; g_fr_latch = 1; s_world = 0xB1; { const int a = Ix(8), nb = n_boss, no_ = n_ours; At(a, 50); Go(9000); CK(nS == 1 && S[0].r.chr == 829576); Alive(); Go(20000); CK(nS == 1 && Live() == 1 && n_boss == nb + 1 && n_ours == no_ + 1); At(a, -130); Go(6000); CK(!Live()); At(a, 50); Go(9000); CK(nS == 2 && Live() == 1); Alive(); Go(600);
        S[1].state = N3_BS_DEAD; Go(600); CK(g_fb[a].beaten && !g_fb[a].dead); At(a, -130); Go(6000); At(a, 50); Go(9000); CK(nS == 2); ++s_rest; Go(9000); CK(nS == 3 && S[2].r.chr == 829576); Alive(); Go(600); }
    // Nue in Sengoku (25, user 2026-12-29): with three Flying Bolts; without DLC 2 nobody stands there
    s_block = 0; g_fb_on = 0; Go(600); nS = 0; g_fb_on = 1; s_world = 0x96; At(Ix(25), 50); Go(9000); CK(!nS); s_own = 3; Go(9000); CK(nS == 4 && S[0].r.chr == 311642 && S[1].r.chr == 663148 && S[3].r.chr == 663148); g_fb_on = 0; Go(600);
    // the curse (boss_curse.h): he is looked at while he stands, and anew each time he comes; his company never
    nS = 0; s_own = 3; ++s_rest; g_fb_on = 1; s_world = 0x96; const int c2 = Ix(2); At(c2, 50); Go(9000); CK(nS == 3); n_see = n_fresh = 0; Go(3000); CK(!n_see); Alive(); Go(600); const int per = n_see; CK(per >= 1 && per <= 3 && n_fresh == 1); Go(3000); CK(n_fresh == 1);
    At(c2, 130); Go(6000); CK(!Live()); At(c2, 50); Go(9000); Alive(); Go(600); CK(n_fresh == 2); ++s_rest; Go(9000); Alive(); Go(600); CK(n_fresh == 3); g_fb_on = 0; Go(600);
    Missions(); Reach(); FieldCrowd(); Near(); Company(); Called(); Stuck(); Fall();
    if (!fails) puts("field_boss_test: ok"); return fails != 0;
}
