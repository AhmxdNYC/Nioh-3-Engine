// ambush.h - AMBUSHES: the wave fights (wave_show.h) on empty ground of the open field (user 2026-12-23 15:32-16:30; DESIGN_VISION 9b). [Spawns] Ambushes, AmbushArmedPct, AmbushEnemyM,
// AmbushApartM, AmbushMax200 (new names whenever the number changes, so that an old ini does not keep the old one: AmbushSpaceM until 2027-01-01).
// By place, never by time: ambush_zones_gen.h lists places you can walk to. After every rest, death or warp a random AmbushArmedPct % of them is armed: a random choice that keeps
// AmbushApartM between two zones and at most AmbushMax200 within 200 m. The one that fired last is not taken again the next time. With a world code the choice and the
// fight of every zone come from the code, a new set after every rest (AbRoundSeed); with Persist Spawns they are the same all session (AbSeeded; user 2026-12-23 20:12: "ambushes should be included in seeds").
// 60 m before an armed zone its fight is loaded, so that everybody stands there at once. Walk into it (20 m) and the fight starts at the first spot in it where
//   - no living enemy is within AmbushEnemyM and nobody who has noticed you within 60 m. Only who lives counts: a camp you have cleared is ambush ground on your way back. If one lives when you come
//     in, the zone waits until you have left it once, so nothing pops up the moment you have killed a camp;
//   - the ground does (ambush_site.h): level, no wall, hole or low roof over 12 m, no water. Tested around YOU, so on ground you really walked on;
//   - you have moved: standing still never starts anything.
// Never in a mission, battle scroll, Demon scroll, carnage, session, arena or base, nor within 22 m of a shrine, 25 m of a lesser crucible, 45 m of an NPC (ours stand up to 15 m from you, so 30 m from him) or of
// a boss of the open field (all of that: AbForbid, asked again before every later wave) or 50 m of the place where you rested or arrived. One ambush at a time; all fights come once before one repeats.
// Pure part: tests/ai/ambush_test.c.
#pragma once
#include "ambush_zones_gen.h"
#include "solo.h"
#include "empty_ground_gen.h"
#define AB_R 2000.0f       // cm: this close to the middle of a zone you are in it
#define AB_NEAR200 20000.0f
#define AB_NOTICED 6000.0f
#define AB_ARRIVE 3500.0f  // cm from where a load put you or you rested
#define AB_BUSY 800.0f     // at a place that is his he starts unless somebody who lives is this near
#define AB_AHEAD 6000.0f   // the fight of an armed zone this near is loaded
enum { AB_OFF = 0, AB_ARMED = 1, AB_SPENT = 2, AB_ROOM = 3 };   // AB_ROOM: chosen, but a lone enemy near by is a trap (solo_tick.h); armed again when he turns out to be none
static int AbMap(int world) { for (int i = 0; i < AB_NMAP; ++i) if (kAbMap[i].map == world) return i; return -1; }
static float AbD2(int a, int b) { const float x = ((float)kAbZone[a][0] - kAbZone[b][0]) * 10.0f, z = ((float)kAbZone[a][1] - kAbZone[b][1]) * 10.0f; return x * x + z * z; }
// arm the zones of one map: st[AB_NZ] is rewritten. The zones that are free from the first visit are chosen first and get their own share, so that a first walk through a region has its third too.
// skip = the zone that fired last (-1 = none). got[4]: possible / armed of the free ones, possible / armed of the others
// The groups on empty ground (empty_ground.h) stand still and are always there: no ambush within 35 m of one, so that the two never fall together (2027-01-01: 25 of them in Bakumatsu, on ground that has places of ambushes too)
#define AB_EG 3500.0f
static int g_ab_eg; static int AbEg(int map, float x, float z) { if (g_ab_eg) for (int i = 0; i < EG_N; ++i) { const float a = kEg[i].mid[0] - x, b = kEg[i].mid[2] - z; if (kEg[i].map == map && a * a + b * b < AB_EG * AB_EG) return 1; } return 0; }
static uint8_t g_ab_no[AB_NZ];   // 1: beside a boss of the open field, never chosen (AbChoose)
static void AbArm(int m, int pct, float apart, int max200, int skip, uint32_t (*rnd)(void*), void* ctx, uint8_t* st, int got[4]) {
    static int ord[AB_NZ], in[AB_NZ]; static uint8_t nb[AB_NZ]; int n = 0; memset(st, 0, AB_NZ); memset(nb, 0, sizeof nb); memset(got, 0, 4 * sizeof *got); if (m < 0) return;
    for (int part = 0; part < 2; ++part) { const int a = kAbMap[m].first + (part ? kAbMap[m].nfree : 0), k = part ? kAbMap[m].n - kAbMap[m].nfree : kAbMap[m].nfree, n0 = n;
        for (int i = 0; i < k; ++i) ord[i] = a + i;
        for (int i = k - 1; i > 0; --i) { const int j = (int)(rnd(ctx) % (uint32_t)(i + 1)), t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
        for (int i = 0; i < k; ++i) { const int z = ord[i]; int near_ = 0, ok = z != skip && !g_ab_no[z];
            for (int q = 0; q < n && ok; ++q) { const float d = AbD2(z, in[q]); if (d < apart * apart) ok = 0; else if (d < AB_NEAR200 * AB_NEAR200) { ++near_; ok = near_ < max200 && nb[q] + 1 < max200; } }
            if (!ok) continue; for (int q = 0; q < n; ++q) if (AbD2(z, in[q]) < AB_NEAR200 * AB_NEAR200) ++nb[q]; nb[n] = (uint8_t)near_; in[n++] = z; }
        const int have = n - n0, take = (have * pct + 99) / 100; got[part * 2] = have; got[part * 2 + 1] = take; for (int i = 0; i < take; ++i) st[in[n0 + i]] = AB_ARMED; }   // the order was random already
}
static int AbNear(int m, const uint8_t* st, float x, float z, float r) {   // the nearest armed zone within r, -1 = none
    if (m < 0) return -1; int b = -1; float bd = r * r;
    for (int i = kAbMap[m].first, e = i + kAbMap[m].n; i < e; ++i) { if (st[i] != AB_ARMED) continue; const float dx = kAbZone[i][0] * 10.0f - x, dz = kAbZone[i][1] * 10.0f - z, d = dx * dx + dz * dz; if (d < bd) { bd = d; b = i; } }
    return b; }
#include "ambush_place.h"
static int AbAt(int m, const uint8_t* st, float x, float z) { return AbNear(m, st, x, z, AB_R); }   // the armed zone you stand in
// The circles of the table, and how much of them counts (user 2026-12-24 21:32: "I would love it if we could squeeze more candidate spots in"): 62 % of his way that evening lay inside one. A camp of a base or an NPC 45 m
// instead of 50 (ours stand up to 15 m in front of you: 30 m from him), a boss of the open field 45 instead of 60 (while he lives the rule about living enemies is there too), a lesser crucible 35 instead of 40, a shrine 35 as before
// 2026-12-28 (user: "I think we are being too cautious with our ambush placements .. reduce the range from shrine/existing spawns"): base and boss 32 m, lesser crucible 25 m, shrine 22 m; an NPC 45 m as before
// 2027-01-01 (user: "why is there an ambush on top of her, ambushes should not exist near field bosses": zone 50 began 15 m from Hino-enma): 45 m round every boss of the open field, beaten or not: the game's own (60 in the table), the
// swapped ones and ours (AbBossAt). The places of field_boss.h and boss_swap.h counted as nothing special until then
#define AB_BOSS 4500.0f
// Bakumatsu has the longest roads without anybody (user 2027-01-01: "bakumatsu should have more ambushes since there's a lot of dead air"): there they may be a little closer, 60 m with 70 elsewhere
static float AbApart(int map, float apart) { return map == 0xE0 ? apart * 6.0f / 7.0f : apart; }
static int AbKeepR(int r) { return r == 50 || r == 60 ? 45 : r >= 45 ? 32 : r > 35 ? 25 : 22; }
static int AbKeep(int map, float x, float z) { for (int i = 0; i < AB_NKEEP; ++i) { if (kAbKeep[i].map != map) continue; const float dx = kAbKeep[i].x * 10.0f - x, dz = kAbKeep[i].z * 10.0f - z, r = AbKeepR(kAbKeep[i].r) * 100.0f; if (dx * dx + dz * dz < r * r) return kAbKeep[i].r; } return 0; }   
// ambushes first (user 2026-12-23 21:34: "ambush spots are calculated as a priority .. and only after those .. the spawn adds for surrounding spawns .. low enough to facilitate ambushes"): is this
// group within r of a zone that was armed after the last load or rest, fired or not?
static int AbPlanned(int m, const uint8_t* st, float x, float z, float r) {
    if (m < 0) return 0; for (int i = kAbMap[m].first, e = i + kAbMap[m].n; i < e; ++i) { if (st[i] == AB_OFF || st[i] == AB_ROOM) continue; const float dx = kAbZone[i][0] * 10.0f - x, dz = kAbZone[i][1] * 10.0f - z; if (dx * dx + dz * dz < r * r) return 1; }
    return 0; }
// ---- the same ambushes again and again: a seed (world code or session) and a map give the armed zones and the fight of each ----
static uint64_t AbMix(uint64_t x) { x += 0x9E3779B97F4A7C15ull; x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull; x = (x ^ x >> 27) * 0x94D049BB133111EBull; return x ^ x >> 31; }
static uint32_t AbSeedRnd(void* s) { uint64_t* p = (uint64_t*)s; *p += 0x9E3779B97F4A7C15ull; return (uint32_t)(AbMix(*p) >> 32); }
// a world code has a new set of ambushes after every rest, all from the code (user 2026-12-24 13:58): round 0 = since the game was started or the code was entered, then one more each time the game deals
// its enemies anew and you had walked away (AB_WALKED) since the last time: a rest, a death, a warp. Kneeling twice, or kneeling and travelling on, is one. Two friends who did the same have the same set.
#define AB_WALKED 1500.0f
static uint64_t AbRoundSeed(uint64_t code, unsigned round) { return (round ? AbMix(code ^ 0x20261224ull * round) : code) | 1ull << 63; }
static void AbSeeded(uint64_t seed, int m, int pct, float apart, int max200, uint8_t* st, int got[4]) { uint64_t s = AbMix(seed ^ ((uint64_t)(m + 1) << 56)); AbArm(m, pct, apart, max200, -1, AbSeedRnd, &s, st, got); }
// fit = how well every fight belongs to the place (AbFit), 0 = alike
static int AbSeedFight(uint64_t seed, int z, const uint8_t* may, const uint8_t* fit) {   // zone z's fight: its sort (wave_show.h WsSort), and the best of four of that sort; its neighbours in the list have four others (a shuffled order of all of them)
    int o[WS_N]; uint64_t s = AbMix(seed ^ 0xA3B0573ull); for (int i = 0; i < WS_N; ++i) o[i] = i; for (int i = WS_N - 1; i > 0; --i) { const int j = (int)(AbSeedRnd(&s) % (uint32_t)(i + 1)), t = o[i]; o[i] = o[j]; o[j] = t; }
    const uint8_t* so = WsSorts(); const uint64_t h = AbMix(seed ^ 0x50F7ull ^ (uint64_t)(z + 1) * 0x9E3779B97F4A7C15ull); const int first = WsSortFor((uint32_t)(h >> 8)), kappa = (h >> 40) % 4 == 0;
    for (int pass = 0; pass < 6; ++pass) { const int sort = (first + pass % 3) % 3; int l[WS_N], n = 0; for (int i = 0; i < WS_N; ++i) if (may[o[i]] && (so[o[i]] & 3) == sort) l[n++] = o[i];
        int b = -1; const int step = n % 5 ? 5 : 7; for (int i = 0, k = 0; k < 4 && i < n; ++i) { const int f = l[(z * step + i) % n]; if (pass < 3 && !kappa && so[f] & 4) continue; ++k; if (b < 0 || (fit && fit[f] > fit[b])) b = f; } if (b >= 0) return b; }
    return -1; }
// the next fight: first its sort, then one of that sort that has not been there since all of that sort were (weighted with the place). may[i] = 0: not possible right now (a DLC is not installed)
typedef struct { uint8_t used[WS_N]; int last, dry; } AbBag;   // last: the one before + 1; dry: so many more without Kappa
static int AbDraw(AbBag* b, const uint8_t* may, const uint8_t* fit, uint32_t (*rnd)(void*), void* ctx, int sort, int again) {   // again: the last one too, and Kappa
    const uint8_t* so = WsSorts(); int k = 0; for (int i = 0; i < WS_N; ++i) if (may[i] && !b->used[i] && (so[i] & 3) == sort && (again || (i + 1 != b->last && !(b->dry > 0 && so[i] & 4)))) k += fit ? fit[i] : 1;
    if (!k) return -1; int r = (int)(rnd(ctx) % (uint32_t)k); for (int i = 0; i < WS_N; ++i) if (may[i] && !b->used[i] && (so[i] & 3) == sort && (again || (i + 1 != b->last && !(b->dry > 0 && so[i] & 4)))) { r -= fit ? fit[i] : 1; if (r < 0) return i; } return -1; }
static int AbNext(AbBag* b, const uint8_t* may, const uint8_t* fit, uint32_t (*rnd)(void*), void* ctx) {
    const int first = WsSortFor(rnd(ctx)); const uint8_t* so = WsSorts();
    for (int again = 0; again < 2; ++again) for (int q = 0; q < 3; ++q) { const int sort = (first + q) % 3; int k = AbDraw(b, may, fit, rnd, ctx, sort, again);
        if (k < 0) { for (int i = 0; i < WS_N; ++i) if ((so[i] & 3) == sort && may[i]) b->used[i] = 0; k = AbDraw(b, may, fit, rnd, ctx, sort, again); }
        if (k >= 0) { b->used[k] = 1; b->last = k + 1; b->dry = so[k] & 4 ? WS_KAPPA_GAP : b->dry > 0 ? b->dry - 1 : 0; return k; } }
    return -1; }
#ifndef RX_PURE_ONLY
static int g_ab_on = 1, g_ab_pct = 100, g_ab_max = 14; static float g_ab_clear = 2500.0f, g_ab_apart = 7000.0f, g_ab_reach = 12000.0f, g_ab_thin = 4000.0f;
static struct { int map, last, zone, hold, dir, half; float a[3]; int arrived; uint8_t st[AB_NZ]; float in[3], c[3], tried[3], at[3], busy[3], fired[3]; int hasBusy, hasFired, hasTried, moves; AsSite s; ULONGLONG t; AbBag bag; int told, rest, pick, pickZone; uint64_t seed, code; unsigned round; int hasFrom; float from[3], ended[3]; ULONGLONG endT; } g_ab = {.map = -2, .last = -1, .zone = -1, .pick = -1, .pickZone = -1};   // pick: the fight that comes next (kept until it is used); pickZone: for a seeded one, whose it is
static int AbForbid(uint64_t me, const float* pp); static const char* AbWhy(int f); static int AbChoose(void); static int AbBusy(uint64_t me, const float* pp, float* dist, float clear, uint64_t skip);
#include "solo_tick.h"
static void AbLoadIni(const char* ini) {
    g_ab_on = GetPrivateProfileIntA("Spawns", "Ambushes", 1, ini) != 0; g_ab_pct = EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushArmedPct", 100, ini), 0, 100); g_ab_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushMax200", 14, ini), 1, 40);
    g_ab_clear = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushEnemyM", 25, ini), 15, 100); g_ab_apart = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushApartM", 70, ini), 25, 500); g_ap_apart = g_ab_apart;
    g_ab_reach = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushReachM", 120, ini), 20, 150); g_ab_thin = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushThinM", 40, ini), 0, 300);
    g_so_pct = EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushSoloPct", 70, ini), 0, 100); g_so_empty = EcClamp((int)GetPrivateProfileIntA("Spawns", "AmbushEmptyPct", 50, ini), 0, 100);
    CueLoadIni(ini); Log("AMBUSH %s: after every rest, death or warp %d%% of the zones are armed, %.0f m from living enemies, %.0f m apart, at most %d within 200 m; one can catch you up to %.0f m from its place; groups within %.0f m of one get two added enemies", g_ab_on ? "ON" : "off", g_ab_pct, g_ab_clear / 100, g_ab_apart / 100, g_ab_max, g_ab_reach / 100, g_ab_thin / 100);
}
// 1 = somebody who lives is too close, 2 = somebody a little further away has noticed you
// clear: how near is too near; skip: he does not count (the bait himself)
static int (*g_ab_ignore)(uint64_t actor);   // empty_ground.h: enemies an ambush takes no notice of
static int AbBusy(uint64_t me, const float* pp, float* dist, float clear, uint64_t skip) {
    uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); int r = 0; const float far2 = clear > AB_NOTICED ? clear * clear : AB_NOTICED * AB_NOTICED;
    for (int i = 0; i < n; ++i) { float p[3]; if (l[i] == skip || !RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x118, &p[2])) continue; const float d = ScD2(p, pp); if (d > far2 || !BxExtraAlive(l[i], me)) continue;
        const int tm = ActorTeam(l[i]); if (tm == ActorTeam(me) || tm == 2 || ElAmbient(l[i]) || (g_ab_ignore && g_ab_ignore(l[i]))) continue; if (d < clear * clear) { *dist = sqrtf(d) / 100.0f; return 1; } if (!r && RxAwareRead(l[i]) == 1) { *dist = sqrtf(d) / 100.0f; r = 2; } }
    return r; }
// somebody to talk to within 45 m, wherever the game put him: one who walks, or came with a quest
#define AB_NPC 4500.0f
static int AbNpc(uint64_t me, const float* pp) {
    uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float p[3]; uint32_t k = 0; if (l[i] == me || !RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x118, &p[2]) || ScD2(p, pp) > AB_NPC * AB_NPC || !RxRd32(l[i], &k)) continue; if (NpcTalk(k >> 4) || (ActorTeam(l[i]) == 2 && ElKindOf(k >> 4) == 1)) return 1; }
    return 0; }
// 0 = nothing speaks against it. Below 10: no ambush of ours belongs here at all, a running one ends. From 10 on: not at this spot
static int AbForbid(uint64_t me, const float* pp) {
    const int w = CurWorld(); if (!g_ps_known || (uint32_t)g_ps_place) return 1; if (ElNoOurs()) return 2; if (AiSession()) return 3; if (g_el_map2 != 1 && EL_INRIFT(pp[0], pp[2])) return 4;
    if (GvArena(pp, 3000.0f, w) >= 0) return 10; const int k = AbKeep(w, pp[0], pp[2]); if (k) return k == 60 ? 13 : 11; if (NbClose(pp) >= 0 || NwAt(pp[0], pp[2], AB_BOSS, 0)) return 13; if (AbEg(w, pp[0], pp[2])) return 15; if (SdCruHere()) return 14; return AbNpc(me, pp) ? 12 : 0; }
static const char* AbWhy(int f) { static const char* const s[16] = {"", "a mission or a battle scroll", "a Demon scroll or the Battlefield of Carnage", "a training session", "the Eternal Rift", "", "", "", "", "", "a boss arena", "a shrine, a base, a boss, a lesser crucible or an NPC's place", "an NPC", "a boss of the open field", "a greater Crucible: the same enemies at every visit", "a group on empty ground"}; return s[f < 0 || f > 15 ? 0 : f]; }
static void AbEnded(void) { float p[4]; if (PlayerChar() && PlayerPos(p)) { memcpy(g_ab.ended, p, 12); g_ab.endT = GetTickCount64(); } }   // wave_show.h: a fight is over, here
#define AB_REST 10000u   // ms between the end of one and the next, wherever
static int AbStillHere(const float* pp) { return g_ab.hasFired && ScD2(pp, g_ab.fired) < 4000.0f * 4000.0f && NbClose(pp) < 0 && !NwAt(pp[0], pp[2], 3000.0f, 0); }   // still at the place where this one began, and not at a boss
static void AbForget(void) { g_ab.zone = -1; g_ab.hold = g_ab.dir = g_ab.hasTried = 0; }
static uint32_t AbRnd(void* p) { (void)p; return ElRnd(); }
// The Bosses tool builds an enemy without a placement of the game where none is free (N3_SUMMON_CAP_MANY), so every fight comes complete wherever you are. Only where it cannot (another build of the
// game) one placement = one enemy, and then only a fight that fits comes, or none
static __attribute__((noinline)) int AbOwners(uint64_t me) {
    { const N3SummonApi* s = AiSummon(); if (s && (s->caps & N3_SUMMON_CAP_MANY)) return WS_MEN; }
    int k = 0; __try { uint64_t cm = 0, c0 = 0; Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0; const uint64_t* reg = *(uint64_t* const*)(c0 + 0x48); if (!reg) return 0;
        for (uint64_t i = 0; i < reg[1] && k < 32; ++i) { const uint32_t id = *(const uint32_t*)(reg[0] + i * 16); const uint64_t w = *(const uint64_t*)(reg[0] + i * 16 + 8); uint64_t live = 0;
            if (id <= 1 || id >= 0x10000000 || (id >= 0x3A && id <= 0x3D) || !w || !Rd64(w, &live) || !live || live == me) continue;
            int used = 0; for (uint32_t d = 1; d <= 4 && !used; ++d) used = ActorByHandle(d << 28 | id) != 0; k += !used; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return k; }
    return k; }
static uint64_t AbSeed(void) { static uint64_t ses; if (g_sd_on) { if (g_ab.code != g_sd_seed + 1) { g_ab.code = g_sd_seed + 1; g_ab.round = 0; } return AbRoundSeed(g_sd_seed, 0); }   /* the same ambushes after every rest: 2026-12-28 ("only when they tick .. should they start getting random spawns on rests"); a new set each time until then */ g_ab.code = 0; if (!g_ps_on) return 0; if (!ses) ses = SdNewSeed() | 1; return ses; }   // 0 = random every time
// how much a fight belongs to the place: the mean weight of its kinds there (region.h). So an ambush brings what lives in this stretch of land too
static void AbFit(int z, uint8_t* fit) { const int s = z - AB_NZ; const float x = s >= 0 ? (float)kSoSpot[s].x : kAbZone[z][0] * 10.0f, zz = s >= 0 ? (float)kSoSpot[s].z : kAbZone[z][1] * 10.0f; uint8_t w[PL_NNAME]; uint64_t h[2]; SdRegion(ElRegionSeed(), CurWorld(), x, zz, w, h);
    for (int i = 0; i < WS_N; ++i) { int sum = 0, n = 0; for (int k = 0; k < WS_P; ++k) { const int t = kWs[i].p[k].n ? PlFind(kWs[i].p[k].chr) : -1; if (t < 0) continue; sum += w[kPlType[t].name] * (kPlType[t].fl & PL_F_DLC ? 3 : 1); ++n; }   /* DLC: as in the groups, user 2026-12-26 */  const int v = n ? sum / n : 1; fit[i] = (uint8_t)(v < 1 ? 1 : v > 255 ? 255 : v); } }
static int AbFight(int owners, int z) { uint8_t may[WS_N], fit[WS_N]; AbFit(z, fit); const int dlc = ElDlcOn(); for (int i = 0; i < WS_N; ++i) { may[i] = WsMost(&kWs[i]) <= owners && !WsBlocked(&kWs[i]); for (int k = 0; k < WS_P && !dlc; ++k) if (kWs[i].p[k].n && ElIsDlcType(kWs[i].p[k].chr)) may[i] = 0; } return g_ab.seed ? AbSeedFight(g_ab.seed, z, may, fit) : AbNext(&g_ab.bag, may, fit, AbRnd, 0); }
static uint32_t AbSetId(void) { uint32_t h = 2166136261u; for (int i = 0; i < AB_NZ; ++i) h = (h ^ (uint32_t)(g_ab.st[i] != AB_OFF && g_ab.st[i] != AB_ROOM)) * 16777619u; for (int i = 0; i < SO_NS; ++i) h = (h ^ g_so_st[i]) * 16777619u; return h; }   // the same number in two logs = the same ambushes
// the choice for this map: before anything else is decided on it. AbTick or the first group that rolls its adds asks for it (AbThin), whoever comes first
static int AbChoose(void) {
    const int w = CurWorld(), m = AbMap(w); if (w <= 0) return -1; if (m == g_ab.map) return m;
    if (m >= 0) g_ap_apart = AbApart(w, g_ab_apart); g_ab.map = m; ApLoad(); AbForget(); SoRelease("a new choice"); if (m < 0) return m; int got[4]; const uint64_t sd = AbSeed(); if (sd != g_ab.seed) { g_ab.seed = sd; g_ab.pick = -1; }
    { int no = 0; for (int i = kAbMap[m].first, e = i + kAbMap[m].n; i < e; ++i) { const float x = kAbZone[i][0] * 10.0f, z = kAbZone[i][1] * 10.0f; no += g_ab_no[i] = NwFind(w, 0, g_fb_on, 0, g_bs_on, x, z, AB_BOSS, 0) || AbKeep(w, x, z) || AbEg(w, x, z); } ElLog("AMBUSH %s: %d of %d places lie beside a boss, a shrine, a base, a crucible, an NPC or a group on empty ground: never one there", kAbMap[m].name, no, kAbMap[m].n); }
    if (sd) AbSeeded(sd, m, g_ab_pct, g_ap_apart, g_ab_max, g_ab.st, got); else AbArm(m, g_ab_pct, g_ap_apart, g_ab_max, g_ab.last, AbRnd, 0, g_ab.st, got);
    // the lone enemies first, there are few of them: what lies too near to one is let go
    if (g_so_pct && !(uint32_t)g_ps_place) { uint64_t s = AbMix(sd ^ 0x50105010ull ^ (uint64_t)(m + 1) << 52); const int k = SoChoose(w, g_so_pct, g_so_empty, sd ? AbSeedRnd : AbRnd, sd ? (void*)&s : 0, g_so_st); g_so_world = w; int off = 0, bait = 0; for (int i = 0; i < SO_NS; ++i) bait += g_so_st[i] == SO_BAIT;
        for (int i = kAbMap[m].first, e = i + kAbMap[m].n; i < e; ++i) if (g_ab.st[i] && SoNear(w, g_so_st, kAbZone[i][0] * 10.0f, kAbZone[i][1] * 10.0f, SO_APART, 1) >= 0) { g_ab.st[i] = AB_ROOM; ++off; }
        ElLog("AMBUSH %s: %d lone enemies are traps, %d as bait, %d will be gone; %d other zones make room", kAbMap[m].name, k, bait, k - bait, off); }
    ElLog("AMBUSH %s: %d of %d zones armed that are free from the start, %d of %d where the game's enemies must be dead first (%s), set %08X, round %u of the code", kAbMap[m].name, got[1], got[0], got[3], got[2], !sd ? "random" : g_sd_on ? "from the world code" : "the same all session", AbSetId(), g_sd_on && !g_ps_on ? g_ab.round : 0u);
    return m; }
static int AbThin(float x, float z) { if (!g_ab_on || g_ab_thin <= 0 || (uint32_t)g_ps_place || SdCruHere()) return 0; return AbPlanned(AbChoose(), g_ab.st, x, z, g_ab_thin); }   // elite.h, spawn_seed_game.h
static void AbTick(void) {
    SoOwe(GetTickCount64()); if (g_so_ngone > 0 && AiSession()) { SoRelease("somebody plays with you"); g_ab.map = -2; }
    if (!g_ab_on || !g_am_state || !g_el_camps) { if (g_so_world >= 0) { SoRelease("switched off"); g_ab.map = -2; } if (g_ws_want >= 0) { g_ws_want = -1; g_ab.map = -2; } return; }   // switched off: the fight held ready is let go
    if (g_el_dry) return;
    if (RestNew(&g_ab.rest) || AiLoading()) { if (g_ab.hasFrom && ScD2(g_ab.at, g_ab.from) > AB_WALKED * AB_WALKED) ++g_ab.round; g_ab.hasFrom = 0; SoRelease(0); g_ab.map = -2; g_ab.arrived = g_ab.hasBusy = g_ab.hasFired = 0; g_ab.endT = 0; g_ab.pickZone = -1; g_ws_want = -1; AbForget(); return; }   // rest, death, warp: a new choice
    const ULONGLONG now = GetTickCount64(); if (!g_ab.dir && now - g_ab.t < 100) return; g_ab.t = now;
    float pp[4]; const int stop = AiStop(); if (stop != 0) { g_ab.dir = 0; return; } const uint64_t me = PlayerChar(); if (!me || !PlayerPos(pp)) return;
    const int w = CurWorld(); if (w <= 0) return; const int m = AbChoose();
    g_ab.moves = ScD2(pp, g_ab.at) > 20.0f * 20.0f; memcpy(g_ab.at, pp, 12); if (!g_ab.hasFrom) { g_ab.hasFrom = 1; memcpy(g_ab.from, pp, 12); }   // since the last look, 100 ms ago
    const int so = m < 0 || g_ps_known == 0 || (uint32_t)g_ps_place || AiSession() || SdCruHere() ? -1 : SoTick(pp, me, now);   // the lone enemies
    if (m < 0 || g_ws.on || g_el_cur_camp >= 0 || !ElQueueFor(GV_CAMP + 1, WS_MEN)) { g_ab.dir = 0; return; }
    for (int q = 0; q < g_elq_n && !SoHard(so); ++q) if (!ElPopRule(q) && ScD2(g_elqa[q].p, pp) < AB_NOTICED * AB_NOTICED) { g_ab.dir = 0; return; }   // somebody else is about to appear here
    if (!g_ab.arrived) { g_ab.arrived = 1; memcpy(g_ab.in, pp, 12); }
    // the zone ahead: its fight is chosen and loaded now
    if (g_ab.arrived && g_ps_known && !(uint32_t)g_ps_place && !ElNoOurs() && !AiSession()) { const int s = SoNear(w, g_so_st, pp[0], pp[2], 9000.0f, 0), a = s >= 0 ? AB_NZ + s : AbWho(g_ab.seed, m, g_ab.st, pp[0], pp[2], g_ab_reach + AB_AHEAD);
        if (a >= 0 && (g_ab.pick < 0 || (g_ab.seed && g_ab.pickZone != a))) { g_ab.pick = AbFight(AbOwners(me), a); g_ab.pickZone = a; if (g_ab.pick >= 0) ElLog("AMBUSH zone %d is ahead: %s gets ready", a, kWs[g_ab.pick].name); }
        g_ws_want = a >= 0 ? g_ab.pick : -1; } else g_ws_want = -1;
    const int z = so >= 0 ? AB_NZ + so : SoNear(w, g_so_st, pp[0], pp[2], AB_NOTICED, 0) >= 0 ? -1 : AbWho(g_ab.seed, m, g_ab.st, pp[0], pp[2], g_ab_reach); if (z < 0) { AbForget(); return; }   // it need not be the place itself: the first good ground around it will do
    if (z != g_ab.zone) { AbForget(); g_ab.zone = z; }
    if (g_ab.hold) return;
    // it began somewhere in this world before: there, and there always (ambush_place.h)
    int sure = 0; if (so < 0 && g_ab.seed) { const int i = ApHas(g_ab.seed, m, z); if (i >= 0) { const float dx = g_ap[i].x - pp[0], dz = g_ap[i].z - pp[2]; if (dx * dx + dz * dz > AP_AT * AP_AT) { g_ab.dir = 0; return; } sure = 1; } }   // (solo.h SoHard: the same by hand)
    const int hard = SoHard(so); if (hard) { if ((g_ab.hasFired && ScD2(pp, g_ab.fired) < g_ap_apart * g_ap_apart) || (g_ab.endT && ScD2(pp, g_ab.ended) < g_ap_apart * g_ap_apart)) return; sure = 1; }
    if (sure) { float d = 0, g; const int f = AbForbid(me, pp); g_ab.dir = 0; if (!g_ab.moves || MrHold(now) || ScD2(pp, g_ab.in) < AB_ARRIVE * AB_ARRIVE || (g_ab.endT && now - g_ab.endT < AB_REST) || f) return;
        if (AbBusy(me, pp, &d, AB_BUSY, hard ? g_so[so].c : 0) == 1 || !g_sc_fn || !ScGround(ScGameRay, pp[0], pp[1], pp[2], &g) || fabsf(g - pp[1]) > 40.0f) return; memcpy(g_ab.c, pp, 12); g_ab.c[1] = g; }
    else if (!g_ab.dir) {
        if (!g_ab.moves) return;   // whatever kept it from starting: it never starts while you stand still
        if (g_ab.hasTried && ScD2(pp, g_ab.tried) < (so >= 0 ? 250.0f * 250.0f : 500.0f * 500.0f)) return;   // standing around in it
        if (MrHold(now) || ScD2(pp, g_ab.in) < AB_ARRIVE * AB_ARRIVE) return;
        if ((g_ab.hasFired && ScD2(pp, g_ab.fired) < g_ap_apart * g_ap_apart) || (g_ab.endT && (now - g_ab.endT < AB_REST || ScD2(pp, g_ab.ended) < g_ap_apart * g_ap_apart)) || (so < 0 && g_ab.hasBusy && ScD2(pp, g_ab.busy) < 2500.0f * 2500.0f)) return;   // AmbushApartM of road between two, from where the last one began and from where it ended (40 m, from the beginning only, until 2027-01-01); 25 m from the last fight
        { static int said; const int f = AbForbid(me, pp); if (f != said) { said = f; if (f) ElLog("AMBUSH zone %d: not here: %s", z, AbWhy(f)); } if (f) return; }
        float d = 0; const int b = so >= 0 ? AbBusy(me, pp, &d, SO_CLEAR, g_so[so].c) : AbBusy(me, pp, &d, g_ab_clear, 0); if (so >= 0 && b) return; if (b == 1) { if (!g_ab.hasBusy || ScD2(pp, g_ab.busy) > 2500.0f * 2500.0f) ElLog("AMBUSH zone %d: a living enemy %.0f m away, %.0f m are needed -> not here", z, d, g_ab_clear / 100); g_ab.hasBusy = 1; memcpy(g_ab.busy, pp, 12); return; } if (b) return;
        float g; if (!g_sc_fn || !ScGround(ScGameRay, pp[0], pp[1], pp[2], &g) || fabsf(g - pp[1]) > 40.0f) return;   // in the air
        memcpy(g_ab.c, pp, 12); g_ab.c[1] = g; memset(&g_ab.s, 0, sizeof g_ab.s); g_ab.s.lo = 1e30f; g_ab.s.hi = -1e30f; g_ab.dir = 1; g_ab.half = 0; return; }
    if (!sure) {   // the ground around the spot, half a direction a frame (at most 0.4 ms)
    if (!g_ab.half) memcpy(g_ab.a, g_ab.c, 12); if (AsHalf(ScGameRay, g_ab.c, g_ab.dir - 1, g_ab.half, g_ab.a, &g_ab.s) && !g_ab.half) { g_ab.half = 1; return; } g_ab.half = 0;
    if (++g_ab.dir <= AS_DIRS && AsMay(&g_ab.s, g_ab.dir - 1)) return; const int all = g_ab.dir > AS_DIRS; g_ab.dir = 0; memcpy(g_ab.tried, g_ab.c, 12); g_ab.hasTried = 1;
    const int good = all && AsGood(&g_ab.s), front = !good || AsFront(&g_ab.s, ElCamYaw(me)); if (g_ab.told < 400) { ++g_ab.told; ElLog("AMBUSH zone %d at %.0f %.0f %.0f: %d of 8 ways reach 8 m, %d reach 12 m, height %.1f m, water %d -> %s", z, g_ab.c[0], g_ab.c[1], g_ab.c[2], g_ab.s.near_, g_ab.s.far_, g_ab.s.near_ ? (g_ab.s.hi - g_ab.s.lo) / 100.0f : 0.0f, g_ab.s.wet, !good ? "no, the next try 5 m on" : front ? "good" : "good, but you look at a wall or a drop: the next try 5 m on"); }
    if (good && front) { static ScIsle isle; ScIsleStart(&isle, g_ab.c); if (ScIsleStep(&isle, ScGameRay, 150) == 1) { ElLog("AMBUSH zone %d at %.0f %.0f %.0f: you stand on a roof -> not here", z, g_ab.c[0], g_ab.c[1], g_ab.c[2]); return; } }
    if (!good || !front) return; }
    const int own = AbOwners(me); int k = g_ab.pick; if (k < 0 || (g_ab.seed && g_ab.pickZone != z) || WsMost(&kWs[k]) > own) k = AbFight(own, z); if (k < 0) { g_ab.hold = 1; ElLog("AMBUSH zone %d: only %d placement(s) free to build on -> not now", z, own); return; }
    if (so >= 0) g_so_st[so] = SO_SPENT; else { g_ab.st[z] = AB_SPENT; g_ab.last = z; ApNote(g_ab.seed, m, z, pp[0], pp[2], g_sd_on); } g_ab.hasFired = 1; memcpy(g_ab.fired, pp, 12); g_ab.pick = g_ab.pickZone = -1; g_ws_want = -1; AbForget(); g_ws_seed = g_ab.seed ? AbMix(g_ab.seed + (uint64_t)z * 977u) | 1 : 0; if (so >= 0) Log("AMBUSH at the place of the lone %s %u starts (%s)", SoName(so), kSoSpot[so].pid, g_so[so].gone ? "nobody there" : "bait"); else if (own < WS_MEN) Log("AMBUSH zone %d starts, %d placements free to build on", z, own); else Log("AMBUSH zone %d starts, %.0f m from its place", z, hypotf(kAbZone[z][0] * 10.0f - pp[0], kAbZone[z][1] * 10.0f - pp[2]) / 100.0f); WsStart(k + 1, 1, now);
}
#endif
