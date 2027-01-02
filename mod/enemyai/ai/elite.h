// elite.h - every spawn rule of the AI overhaul (DESIGN_VISION section 9): elite bosses (barless human bosses), field human / yokai adds,
// ninja squads, base bosses + reinforcements, BaseHold (a base is conquered only after our extras are dead too), mission-reload hold and the
// load-cover re-roll. All spawns go through the summon service (ai_host.h AiSpawn): regular enemies, no boss bar, no boss mode, no BGM.
//   commands  elite <n|chr> [dist] [angle] [hp%] | ec <on> [dry] [chance] [hp] | ep ... | eb <pct> [max] [hold] | esee <m> <s> | eliteclear
//   test      dev ini [Spawns] TestForceChr / TestForceCamp: that camp always spawns that boss (developer only)
#ifndef ELITE_H
#define ELITE_H
#include "spawndeny.h"
#include <stdint.h>
#include "elites_gen.h"
// is this camp a base on this map (CurWorld)? 2 and more = yes. The maps share coordinates: a base of Edo is open field in Sengoku (user 2026-12-23: a cleared Edo base did not count our adds, it was
// no base in the list). map below 1 or one the table does not name: the old number, the same for every map
static int ElAreaOn(int c, int map) {
    int any = 0; if (c < 0 || c >= EL_NCAMP) return 0;
    for (int i = 0; i < EL_NBASEMAP; ++i) if (kElBaseMap[i].camp == c) { any = 1; if (kElBaseMap[i].map == map) return kElBaseMap[i].n; }
    return any && (map == 0x96 || map == 0xB1 || map == 0x35 || map == 0xE0 || map == 0xEA) ? 0 : kElCamp[c].area;
}
#include "dlc_gen.h"           // 2026-12-16 DLC / new-patch regular enemy types: kind, role, placements (name-classified offline)
#include "elite_kind_gen.h"   // kElKindKey/Val: human / yokai / EXCLUDED per type (user 2026-12-16: no ally NPC, no story NPC, no humans among yokai)
#include "elite_types_gen.h"   // kElHumKeys: base own-types that are human (key64), see FINDINGS 2026-12-07
#include "elite_role_gen.h"    // ElRoleOf: coarse role class per base add type (composition-aware adds)
#include "adds.h"
#include "late_wave.h"     // who comes when half of the fight is dead
static int g_lw_pct = 0, g_lw_delay = 1500;   // [Spawns] LateWavePct, LateDelayMs. 0 since 2026-12-23 16:11 (user: "keep late arrivals exclusively to our new ambush system")
#include "persist.h"   // what every group got, kept until the game is closed
// ---- pure logic (tests/elite_test.c) ----
static int ElHpMax(uint64_t max, int pct) { const uint64_t m = max * (uint64_t)(pct < 1 ? 1 : pct > 1000 ? 1000 : pct) / 100; return (int)(m < 1 ? 1 : m > 0x7FFFFFFF ? 0x7FFFFFFF : m); }
static int ElFindChr(uint32_t chr) { for (int i = 0; i < EL_N; ++i) if (kEl[i].chr == chr) return i; return -1; }
// 2026-12-08 (user: field boss rolls far below the configured chance - 2 successes in 59 distinct field-group evaluations
// this session, vs ~18 expected at 30%): g_el_rng is a plain xorshift32 whose low bits (what '% 100' actually uses) are
// known to be weaker/more correlated than its high bits, especially when many different call sites (camp chance, pocket
// chance, type picks, second-boss picks) all draw from ONE shared stream in close succession. Finish every draw with a
// cheap multiplicative mix (murmur3-style) before using it, without changing the underlying xorshift32 state advance
// (other code elsewhere still only ever sees the state via ElRnd()/ElPickDistinct(), never raw).
static uint32_t ElMix(uint32_t x) { x *= 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return x; }
// 2026-12-08 (user: "why is field only 13? tier 1/2 should both be allowed to spawn, we've been over this"): kEl[i].field
// was never a design judgment about open-world suitability - the Boss Tiers sheet's own "How tiers are used" page says
// it straight: "Placeholder: field bosses (the 13 marked Yes) = 1, every other roster boss = 3" and "the field flag and
// placeholder rule are from the mod (elite.h)" - i.e. the 13-entry list was only ever the pre-tiering placeholder for
// tier 1, exported back into the sheet for reference, not an independent "safe for the open field" flag. Now that every
// row has a real hand-set tier (22 tier-1 / 13 tier-2 / 0 tier-3), field eligibility is tier-1-or-2, not the stale list.
// Tier 3 ("dangerous... never with another tier 3") is deliberately excluded from solo field placement.
#define ElFieldOk(i) (kElTier[(i)] <= 2)
// pick a roster row from random word r; set 0 = field bosses only (tier 1/2; falls back to all when there are none), 1 = all
static int ElPick(uint32_t r, int set) {
    int n = 0; for (int i = 0; i < EL_N; ++i) if ((set || ElFieldOk(i)) && !AddBlocked(kEl[i].chr) && !DlcShut(kEl[i].chr)) ++n;
    if (!n) { n = EL_N; set = 1; }
    int k = (int)(r % (uint32_t)n);
    for (int i = 0; i < EL_N; ++i) if ((set || ElFieldOk(i)) && !AddBlocked(kEl[i].chr) && !DlcShut(kEl[i].chr)) { if (!k--) return i; }
    return 0;
}
// command argument: 1..EL_N = roster row, 0 = random, > 1000 = raw character id. Returns the chr, 0 = bad; *row = roster row or -1.
static __attribute__((unused)) uint32_t ElResolve(long long v, uint32_t rnd, int set, int* row) {
    *row = -1;
    if (v == 0) { *row = ElPick(rnd, set); return kEl[*row].chr; }
    if (v >= 1 && v <= EL_N) { *row = (int)v - 1; return kEl[*row].chr; }
    if (v > 1000 && v < 0x10000000) { *row = ElFindChr((uint32_t)v); return (uint32_t)v; }
    return 0;
}
// the elite stands on the far side of the camp's enemies from the player: centre c, away from p, r cm beyond the farthest (clamped 300..1500)
static __attribute__((unused)) void ElSpot(float cx, float cz, float px, float pz, float r, float* ox, float* oz) {
    float dx = cx - px, dz = cz - pz; const float l = sqrtf(dx * dx + dz * dz);
    if (l < 1.0f) { *ox = cx + r; *oz = cz; return; }
    *ox = cx + dx / l * r; *oz = cz + dz / l * r;
}
// the elite group-size roll (DESIGN 9.4, user 2026-12-04): a host group of 2 / 3 / 4+ enemies rolls p2 / p3 / p4 percent for a first boss; a second boss only after a
// first one, with its own small chance, and only when the two threat tiers add up to <= maxSum. 2026-12-07: real per-boss tiers from Nioh3_Boss_Tiers.xlsx, wired in via
// tools_ce/gen_elites_header.py's kElTier[] (22 tier-1 / 13 tier-2, 0 tier-3 in the current sheet); the old field=1/other=3 guess now only covers a roster boss the sheet
// doesn't have yet. NOTE: EliteTierSum ([Spawns], default 4) was tuned for the old placeholder tiers (max tier was 3) - with real tiers topping out at 2 this default may
// now be too permissive (every pairing qualifies); needs review with the user before relying on it to gate pairs.
static int ElTier(int row) { return row >= 0 && row < EL_N ? kElTier[row] : 3; }
static int ElPairOk(int a, int b, int maxSum) { return ElTier(a) + ElTier(b) <= maxSum; }
// 2026-12-12 (user): which elite SETS may stand together. 1 elite: always. 2: the tiers add up to <= maxSum (4 = tier 1 + 1, 1 + 2, 2 + 2 are fine; a tier 3 only ever with a tier 1: 3 + 1 = 4, 3 + 2 = 5 and 3 + 3 = 6 are refused).
// 3: only three tier-1 elites. More than 3: never. Pure on the tiers so it can be tested without a tier-3 boss existing.
static int ElTierSetOk(const int* t, int n, int maxSum) {
    if (n <= 1) return n == 1 || n == 0;
    if (n == 2) return t[0] + t[1] <= maxSum && !(t[0] >= 3 && t[1] >= 3);
    if (n == 3) return t[0] == 1 && t[1] == 1 && t[2] == 1;
    return 0;
}
// base reinforcements (user 2026-12-05: bigger bases): pct percent of the live enemy count, at least 1, at most max (and 12 = queue room)
// 2026-12-21 (user: one base had too many adds): base camps within 40 m are ONE base with one shared allowance until the next load:
// EL_CL_BOSS human bosses and EL_CL_ADDS reinforcements. The entry also expires once the player has been away for the camp reset time.
#define EL_NCL 16
#define EL_CL_R 4000.0f
#define EL_CL_BOSS 2
#define EL_CL_ADDS 8   // 5 until 2026-12-28, 9 that morning
typedef struct { float x, z; int boss, adds; uint64_t seen; } ElCluster;   // seen == 0: free slot
static ElCluster g_el_cl[EL_NCL];
static ElCluster* ElClusterAt(float x, float z, uint64_t now) {
    int old = 0;
    for (int i = 0; i < EL_NCL; ++i) { ElCluster* c = &g_el_cl[i]; const float dx = c->x - x, dz = c->z - z; if (c->seen && dx * dx + dz * dz <= EL_CL_R * EL_CL_R) return c; if (c->seen < g_el_cl[old].seen) old = i; }
    ElCluster* c = &g_el_cl[old]; c->x = x; c->z = z; c->boss = c->adds = 0; c->seen = now ? now : 1; return c;
}
// 2026-12-21 (user: never more than 3 bosses within 100 m, however many spawns are there): every boss the mod adds is noted with its group's position
// until the next load (or the player has been away for the camp reset time). A new group gets only the room left around itself AND around every noted
// boss within 100 m, so no circle of 100 m around a boss ever holds more than EL_BS_MAX. The game's own bosses are not counted.
#define EL_BS_N 64
#define EL_BS_MAX 3
#define EL_BS_R 10000.0f
typedef struct { float x, z; uint64_t seen; } ElBossSpot;   // seen == 0: free slot
static ElBossSpot g_el_bs[EL_BS_N];
static uint64_t g_ps_place;   // map + mission of the memory (persist.h)
static int g_ps_known;        // the mission number was readable the last time: only then 0 means the open field (ambush.h)
static int ElBossCount(float x, float z) { int n = PsWaiting(g_ps_place, x, z, EL_BS_R, PS_BOSS, 0); for (int i = 0; i < EL_BS_N; ++i) { if (!g_el_bs[i].seen) continue; const float dx = g_el_bs[i].x - x, dz = g_el_bs[i].z - z; if (dx * dx + dz * dz <= EL_BS_R * EL_BS_R) ++n; } return n; }
static int ElBossRoom(float x, float z) {
    int room = EL_BS_MAX - ElBossCount(x, z);
    for (int i = 0; i < EL_BS_N; ++i) { if (!g_el_bs[i].seen) continue; const float dx = g_el_bs[i].x - x, dz = g_el_bs[i].z - z; if (dx * dx + dz * dz > EL_BS_R * EL_BS_R) continue;
        const int r = EL_BS_MAX - ElBossCount(g_el_bs[i].x, g_el_bs[i].z); if (r < room) room = r; }
    for (int i = 0; i < g_ps_n; ++i) { const PsRec* p = &g_ps[i]; if (p->place != g_ps_place || !PsUse(p) || !(p->done & PS_BOSS) || (p->used & PS_BOSS) || !p->nb || PsD2(p, x, z) > EL_BS_R * EL_BS_R) continue;   // remembered bosses that do not stand there yet
        const int r = EL_BS_MAX - ElBossCount(p->x, p->z); if (r < room) room = r; }
    return room > 0 ? room : 0;
}
static void ElBossAdd(float x, float z, uint64_t now) { int old = 0; for (int i = 0; i < EL_BS_N; ++i) { if (!g_el_bs[i].seen) { old = i; break; } if (g_el_bs[i].seen < g_el_bs[old].seen) old = i; }
    g_el_bs[old].x = x; g_el_bs[old].z = z; g_el_bs[old].seen = now ? now : 1; }
static void ElBossTick(float px, float pz, uint64_t now, uint64_t reset) {
    for (int i = 0; i < EL_BS_N; ++i) { ElBossSpot* b = &g_el_bs[i]; if (!b->seen) continue; const float dx = b->x - px, dz = b->z - pz;
        if (dx * dx + dz * dz <= 15000.0f * 15000.0f) b->seen = now ? now : 1; else if (now - b->seen > reset) b->seen = 0; }
}
static void ElClusterTick(float px, float pz, float range, uint64_t now, uint64_t reset) {
    for (int i = 0; i < EL_NCL; ++i) { ElCluster* c = &g_el_cl[i]; if (!c->seen) continue; const float dx = c->x - px, dz = c->z - pz;
        if (dx * dx + dz * dz <= range * range) c->seen = now ? now : 1; else if (now - c->seen > reset) c->seen = 0; }
}
// yokai the generated table marks human: they came as "human" adds and never as yokai adds. 2026-12-21: Yoki, Enki, Itsumade. 2026-12-22: every key of the table checked against its own move file
// (chara table +21C): 16 more. 12014 is out again: it runs the ninja file 46B51A4C (seen live), the note that called it a yokai was wrong and had cost the squads one ninja type.
static int ElKindFixYokai(uint32_t k) {
    static const uint32_t y[21] = {97403 /* Tesso */, 714984 /* Aberrant Soldier of DLC 1: both were "ambiguous" = excluded, all their placements are enemies */, 999088, 109203, 433499, 521334 /* Tsurara-onna */, 536709 /* Kyokotsu */, 115893 /* Waira */, 970966 /* Karasu Tengu */, 185713, 707465, 257993 /* Yagyohei */, 141706 /* Gaki Chief */, 986563 /* Gaki */,
        482715 /* One-eyed Oni */, 352684 /* Ippon-Datara */, 597530, 530144 /* Ninja Yoki */, 445093 /* big Shigurui */, 560912 /* Yasha */, 410613 /* Yamainu */};
    for (int i = 0; i < 21; ++i) if (y[i] == k) return 1; return 0; }
// nearest known-walkable sample to a planned spot: same level (15 m), never within 4 m of the player. -1 = none within 40 m.
static int ElNearSample(const float (*s)[3], int n, float x, float z, float my, float px, float pz, float* dist2) {
    int bi = -1; float bd = 1e30f;
    for (int i = 0; i < n; ++i) { const float dx = s[i][0] - x, dz = s[i][2] - z, dd = dx * dx + dz * dz, ex = s[i][0] - px, ez = s[i][2] - pz;
        if (dd < bd && fabsf(s[i][1] - my) < 1500.0f && ex * ex + ez * ez >= 400.0f * 400.0f) { bd = dd; bi = i; } }
    if (dist2) *dist2 = bd;
    return bi >= 0 && bd <= 4000.0f * 4000.0f ? bi : -1;
}
// the floor of a group: the height a third of the way up its fighters' heights; spawns stand from EL_FL_DOWN below to EL_FL_UP above it
#define EL_FL_DOWN 350.0f
#define EL_FL_UP 200.0f
static int ElLowThird(float* y, int n, float* out) { if (n <= 0) return 0; for (int i = 1; i < n; ++i) { const float v = y[i]; int k = i; while (k > 0 && y[k - 1] > v) { y[k] = y[k - 1]; --k; } y[k] = v; } *out = y[(n - 1) / 3]; return 1; }
static int ElRoom(int want, int cap, int used) { const int r = cap - used; return r <= 0 ? 0 : want < r ? want : r; }
// field = the open field: 3 to 5 again, as on the day of 2026-12-28 (user 2026-12-31 18:45: "undo enemy adds being lowered, keep ambushes"; testers met a lot of 1v1 and 1v2). A mission keeps 2 to 4, as since that evening
static int ElFieldAddCount(int live, int extra, int max, int field) { if (live < 1) return 0; const int n = (field ? 3 : 2) + (live >= 5) + (extra != 0 && live >= 2); if (!field && max > 4) max = 4; return n > max ? max : n; }
// what one place takes: at most EL_FA_MAX of ours within EL_FA_R of a field group, all neighbours together; where that is full a group still gets one. (2026-12-24, the whole game reckoned: up to 14 of ours
// within 50 m where the game's own groups stand closest, 7 % of the groups with 8 or more.) Those who are dead do not count.
#define EL_FA_R 5000.0f
#define EL_FA_MAX 9   // the open field: 9 and never less than two, as on 2026-12-28 (8 and one from that evening until 12-31); a mission: 8 and one
static int ElFieldRoom(int near_, int field) { const int r = EL_FA_MAX - !field - near_, least = field ? 2 : 1; return r < least ? least : r; }
static int ElAddPct(int size, int p2, int p3, int p4, int p5) { return size >= 5 ? p5 : size < 1 ? 0 : size <= 2 ? p2 : size == 3 ? p3 : p4; }   // add chance for a group of 1-2 / 3 / 4 / 5+
static int ElBaseAddCount(int live, int pct, int max) { if (live < 1 || pct <= 0 || max <= 0) return 0; int n = (live * pct + 99) / 100; if (n < 2) n = 2; if (n > max) n = max; return n > 12 ? 12 : n; }   // two at the least
// the k-th reinforcement uses the base's own types round-robin (0 = the base has none); types are key64, 0 ends the list
static __attribute__((unused)) uint32_t ElBaseAddType(const uint32_t* ty, int nty, int k) { int n = 0; while (n < nty && ty[n]) ++n; return n ? ty[k % n] : 0; }
// what an add event brings: spawn_plan.h (encounter plans, 2026-12-23). The lists below say who can come.
// d137 NINJA SQUADS (user 2026-12-18 21:05): ninjas are among the most common human adds and always come at least two at a time.
// kElNinja = every spawnable ninja placement key of kind 1 (TMN1 spawned them): 12014 / 226987 / 952527 sword (952527 + hand cannon), 931704 dual swords,
// 168877 / 268122 claws, 317568 tonfa, 646459 staff. Left out: 529514 kusarigama (kind 2 = excluded), 674035 tonfa (no kind entry = excluded),
// 79941 / 112332 (training ninjas, SpawnDenied), 383854 Ninja Yoki, Fuma 319859 / 826751 (no kind entry), Hanzo (boss). Many ninja keys have no role entry,
// so ElRole forces role class 1 (skirmisher) for all of them.
#define EL_NNINJA 8
static const uint32_t kElNinja[EL_NNINJA] = {12014, 226987, 952527, 931704, 168877, 268122, 317568, 646459};
static int ElIsNinja(uint32_t k) { for (int i = 0; i < EL_NNINJA; ++i) if (kElNinja[i] == k) return 1; return 0; }
// CASTERS (user 2026-12-21): alchemists and Onmyo mages are common human adds: the Ritual plan of spawn_plan.h brings ONE of them where nobody casts yet.
// Mages = the 14 keys spawned in TMN1 (move files A2356ED4 / A2975C9B); alchemists: 2026-12-22 all 14 of the chara table (10 were missing here and
// counted as plain soldiers), on every map: models are loaded on demand (DLC keys spawned on the Sengoku map 2026-12-22 10:31). The first EL_NALCHW are the full-size ones, the last four (base HP 500) only come where they are native.
#define EL_NMAGE 18
#define EL_NMAGEW 14   // the last four (2026-12-22: they came as plain soldiers) only where they are native
static const uint32_t kElMage[EL_NMAGE] = {626769, 835188, 477936, 183178, 60140, 416882, 188177, 936488, 192469, 742079, 225591, 573959, 474184, 505864, 854502, 379736, 686399, 398485};
#define EL_NALCH 14
#define EL_NALCHW 10
static const uint32_t kElAlch[EL_NALCH] = {240622, 841488, 715969, 384489, 201350, 445508, 829851, 935409, 955921, 6150, 798417, 916093, 63693, 881955};
// DLC GUESTS (user 2026-12-22 11:17: "make sure enemies from both dlc 1 and dlc 2 still make it into our general spawn tables"): regular DLC types that may come on every map, like every regular enemy of the base game (AnywherePct).
// Every regular enemy that belongs to the DLCs (all or most of its placements there, base HP over 1000, enemy placements by word +98), no bosses, no NPCs, no weak story variants. Open field and battle scrolls
// share this code. (Doubles in the lists do not count: a plan picks the name first, each equally likely.)
#define EL_NDH1 19
#define EL_NDH2 25
#define EL_NDY 16
static const uint32_t kElDlcH1[EL_NDH1] = {345505 /* Yagyu soldier */, 863964, 412903, 587292, 123232, 698145, 97344, 48041, 316202, 977921, 367292, 353008, 315104, 664083, 389942, 705732, 39499, 836952, 562295 /* Rebel Ronin */};
static const uint32_t kElDlcH2[EL_NDH2] = {766841, 743166, 65438, 766841, 743166, 65438 /* Black Knight */, 278238, 60469, 521423, 77891, 39022, 604933, 682946, 704208, 271960, 651974, 322604, 576149, 25701, 881869, 563516, 218579, 326026 /* Rebel Member */,
    660021, 890939 /* Yamatai Soldier */};
static const uint32_t kElDlcY[EL_NDY] = {859974, 859974 /* Gamatsuki, the toad */, 149808, 149808 /* Abura-sumashi */, 766716, 766716 /* Takurobi */, 272983, 774101 /* Garappa */, 279367, 512025 /* Doronyudo */, 97403, 97403 /* Tesso */,
    356127 /* Akaname */, 572468 /* Koroka */, 714984 /* Aberrant Soldier */, 808646 /* Fuku Kappa */};
static int ElIsMage(uint32_t k) { for (int i = 0; i < EL_NMAGE; ++i) if (kElMage[i] == k) return 1; return 0; }
static int ElIsAlch(uint32_t k) { for (int i = 0; i < EL_NALCH; ++i) if (kElAlch[i] == k) return 1; return 0; }
static int ElIsCaster(uint32_t k) { return ElIsMage(k) || ElIsAlch(k); }
static int ElIsDlcType(uint32_t k) { if (ElIsAlch(k)) return 1; for (int i = 0; i < EL_NDH1; ++i) if (kElDlcH1[i] == k) return 1; for (int i = 0; i < EL_NDH2; ++i) if (kElDlcH2[i] == k) return 1; for (int i = 0; i < EL_NDY; ++i) if (kElDlcY[i] == k) return 1; return 0; }
static int ElRole(uint32_t k) { return ElIsNinja(k) ? 1 : ElIsCaster(k) ? 2 : ElRoleOf(k); }
static int ElSizePct(int size, int p2, int p3, int p4) { return size < 1 ? 0 : size <= 2 ? p2 : size == 3 ? p3 : p4; }
// enemy bases always get min..max human bosses (user 2026-12-04: 2-3; user 2026-12-05 21:53: dropped back to a flat 2 -
// 2-3 per base with no tier check, and several nearby bases firing in the same visit, produced "5-6+ human bosses,
// absolute mess" in TE2. See ElBaseSecondRow below for the tier-biased replacement for the pick loop in ElTick.)
static int ElBaseCount(uint32_t r, int mn, int mx) { if (mx < mn) mx = mn; return mn + (int)(r % (uint32_t)(mx - mn + 1)); }
// a pick that differs from the rows already taken (up to n of them); tries a few times, else accepts a repeat
static int ElPickDistinct(uint32_t* rng, int set, const int* taken, int n) {
    int row = 0;
    for (int t = 0; t < 12; ++t) { uint32_t r = *rng; r ^= r << 13; r ^= r >> 17; r ^= r << 5; *rng = r; row = ElPick(ElMix(r), set); int dup = 0; for (int i = 0; i < n; ++i) dup |= taken[i] == row; if (!dup) return row; }
    return row;
}
// second base boss: if the first is tier 1, bias toward another tier 1 (tier1Pct% of the time) so "2 tier-1 bosses" is the
// common case; if the first is tier 2/3, this is the ONLY addition (the caller already caps base bosses at 2 total), so no
// extra tier check is needed here - a tier 2/3 pick can never be paired with more than one companion.
static int ElBaseSecondRow(uint32_t* rng, int set, int firstRow, int tier1Pct) {
    const int taken[1] = { firstRow };
    uint32_t r0 = *rng; r0 ^= r0 << 13; r0 ^= r0 >> 17; r0 ^= r0 << 5; *rng = r0;   // consumed whether or not the biased branch is taken, so callers stay deterministic
    if (ElTier(firstRow) == 1 && (int)(r0 % 100u) < tier1Pct) {
        for (int t = 0; t < 12; ++t) {
            uint32_t r = *rng; r ^= r << 13; r ^= r >> 17; r ^= r << 5; *rng = r;
            const int row = ElPick(r, set); if (row != firstRow && ElTier(row) == 1) return row;
        }
    }
    return ElPickDistinct(rng, set, taken, 1);
}
// spot on the far side of (cx,cz) from the player, rotated by angDeg around the centre (so 2-3 base bosses do not stack)
static void ElSpotAng(float cx, float cz, float px, float pz, float r, float angDeg, float* ox, float* oz) {
    float dx = cx - px, dz = cz - pz; float l = sqrtf(dx * dx + dz * dz); if (l < 1.0f) { dx = 1.0f; dz = 0.0f; l = 1.0f; }
    const float a = atan2f(dx, dz) + angDeg * 0.0174532925f; *ox = cx + sinf(a) * r; *oz = cz + cosf(a) * r;
}
// 2026-12-21 (user: "nothing should be blocking our spawn adds"): every group gets an add kind. Return 0 none, 1 human, 2 yokai.
// Only humans = human adds, only yokai = yokai adds (d152: human groups never get yokai; an unidentified enemy no longer blocks them). Both, as the game placed them: whoever is the larger half,
// humans when equal (user 2026-12-23 20:12: "no human adds in exclusively yokai areas"; one man among four Gaki made it a human group before; quest NPCs do not count at all, npc_keys_gen.h).
// A group of only unidentified enemies (farmers, crows) = human adds. Only YokaiAdds=0 returns 0 for yokai.
static int g_el_lastmag;   // the mages and alchemists among g_el_lasthum
static int ElAddsKind(int live, int hum, int yok, int yokaiAddsOn) {
    if (live < 1) return 0; if (hum && yok && g_el_lastmag >= hum) hum = 0;   /* a mage alone among yokai leads yokai (2026-12-28, spawn_seed.h SdHum) */
    if ((hum >= 1 && hum >= yok) || yok < 1) return 1;
    return yokaiAddsOn ? 2 : 0;
}
// move files the census left 'unknown' but whose regular enemies are HUMAN (DLC_ENEMIES.md, 2026-12-16 census): counted as humans by the camp count
static const uint32_t kElHumanFileExtra[] = {0xF18404FBu, 0x19C1FE61u, 0x37F8A93Fu, 0x45D2ACC0u, 0x6857325Bu};
static int ElFileHumanExtra(uint32_t key) { for (unsigned i = 0; i < sizeof kElHumanFileExtra / sizeof kElHumanFileExtra[0]; ++i) if (kElHumanFileExtra[i] == key) return 1; return 0; }
#include "hud_count.h"   // the base label counts our spawns
#include "scatter.h"     // where a spawn stands
#include "ground_fit.h"  // a formation fitted to the ground
#include "popin.h"       // never before your eyes, never at a shrine
#include "fixed_place.h" // one place for everybody, the same at every visit
#include "harmless_gen.h" // crows, corpses, villagers: no fighters
#include "npc_keys_gen.h" // quest NPCs, summoned helpers: never members of a group
// who counts in a group (2026-12-22): only an actor whose move file is known and is a fighter's. Not counted: animals, corpses, villagers, spirits, NPC yokai, body parts,
// every move file without one attack that is neither human nor yokai, and an actor whose file is not read yet (key 0: he counts as soon as it is)
static int ElNotEnemy(uint32_t key, unsigned sqflags) {
    if (!key) return 1;
    for (unsigned i = 0; i < sizeof kElAmbient / sizeof *kElAmbient; ++i) if (kElAmbient[i] == key) return 1;
    if (sqflags & 3u) return 0;   // a human or yokai fighter
    for (unsigned i = 0; i < sizeof kElNoAtk / sizeof *kElNoAtk; ++i) if (kElNoAtk[i] == key) return 1;
    return 0;
}
// what an actor counts as (user 2026-12-22 11:46: an alchemist and two ninjas joined a group of gaki). His CHARACTER decides (kind: 0 yokai, 1 human, 2 not in the lists); only when that is unknown his move file does.
// 95A50CA1 = the common human body (stand, react, fall; no weapon): an unknown character that has nothing else is a lying or sitting body, no fighter. One of them stood among those gaki and made the group "human".
// Skeleton Warriors are yokai that use a soldier's move file: they count as yokai now. Returns 1 human, 0 yokai, 2 unknown fighter, -1 not counted.
#define EL_BODYFILE 0x95A50CA1u
static int ElCountAs(int kind, uint32_t file, unsigned sqflags, int extraHuman) {
    if (kind == 0 || kind == 1) return kind;
    if (file == EL_BODYFILE) return -1;
    if ((sqflags & 1u) || extraHuman) return 1;
    return sqflags & 2u ? 0 : 2;
}
// 2026-12-22: the DLC 2 map (Shimabara, CurWorld EA) has its own camps, EL_CAMP2 onwards; all older camps and pockets are of the other maps. Coordinates repeat from map to map, so each side is used on its own map only.
static int g_el_map2 = -1;   // 1 = on the DLC 2 map, 0 = on another one, -1 = map unknown (every camp counts, as before)
static int ElCampHere(int c) { return g_el_map2 < 0 || (c >= EL_CAMP2) == (g_el_map2 != 0); }
static int ElKindOf(uint32_t k) { if (ElKindFixYokai(k)) return 0; if (k == 367292u) return 1; /* Rebel Ronin of DLC 1, was "ambiguous" */ for (int q = 0; q < EL_NKIND; ++q) if (kElKindKey[q] == k) return kElKindVal[q]; return DlcKind(k); }   // 0 yokai, 1 human, 2 excluded (unknown = excluded)
static int ElTypeOk(uint32_t t, int human) { if (AddBlocked(t) || DlcShut(t)) return 0; const int kd = ElKindOf(t); return human ? kd == 1 : kd == 0; }
#include "found_groups.h" // groups that are on no list
#include "blacklist.h"   // [Spawns] AddBlacklist: never added
#include "spawn_seed.h"   // spawn codes: a world or one encounter as a short text
#ifndef RX_PURE_ONLY
// ---- game side ----
static int g_el_tfChr, g_el_tfCamp = -1;   // d70 TEST OVERRIDE, dev ini only: [Spawns] TestForceChr / TestForceCamp - that camp always spawns exactly that boss (roll, human gate, one-boss-per-group, wait-for-humans all skipped); 0 = off
static int g_el_fit = 1;   // [Spawns] AddHpFit: field and base adds get the HP factor of the enemies they stand with (ElStrTick)
static int g_el_extras = 1;   // [Spawns] ExtraEnemies, the row of the page: 0 = no added enemies, bosses and Biwa; the ambushes have a switch of their own
static int g_el_camps, g_el_dry = 1, g_el_chance = 30, g_el_hp = 100, g_el_set, g_el_minrec = 3, g_el_min = 2500, g_el_max = 7000, g_el_reset = 120000;
static struct { uint8_t st; ULONGLONG lastLive; uint8_t bxReg, defLog, adone; int cnt; ULONGLONG cntT; } g_elc[EL_NCAMP];   // bxReg: BaseHold group-id already sampled for this engagement (2026-12-07)
static struct { uint32_t h; int pct; DWORD t0; int row; } g_ehp[8];
#define EL_QMAX 96   // 48 until 2026-12-28: twice as many of ours wait for a place now
static struct { uint32_t chr; float p[3], yaw; int camp, hp, add, ps, hasO, tries, tp, near_; float o[3], g[3]; ULONGLONG goneT, due; int front; float ang, dist; int bl, fx, hm, alone; float bp[3]; } g_elqa[EL_QMAX];   // front: the first wave of an ambush, its spot is found in front of the camera when its turn comes (ang, dist; ElFront). boss_limit.h: bl 0 not looked at yet, 1 let in, 2 counted already; fx 1 = near a boss: his place is bp, wherever you come from; 2 = he has a place of his own (persist.h PsHomeOf), the same at every visit; due: since when he waits there; alone: his place is looked for without you
      // add = 1: a base reinforcement of the base's own enemy type (not a boss); 2 = its spot is final already (graves.h); ps = its place in the memory (persist.h); hasO: g = the plan itself, o = the same away from a shrine, p = where the last try looked for a spot (popin.h), tries = how many failed, tp = the rule of the last try (0 none, 1 far, 2 hidden)
// 2026-12-22 (user 11:32: "Make sure Demon scrolls aren't touched with our spawn adds, I'm worried that would break them"): no spawn of ours in a Demon scroll (Hundred Demon Realms Picture Scroll, "Emaki").
// The game's own test Emaki::IsEmakiMission (exe+B0AD70) = byte [[exe+48EC650]]+2C38, set at every mission start (1E416D4) from bit 0 of mission record +43; one mission of 161 has it, battle scrolls do not.
// Same object +3026 = the Battlefield of Carnage (read by ShuraIkusaba::IsOpenFieldMode, exe+ADC630): floors that end when the enemies are dead, so off as well unless AddsInCarnage = 1.
static int g_el_carnage;   // [Spawns] AddsInCarnage
static __attribute__((noinline)) int ElNoAddMode(void) {   // 0 = adds allowed, 1 = Demon scroll, 2 = Battlefield of Carnage, 3 = nobody can tell (no character manager: a load, the title screen), so none either
    __try { uint64_t cm = 0, c0 = 0; Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 3; Rd64(cm, &c0); if (!c0) return 3;
        if (*(volatile uint8_t*)(c0 + OFF_DEMON)) return 1; return !g_el_carnage && *(volatile uint8_t*)(c0 + OFF_CARNAGE) ? 2 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 3; }
}
static int g_do_here; static int ElNoOurs(void) { const int m = ElNoAddMode(); return m ? m : g_do_here ? 4 : 0; }   // the same, and 4 = the dojo (dojo.h): asked by everything that brings somebody of ours. ElNoAddMode itself stays as it is for the boss travel and the bosses of the field
#define GV_CAMP (EL_NCAMP + EL_NPK)   // the "camp" of a Biwa Boku-boku at graves (graves.h)
static int GvBiwaKey(uint32_t k); static int GvBiwaNear(float x, float z); static void GvNote(float x, float z); static void GvAgain(const char* why); static void GvDone(uint32_t h); static void GvReset(void); static void GvLoadIni(const char* ini); static void GvParam(int on);
static int g_elq_n;
// the spawn queue may hold only one group's event at a time (no two groups' spawns interleave). A group's own human / yokai adds and its elite boss
// are one event: the boss joins its adds in the queue (before 2026-12-21 a queued add silently dropped the boss roll that followed it).
static int ElQueueFor(int owner, int extra) { (void)owner; return g_elq_n + extra <= EL_QMAX; }   // 2026-12-21: another group's queued spawns no longer block (every entry carries its own camp)
// ---- ground trail (user 2026-12-16 14:53: adds spawned in awkward spots, clipped Gaki doing a climb animation): the spawn spot used the group's mean height at a computed X/Z, i.e. any point,
// off the navmesh or inside rock. Spots now snap to a position the player or a live enemy actually stood on (known walkable, correct height).
#define EL_TRAIL_N 3000
static float g_trl[EL_TRAIL_N][3]; static int g_trl_n, g_trl_w; static DWORD g_trl_t, g_trl_tp; static float g_trl_lastp[3];
static void ElTrailAdd(float x, float y, float z) { g_trl[g_trl_w][0] = x; g_trl[g_trl_w][1] = y; g_trl[g_trl_w][2] = z; g_trl_w = (g_trl_w + 1) % EL_TRAIL_N; if (g_trl_n < EL_TRAIL_N) ++g_trl_n; }
// 2026-12-21 (ground check): a sample counts only if its height held still (<= EL_STILL_DY), so a jumping, launched or falling actor never becomes a spawn point.
#define EL_STILL_DY 40.0f
static float g_trl_pp[3], g_trl_py[2]; static int g_trl_pn;
static struct { uint64_t c; float y, x, z, h; } g_trl_en[RX_LIST_GUARD];   // x, z, h: his last sample (the same spot at another height is a new one: 2026-12-25, a sample taken in the air kept the ground below it out). One who stands still gave the same spot every second: 6 minutes at a shrine pushed all the ground you had walked on out of the ring
static void ElTrailClear(void) { g_trl_n = g_trl_w = g_trl_pn = 0; g_trl_lastp[0] = g_trl_lastp[2] = 1e9f; memset(g_trl_en, 0, sizeof g_trl_en); }
static int ElStill(float y, float prev) { return fabsf(y - prev) <= EL_STILL_DY; }
static int ElKeyIn(uint32_t key, const uint32_t* k, int n) { for (int i = 0; i < n; ++i) if (k[i] == key) return 1; return 0; }
static uint32_t ElFileKeyOf(uint64_t c) { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, (DWORD)GetTickCount64()) : -1; return f >= 0 && f < RX_NFILES ? kRxFileKey[f] : 0; }
static int ElFighter(uint64_t c) { const uint32_t k = ElFileKeyOf(c); return k && !ElKeyIn(k, kElNoAtk, (int)(sizeof kElNoAtk / sizeof *kElNoAtk)); }   // unknown move file: not proven, no
static int ElKindOf(uint32_t k);
static int ElChrKind(uint64_t c) { uint32_t k = 0; return RxRd32(c, &k) && k ? ElKindOf(k >> 4) : 2; }   // [chr+0] = character key * 16
static int ElAmbient(uint64_t c) { const uint32_t k = ElFileKeyOf(c); if (k == EL_BODYFILE && ElChrKind(c) == 2) return 1; const int f = k ? RxFileByKey(k) : -1; return ElNotEnemy(k, f >= 0 && f < RX_NFILES ? (unsigned)kSqFlags[f] : 0u); }
static void ElTrailTick(void) {
    const DWORD now = GetTickCount(); if (now - g_trl_t < 250) return; g_trl_t = now;
    const uint64_t pl = PlayerChar(); if (!pl) { ElTrailClear(); return; } if (AiLoading()) { g_trl_pn = 0; return; }   // you still stand at the old place while the new map comes
    float p[3]; int ok = 1; for (int q = 0; q < 3; ++q) ok &= RxRdF(pl + 0x110 + 4 * q, &p[q]); if (!ok) return;
    memcpy(g_trl_pp, p, sizeof p);
    const int still = g_trl_pn >= 2 && ElStill(p[1], g_trl_py[0]) && ElStill(p[1], g_trl_py[1]);   // three samples over 500 ms
    g_trl_py[1] = g_trl_py[0]; g_trl_py[0] = p[1]; if (g_trl_pn < 2) ++g_trl_pn;
    if (still) { const float dx = p[0] - g_trl_lastp[0], dz = p[2] - g_trl_lastp[2]; if (g_trl_n == 0 || dx * dx + dz * dz > 120.0f * 120.0f || !ElStill(p[1], g_trl_lastp[1])) { ElTrailAdd(p[0], p[1], p[2]); memcpy(g_trl_lastp, p, sizeof p); } }
    if (now - g_trl_tp < 1000) return; g_trl_tp = now;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; float q3[3]; int o2 = 1; for (int q = 0; q < 3; ++q) o2 &= RxRdF(c + 0x110 + 4 * q, &q3[q]); if (!o2) continue;
        const int same = g_trl_en[i].c == c, held = same && ElStill(q3[1], g_trl_en[i].y); if (!same) g_trl_en[i].x = g_trl_en[i].z = 1e9f; g_trl_en[i].c = c; g_trl_en[i].y = q3[1]; if (!held) continue;   // same enemy, same height 1 s apart
        if (!ElFighter(c)) continue;   // a crow on a roof is no proof that a soldier can stand there
        const float dx = q3[0] - p[0], dz = q3[2] - p[2]; if (dx * dx + dz * dz > 10000.0f * 10000.0f) continue; /* 80 m until 2026-12-29: a group 85 m away had its answer and no ground; 60 m until 2026-12-23, but groups are decided from 70 m on: those of 60-70 m had no ground, as beside a shrine */ const float sx = q3[0] - g_trl_en[i].x, sz = q3[2] - g_trl_en[i].z; if (sx * sx + sz * sz <= 120.0f * 120.0f && ElStill(q3[1], g_trl_en[i].h)) continue; g_trl_en[i].x = q3[0]; g_trl_en[i].z = q3[2]; g_trl_en[i].h = q3[1]; ElTrailAdd(q3[0], q3[1], q3[2]); }
}
// snap a planned spawn spot to the nearest known-walkable sample: (ox,oz) become the sample's X/Z, the return value is its height. Looks within 15 m, then 40 m,
// never within 4 m of the player; unchanged (returns my) when nothing is near. g_el_snapped says which.
static int g_el_snapped;
static float ElSnap(float* ox, float* oz, float my) {
    float bd = 0; const int bi = ElNearSample((const float (*)[3])g_trl, g_trl_n, *ox, *oz, my, g_trl_pp[0], g_trl_pp[2], &bd);
    g_el_snapped = bi >= 0;
    if (!g_el_snapped) { static int nl; if (nl++ < 40) Log("ELITE spawn spot %.0f %.0f: no walkable sample within 40 m (%d samples), held until one exists", *ox, *oz, g_trl_n); return my; }
    static int nl2; if (nl2++ < 80) Log("ELITE spawn spot %.0f %.0f snapped to walkable %.0f %.0f (%.1f m), height %.0f -> %.0f", *ox, *oz, g_trl[bi][0], g_trl[bi][2], sqrtf(bd) / 100.0f, my, g_trl[bi][1]);
    *ox = g_trl[bi][0]; *oz = g_trl[bi][2]; return g_trl[bi][1];
}
// the same for a spawn of a group: a sample more than 12 m from the plan is no use, he would stand away from his group (user 2026-12-24 21:32: "there was just a single human soldier there. Where did he come from? There
// was no nearby pack": the plan had been moved 33 m to the only known ground). The plan stays; he waits until there is ground near it
static float ElSnapNear(float* ox, float* oz, float my, int group) { const float x = *ox, z = *oz, y = ElSnap(ox, oz, my); if (!group || !g_el_snapped) return y; if (g_sc_on && g_sc_fn) { *ox = x; *oz = z; return y; }   /* the search tests the ground at the plan itself; moved to the nearest known sample (7 m on average) everybody lost his place in the formation, 2026-12-26 */
    if ((*ox - x) * (*ox - x) + (*oz - z) * (*oz - z) <= 1200.0f * 1200.0f) return y; *ox = x; *oz = z; return my; }
// final spot of a queued spawn, picked when it is really spawned: apart from every living enemy and every spot used since the last load (scatter.h)
#define EL_USED_N 48
#define EL_FAR_CM 1200.0f
#define EL_JOINMIN 1800.0f   // ElJoin: nobody who joins a fight appears nearer to you; after six spots that did not do
#define EL_JOINLEAST 1500.0f
#define EL_SETTLE 700   // ms: a group that has not grown for so long is complete. (2 s until 2026-12-24: at a run that is 20 m, and the group was seen without its adds)
static float g_el_used[EL_USED_N][3]; static int g_el_usedn;
static void ElUsed(const float p[3]) { if (g_el_usedn == EL_USED_N) { memmove(g_el_used, g_el_used + 1, sizeof g_el_used[0] * (EL_USED_N - 1)); --g_el_usedn; } memcpy(g_el_used[g_el_usedn++], p, 12); }
static uint32_t ElRnd(void);
static int g_el_close;   // the one to be placed rises out of the ground (wave entrance): he may stand close to you
static int g_el_plfail; static ULONGLONG g_el_plnext;   // failed placements in a row / next try
// the floor the group's own fighters stand on around (x, z): the lower third of their heights (archers on towers and roofs do not set it), within 25 m, else 40 m
// 2026-12-22 (user: "spawn adds never ever work off of our own spawns ... only the untouched original spawns"): an actor we put into the world (his handle, [chr+4], is in our ring) or a
// character raised from a grave (fixed ids 3A..3D: revenant, blue-grave helper, Mujina and his copy), or any revenant at all by his type (user 10:46: also those of the game's own Biwas). A revenant our Biwa raised had counted as "1 human" and got 2 ninjas
static int ElRaised(uint32_t id) { return id >= 0x3A && id <= 0x3D; }
static int ElIsRevenant(uint32_t key) { return key == 515343u || key == 222597u; }
static int ElNewBoss(uint64_t c); static int FbMember(uint32_t h);   // boss_swap.h: another boss at a place of the game; field_boss.h: a new boss or one of his company
static int ElNotOriginal(uint64_t c) { uint32_t h = 0, k = 0; if (RxRd32(c, &k) && ElIsRevenant(k >> 4)) return 1; if (!RxRd32(c + 4, &h) || !h) return 0; if (ElRaised(h) || AdGuest(h)) return 1; for (int q = 0; q < g_ours_n; ++q) if (g_ours_h[q] == h) return 1; return 0; }
static __attribute__((noinline)) int ElFloor(float x, float z, float* fl) {
    const uint64_t pl = PlayerChar(); if (!pl) return 0; uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD); float y1[64], y2[64]; int n1 = 0, n2 = 0;
    for (int i = 0; i < n; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; const int tm = ActorTeam(c); if (tm == ActorTeam(pl) || tm == 2) continue;
        float q3[3]; int ok = 1; for (int q = 0; q < 3; ++q) ok &= RxRdF(c + 0x110 + 4 * q, &q3[q]); if (!ok) continue;
        const float dx = q3[0] - x, dz = q3[2] - z, dd = dx * dx + dz * dz; if (dd > 4000.0f * 4000.0f || ElNotOriginal(c) || !ElFighter(c)) continue;
        if (dd <= 2500.0f * 2500.0f && n1 < 64) y1[n1++] = q3[1]; if (dd <= 4000.0f * 4000.0f && n2 < 64) y2[n2++] = q3[1]; }
    return ElLowThird(n1 ? y1 : y2, n1 ? n1 : n2, fl);
}
// where the spot search found a roof (scatter.h ScIsle): round it ours are looked for on the ground below
static struct { float p[3]; } g_el_roof[24]; static int g_el_nroof; static ScIsle g_el_isle; static float g_el_isp[3];
static void ElRoofAdd(const float p[3]) { memcpy(g_el_roof[g_el_nroof++ % 24].p, p, 12); }
static int ElRoofAt(float x, float z, float y, float r) { for (int i = 0; i < g_el_nroof && i < 24; ++i) { const float dx = g_el_roof[i].p[0] - x, dz = g_el_roof[i].p[2] - z; if (dx * dx + dz * dz < r * r && fabsf(g_el_roof[i].p[1] - y) < 250.0f) return i; } return -1; }
static int FxWant(int ps); static void FxDrop(int ps);   // fixed_tick.h
static int g_el_by;   // he rises beside you, or at his place: the floor is the one he was planned on, not that of his group (2026-12-30: a Karasu Tengu "near you" stood 9 m below, behind a rock)
static void ElBand(const float p[3], float* lo, float* hi, float* fl) { if (g_el_by) { *fl = p[1]; *lo = *fl - 250.0f; *hi = *fl + 250.0f; return; } if (g_pp_st) { *fl = g_pp_sty; *lo = *fl - EL_FL_DOWN; *hi = *fl + EL_FL_UP; return; }   /* greater.h: the floor is known */ if (!ElFloor(p[0], p[2], fl)) *fl = p[1]; const int k = ElRoofAt(p[0], p[2], *fl, 2500.0f); if (k >= 0) { *hi = g_el_roof[k].p[1] - 180.0f; *lo = g_el_roof[k].p[1] - 1500.0f; *fl = (*hi + *lo) / 2; return; } *lo = *fl - EL_FL_DOWN; *hi = *fl + EL_FL_UP; }
// can this queued spawn be placed now? a sample on the right floor within 40 m
static int ElReady(const float p[3]) {
    if (!g_sc_on) return ElNearSample((const float (*)[3])g_trl, g_trl_n, p[0], p[2], p[1], g_trl_pp[0], g_trl_pp[2], 0) >= 0;
    float lo, hi, fl; ElBand(p, &lo, &hi, &fl);
    for (int i = 0; i < g_trl_n; ++i) if (g_trl[i][1] >= lo && g_trl[i][1] <= hi && ScD2(g_trl[i], p) <= 2500.0f * 2500.0f) return 1;
    return 0;
}
// A search runs over some frames (scatter.h ScStep), one spot a frame. g_elj.q = who it is for: his plan, type and group, wherever he stands in the queue by now
static struct { int on, nb, frames; ScJob j; uint32_t chr; int camp; float plan[3], fl; LONG r0; double us, worst; } g_elj; static float g_elj_busy[EL_USED_N + RX_LIST_GUARD + 64][3];
static int g_el_forhome; static uint32_t g_el_homernd;   // his own place is looked for: you do not count, and the dice are his own
static __attribute__((noinline)) int ElPlace(float p[3]) {   // 0 = no good spot yet: the spawn stays in the queue. -1 = still searching: ask again next frame
    const uint64_t pl = PlayerChar();
    ScInstall();
    if (g_el_isle.on && !(g_elj.on && !memcmp(p, g_elj.plan, 12))) g_el_isle.on = 0;   // it was for somebody else
    if (g_el_isle.on) { const int i = ScIsleStep(&g_el_isle, g_sc_fn ? ScGameRay : 0, 24); if (i < 0) return -1; g_elj.on = 0; memcpy(p, g_el_isp, 12); if (!i || (g_pp_st && g_pp_tries >= 8)) return 1; if (g_pp_st) { if (g_el_usedn > 0) --g_el_usedn; return 0; }   /* greater.h: another spot on his own floor, never the one below; where there is no other (a gallery, a landing) this one */ ElRoofAdd(p); if (g_el_usedn > 0) --g_el_usedn;
        static int nl; if (nl++ < 200) Log("SCATTER %.0f %.0f %.0f is a roof, or a place nobody can walk to: ours stand on the ground below it", p[0], p[1], p[2]); return 0; }
    if (!g_sc_on || !pl) { g_elj.on = 0; p[1] = ElSnap(&p[0], &p[2], p[1]); return 1; }
    LARGE_INTEGER qf, q0, q1; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0); const ScRay ray = g_sc_fn ? ScGameRay : 0;
    if (!g_elj.on) { float lo, hi; memset(&g_elj, 0, offsetof(__typeof__(g_elj), j)); g_elj.us = g_elj.worst = 0; memcpy(g_elj.plan, p, 12); ElBand(p, &lo, &hi, &g_elj.fl); const float want[3] = {p[0], g_elj.fl, p[2]}; g_elj.on = 1; g_elj.r0 = g_sc_rays;
        memcpy(g_elj_busy, g_el_used, sizeof g_el_used[0] * (size_t)g_el_usedn); g_elj.nb = g_el_usedn;
        uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
        for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(list[i], pl)) continue; float q[3]; int ok = 1; for (int k = 0; k < 3; ++k) ok &= RxRdF(list[i] + 0x110 + 4 * k, &q[k]); if (ok) memcpy(g_elj_busy[g_elj.nb++], q, 12); }
        if (g_el_forhome) g_elj.nb += PsHomesNear(g_ps_place, p[0], p[2], 3000.0f, g_elj_busy + g_elj.nb, 64);
        const float gap = (g_pp_mode ? g_pp_tries : g_el_plfail) >= 10 ? 150.0f : SC_GAP;   // 5 s without a spot: closer together is fine, on top of each other never
        g_sc_pull = g_el_close ? 1.5f : 0.35f; g_sc_pmin = g_pp_mode ? (g_pp_mode == 1 ? PP_FAR : PP_HID) * g_pp_k : g_el_by ? (g_pp_tries >= 6 ? EL_JOINLEAST : EL_JOINMIN) : g_el_close ? 400.0f : g_el_plfail >= 10 ? SC_PLAYER : EL_FAR_CM;   // a group's: popin.h. The later waves of an ambush: 12 m from you, after 5 s without such a spot 5 m will do
        { float me_[3]; int ok_ = ray && !g_pp_mode; for (int k = 0; k < 3 && ok_; ++k) ok_ = RxRdF(pl + 0x110 + 4 * k, &me_[k]); g_sc_open = ok_ && !ScUnder(ray, me_); }
        if (g_el_forhome) g_sc_pmin = 0;
        g_sc_far = g_pp_mode != 0 || g_el_by;   /* ElJoin: round his plan, by a walk from ground that is known, or he ends up beside you (5 to 16 m until 2027-01-01) */ g_sc_form = 1; ScStart(&g_elj.j, ray, (const float (*)[3])g_trl, g_trl_n, want, gap, lo, hi, g_el_forhome ? g_el_homernd : ElRnd());
        g_sc_far = g_sc_open = g_sc_form = 0; g_sc_pmin = SC_PLAYER; g_sc_pull = 0.35f; }   // graves.h asks for its own spots
    float o[3]; const int nb = g_elj.nb, r = ScStep(&g_elj.j, ray, (const float (*)[3])g_trl, g_trl_n, (const float (*)[3])g_elj_busy, nb, g_trl_pp, 1, o);
    QueryPerformanceCounter(&q1); { const double us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)qf.QuadPart; ++g_elj.frames; g_elj.us += us; if (us > g_elj.worst) g_elj.worst = us; } if (r < 0) return -1;
    const float fl = g_elj.fl, *want = g_elj.j.want; if (!r) g_elj.on = 0;
    if (!r) { if ((g_pp_mode ? g_pp_tries : g_el_plfail++) % 20 == 0 && InterlockedIncrement(&g_sc_nlog) <= 400) Log("SCATTER no free spot near %.0f %.0f on the floor at %.0f (%d samples): waiting", p[0], p[2], fl, g_trl_n); return 0; }
    g_el_plfail = 0; memcpy(p, o, 12);
    float nn = 1e9f; for (int i = 0; i < nb; ++i) { const float d = sqrtf(ScD2(p, g_elj_busy[i])); if (d < nn) nn = d; }
    if (InterlockedIncrement(&g_sc_nlog) <= 400) Log("SCATTER spot %.0f %.0f %.0f: %s, floor %.0f (%+.1f m), %.1f m from the plan, nearest enemy or spawn %.1f m (%ld line tests in %d frames, %.2f ms in all, %.2f ms in one frame)", p[0], p[1], p[2],
        r == 2 ? "tested ground" : "known sample", fl, (p[1] - fl) / 100.0f, sqrtf(ScD2(p, want)) / 100.0f, nn > 1e8f ? -1.0f : nn / 100.0f, (long)(g_sc_rays - g_elj.r0), g_elj.frames, g_elj.us / 1000, g_elj.worst / 1000);
    ElUsed(p);
    if (ray) { ScIsleStart(&g_el_isle, p); memcpy(g_el_isp, p, 12); memcpy(p, g_elj.plan, 12); return -1; }   // is it a roof? The answer comes in the next frames; until then he is known by his plan
    g_elj.on = 0; return 1;
}
// The first wave of an ambush stands IN FRONT of you (user 2026-12-23 20:12). The search above starts from ground somebody has walked on; running into new ground that is all behind you. This
// one walks from you: straight lines into the picture of the camera, tested with the same rules. It asks where you are and look every frame, so it does not matter that you run.
static float g_el_vel[2];   // cm per second, wave_show.h
#define EL_LEAD 0.7f   // s from the order until he stands there for all to see. 0.35 until 2027-01-01, and nothing at all for whoever runs faster than 10 m/s
static float ElCamYaw(uint64_t me) { float y = 0, fx = 0, fz = 0; __try { y = AiCamYaw(); } __except (EXCEPTION_EXECUTE_HANDLER) { y = 0; } if (y != 0) return y; return RxRdF(me + 0x140, &fx) && RxRdF(me + 0x148, &fz) ? atan2f(fx, fz) * 57.2957795f : 0; }
static __attribute__((noinline)) int ElFront(int qi) {   // 1 = p is a good spot, -1 = ask again next frame, 0 = no such spot: the ordinary search
    __typeof__(g_elqa[0])* e = &g_elqa[qi]; const uint64_t pl = PlayerChar(); if (!g_sc_fn || !pl) { e->front = 0; return 0; }
    if (!g_elj.on) { memset(&g_elj, 0, offsetof(__typeof__(g_elj), j)); g_elj.on = 1; memcpy(g_elj.plan, e->p, 12); g_elj.us = g_elj.worst = 0; g_elj.j.t = 0; }
    float c[3]; for (int k = 0; k < 3; ++k) if (!RxRdF(pl + 0x110 + 4 * k, &c[k])) return -1;
    int nb = 0; memcpy(g_elj_busy, g_el_used, sizeof g_el_used[0] * (size_t)g_el_usedn); nb = g_el_usedn;
    { uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD); for (int i = 0; i < n; ++i) { float q[3]; int ok = RxAliveEnemy(list[i], pl); for (int k = 0; k < 3 && ok; ++k) ok = RxRdF(list[i] + 0x110 + 4 * k, &q[k]); if (ok) memcpy(g_elj_busy[nb++], q, 12); } }
    const float yaw = ElCamYaw(pl), v = sqrtf(g_el_vel[0] * g_el_vel[0] + g_el_vel[1] * g_el_vel[1]), lead = v > 1600.0f ? 0 : EL_LEAD;   // where you are when he can be seen
    float o[3]; g_sc_open = !ScUnder(ScGameRay, c); const int r = ScFrontStep(ScGameRay, c, yaw, e->ang, e->dist, g_el_vel[0] * lead, g_el_vel[1] * lead, (const float (*)[3])g_elj_busy, nb, &g_elj.j.t, o); g_sc_open = 0; ++g_elj.frames;
    if (r < 0) return -1; g_elj.on = 0;
    if (!r) { Log("AMBUSH chr %u: no open ground in front of you (%d tries) -> the ordinary search", e->chr, g_elj.j.t); e->front = 0; const float a = (yaw + e->ang) / 57.2957795f; e->p[0] = c[0] + sinf(a) * e->dist; e->p[1] = c[1]; e->p[2] = c[2] + cosf(a) * e->dist; return 0; }
    memcpy(e->p, o, 12); e->yaw = atan2f(c[0] - o[0], c[2] - o[2]) * 57.2957795f; ElUsed(e->p);
    float d = atan2f(o[0] - c[0], o[2] - c[2]) * 57.2957795f - yaw; d = remainderf(d, 360.0f);
    Log("AMBUSH chr %u: %.1f m from you, %.0f degrees off the middle of the picture, you run %.1f m/s (found in %d frames)", e->chr, sqrtf(ScD2(o, c)) / 100.0f, d, v / 100.0f, g_elj.frames); return 1;
}
// a spot the game could not ground: forget every sample within 3 m of it
static void ElForget(float x, float z) { for (int i = 0; i < g_trl_n; ++i) { const float dx = g_trl[i][0] - x, dz = g_trl[i][2] - z; if (dx * dx + dz * dz <= 300.0f * 300.0f) g_trl[i][1] = 1e9f; } }
static int g_el_bases = 1, g_el_basemin = 2, g_el_basemax = 2, g_el_basepct = 100, g_el_basearea = 2, g_el_pockets, g_el_p2 = 30, g_el_p3 = 25, g_el_p4 = 20, g_el_second = 10, g_el_pairsum = 4, g_el_third = 30, g_el_cd = 90000;
static ULONGLONG g_el_cd_until;
static int AbThin(float x, float z);   // ambush.h: an ambush is planned near by: this group gets less
static int SdCruHere(void); static uint64_t SdMix(uint64_t x);   // spawn_seed_game.h, spawn_seed.h
static int AbSolo(float x, float z);   // solo_tick.h: a lone enemy within 30 m is a trap: this group gets nobody
static int g_el_ya = 1, g_el_ha = 1, g_el_ha2 = 100, g_el_ha3 = 100, g_el_ha4 = 100, g_el_hamax = 5, g_el_caster = 50, g_el_any = 50, g_el_sig = 50, g_el_brute = 1, g_el_dlcok, g_el_dlcbad, g_el_ha_ring_n; enum { EL_HA_N = 64 }; static float g_el_ha_p[EL_HA_N][2]; static ULONGLONG g_el_ha_t[EL_HA_N]; static uint8_t g_el_ha_n[EL_HA_N];   // the groups decided in this visit: where, when, how many adds
// one boss per group (user 2026-12-12 20:10): a camp roll and a pocket roll can cover the same group; whichever adds a boss first notes where, the other skips within 40 m
static float g_el_bp[16][2]; static ULONGLONG g_el_bt[16]; static int g_el_bn;
static void ElBossNote(float x, float z, ULONGLONG now) { const int i = g_el_bn++ & 15; g_el_bp[i][0] = x; g_el_bp[i][1] = z; g_el_bt[i] = now; }
static int ElBossNear(float x, float z, ULONGLONG now, ULONGLONG win) { for (int i = 0; i < 16; ++i) if (g_el_bt[i] && now - g_el_bt[i] < win) { const float dx = g_el_bp[i][0] - x, dz = g_el_bp[i][1] - z; if (dx * dx + dz * dz < 4000.0f * 4000.0f) return 1; } return 0; }
// base boss tiering (user 2026-12-05 21:53): EliteBaseMax defaults to 2 now (was 3) - TE2 showed 5 nearby bases each
// adding 1-3 bosses with no tier check landed 8 human bosses on screen at once ("absolute mess"). EliteBaseTier1Pct = how
// often the second base boss is forced to tier 1 when the first is tier 1 (so "2 tier-1 bosses" is the common case).
// EliteBaseCooldownS = after any base queues its bosses, no OTHER base re-rolls for this long, so camps near each other
// (same observed case: camps 198/252/238/255/260 all within the 25-70 m window at once) don't all fire together.
static int g_el_basetier1 = 70, g_el_basecd = 45000; static ULONGLONG g_el_basecd_until;
// ---- recipes: how many of ours came by one, and which were the last ones. Counted when they are sent, over the last 60 to 120 enemies ----
#define EL_NOLD 6
static int g_rc_max = 33, g_rc_theme = 1, g_rc_all, g_rc_sig; static uint8_t g_rc_old[EL_NOLD]; static unsigned g_rc_i;
static int ElRcMay(int n) { return (g_rc_sig + n) * 100 <= g_rc_max * (g_rc_all + n + 6); }   // 6: the first ones of a session are not all by the rules
static void ElRcSent(const PlOut* o) { if (o->n < 1) return; const int rc = o->plan == PL_SIG || o->plan == PL_GARR; g_rc_all += o->n; if (rc) g_rc_sig += o->n; if (g_rc_all >= 120) { g_rc_all /= 2; g_rc_sig /= 2; } if (o->sig && o->n > 1) g_rc_old[g_rc_i++ % EL_NOLD] = (uint8_t)o->sig; }
static int g_el_ninjasq = 50, g_el_ninjasq3 = 35, g_el_nnatw = 1;   // [Spawns] NinjaSquadPct / CasterPct: how likely the plans Ambush / Ritual are among those that fit (Vanguard is 50; 0 = never),
                                                                  // NinjaSquad3Pct (chance the squad is 3 when the group allows 3 adds), NinjaNativeWeight (extra weight of area-native ninja types)
_Static_assert(EL_NCLS == RO_NCLS, "role classes: roles.h and elite_role_gen.h");
static PlNat g_el_lastnat[PL_NATS], g_el_nat[PL_NATS]; static int g_el_lastnn, g_el_nn;   // who the last ElCampLive counted: character, how many, role class; g_el_nat = the same for the group being decided now
static int g_el_minhum = 2, g_el_pminhum = 2, g_el_lasthum, g_el_lastyok;   /* d152: g_el_lastyok = positive yokai (SQF_YOKAI) counted by the last ElCampLive */   // [Spawns] EliteBaseMinHumans / ElitePocketMinHumans (user 2026-12-07): human bosses only where >= N live humans stand; g_el_lasthum = humans counted by the last ElCampLive
// 2026-12-08 (user 11:01: "define human spawn... I'm worried spawns are too small an area"): a spawn = one kElCamp cluster = a greedy 25 m-radius group of
// >= 3 placement records (tools_ce/gen_elites_header.py, centre = mean of its records, coordinates are CENTIMETRES). Its live / human count is every live enemy
// within g_el_countr of that centre. Measured by replicating the generator: 98.5 % of the 756 clusters have every member within 30 m of the centre (70 % within 20 m,
// farthest member median 15.6 m, p90 25.4 m, max 37 m), so the original 30 m is right and stays the default ([Spawns] EliteCountM). (A 45 m trial was based on a
// wrong measurement - mission-wide name stems pulled in other clusters' records - and was reverted the same day.)
// Humans = SQF_HUMAN move-file flag (squad_rules_data_gen.h) of the enemy's resolved move file; enemies we spawned ourselves (pocket adds, reinforcements, bosses)
// are NOT counted: the gate is "2+ humans BEFORE our adds".
static ULONGLONG g_el_see_until; static int g_el_see_r = 4000;
static int g_el_countr = 3000; static float g_el_ppx, g_el_ppz;   // player xz, set each ElTick (probe log only)
// Eternal Rift (= the Hazama hub, mission 0x1AB3, user 2026-12-08: only area with Great Scampuss / Senji Toyo): every spawn rule is off while the player is in its coordinate box
// (all 41 Hazama placements lie in x 23322..31254, z 32334..41162 cm; no other mission has a placement within 80 m of that box).
#define EL_INRIFT(x, z) ((x) > 15300.0f && (x) < 39300.0f && (z) > 24300.0f && (z) < 49100.0f)
static int g_el_yp2 = 100, g_el_yp3 = 100, g_el_yp4 = 100, g_el_yp5 = 100, g_el_ha5 = 100, g_el_yextra = 50, g_el_ybase = 75;   // 2026-12-22 (user: "yokai need a slight buff"): YokaiAddChance2/3/4, YokaiAddExtraPct, YokaiBaseAddsPct
static int g_cr_on, g_jo_stock, g_gr_stock, g_am_state;   // crucible.h, jailer.h, ai_master.h
static int g_el_baseadd = 75, g_el_baseaddmax = 7;   // [Spawns] BaseAddsPct / BaseAddsMax: reinforcements = pct % of the live enemies of a base, own types
static void* g_eamgr;
static int g_bx_on;   // [Spawns] BaseHold: the base's conquest waits for our bosses / reinforcements (hooks the game's group-dead check)
static struct { uint8_t st; int cnt; ULONGLONG lastLive, cntT; } g_elp[EL_NPK];
static int g_el_cur_camp = -1, g_el_cur_hp, g_el_cur_row = -1, g_el_nlog, g_el_cur_add, g_el_cur_ps, g_el_cur_knew; static uint32_t g_el_cur_chr;
static uint32_t g_el_rng = 0x9E3779B9u;
static volatile LONG g_el_n_would, g_el_n_spawned, g_el_n_refused;
static ULONGLONG g_el_t;
static uint32_t ElRnd(void) { g_el_rng ^= g_el_rng << 13; g_el_rng ^= g_el_rng >> 17; g_el_rng ^= g_el_rng << 5; return ElMix(g_el_rng); }
static void ElLog(const char* fmt, ...) { if (g_el_nlog >= 6000) return; ++g_el_nlog; char m[900]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("ELITE %s", m); }
static int ElNBases(void) { int n = 0; for (int i = 0; i < EL_NCAMP; ++i) n += ElAreaOn(i, 0) >= g_el_basearea; return n; }
static uint8_t g_el_area[EL_NCAMP]; static int g_el_areaw = -1;   // ElAreaOn of the map you are on
static void ElAreaMap(int w) { if (w <= 0) return; if (w == g_el_areaw) return; g_el_areaw = w; ElTrailClear(); int n = 0; for (int i = 0; i < EL_NCAMP; ++i) { const int a = ElAreaOn(i, w); g_el_area[i] = (uint8_t)(a > 255 ? 255 : a); n += a >= g_el_basearea; } ElLog("map 0x%X: %d camps belong to an enemy base here", (unsigned)w, n); }
static int ElNField(void) { int n = 0; for (int i = 0; i < EL_N; ++i) n += ElFieldOk(i); return n; }
static int HlFind(int map, float x, float y, float z, float r, float* o); static int HlAt(float x, float y, float z, float r, float* o); static int HlOwner(int owner, float x, float z); static int NwSay(int owner, float x, float z); static int NwNear(int owner, float x, float z); static int NwAt(float x, float z, float r, float o[2][2]);   // new_boss.h
static int GhNb(int owner); static void NbLoadIni(const char* ini); static void NbRefused(void); static int NbClose(const float* p); static int BsInWave(int fight, int wave); static int NbAt(float x, float z); static int NbOwner(int camp); static int NbShare(int owner, int tab); static void NbSay(int i, int n, const char* what); static void NbTrim(int room, int* na, int* nb);   // boss_limit.h
static void ElLoadIni(const char* ini) {
    { char s[1024], bad[64]; GetPrivateProfileStringA("Spawns", "AddBlacklist", BL_DEFAULT, s, sizeof s, ini); const int n = BlSet(s, bad, sizeof bad); Log("BLACKLIST: %s -> %d character(s) are never added", s[0] ? s : "(empty)", n); if (bad[0]) Log("BLACKLIST: no enemy is called \"%s\"", bad); }
    NbLoadIni(ini); g_el_camps = GetPrivateProfileIntA("Spawns", "EliteCamps", 0, ini) != 0;
    g_el_tfChr = DevIniInt("Spawns", "TestForceChr", 0); g_el_tfCamp = DevIniInt("Spawns", "TestForceCamp", -1); if (g_el_tfChr) Log("ELITE TEST OVERRIDE ON: camp %d always spawns chr %d (TestForceChr / TestForceCamp)", g_el_tfCamp, g_el_tfChr);
    g_el_dry = GetPrivateProfileIntA("Spawns", "EliteDryRun", 1, ini) != 0;
    g_el_chance = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChancePct", 30, ini), 0, 100);
    g_el_fit = GetPrivateProfileIntA("Spawns", "AddHpFit", 1, ini) != 0;
    g_el_hp = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteHpPct", 100, ini), 1, 1000);
    g_el_set = GetPrivateProfileIntA("Spawns", "EliteSet", 1, ini) != 0;
    g_el_minrec = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteMinRecords", 3, ini), 1, 20);
    g_el_min = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteMinM", 25, ini), 5, 200) * 100;
    g_el_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteMaxM", 85, ini), 10, 300) * 100; if (g_el_max < g_el_min) g_el_max = g_el_min;
    g_el_reset = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteResetS", 120, ini), 10, 3600) * 1000;
    g_el_bases = GetPrivateProfileIntA("Spawns", "EliteBases", 1, ini) != 0;
    g_el_basemin = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMin", 2, ini), 1, 3); g_el_basemax = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMax", 2, ini), g_el_basemin, 3);
    g_el_basepct = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseChancePct", 100, ini), 0, 100); g_el_basearea = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMinArea", 2, ini), 1, 20);
    g_el_basetier1 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseTier1Pct", 70, ini), 0, 100);
    g_el_basecd = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseCooldownS", 45, ini), 0, 3600) * 1000;
    g_el_countr = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteCountM", 30, ini), 15, 100) * 100;
    g_el_baseadd = g_el_ybase = EcClamp((int)GetPrivateProfileIntA("Spawns", "ReinforcePct", 75, ini), 0, 300); g_el_baseaddmax = EcClamp((int)GetPrivateProfileIntA("Spawns", "ReinforceMax", 6, ini), 0, 7);   // the names before 2026-12-28 (BaseAddsPct ..) are not read any more: an old ini would keep the old numbers
    g_cr_on = GetPrivateProfileIntA("Spawns", "CrucibleAdds", 1, ini) != 0; g_jo_stock = GetPrivateProfileIntA("Spawns", "JailerOni", 0, ini) != 0; g_gr_stock = GetPrivateProfileIntA("Spawns", "CrucibleGrudges", 0, ini) != 0;
    g_bx_on = GetPrivateProfileIntA("Spawns", "BaseHold", 0, ini) != 0; g_hc_on = GetPrivateProfileIntA("Spawns", "HudCount", 1, ini) != 0; g_sc_on = GetPrivateProfileIntA("Spawns", "Scatter", 1, ini) != 0;
    g_el_minhum = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMinHumans", 2, ini), 0, 8); g_el_pminhum = EcClamp((int)GetPrivateProfileIntA("Spawns", "ElitePocketMinHumans", 2, ini), 0, 8);
    g_el_pockets = GetPrivateProfileIntA("Spawns", "ElitePockets", 0, ini) != 0;
    g_el_p2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance2", 30, ini), 0, 100); g_el_p3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance3", 25, ini), 0, 100);
    g_el_p4 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance4", 20, ini), 0, 100); g_el_second = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteSecondPct", 10, ini), 0, 100);
    g_el_pairsum = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteTierSum", 4, ini), 2, 6); g_el_third = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteThirdPct", 30, ini), 0, 100); g_el_cd = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteCooldownS", 90, ini), 0, 3600) * 1000;
    Log("ELITE rules: bases (>= %d ENEMYAREA records) %s: %d-%d bosses at %d%% (tier-1 pair bias %d%%, base cooldown %d s) | pockets %s: group of 2 / 3 / 4+ rolls %d / %d / %d%%, second boss %d%% (tier sum <= %d), cooldown %d s | %d bases, %d host pockets", g_el_basearea,
        g_el_bases ? "ON" : "off", g_el_basemin, g_el_basemax, g_el_basepct, g_el_basetier1, g_el_basecd / 1000, g_el_pockets ? "ON" : "off", g_el_p2, g_el_p3, g_el_p4, g_el_second, g_el_pairsum, g_el_cd / 1000, ElNBases(), EL_NPOCKET);
    g_lw_pct = EcClamp((int)GetPrivateProfileIntA("Spawns", "LateWavePct", 0, ini), 0, 100); g_lw_delay = EcClamp((int)GetPrivateProfileIntA("Spawns", "LateDelayMs", 1500, ini), 0, 20000);
    g_el_ha = GetPrivateProfileIntA("Spawns", "HumanAdds", 1, ini) != 0; g_el_ha2 = g_el_ha3 = g_el_ha4 = g_el_ha5 = g_el_yp2 = g_el_yp3 = g_el_yp4 = g_el_yp5 = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddChancePct", 100, ini), 0, 100);   // every group (2026-12-28 "Adds should be guaranteed"); HumanAddChance2 .. YokaiAddChance5 are not read any more
    g_mr_on = GetPrivateProfileIntA("Spawns", "MissionReloadHold", 1, ini) != 0; g_mr_ms = EcClamp((int)GetPrivateProfileIntA("Spawns", "MissionReloadHoldMs", 6000, ini), 500, 30000);
    g_ps_on = GetPrivateProfileIntA("Spawns", "PersistSpawns", 0, ini) != 0; Log("PERSIST spawns during the session: %s", g_ps_on ? "ON (every group keeps what it got until the game is closed)" : "off (groups roll again after a rest, death or warp)");
    g_el_carnage = GetPrivateProfileIntA("Spawns", "AddsInCarnage", 0, ini) != 0; g_el_caster = EcClamp((int)GetPrivateProfileIntA("Spawns", "CasterPct", 50, ini), 0, 100); g_el_any = EcClamp((int)GetPrivateProfileIntA("Spawns", "AnywherePct", 50, ini), 0, 100);
    g_rc_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "RecipeMaxPct", 33, ini), 0, 100); g_rc_theme = GetPrivateProfileIntA("Spawns", "ThemedBases", 1, ini) != 0; g_el_sig = EcClamp((int)GetPrivateProfileIntA("Spawns", "SignaturePct", 50, ini), 0, 100); g_el_brute = GetPrivateProfileIntA("Spawns", "BruteAdds", 1, ini) != 0;
    Log("ELITE plans: every add event answers what the group lacks (spawn_plan.h); %d%% of the picks from the whole game with both DLCs, the rest from the area; signature groups %d%%, brutes %s", g_el_any, g_el_sig, g_el_brute ? "ON" : "off");
    g_el_yextra = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddExtraPct", 50, ini), 0, 100);
    Log("ELITE yokai adds: group of 1-2 / 3 / 4 / 5+ rolls %d / %d / %d / %d%%, one more add %d%% of the time (groups of 2+), yokai bases reinforce with %d%%", g_el_yp2, g_el_yp3, g_el_yp4, g_el_yp5, g_el_yextra, g_el_ybase);
    g_el_ya = GetPrivateProfileIntA("Spawns", "YokaiAdds", 1, ini) != 0; g_el_ninjasq = EcClamp((int)GetPrivateProfileIntA("Spawns", "NinjaSquadPct", 50, ini), 0, 100); g_el_ninjasq3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "NinjaSquad3Pct", 35, ini), 0, 100); g_el_nnatw = EcClamp((int)GetPrivateProfileIntA("Spawns", "NinjaNativeWeight", 1, ini), 1, 10); g_el_hamax = EcClamp((int)GetPrivateProfileIntA("Spawns", "AddMax", 5, ini), 1, 7);
    Log("ELITE human adds: %s, group of 1-2 / 3 / 4 / 5+ rolls %d / %d / %d / %d%%, 2-%d adds by plan", g_el_ha ? "ON" : "off", g_el_ha2, g_el_ha3, g_el_ha4, g_el_ha5, g_el_hamax);
    Log("ELITE plan weights: Ambush %d (2 ninjas, 3 in %d%% where the group allows 3, never one; recent ninja types weigh 1/4, those of the area x%d), Ritual %d, Vanguard 50", g_el_ninjasq, g_el_ninjasq3, g_el_nnatw, g_el_caster);
    g_el_rng ^= (uint32_t)GetTickCount() * 2654435761u; GvLoadIni(ini);
    Log("ELITE ini: EliteCamps %d, DryRun %d, chance %d%%, HP %d%%, set %s, camps >= %d records, window %d-%d m, count radius %d m, reset %d s | roster %d (%d field), %d camps%s", g_el_camps, g_el_dry,
        g_el_chance, g_el_hp, g_el_set ? "all" : "field", g_el_minrec, g_el_min / 100, g_el_max / 100, g_el_countr / 100, g_el_reset / 1000, EL_N, ElNField(), EL_NCAMP,
        g_el_camps ? (g_el_dry ? " - DRY RUN: logs only" : " - SPAWNING") : " - off");
}
// HP scale: [[actor+0x3A0]+0x58] current, [+0x50] max (ActorHp). Applied once the actor exists; max and current set to max * pct / 100.
static __attribute__((noinline)) int ElScaleHp(uint64_t a, int pct, uint64_t* before, uint64_t* after) {
    uint64_t h = 0, cur = 0, mx = 0; *before = *after = 0;
    __try {
        if (!Rd64(a + 0x3A0, &h) || !h || !Rd64(h + 0x58, &cur) || !Rd64(h + 0x50, &mx) || !mx) return 0;
        *before = mx; if (pct == 100) { *after = mx; return 1; }
        const uint64_t nm = (uint64_t)ElHpMax(mx, pct);
        *(volatile uint64_t*)(h + 0x50) = nm; *(volatile uint64_t*)(h + 0x58) = nm; *after = nm; return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void ElQueueHp(uint32_t h, int pct, int row) {
    for (int i = 0; i < 8; ++i) if (!g_ehp[i].h) { g_ehp[i].h = h; g_ehp[i].pct = pct; g_ehp[i].t0 = GetTickCount(); g_ehp[i].row = row; return; }
    ElLog("HP scale queue full, handle 0x%X keeps its stock HP", h);
}
static void ElHpTick(void) {
    for (int i = 0; i < 8; ++i) {
        if (!g_ehp[i].h) continue;
        const uint64_t a = ActorByHandle(g_ehp[i].h); uint64_t b = 0, f = 0;
        if (a && ElScaleHp(a, g_ehp[i].pct, &b, &f)) { ElLog("%s 0x%X: HP %llu -> %llu (%d%%)", g_ehp[i].row >= 0 ? kEl[g_ehp[i].row].name : "character", g_ehp[i].h, b, f, g_ehp[i].pct); g_ehp[i].h = 0; }
        else if (GetTickCount() - g_ehp[i].t0 > 5000) { ElLog("HP scale for 0x%X gave up (actor %s)", g_ehp[i].h, a ? "has no readable HP" : "never appeared"); g_ehp[i].h = 0; }
    }
}
// told the result of a plain spawn (handle 0 = refused), for any spawn that has a pending elite HP scale
static void ElSpawned(uint32_t h, int hpPct, int row) { DaRegBoss(h); if (row >= 0) DaRegEvFile(h, kEl[row].name); if (h && hpPct && hpPct != 100) ElQueueHp(h, hpPct, row); }   // every elite = a boss for the deflect read (deflect_ai.h)
// ---- conquest hold (user 2026-12-05: bases with extra bosses / reinforcements must not be "cleared" while those still live) ----
// The base conquest is the mission script waiting on the game's own group-dead check +2BE394(groupId) (FINDINGS "2026-12-05 base trigger"): it answers 1 when no
// registered placement of that script group is alive. Our spawned bosses / reinforcements are not placements, so they never count. BaseHold wraps the check:
// when the game says "dead" and one of OUR extras tagged with that group id is alive, it answers 0 instead. The group id is learned from the live base members
// (ids in the 5 slots at [actor+0xF8]+0x24 that are local to the base: >= 2 members near the centre and hardly anyone else carries them). Default OFF; logs every step.
#define BX_N 8
#define BX_H 20
static struct { uint32_t gid[3], area; int camp, n; uint32_t h[BX_H]; volatile LONG alive; ULONGLONG t; } g_bx[BX_N];   // area: the base's own area id (hud_count.h HcAreaAt, the id its conquest is called with), 0 = not known yet
static volatile LONG g_bx_n_held, g_bx_hooked; static ULONGLONG g_bx_t;
static int g_bxra_nlog;   // TODO C2 HUD-counter research (user 2026-12-07 22:5x, POSTSCRIPT_camp_adds_and_counter.md step 1): log every +2BE394 caller's return address so a HUD-reading caller can be spotted by correlating BXPROBE lines against the on-screen N/N at a fresh (unthinned) base
static uint8_t (*o_bx_dead)(uint32_t gid);
// 2026-12-07 (TE4 retest 14:22): every registry actor reads group slots [chr+0xF8]+0x24 as EMPTY (campwatch prints 'groups -' for all 218 lines),
// so the id could never be guessed from actors (BxFindGroups finds 0 candidates, always). New approach: LEARN the conquest group from the game's own
// queries. Every gid passed to +2BE394 is tracked (g_bxq): result 0 = placements still alive, a 0 -> 1 flip = that group just died. If a flip
// happens while some base's extras are alive, the answer is forced back to 0 and that gid stays held until the extras are all dead. Logged by BxTick.
#define BXQ_N 96
static struct { uint32_t gid; uint8_t last, held, pend, lr; uint32_t lc; } g_bxq[BXQ_N]; static volatile LONG g_bxq_n;
// 2026-12-22: a conquest waits only for the extras of ITS base. Before, one of ours alive in the next base (or any script group that died meanwhile) was held as well.
// area 0 = "a script group died": that check never decides a base (THB1), so it only waits while a base's area is unknown
static int BxAlive(uint32_t area) { for (int i = 0; i < BX_N; ++i) if (g_bx[i].alive && (!g_bx[i].area || (area && g_bx[i].area == area))) return 1; return 0; }
static uint8_t h_bx_dead(uint32_t gid) {
    uint8_t r = o_bx_dead(gid);
    if (!g_bx_on || gid <= 1) return r;
    int k = -1; const int n = (int)g_bxq_n;
    for (int j = 0; j < n; ++j) if (g_bxq[j].gid == gid) { k = j; break; }
    if (k < 0 && n < BXQ_N) { k = n; g_bxq[k].gid = gid; g_bxq[k].last = r; g_bxq[k].held = 0; g_bxq[k].pend = 1; InterlockedExchange(&g_bxq_n, n + 1); }
    if (k < 0) return r;
    // 2026-12-08 (TODO C2 blocker): the old probe logged EVERY query and burned its 4000-line cap in ~35 s (the game polls these gids continuously), so
    // the capture test (THC1) got nothing. Now a line is written only when a gid's (result, caller) pair CHANGES (first sight, 0 <-> 1 flips, a new caller),
    // cap 20000 - a base kill / HUD change shows up as a line, the polling does not.
    { const uint32_t cl = (uint32_t)((uintptr_t)__builtin_return_address(0) - B);
      if (g_bxq[k].lc != cl || g_bxq[k].lr != r) { g_bxq[k].lc = cl; g_bxq[k].lr = r; if (g_bxra_nlog < 20000) { ++g_bxra_nlog; Log("BXPROBE group-dead query: gid=%u result=%u caller=+%X (logged on change only)", gid, r, cl); } } }
    if (g_bxq[k].held) { if (BxAlive(0)) { InterlockedIncrement(&g_bx_n_held); return 0; } g_bxq[k].held = 0; g_bxq[k].pend = 2; return r; }
    if (r && !g_bxq[k].last && BxAlive(0)) { g_bxq[k].held = 1; g_bxq[k].last = 1; g_bxq[k].pend = 3; InterlockedIncrement(&g_bx_n_held); return 0; }
    g_bxq[k].last = r; return r;
}
// 2026-12-08 THB1 FAIL: the base cleared with an add alive and h_bx_dead never saw a flip (only gids 301/501/506/508, always 0). So the base clear is not that check.
// Second hook on the EnemyArea clear-flag read +30A760(mgr, areaId) (= script EnemyArea::IsClearEnemyArea): same learn-the-flip logic. A 0 -> 1 flip of an area
// while any base's extras live is forced back to 0 and held until the extras are dead. Logged as EAPROBE (change only).
#define BXE_N 192
static struct { uint32_t id; uint8_t last, held, pend; uint32_t lc; } g_bxe[BXE_N]; static volatile LONG g_bxe_n, g_bxe_hooked; static int g_bxe_nlog;
static uint8_t (*o_ea_clear)(void* mgr, uint32_t id);
static uint32_t g_eac[48]; static int g_eac_n;
static uint8_t h_ea_clear(void* mgr, uint32_t id) {
    uint8_t r = o_ea_clear(mgr, id); g_eamgr = mgr;
    if (!g_bx_on) return r;
    int k = -1; const int n = (int)g_bxe_n;
    for (int j = 0; j < n; ++j) if (g_bxe[j].id == id) { k = j; break; }
    if (k < 0 && n < BXE_N) { k = n; g_bxe[k].id = id; g_bxe[k].last = r; g_bxe[k].held = 0; g_bxe[k].pend = 1; g_bxe[k].lc = 0xFFFFFFFFu; InterlockedExchange(&g_bxe_n, n + 1); }
    if (k < 0) return r;
    { const uint32_t cl = (uint32_t)((uintptr_t)__builtin_return_address(0) - B);
      if (g_bxe[k].lc != r) { g_bxe[k].lc = r; if (g_bxe_nlog < 600) { ++g_bxe_nlog; Log("EAPROBE area %u result %u (caller +%X)", id, r, cl); } }
      int seen = 0; for (int q = 0; q < g_eac_n; ++q) if (g_eac[q] == cl) { seen = 1; break; } if (!seen && g_eac_n < 48) { g_eac[g_eac_n++] = cl; Log("EAPROBE caller +%X reads areas (first seen on area %u)", cl, id); }
    }
    if (g_bxe[k].held) { if (BxAlive(id)) { InterlockedIncrement(&g_bx_n_held); return 0; } g_bxe[k].held = 0; g_bxe[k].pend = 2; return r; }
    if (r && !g_bxe[k].last && BxAlive(id)) { g_bxe[k].held = 1; g_bxe[k].last = 1; g_bxe[k].pend = 3; InterlockedIncrement(&g_bx_n_held); return 0; }
    g_bxe[k].last = r; return r;
}
// 2026-12-08 THB1 run 3 (EAWATCH): the flag writer +217D244 is called from +1C24E54(areaId) = the "area conquered" handler (flag + conquest sounds / UI), reached via
// +1A650BE <- +2A2472 <- +2A2930 <- +2A236B. Veto it: while any base's extras live, a conquer of a not-yet-clear area is swallowed and remembered; once the extras are dead
// the game's own retry (if it has one) or our deferred call performs it. Logged as AREADONE.
// 2026-12-08: an extra counts as alive only if the AI-alive test holds AND its HP is not 0 (a killed add can keep [chr+0xAB84] == -1 and its brain for a while).
static int BxExtraAlive(uint64_t a, uint64_t pl) {
    if (!a || !RxAliveEnemy(a, pl)) return 0;
    uint64_t hc = 0, hm = 0; if (ActorHp(a, &hc, &hm) && hm && (int64_t)hc <= 0) return 0;
    return 1;
}
// the waiting conquests: put in by the game's script thread, taken out by our step. One that finds no room is never held (until 2026-12-25 it was lost: that base could not be conquered any more)
static void (*o_area_done)(uint32_t id); static uint32_t g_adp_id[8]; static volatile int g_adp_n; static SRWLOCK g_adp_lk = SRWLOCK_INIT;
static int BxPendPut(uint32_t id) { int ok = 0; AcquireSRWLockExclusive(&g_adp_lk); for (int q = 0; q < g_adp_n; ++q) ok |= g_adp_id[q] == id; if (!ok && g_adp_n < 8) { g_adp_id[g_adp_n] = id; ++g_adp_n; ok = 1; } ReleaseSRWLockExclusive(&g_adp_lk); return ok; }
static void BxPendDrop(uint32_t id) { AcquireSRWLockExclusive(&g_adp_lk); int w = 0; for (int q = 0; q < g_adp_n; ++q) if (g_adp_id[q] != id) g_adp_id[w++] = g_adp_id[q]; g_adp_n = w; ReleaseSRWLockExclusive(&g_adp_lk); }
static int BxPendGet(uint32_t out[8]) { AcquireSRWLockExclusive(&g_adp_lk); const int n = g_adp_n; memcpy(out, g_adp_id, sizeof g_adp_id); ReleaseSRWLockExclusive(&g_adp_lk); return n; }
static ULONGLONG g_adp_rel, g_adp_t0; static volatile LONG g_adp_cnt;
// Is a base really won? (a tester, 2026-12-30 23:28: "He rested and the base capture trigger went, base was still full".) The game says it once, when the last of its own falls; while ours live we keep it for later. He rests or dies: ours are gone
// ("all dead"), the game's own are back - and the kept conquest was carried out on a full base. Now a rest, a death or a load throws it away when somebody of ours still lived, and before it is carried out the game's own count is asked.
static uint8_t g_adp_sure[8]; static uint32_t g_adp_sid[8];   // for whom that count said "all" when the conquest was kept: only then it can say no later
static int BxCount(uint32_t id, uint32_t* k, uint32_t* t);   // hud_count.h
static void BxPendSeen(const uint32_t* id, int n) { for (int i = 0; i < n; ++i) { int s = -1, f = 0; for (int j = 0; j < 8; ++j) { if (g_adp_sid[j] == id[i]) s = j; if (!g_adp_sid[j]) f = j; } if (s >= 0) continue; uint32_t k = 0, t = 0; const int ok = BxCount(id[i], &k, &t); g_adp_sid[f] = id[i]; g_adp_sure[f] = ok && t && k >= t; } }
static int BxPendWon(uint32_t id) { uint32_t k = 0, t = 0; int sure = 0; for (int j = 0; j < 8; ++j) if (g_adp_sid[j] == id) { sure = g_adp_sure[j]; g_adp_sid[j] = 0; } if (!BxCount(id, &k, &t) || BxWonBy(sure, k, t)) return 1; Log("AREADONE area %u is not won: %u of the game's %u are dead, the others are back", id, k, t); return 0; }
static void h_area_done(uint32_t id) {
    if (g_bx_on && g_eamgr && BxAlive(id) && !o_ea_clear(g_eamgr, id) && BxPendPut(id)) {
        if (InterlockedIncrement(&g_adp_cnt) <= 40) Log("AREADONE vetoed conquer of area %u (our extras alive; %d pending)", id, g_adp_n);
        InterlockedIncrement(&g_bx_n_held); return;
    }
    o_area_done(id);
}
static void BxInstallAd(void) {
    static const uint8_t pro[5] = {0x48,0x89,0x5C,0x24,0x08}; const uint32_t f = Grva(0x1C24E54);
    AI_HOOK(o_area_done, f ? B + f : 0, pro, 5, h_area_done, "ELITE BaseHold area conquest (1C24E54)");
}
static void ElQDrop(int owner); static int SnAsleep(uint64_t c);   // base_tick.h
static void BxReleaseAd(void) {   // called from BxTick: extras all dead -> let the pending conquests happen
    if (!g_adp_n) { g_adp_t0 = 0; memset(g_adp_sid, 0, sizeof g_adp_sid); return; }
    const ULONGLONG now0 = GetTickCount64(); if (!g_adp_t0) g_adp_t0 = now0;
    uint32_t pend[8]; const int np = BxPendGet(pend); BxPendSeen(pend, np); int wait = 0; for (int q = 0; q < np; ++q) wait += BxAlive(pend[q]);
    if (wait == np) { g_adp_rel = 0;
        // 2026-12-08 THB1 run 4: the conquer was vetoed but 'alive' stayed 1 for minutes although the user killed every add. Log every extra's state, and fail safe:
        // after 120 s of waiting with no live extra within 80 m of the player, release (an add stuck / out of reach must not block the base forever).
        static ULONGLONG lt; const uint64_t pl = PlayerChar(); int near_ = 0;
        const int dolog = now0 - lt >= 5000; if (dolog) lt = now0;
        for (int i = 0; i < BX_N; ++i) for (int k = 0; k < g_bx[i].n; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); uint64_t hc_ = 0, hm_ = 0; if (a) ActorHp(a, &hc_, &hm_); const int al = a && BxExtraAlive(a, pl); float xyz[4] = {0,0,0,0}, pp[4] = {0,0,0,0};
            if (a) memcpy(xyz, (void*)(a + 0x110), 16); if (pl) memcpy(pp, (void*)(pl + 0x110), 16); const float dx = xyz[0] - pp[0], dz = xyz[2] - pp[2]; const int dist = (int)(sqrtf(dx * dx + dz * dz) / 100.0f);
            if (al && dist <= 80) near_ = 1;
            if (dolog) ElLog("AREADONE waiting: camp %d extra %u actor %p alive %d (ai-alive %d, hp %llu/%llu) at %.0f %.0f %.0f (%d m from you)", g_bx[i].camp - 1, g_bx[i].h[k], (void*)a, al, (int)(a && RxAliveEnemy(a, pl)), (unsigned long long)hc_, (unsigned long long)hm_, xyz[0], xyz[1], xyz[2], dist); }
        { static ULONGLONG lw; if (now0 - lw >= 2000) { lw = now0; float pp[4]; if (pl && PlayerPos(pp)) for (int i = 0; i < BX_N; ++i) for (int k = 0; k < g_bx[i].n; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); float x, z; if (a && BxExtraAlive(a, pl) && RxAwareRead(a) != 1 && !SnAsleep(a) && RxRdF(a + 0x110, &x) && RxRdF(a + 0x118, &z) && hypotf(x - pp[0], z - pp[2]) < 6000.0f) RxWake(a); } } }   // only ours are left: they come to you, nobody has to look for them (2026-12-28)
        if ((!near_ && now0 - g_adp_t0 > 30000) || now0 - g_adp_t0 > 600000) { ElLog("AREADONE fail-safe: %s: releasing the veto", near_ ? "10 minutes waiting" : "30 s waiting, no live extra within 80 m of you"); for (int i = 0; i < BX_N; ++i) { if (g_bx[i].camp) ElQDrop(g_bx[i].camp - 1); g_bx[i].alive = 0; g_bx[i].n = 0; } HcDropLive(); }   /* who still waits for a place stays away: he would hold it again */
        else return; }
    if (AiLoading()) { g_adp_rel = 0; return; }   // 2026-12-12: never perform the held conquer while a load cover (rest / death / warp) is up; the 1.5 s timer restarts after it drops
    const ULONGLONG now = GetTickCount64(); if (!g_adp_rel) { g_adp_rel = now; return; }
    if (now - g_adp_rel < 1500) return;   // give the game's own retry a moment first
    for (int q = 0; q < np; ++q) { const uint32_t id = pend[q]; if (BxAlive(id)) continue;   // another base, its extras still live
        BxPendDrop(id); if (!BxPendWon(id)) continue; if (g_eamgr && !o_ea_clear(g_eamgr, id)) { Log("AREADONE extras dead: performing the held conquer of area %u now", id); o_area_done(id); } else Log("AREADONE extras dead: area %u already conquered by the game's own retry", id); }
    g_adp_rel = 0;
}
static void BxInstallEa(void) {
    if (g_bxe_hooked) return;
    static const uint8_t pro[15] = {0x89,0x54,0x24,0x10,0x48,0x83,0xEC,0x28,0x4C,0x8B,0x51,0x08,0x4C,0x8B,0xD9}; const uint32_t f = Grva(0x30A760);
    const int ok = AI_HOOK(o_ea_clear, f ? B + f : 0, pro, 8, h_ea_clear, "ELITE BaseHold area clear (30A760)");
    InterlockedExchange(&g_bxe_hooked, ok ? 1 : -1); if (ok) BxInstallAd();
}
static void BxInstall(void) {
    if (g_bx_hooked) return;
    static const uint8_t pro[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20}; const uint32_t f = Grva(0x2BE394);
    const int ok = AI_HOOK(o_bx_dead, f ? B + f : 0, pro, 5, h_bx_dead, "ELITE BaseHold group dead (2BE394)");
    InterlockedExchange(&g_bx_hooked, ok ? 1 : -1); if (ok) BxInstallEa();
}
// group ids of the live registered enemies: near = within radius of (cx, cz). out: up to 3 ids that are local to the base.
static __attribute__((noinline)) int BxFindGroups(float cx, float cz, float radius, uint32_t* out) {
    enum { CAP = 64 }; uint32_t ids[CAP]; int near_[CAP], all_[CAP], n = 0, nm = 0; memset(near_, 0, sizeof near_); memset(all_, 0, sizeof all_);
    const uint64_t me = PlayerChar();
    __try {
        uint64_t cm = 0, c0 = 0; Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
        uint64_t* reg = *(uint64_t**)(c0 + 0x48); if (!reg) return 0;
        const uint64_t arr = reg[0], cnt = reg[1];
        for (uint64_t i = 0; i < cnt; ++i) {
            const uint32_t id = *(uint32_t*)(arr + i * 16); const uint64_t w = *(uint64_t*)(arr + i * 16 + 8); uint64_t live = 0, go = 0;
            if (id <= 1 || id >= 0x10000000 || !w || !Rd64(w, &live) || !live || live == me || !Rd64(live + 0xF8, &go) || !go) continue;
            float xyz[4]; memcpy(xyz, (void*)(live + 0x110), 16); const float dx = xyz[0] - cx, dz = xyz[2] - cz; const int isNear = dx * dx + dz * dz <= radius * radius; nm += isNear;
            for (int k = 0; k < 5; ++k) {
                const uint32_t g = *(uint32_t*)(go + 0x24 + 4 * k); if (!g || g == 0xFFFFFFFFu) continue;
                int j = 0; while (j < n && ids[j] != g) ++j;
                if (j == n) { if (n >= CAP) continue; ids[n++] = g; }
                ++all_[j]; near_[j] += isNear;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    int k = 0;
    for (int j = 0; j < n; ++j) {
        const int local = near_[j] >= 2 && all_[j] <= near_[j] + 2;
        if (g_bx_on || g_el_nlog < 400) ElLog("base group candidate id %u: %d members near (of %d), %d registry-wide%s", ids[j], near_[j], nm, all_[j], local ? " -> LOCAL, held" : "");
        if (local && k < 3) out[k++] = ids[j];
    }
    return k;
}
static int BxSlot(int camp, ULONGLONG now) {
    int best = 0; for (int i = 0; i < BX_N; ++i) { if (g_bx[i].camp == camp + 1) { g_bx[i].t = now; return i; } if (g_bx[i].t < g_bx[best].t) best = i; }
    memset(&g_bx[best], 0, sizeof g_bx[best]); g_bx[best].camp = camp + 1; g_bx[best].t = now; return best;
}
static void BxRegister(int camp, float cx, float cz) {   // a base visit starts: learn its group ids (once per slot)
    if (!g_bx_on || camp < 0 || camp >= EL_NCAMP) return;
    BxInstall(); const int i = BxSlot(camp, GetTickCount64()); const uint64_t pl = PlayerChar(); int w = 0;
    for (int k = 0; k < g_bx[i].n; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); if (a && BxExtraAlive(a, pl)) g_bx[i].h[w++] = g_bx[i].h[k]; }   // walked away and back without a load: who still lives still belongs to the base (2026-12-22)
    g_bx[i].n = w; g_bx[i].alive = w > 0; if (!g_bx[i].area) g_bx[i].area = HcAreaAt((float)kElCamp[camp].cx, (float)kElCamp[camp].cz);   /* once known it stays: a camp never changes its base, the enemy next to it may be another base's (2026-12-31) */
    uint32_t ids[3] = {0, 0, 0}; const int k = BxFindGroups(cx, cz, 3000.0f, ids); for (int j = 0; j < 3; ++j) g_bx[i].gid[j] = j < k ? ids[j] : 0;
    ElLog("BaseHold: camp %d -> area %u, %d of ours still there, %d local group id(s) %u %u %u", camp, g_bx[i].area, w, k, g_bx[i].gid[0], g_bx[i].gid[1], g_bx[i].gid[2]);
}
static void BxAdd(int camp, uint32_t h) {
    if (!g_bx_on || !h || camp < 0 || camp >= EL_NCAMP) return;
    for (int i = 0; i < BX_N; ++i) for (int k = 0; k < g_bx[i].n; ++k) if (g_bx[i].h[k] == h) { g_bx[i].h[k--] = g_bx[i].h[--g_bx[i].n]; }   // a reused handle belongs to this base now, not to the one it was cleared for
    for (int i = 0; i < BX_N; ++i) if (g_bx[i].camp == camp + 1) { if (g_bx[i].n < BX_H) g_bx[i].h[g_bx[i].n++] = h; g_bx[i].alive = 1; HcAddRaw(h, camp, g_bx[i].area ? g_bx[i].area : HcAreaAt((float)kElCamp[camp].cx, (float)kElCamp[camp].cz), GetTickCount64()); return; }
}
static __attribute__((noinline)) int BxCount(uint32_t id, uint32_t* k, uint32_t* t) { uint32_t o[4] = {0, 0, 0, 0}; if (!g_hc_ok || !o_hc_pair || !id) return 0; __try { const uint32_t* r = o_hc_pair(o, id); if (!r) return 0; *k = r[0]; *t = r[1]; return *t > 0 && *t < 1000 && *k <= *t; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static uint32_t HcCampArea(int camp) { for (int i = 0; i < BX_N; ++i) if (camp >= 0 && g_bx[i].camp == camp + 1) return g_bx[i].area; return 0; }
static int HcPending(uint32_t area) { int n = 0; if (!area) return 0; for (int q = 0; q < g_elq_n + (g_el_cur_camp >= 0); ++q) n += HcCampArea(q < g_elq_n ? g_elqa[q].camp : g_el_cur_camp) == area; return n; }
// the base he belongs to: ours by their camp, the game's own by their placement
static uint32_t SnAreaOf(uint64_t c, uint32_t h) { for (int i = 0; i < HC_N; ++i) if (g_hc[i].h == h && g_hc[i].st <= HC_ALIVE) return g_hc[i].area ? g_hc[i].area : HcCampArea(g_hc[i].camp);
    uint64_t r = 0; uint32_t id = 0; uint16_t a = 0; return Rd64(c + 0xF8, &r) && r && RxRd32(r, &id) && id == h && RxRd16(r + 0x18, &a) ? a : 0; }
// log only: how many of a base know about you, and how fast it went (user 2026-12-30 22:59: "the entire base of 21 aggros as soon as we enter"). A line for every new most, up to 60 m from you; ours = how many of them we brought
static void HcKnow(uint32_t area, uint64_t pl, ULONGLONG now) {
    static ULONGLONG t, first; static uint32_t was; static int most; if (now - t < 500) return; t = now; if (area != was) { was = area; most = 0; first = 0; } if (!area) return;
    uint64_t l[RX_LIST_GUARD]; const int n = RxNear(l, RX_LIST_GUARD, pl, 6000); int all = 0, know = 0, ours = 0; float far_ = 0, pp[4]; if (!PlayerPos(pp)) return;
    for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(l[i], pl)) continue; ++all; if (RxAwareRead(l[i]) != 1) continue; ++know; uint32_t h = 0; RxRd32(l[i] + 4, &h); for (int k = 0; k < HC_N; ++k) if (h && g_hc[k].h == h) { ++ours; break; }
        float x, z; if (RxRdF(l[i] + 0x110, &x) && RxRdF(l[i] + 0x118, &z)) { const float d = hypotf(x - pp[0], z - pp[2]) / 100.0f; if (d > far_) far_ = d; } }
    if (!know) { most = 0; first = 0; return; } if (!first) first = now; if (know <= most) return; most = know; HCLOG("BASE area %u: %d of %d know about you after %.1f s (%d of them ours), the farthest %.0f m away", area, know, all, (double)(now - first) / 1000.0, ours, far_); }
static int HcBack(uint32_t h);
static void HcTick(void) {   // every 150 ms: follow our base spawns; the label is refreshed at once for a kill, and 600 ms after the last new spawn
    static ULONGLONG last, chg; const ULONGLONG now = GetTickCount64(); if (g_hc_ok && AiLoading()) { HcClear(); return; }   // rest / death / warp: the natives come back, ours are gone. Seen in its first frame, a load can be short
    if (now - last < 150) return; last = now;
    if (g_bx_on && PlayerChar()) HcInstall();   // once, in the world: before the first label is built
    if (!g_hc_ok) return;
    const uint64_t pl = PlayerChar(); if (!pl) return;
    for (int i = 0; i < HC_N; ++i) { HcSpawn* s = &g_hc[i]; if (!s->h || s->st == HC_DEAD || s->st == HC_GONE) continue;
        const uint64_t a = ActorByHandle(s->h); const int al = a && BxExtraAlive(a, pl), dead = a && !al && RxDead(a); float p[3] = {0, 0, 0}, pp[4] = {0, 0, 0, 0}, d = 999; if (a && RxRdF(a + 0x110, &p[0]) && RxRdF(a + 0x114, &p[1]) && RxRdF(a + 0x118, &p[2]) && PlayerPos(pp)) d = hypotf(p[0] - pp[0], p[2] - pp[2]) / 100.0f;
        if (al) { s->odd = 0; if (s->st == HC_NEW) s->y0 = p[1]; if (!s->knows) s->knows = RxAwareRead(a) == 1; } else if (a && !dead && !s->odd) s->odd = now;
        const int yours = HcYours(s->knows, d, (s->y0 - p[1]) / 100.0f), ns = HcNext(s->st, a != 0, al, dead, yours, s->odd ? now - s->odd : 0, now - s->t0);
        if (dead && !yours && s->st == HC_ALIVE) HCLOG("HUDCOUNT spawn 0x%X (camp %d) died without you at %.0f %.0f %.0f, %.0f m from you, %.1f m below his place", s->h, s->camp, p[0], p[1], p[2], d, (s->y0 - p[1]) / 100.0f);
        if (!s->area && ns == HC_ALIVE && !(s->area = HcCampArea(s->camp))) s->area = HcAreaAt((float)kElCamp[s->camp].cx, (float)kElCamp[s->camp].cz);
        if (ns == s->st) continue;
        if (ns == HC_ALIVE) chg = now;
        HCLOG("HUDCOUNT spawn 0x%X (camp %d, area %u): %s", s->h, s->camp, s->area, ns == HC_ALIVE ? "in" : ns == HC_DEAD ? "killed" : "gone, not by you"); s->st = (uint8_t)ns; if (ns == HC_GONE && (!a || dead)) HcBack(s->h); }
    HcKnow(g_hc_sa, pl, now); if (!g_hc_sa) return; int k, t; HcSum(g_hc_sa, &k, &t);
    // who was still to come and never found a place, or came: the label counted him in, so it is asked for again (2026-12-28; it stood at 6/8 for good)
    static int pw; static ULONGLONG pt; const int pe = HcPending(g_hc_sa); if (pe != pw) { pw = pe; pt = now; }
    if ((k != g_hc_sk) || (t != g_hc_st && now - chg >= 600) || (pe != g_hc_sp && now - pt >= 600)) InterlockedExchange(&g_hc_want, (LONG)g_hc_sa);   // done by the game's own area update (hud_count.h)
}
#define EL_LEFT_CM 15000.0f   // this far from a spot you have left its group
static void BxForget(void) { for (int i = 0; i < BX_N; ++i) { g_bx[i].n = 0; InterlockedExchange(&g_bx[i].alive, 0); } }   // rest, load: they are gone, and a handle comes back for somebody else (20:03:04: a ninja of a wave fight held the base of camp 251)
static void BxLost(const char* why) { uint32_t p[8]; const int n = g_adp_n ? BxPendGet(p) : 0; for (int i = 0; i < n; ++i) if (BxAlive(p[i])) { BxPendDrop(p[i]); for (int j = 0; j < 8; ++j) if (g_adp_sid[j] == p[i]) g_adp_sid[j] = 0; Log("AREADONE the kept conquest of area %u is thrown away: %s, and some of ours still lived", p[i], why); } }
static void BxTick(void) {   // every 500 ms: is any extra of a tracked base still alive?
    if (GetTickCount64() - g_bx_t < 500) return; g_bx_t = GetTickCount64();
    if (!g_bx_on) { if (g_adp_n) { for (int i = 0; i < BX_N; ++i) { g_bx[i].alive = 0; g_bx[i].n = 0; } HcDropLive(); BxReleaseAd(); } return; }   // switched off while a conquest waited: let it happen
    for (int j = 0; j < (int)g_bxq_n && j < BXQ_N; ++j) if (g_bxq[j].pend) {
        const uint8_t pd = g_bxq[j].pend; g_bxq[j].pend = 0;
        ElLog("BaseHold: group %u %s", g_bxq[j].gid, pd == 1 ? (g_bxq[j].last ? "first queried: already dead" : "first queried: alive") : pd == 2 ? "released (all extras dead)" : "just died while our extras live -> HELD (conquest waits)");
    }
    BxReleaseAd();
    for (int j = 0; j < (int)g_bxe_n && j < BXE_N; ++j) if (g_bxe[j].pend) {
        const uint8_t pd = g_bxe[j].pend; g_bxe[j].pend = 0;
        ElLog("BaseHold: area %u %s", g_bxe[j].id, pd == 1 ? (g_bxe[j].last ? "first queried: already clear" : "first queried: not clear") : pd == 2 ? "released (all extras dead)" : "just became CLEAR while our extras live -> HELD (conquest waits)");
    }
    const uint64_t pl = PlayerChar(); if (!pl) return;
    for (int i = 0; i < BX_N; ++i) {
        if (!g_bx[i].camp) continue; int any = 0; if (!g_bx[i].area)   /* also while none of them stands there yet (2026-12-28): the game's own all dead before one of ours had found his place = the base was won at 6/8, and they came after it */ g_bx[i].area = HcAreaAt((float)kElCamp[g_bx[i].camp - 1].cx, (float)kElCamp[g_bx[i].camp - 1].cz);
        for (int q = 0; q < g_elq_n && !any; ++q) if (g_elqa[q].camp == g_bx[i].camp - 1 && ScD2(g_elqa[q].p, g_trl_pp) <= EL_LEFT_CM * EL_LEFT_CM) any = 1;   // still queued (or queued again after an under-floor spawn): the base is not cleared
        if (g_el_cur_camp == g_bx[i].camp - 1) any = 1;   // being spawned right now
        for (int k = 0; k < g_bx[i].n && !any; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); if (a && BxExtraAlive(a, pl)) any = 1; }
        const int was = (int)g_bx[i].alive, now = any;
        if (was != now) ElLog("BaseHold: camp %d extras %s (%d tracked), held answers so far %ld", g_bx[i].camp - 1, now ? "alive: conquest waits" : "all dead: conquest released", g_bx[i].n, (long)g_bx_n_held);
        InterlockedExchange(&g_bx[i].alive, now);
    }
}
// the last camp spawns (boss or add), so one that fell through the floor can go back into the queue and be tracked like any other (ElDone: base hold, boss registration, HP, "ours")
static struct ElLast { uint32_t h, chr; int camp, hp, add, ps; float p[3], g[3], yaw; } g_el_last[256]; static int g_el_lastw;   // g: his place in the group, when he rose near you instead. 256 since 2026-12-26, as many as g_ours_h: whoever is found below the ground later must still be known
static float g_el_cur_p[3], g_el_cur_g[3], g_el_cur_yaw; static void TeDone(uint32_t h); static int TeTyped(const char* s);   // entrance_test.h
static uint32_t g_el_rt_chr; static int g_el_rt_camp = -1, g_el_rt_n; static DWORD g_el_rt_t;
// the summon service found h under the floor and has deleted it: queue it again at another walkable spot, four times at most
static void WsFell(uint32_t h, const float p[3]);
// 2026-12-23, his log 20:00 and 20:09: one ninja (317568) fell five times in a row at five places where others stand: it is the character, not the place (his body seems not to be there yet), and the base was one
// short. The second time somebody else of his kind comes.
// 2026-12-25: they do not fall. All 25 in his logs had height 0: the game had not put them anywhere yet. Always claws, tonfa or cestus, 21 of 29 made 50 m and more from him; of all others none of 291. The
// service gives such a one 2 s now, then somebody else of his kind comes at once, and this character is not made that far away again until the game is started anew.
#define EL_SLOWCM 4500.0f
static uint32_t g_el_slow[24]; static int g_el_nslow;
static int ElSlow(uint32_t k) { for (int i = 0; i < g_el_nslow; ++i) if (g_el_slow[i] == k) return 1; return 0; }
// somebody else of his kind; the same man for the same place of the same group every time (Persist, world codes)
static uint32_t ElNotSlow(uint32_t k, int camp, int ps) { const uint32_t r = (uint32_t)(camp * 31 + ps); for (uint32_t i = 0; i < 12; ++i) { const uint32_t o = PlInstead(k, r + i); if (!o) return 0; if (!ElSlow(o)) return o; } return 0; }
// 2026-12-26 (user 19:21: "if an add spawns under the ground, despawn them and respawn using the ambush trigger effect. That way they might spawn in player view BUT they will spawn with a more immersion friendly way"):
// whoever was below the ground comes again with the wave entrance of the ambushes and need not wait for a spot out of your sight. A yokai rises at his place in the group; did he know about you already, 6.5 m from you on
// the side of his place. Humans have no entrance: they run in from 20 m behind you when he knew about you, else the ordinary rule (popin.h). No place for the entrance within EL_RISEMS: the ordinary rule too, so nobody is lost.
// The mark is in hp: LW_HP for an add (he has no HP setting of his own), EL_RISE + his setting for an elite or a Biwa. Every writer of the queue sets hp, so an old slot cannot carry it over.
enum { EL_RISE = 100000, EL_RISEMS = 10000 };
static int g_el_below, g_el_belowaw, g_el_belowold;   // set by clip_tick.h around ElFell: found below the ground; he knew about you; long after he came (the ground of his place was good)
static int ElHpOf(int hp) { return hp >= EL_RISE ? hp - EL_RISE : hp; }
static int ElRises(int q) { return g_elqa[q].hp == LW_HP || g_elqa[q].hp >= EL_RISE; }
static int LwKnown(uint32_t chr);   // late_tick.h
static int ElEnt(uint32_t chr) { const int k = LwKnown(chr), t = PlFind(chr); return k >= 0 ? k : t >= 0 && !kPlType[t].human; }   // has he an entrance? Seen in his own move file, else: every yokai of the add list has one
// A load does not always take all of ours either: the tool gives up its list there ("the load frees every dynamic actor"), but on 2026-12-28 a gaki with 2137 of 18233 HP who was down as you died at 19:32:00 was still there after
// it, at the same address, and stood in the crucible beside the new ones two minutes later (user: "adds persisting between shrine rests like gaki in a lesser crucible at 1933"). Who of ours is still in the list when the load
// begins is written down; is he there when it ends, the same actor with the same handle and the same beginning, he goes, by the game's own despawn queue (common/boss_spawn.h ActorDelete).
// Then all handles of ours are forgotten: the game gives them out again, and one of its own enemies must not count as ours.
static struct { uint64_t c; uint32_t h, chr; } g_el_kp[48]; static int g_el_nkp;
static int ElSame(uint64_t c, uint32_t h, uint32_t chr) { uint32_t a = 0, k = 0, b = 0; if (!RxRd32(c + 4, &a) || a != h || !RxRd32(c, &k)) return 0; if (OFF_ENEMYFLAG) RxRd32(c + OFF_ENEMYFLAG + 4, &b); return AiOurs(k, b, chr); }
static void ElLoadKeep(int loading) {
    static int was; if (loading == was) return; was = loading; uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD);
    if (loading) { g_el_nkp = 0; for (int i = 0; i < n && g_el_nkp < 48; ++i) { uint32_t h = 0; if (!RxRd32(l[i] + 4, &h) || !h) continue; int our = 0; for (int q = 0; q < g_ours_n && !our; ++q) our = g_ours_h[q] == h; const struct ElLast* e = 0; for (int q = 0; our && q < 256 && !e; ++q) if (g_el_last[q].h == h) e = &g_el_last[q];
            if (e && ElSame(l[i], h, e->chr)) { g_el_kp[g_el_nkp].c = l[i]; g_el_kp[g_el_nkp].h = h; g_el_kp[g_el_nkp++].chr = e->chr; } } return; }
    int k = 0; for (int j = 0; j < g_el_nkp; ++j) for (int i = 0; i < n; ++i) if (l[i] == g_el_kp[j].c && ElSame(l[i], g_el_kp[j].h, g_el_kp[j].chr)) { ((void (*)(uint64_t))GrFn(0x681E9C))(l[i]); ++k; break; }
    if (k) ElLog("LOAD: %d of ours the game had left standing (of %d who were there when it began) are removed", k, g_el_nkp); g_el_nkp = 0; g_ours_n = g_ours_w = 0; }
static struct ElLast* ElLastOf(uint32_t h) { for (int i = 0; h && i < 256; ++i) if (g_el_last[i].h == h) return &g_el_last[i]; return 0; }
static void ElNearYou(int ent, const float* pp, float at[3]) { const float a = (ent ? 0.0f : 3.14159265f) + atan2f(at[0] - pp[0], at[2] - pp[2]), r = ent ? LW_NEAR : LW_RUN; at[0] = pp[0] + sinf(a) * r; at[2] = pp[2] + cosf(a) * r; at[1] = ElSnap(&at[0], &at[2], pp[1]); }   // towards his place, or behind you
// somebody of a group who comes while you fight already (ElJoin, ElFell): far off and behind you, never beside you (user 2027-01-01 23:51: "late joiners should appear further away, if they spawn next to player in middle of combat that's
// dumb"). Until then yokai rose 6.5 m from you and men began 12 to 20 m behind. 24 m behind your picture, then from there to the sides; at least 18 m, and 30 m where you look. The later waves of an ambush are not meant: they come close (ElNearYou)
#define EL_JOIN 2400.0f   // ground you have walked on is looked for within 25 m of it: where you stand will do
static int ElJoinMay(float d, float off, int tries) { return d >= (tries >= 6 ? EL_JOINLEAST : EL_JOINMIN) && (d >= 3000.0f || fabsf(off) >= 70.0f); }
static void ElJoinAt(const float* pp, int tries, float at[3]) { const uint64_t me = PlayerChar(); const float off = (float)((tries + 1) / 2 % 6) * 20.0f, a = ((me ? ElCamYaw(me) : 0.0f) + 180.0f + (tries & 1 ? off : -off)) / 57.2957795f; at[0] = pp[0] + sinf(a) * EL_JOIN; at[2] = pp[2] + cosf(a) * EL_JOIN; at[1] = pp[1]; at[1] = ElSnapNear(&at[0], &at[2], pp[1], 1); }
static int ElJoinSpot(int q) {   // asked when his spot has been found, for where you are now. 0 = too near or before your eyes: the next one
    __typeof__(g_elqa[0])* e = &g_elqa[q]; const uint64_t me = PlayerChar(); float c[4]; if (!me || !PlayerPos(c)) return 0; const float d = sqrtf(ScD2(e->p, c)), off = remainderf(atan2f(e->p[0] - c[0], e->p[2] - c[2]) * 57.2957795f - ElCamYaw(me), 360.0f);
    if (ElJoinMay(d, off, e->tries)) { ElLog("JOIN chr %u comes %.0f m from you, %.0f degrees off the middle of the picture", e->chr, d / 100.0f, off); return 1; } ++e->tries; ElJoinAt(c, e->tries, e->p); return 0; }
static void ElFell(uint32_t h) {
    struct ElLast* l = ElLastOf(h); if (!l) return;
    HcDrop(h); l->h = 0;
    float pp[4], at[3]; memcpy(at, l->g, 12); if (l->camp == GV_CAMP + 1) { if (g_el_belowaw && PlayerPos(pp)) ElNearYou(ElEnt(l->chr), pp, at); WsFell(h, at); return; }   // wave_show.h
    if (l->camp == GV_CAMP && !g_el_belowold) { GvAgain("he fell through the floor"); return; }
    const DWORD now = GetTickCount();
    g_el_rt_n = (g_el_rt_camp == l->camp && g_el_rt_chr == l->chr && now - g_el_rt_t < 30000) ? g_el_rt_n + 1 : 1;
    g_el_rt_camp = l->camp; g_el_rt_chr = l->chr; g_el_rt_t = now; uint32_t who = l->chr; const int np = g_ai_noplace; if (np && l->add && !ElSlow(who) && g_el_nslow < 24) g_el_slow[g_el_nslow++] = who;
    const int home = np && PsHomeOf(l->ps) != 0;   /* his place is too far off for his kind: he waits until you are nearer, nobody else comes instead of him */ if (l->add && !home && (np || g_el_rt_n >= 2)) { const uint32_t o = ElNotSlow(who, l->camp, l->ps); if (o) { ElLog("camp %d: chr %u %s -> %u takes his place", l->camp, who, np ? "got no place in the world" : "falls again and again", o); who = g_el_rt_chr = o; } }
    const int moved = ScD2(l->p, l->g) > 100.0f; float ox = l->g[0], oz = l->g[2], ny = l->g[1]; if (moved) ElForget(l->p[0], l->p[2]); if (np || g_el_belowold || moved) g_el_snapped = 1; else { FxDrop(l->ps); PsHomeSet(l->ps, 0); ElForget(ox, oz); ny = ElSnapNear(&ox, &oz, l->p[1], 1); }   // the ground was good
    if (!g_el_snapped) { ox = l->p[0]; oz = l->p[2]; g_el_snapped = 1; }   // the search for a spot (scatter.h) goes on from there
    if (g_el_rt_n > 12) { ElLog("camp %d chr %u: 12 times in a row without ground, given up", l->camp, l->chr); return; }
    if (g_elq_n >= EL_QMAX) g_elq_n = EL_QMAX - 1;
    memmove(&g_elqa[1], &g_elqa[0], sizeof g_elqa[0] * (size_t)g_elq_n); ++g_elq_n;   // front of the queue
    const int base = l->hp == LW_HP ? 0 : ElHpOf(l->hp), ent = !np && ElEnt(who); const char* how = "comes out of your sight";
    __typeof__(g_elqa[0])* e = &g_elqa[0]; memset(e, 0, sizeof *e); e->chr = who; e->yaw = l->yaw; e->camp = l->camp; e->hp = base; e->add = l->add; e->ps = l->ps; e->bl = home ? 0 : 2; e->fx = !home && GhNb(l->camp) >= 0; memcpy(e->bp, l->g, 12);
    if (!np && l->add != 2 && !e->fx && g_el_belowaw && PlayerPos(pp)) { ElJoinAt(pp, 0, at); ox = at[0]; ny = at[1]; oz = at[2]; e->near_ = 1; how = ent ? "rises behind you, 24 m off" : "runs in from behind you, 24 m off"; }
    else if (ent) how = "rises at his place";
    if (!np && (ent || e->near_)) { e->hp = l->add == 1 ? LW_HP : EL_RISE + base; e->goneT = GetTickCount64(); }
    e->p[0] = ox; e->p[1] = ny; e->p[2] = oz; memcpy(e->g, l->g, 12);
    ElLog("camp %d chr %u %s: retry %d at %.0f %.0f %.0f, he %s", l->camp, l->chr, np ? "got no place in the world" : g_el_below ? "was below the ground" : "fell through the floor", g_el_rt_n, ox, ny, oz, how);
}
// One of ours in a base is gone and it was not you: the game cleared the place a moment after he came (log 12:41:03, 3 s after a rest: the base stood at 17 instead of 18 for good), or he fell to his death. The base keeps
// its number (user 2026-12-31): the same enemy comes back to the same place, three times at the most until the next rest or load.
static int HcBack(uint32_t h) {
    struct ElLast* l = ElLastOf(h); if (!l || l->camp < 0 || l->camp >= EL_NCAMP || g_elq_n >= EL_QMAX || !g_el_extras || !g_el_camps || AiStop() < 0 || AiSession() || AiLoading() || ElNoOurs() || !HcBackMay(l->camp, l->ps, l->chr)) return 0;
    __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n++]; memset(e, 0, sizeof *e); e->chr = l->chr; memcpy(e->p, l->g, 12); e->yaw = l->yaw; e->camp = l->camp; e->hp = l->hp == LW_HP ? 0 : ElHpOf(l->hp); e->add = l->add; e->ps = l->ps; l->h = 0;
    ElLog("camp %d chr %u is gone and you did not kill him: he comes back to his place", e->camp, e->chr); return 1;
}
static void LwCame(uint32_t h, int knew); static void LwAdd(int owner, const uint32_t* chr, const int* ps, int n, float x, float y, float z, ULONGLONG now); static void LwReset(void); static uint32_t SdInstead(uint32_t chr, int owner, int ps); static void ElStrNote(uint32_t h, uint32_t chr, int camp);
static void ElDone(uint32_t h, uint32_t owner) {   // camp elite: result of our absolute spawn
    if (!h && AiLoading()) { g_el_cur_camp = -1; return; }   // a load took the order back: two of them had switched the DLC characters off for the session
    InterlockedIncrement(h ? &g_el_n_spawned : &g_el_n_refused); if (!h) NbRefused();
    ElLog("camp %d %s (chr %u) -> 0x%X owner %u%s", g_el_cur_camp, g_el_cur_add ? "reinforcement" : g_el_cur_row >= 0 ? kEl[g_el_cur_row].name : "?", g_el_cur_chr, h, owner, h ? "" : " (refused / gave up)");
    if (g_el_cur_add == 1 && ElIsDlcType(g_el_cur_chr)) { if (h) ++g_el_dlcok; else if (++g_el_dlcbad == 2 && !g_el_dlcok) ElLog("DLC types do not load here: none for the rest of the session"); }
    if (!h && g_el_cur_add == 1 && !g_el_dlcok && g_elq_n < EL_QMAX) { const uint32_t s = SdInstead(g_el_cur_chr, g_el_cur_camp, g_el_cur_ps);   // a spawn code named a DLC enemy that is not there
        if (s) { __typeof__(g_elqa[0])* q = &g_elqa[g_elq_n++]; q->chr = s; memcpy(q->p, g_el_cur_p, 12); q->yaw = g_el_cur_yaw; q->camp = g_el_cur_camp; q->hp = 0; q->add = 1; q->ps = g_el_cur_ps; q->hasO = q->tries = q->tp = q->bl = 0; ElLog("camp %d: %u does not load, its stand-in %u takes the place", g_el_cur_camp, g_el_cur_chr, s); } }
    DaForget(h); if (h && !g_el_cur_add) ElSpawned(h, ElHpOf(g_el_cur_hp), g_el_cur_row);   // a reinforcement is a plain enemy: no boss registration, stock HP
    if (h) { BxAdd(g_el_cur_camp, h); AdNoteOurs(h); if (g_el_cur_add == 1) { ElStrNote(h, g_el_cur_chr, g_el_cur_camp); } if ((g_el_cur_add == 1 && g_el_cur_hp == LW_HP) || g_el_cur_hp >= EL_RISE) LwCame(h, g_el_cur_knew); }
    if (g_el_cur_camp == GV_CAMP) GvDone(h);
    if (g_el_cur_camp == GV_CAMP + 1) TeDone(h);
    { struct ElLast* o = h ? ElLastOf(h) : 0; if (o) o->h = 0; struct ElLast* l = &g_el_last[g_el_lastw++ & 255]; l->h = h; l->chr = g_el_cur_chr; l->camp = g_el_cur_camp; l->hp = g_el_cur_hp; l->add = g_el_cur_add; l->ps = g_el_cur_ps; PsHandle(g_el_cur_ps, h); memcpy(l->p, g_el_cur_p, 12); memcpy(l->g, g_el_cur_g, 12); l->yaw = g_el_cur_yaw; }
    g_el_cur_camp = -1;
}
static void ElNatAdd(uint32_t key, int cls) { for (int i = 0; i < g_el_lastnn; ++i) if (g_el_lastnat[i].key == key) { ++g_el_lastnat[i].n; return; } if (g_el_lastnn < PL_NATS) { PlNat* q = &g_el_lastnat[g_el_lastnn++]; q->key = key; q->n = 1; q->cls = cls; } }
static void ElNatKeep(void) { memcpy(g_el_nat, g_el_lastnat, sizeof g_el_nat); g_el_nn = g_el_lastnn; }
// the wave fights of the open field (lesser crucibles) bring ours by themselves (crucible.h), so their enemies are nobody's group there: else the first wave had the adds of the camp as well, up to nine for two enemies (2026-12-28)
static __attribute__((noinline)) int ElWaveOf(uint64_t c) { uint64_t r = 0; uint32_t a = 0, b = 0; uint16_t w = 0; return Rd64(c + 0xF8, &r) && r && RxRd32(r, &a) && RxRd32(c + 4, &b) && a == b && RxRd16(r + 0x1A, &w) ? w : 0; }
// live enemies within radius cm of (cx, cz): count, mean y, mean x / z; who they are: g_el_lastnat
static int GhNb(int owner) { const GhRow* r = GhOf(owner); if (!r) return NbOwner(owner); const float p[3] = {(float)r->x, (float)r->y, (float)r->z}; return NbClose(p); }   // NbOwner for everybody; a place of a greater Crucible knows its floor, so a boss far below it is not its boss
static const GhRow* g_el_gh; static int FgRow(uint64_t c, float at[3], int* wave);   // greater.h: count those the game placed there, on that floor, wherever they walk
static __attribute__((noinline)) int ElCampLive(int cx, int cz, int radius, float* my, float* mx, float* mz) {
    int n = 0, nh = 0, ny = 0; float sy = 0, sx = 0, sz = 0; const uint64_t pl = PlayerChar(); g_el_lasthum = 0; g_el_lastyok = 0; g_el_lastmag = 0; g_el_lastnn = 0; if (!pl) return 0;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); const DWORD now32 = (DWORD)GetTickCount64();
    for (int i = 0; i < cnt; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        { const int tm = ActorTeam(c); if (tm == ActorTeam(pl) || tm == 2) continue; }   // friendly NPCs (team 0 = the player's team) and neutrals (team 2) never count (user 2026-12-08; hostile enemies are team 1, FINDINGS 12:50)
        float xyz[4];
        __try { memcpy(xyz, (void*)(c + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        const float dx = xyz[0] - (float)cx, dz = xyz[2] - (float)cz;
        if (g_el_gh) { float at[3]; int w_ = 0; if (dx * dx + dz * dz > 6000.0f * 6000.0f) continue; if (!FgRow(c, at, &w_)) memcpy(at, xyz, 12); /* no row: where he stands */ if (w_ || !GhNear(g_el_gh, at)) continue; }
        else if (dx * dx + dz * dz > (float)radius * (float)radius) continue;   // before the dear questions: this runs for every group near you
        if (ElNewBoss(c)) continue;   // nobody comes because of him (user 2026-12-29 16:26)
        if (ElNotOriginal(c)) continue;   // only original enemies count: never our own spawns, never a raised revenant
        if (g_cr_on && !(uint32_t)g_ps_place && ElWaveOf(c)) continue;
        { uint32_t ck = 0; if (RxRd32(c, &ck) && NpcKey(ck >> 4)) continue; }   // a quest giver, a summoned helper
        if (ElAmbient(c)) continue;   // 2026-12-22: crows, corpses and villagers are team 1 too; they inflated the count and pulled the mean height up to the roofs
        ++n; sy += xyz[1]; sx += xyz[0]; sz += xyz[2];
        { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, now32) : -1; const int fk = f >= 0 && f < RX_NFILES, as = ElCountAs(ElChrKind(c), fk ? kRxFileKey[f] : 0u, fk ? (unsigned)kSqFlags[f] : 0u, fk && ElFileHumanExtra(kRxFileKey[f])), isH = as == 1;
          nh += isH; ny += as == 0; { uint32_t ck = 0; RxRd32(c, &ck); g_el_lastmag += isH && ElIsCaster(ck >> 4); ElNatAdd(ck >> 4, RoClass(RoData(fk ? f : -1, ck >> 4) & 15)); }
          {   // NPC probe v2 (user 2026-12-08 12:14): actor+0x2B8 is NOT a stable char id (drifting number ~1.2e9, FINDINGS 12:40), so log each distinct ACTOR once with its team (actor+0xB0 -> +0x10),
              // the player's team, move file key and flags: friendly NPCs should differ from hostile enemies in team.
              static uint64_t seenA[600]; static int seenN; int dup = 0; for (int q = 0; q < seenN; ++q) if (seenA[q] == c) { dup = 1; break; }
              if (!dup && seenN < 600) { seenA[seenN++] = c; { uint32_t ck = 0; RxRd32(c, &ck); ElLog("seen actor %p character %u kind %d (0 yokai, 1 human, 2 unknown) team %d (player %d) file %d key %08X sqflags 0x%X counted-human %d at %.0f %.0f %.0f (%.1f m from player)", (void*)c, ck >> 4, ElKindOf(ck >> 4), ActorTeam(c), ActorTeam(pl), f, (f >= 0 && f < RX_NFILES) ? kRxFileKey[f] : 0u, (f >= 0 && f < RX_NFILES) ? (unsigned)kSqFlags[f] : 0u, isH, xyz[0], xyz[1], xyz[2], sqrtf((xyz[0] - g_el_ppx) * (xyz[0] - g_el_ppx) + (xyz[2] - g_el_ppz) * (xyz[2] - g_el_ppz)) / 100.0f); } } } }
    }
    g_el_lasthum = nh; g_el_lastyok = ny;
    if (n) { *my = sy / (float)n; *mx = sx / (float)n; *mz = sz / (float)n; }
    return n;
}
// ---- adds of the open field (user 2026-12-12 20:11): EVERY non-base spawn (the game's "camp" or our "pocket", same thing) gets some (AddChancePct 100, 2026-12-28; before, dice by group size).
// How many: ElFieldAddCount; who comes is one plan of spawn_plan.h (2026-12-23). One decision per group (own ring, like the one-boss rule).
static uint32_t g_el_nrecent[6]; static int g_el_nrecent_i;   // the last ninja types (user 2026-12-18 21:29 "a good variety of ninjas, not just sword"): they weigh 1 against 4
// DLC types are left out for the rest of the session when 2 of them failed to load and none ever did (DLC not installed)
static int ElDlcOn(void) { return g_el_dlcok || g_el_dlcbad < 2; }
static int ElHumPool(float x, float z, uint32_t* out, int cap, int human) {   // human = 1: human types within 150 m of add pockets / 600 m of bases; 0: yokai types (everything not human) within 600 m
    int n = 0; const float pr = human ? 15000.0f : 60000.0f; const int nobi = !human && GvBiwaNear(x, z);   // user 2026-12-22: no second Biwa Boku-boku within 60 m of another
    for (int i = 0; i < AD_NPOCKETS; ++i) { const float dx = (float)kAdPocket[i].cx - x, dz = (float)kAdPocket[i].cz - z; if (dx * dx + dz * dz > pr * pr) continue;
        for (int k = 0; k < kAdPocket[i].nadd; ++k) { const uint32_t t = kAdChar[kAdPocket[i].add0 + k]; if (!ElTypeOk(t, human) || (nobi && GvBiwaKey(t))) continue; int dup = 0; for (int j = 0; j < n; ++j) dup |= out[j] == t; if (!dup && n < cap) out[n++] = t; } }
    for (int c = 0; c < EL_NCAMP; ++c) { if (kElCamp[c].area < 2 || !ElCampHere(c)) continue; const float dx = (float)kElCamp[c].cx - x, dz = (float)kElCamp[c].cz - z; if (dx * dx + dz * dz > 60000.0f * 60000.0f) continue;
        for (int k = 0; k < EL_BASETY && kElBaseTy[c][k]; ++k) { const uint32_t t = kElBaseTy[c][k]; if (!ElTypeOk(t, human) || (nobi && GvBiwaKey(t))) continue; int dup = 0; for (int j = 0; j < n; ++j) dup |= out[j] == t; if (!dup && n < cap) out[n++] = t; } }
    for (int i = 0; i < DLC_NPOS; ++i) { const float dx = (float)kDlcPos[i].cx - x, dz = (float)kDlcPos[i].cz - z; if (dx * dx + dz * dz > pr * pr) continue; const uint32_t t = kDlcPos[i].key; if (!ElTypeOk(t, human) || (nobi && GvBiwaKey(t))) continue; int dup = 0; for (int j = 0; j < n; ++j) dup |= out[j] == t; if (!dup && n < cap) out[n++] = t; }   // DLC / new-patch types placed near here
    if (!n) {   // 2026-12-13: no data within range (tutorial / Edo / battle-scroll areas): fall back to the nearest add pockets and bases at ANY distance, so the roll is never wasted
        int used[6] = {-1, -1, -1, -1, -1, -1};
        for (int pass = 0; pass < 6; ++pass) { int bi = -1; float bd = 1e30f;
            for (int i = 0; i < AD_NPOCKETS; ++i) { int u = 0; for (int k = 0; k < pass; ++k) u |= used[k] == i; if (u) continue; const float dx = (float)kAdPocket[i].cx - x, dz = (float)kAdPocket[i].cz - z, dd = dx * dx + dz * dz; if (dd < bd) { bd = dd; bi = i; } }
            if (bi < 0) break; used[pass] = bi;
            for (int k = 0; k < kAdPocket[bi].nadd; ++k) { const uint32_t t = kAdChar[kAdPocket[bi].add0 + k]; if (!ElTypeOk(t, human) || (nobi && GvBiwaKey(t))) continue; int dup = 0; for (int j = 0; j < n; ++j) dup |= out[j] == t; if (!dup && n < cap) out[n++] = t; } }
        if (!n) { int bc = -1; float bd = 1e30f; for (int c = 0; c < EL_NCAMP; ++c) { if (kElCamp[c].area < 2 || !ElCampHere(c)) continue; const float dx = (float)kElCamp[c].cx - x, dz = (float)kElCamp[c].cz - z, dd = dx * dx + dz * dz; if (dd < bd) { bd = dd; bc = c; } }
            if (bc >= 0) for (int k = 0; k < EL_BASETY && kElBaseTy[bc][k]; ++k) { const uint32_t t = kElBaseTy[bc][k]; if (!ElTypeOk(t, human) || (nobi && GvBiwaKey(t))) continue; if (n < cap) out[n++] = t; } }
    }
    return n;
}
static uint64_t ElRegionSeed(void);   // the world code, else one number per session
static uint32_t ElRndP(void* p) { (void)p; return ElRnd(); }
static const char* ElPlTag(const PlOut* o, int k) { return o->brute && k == o->n - 1 ? " - BRUTE" : ElIsNinja(o->a[k]) ? " - NINJA SQUAD" : ElIsAlch(o->a[k]) ? " - ALCHEMIST" : ElIsMage(o->a[k]) ? " - MAGE" : ElIsDlcType(o->a[k]) ? " - DLC" : ""; }
// one add event: the plan for the group whose members are in g_el_nat. n = how many, max = the most (a brute comes on top)
static void ElPlan(int owner, int human, int base, int live, int n, int max, float mx, float mz, PlOut* o) {
    uint32_t pool[64]; PlReq r; memset(&r, 0, sizeof r); r.rnd = ElRndP; r.human = human; r.base = base; r.size = live; memcpy(r.nat, g_el_nat, sizeof r.nat); r.nnat = g_el_nn; r.pool = pool; r.np = ElHumPool(mx, mz, pool, 64, human); r.n = n; r.max = max;
    r.brute = g_el_brute; r.sigPct = g_el_sig; r.anyPct = g_el_any; r.dlc = ElDlcOn(); r.shut = g_dlc_shut; r.wAmbush = g_el_ninjasq; r.wRitual = g_el_caster; r.sq3Pct = g_el_ninjasq3; r.latePct = base ? 0 : g_lw_pct;
    for (int i = 0; i < EL_NNINJA; ++i) { int nat = 0, rec = 0; for (int j = 0; j < r.np; ++j) nat |= pool[j] == kElNinja[i]; for (int j = 0; j < 6; ++j) rec |= g_el_nrecent[j] == kElNinja[i]; r.nw[i] = !ElTypeOk(kElNinja[i], 1) ? 0 : (rec ? 1 : 4) * (nat ? g_el_nnatw : 1); }
    SdRegion(ElRegionSeed(), CurWorld(), mx, mz, r.rw, r.here);   // who belongs to this stretch of land
    // whom there are enough of here already: the game's own round about, and those who came to the groups near by (the last 24)
    static struct { float x, z; int look; } seen[24]; static int ns; uint16_t ow[PL_NNAME], ad[PL_NNAME]; memset(ad, 0, sizeof ad); SdOwn(CurWorld(), mx, mz, ow); for (int i = 0; i < 24; ++i) if (seen[i].look && (seen[i].x - mx) * (seen[i].x - mx) + (seen[i].z - mz) * (seen[i].z - mz) < SD_GL_A * SD_GL_A && (seen[i].x != mx || seen[i].z != mz)) ad[seen[i].look - 1] += 10; SdGlut(ow, ad, r.glut);
    // a base always has its garrison, or it would be another camp after a rest; what garrisons bring counts, and the recipes of the open field make room for it
    // recipes and garrisons: at most RecipeMaxPct % of the added enemies (user 2026-12-26 13:35), and none of the last ones again (13:31, "No recipe twice")
    if (base) r.theme = g_rc_theme ? SdTheme(ElRegionSeed(), owner, CurWorld()) : 0; else if (!ElRcMay(3)) r.sigPct = 0;
    for (int i = 0; i < EL_NOLD; ++i) if (g_rc_old[i]) r.no[r.nno++] = g_rc_old[i];
    PlRun(&r, o);
    for (int i = 0; i < o->n; ++i) { const int t = PlFind(o->a[i]); if (t >= 0 && !kPlType[t].human) { seen[ns % 24].x = mx; seen[ns % 24].z = mz; seen[ns++ % 24].look = PlLook(kPlType[t].name) + 1; } }
    for (int i = 0; i < o->n; ++i) if (ElIsNinja(o->a[i])) g_el_nrecent[g_el_nrecent_i++ % 6] = o->a[i];
    char who[160] = "", t[160]; int w = 0; for (int i = 0; i < g_el_nn && w < (int)sizeof who - 1; ++i) { const int k = PlFind(g_el_nat[i].key), nm = k >= 0 ? kPlType[k].name : -1; int c = 0, before = 0;
        for (int j = 0; j < g_el_nn; ++j) { const int q = PlFind(g_el_nat[j].key); if (j == i || (nm >= 0 && q >= 0 && kPlType[q].name == nm)) { c += g_el_nat[j].n; before |= j < i; } }
        if (before) continue; w += nm >= 0 ? snprintf(who + w, sizeof who - (size_t)w, "%s%dx %s", w ? ", " : "", c, kPlName[nm]) : snprintf(who + w, sizeof who - (size_t)w, "%s%dx type %u", w ? ", " : "", c, g_el_nat[i].key); }
    PlSay(o, t, sizeof t); ElLog("PLAN %s | %s %d%s: %s", t, owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, base ? " (BASE)" : "", who);
}
// ---- formations and the ground (ground_fit.h). Everybody of a group waits until its formation is fitted, a few frames; he is known by the place he was queued with ----
#define EL_FITS 6
static struct { int owner, n, tries; uint32_t a[PL_MAXA]; int in[PL_MAXA]; float q[PL_MAXA][3], my; ULONGLONG t, next; int on; FgJob j; } g_fit[EL_FITS]; static int g_fit_n[4];   // q: the place in the queue
// do the ones of this group have places of their own? Not beside a boss (boss_limit.h gives them theirs), and not when everything is rolled anew at every visit
static void GhFor(int owner) { const GhRow* r = GhOf(owner); g_pp_st = r != 0; if (r) g_pp_sty = (float)r->y; }   // whose turn it is: from here on shrines and heights are asked for his floor
static int ElHomed(int owner, int ps) { if (owner >= GV_CAMP || owner < 0 || GhNb(owner) >= 0) return 0; int k; const PsRec* r = ps ? PsRefRec(ps, &k) : PsExact(g_ps_place, owner); return r ? PsUse(r) : g_ps_on; }
// everybody new in the queue who has a place of his own (persist.h) and no boss near him: marked before the boss limit looks at the rest. Known already: no formation is made for him again
static void ElHomeGate(void) { for (int q = 0; q < g_elq_n; ++q) { __typeof__(g_elqa[0])* e = &g_elqa[q]; if (e->bl) continue; e->hm = e->camp < GV_CAMP && e->ps > 0 && e->add != 2 && !ElRises(q) && ElHomed(e->camp, e->ps) && (GhOf(e->camp) || NbClose(e->p) < 0); if (!e->hm) continue;
        e->bl = 1; e->fx = 0; e->due = 0; const float* o = PsHomeOf(e->ps); if (o) { memcpy(e->p, o, 12); e->hasO = 0; } memcpy(e->bp, e->p, 12); } }
static int ElFitFind(int q, int* k) { for (int f = 0; f < EL_FITS; ++f) if (g_fit[f].n && g_fit[f].owner == g_elqa[q].camp && g_elqa[q].add == 1 && !(g_elqa[q].hm && PsHomeOf(g_elqa[q].ps))) for (int i = 0; i < g_fit[f].n; ++i) if (g_fit[f].in[i] && g_fit[f].a[i] == g_elqa[q].chr && !memcmp(g_fit[f].q[i], g_elqa[q].p, 12)) { if (k) *k = i; return f; } return -1; }
static void ElFitTick(ULONGLONG now) {
    int f = -1; float fd = 0, pl_[4] = {0}; const int at_ = PlayerChar() && PlayerPos(pl_); for (int i = 0; i < EL_FITS; ++i) { if (!g_fit[i].n) continue; const float d = now - g_fit[i].t > 3000 ? -2.0f : g_fit[i].on ? -1.0f : at_ ? ScD2(g_fit[i].j.c0, pl_) : (float)i; if (f < 0 || d < fd) { f = i; fd = d; } } if (f < 0) return;   // one that is over or begun, then the nearest to you; the oldest until 2027-01-01
    __typeof__(g_fit[0])* b = &g_fit[f]; GhFor(b->owner);
    int left = 0; for (int q = 0; q < g_elq_n; ++q) left += ElFitFind(q, 0) == f; ScInstall(); const uint64_t me = PlayerChar(); if (!left || !g_sc_on || !g_sc_fn || !me || now - b->t > 3000) { if (left) { ++g_fit_n[2]; ElLog("FORMATION of %d: no ground known around it -> everybody for himself", b->n); } b->n = 0; return; }
    if (now < b->next) return; static float busy[RX_LIST_GUARD + EL_USED_N + 64][3]; int nb = g_el_usedn; memcpy(busy, g_el_used, sizeof busy[0] * (size_t)nb);
    { uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); for (int i = 0; i < n; ++i) { float p[3]; int ok = RxAliveEnemy(l[i], me); for (int k = 0; k < 3 && ok; ++k) ok = RxRdF(l[i] + 0x110 + 4 * k, &p[k]); if (ok) memcpy(busy[nb++], p, 12); } }
    if (ElHomed(b->owner, 0)) nb += PsHomesNear(g_ps_place, b->j.c0[0], b->j.c0[2], 4000.0f, busy + nb, 64);
    if (!b->on) { for (int k = 0; k < 3; ++k) if (!RxRdF(me + 0x110 + 4 * k, &b->j.pl[k])) return; const int view_ = ElHomed(b->owner, 0) && hypotf(b->j.c0[0] - b->j.pl[0], b->j.c0[2] - b->j.pl[2]) >= PP_VIEW * ((uint32_t)g_ps_place ? 0.7f : 1.0f); float fl; ElBand(b->j.c0, &b->j.lo, &b->j.hi, &fl); b->j.c0[1] = fl; b->j.nno = 0; { float s_[2]; const float k_ = (uint32_t)g_ps_place ? 0.7f : 1.0f; if (PpShrine(CurWorld(), b->j.c0[0], b->j.c0[2], PP_SHRINE + FG_REACH, s_)) { float* o_ = b->j.no[b->j.nno++]; o_[0] = s_[0]; o_[1] = s_[1]; o_[2] = PP_SHRINE + 50.0f; } if (!view_ && PpHome(b->j.c0[0], b->j.c0[2], PP_SHRINE * k_ + FG_REACH)) { float* o_ = b->j.no[b->j.nno++]; o_[0] = g_pp_home[0]; o_[1] = g_pp_home[1]; o_[2] = PP_SHRINE * k_ + 50.0f; } } b->j.open = !ScUnder(ScGameRay, b->j.pl); if (view_) { float v_[2]; PpView(CurWorld(), b->owner, b->j.c0[0], b->j.c0[2], v_); b->j.pl[0] = v_[0]; b->j.pl[1] = fl; b->j.pl[2] = v_[1]; } b->j.need = PP_FAR * ((uint32_t)g_ps_place ? 0.7f : 1.0f) + 300.0f; FgStart(&b->j); b->on = 1; }
    const LONG r0 = g_sc_rays; const int r = FgStep(&b->j, ScGameRay, (const float (*)[3])g_trl, g_trl_n, (const float (*)[3])busy, nb); b->tries += (int)(g_sc_rays - r0); if (r == FG_MORE) return;
    if (r == FG_BLIND) { b->on = 0; b->next = now + 400; return; }   // the group is there, its ground not yet
    const GhRow* gh = GhOf(b->owner); int far_ = 0; if (gh && r == FG_OK) for (int k = 0; k < b->n; ++k) far_ |= GhFar(gh, b->j.p[k]);   // too far back: another room
    if (r == FG_OK && !far_) { ++g_fit_n[0]; float lo = 1e9f, hi = -1e9f; for (int q = 0; q < g_elq_n; ++q) { int k; if (ElFitFind(q, &k) != f) continue; memcpy(g_elqa[q].p, b->j.p[k], 12); b->in[k] = 0; if (g_elqa[q].hm) { PsHomeSet(g_elqa[q].ps, g_elqa[q].p); g_elqa[q].hasO = 0; } }
        for (int k = 0; k < b->n; ++k) { if (b->j.p[k][1] < lo) lo = b->j.p[k][1]; if (b->j.p[k][1] > hi) hi = b->j.p[k][1]; }
        ElLog("FORMATION of %d (%s) stands on the ground: turned %.0f degrees, %.0f %% wide, %.0f m further back, %.1f m between the highest and the lowest (%d line tests)", b->n, kPlForm[b->j.form], b->j.turn, b->j.scale * 100, b->j.shift / 100, (hi - lo) / 100, b->tries); }
    else { ++g_fit_n[1]; ElLog("FORMATION of %d (%s): %s (%d line tests) -> everybody for himself", b->n, kPlForm[b->j.form], b->j.tested ? "the ground there has no room for it" : "you or a shrine are too near for all of it", b->tries); }
    b->n = 0; }
// queue adds around the group, each where his role wants him (PlAngles). skip[k] = he still stands, his place stays his. ps = his place in the memory. Returns how many
static int ElQueueAdds(int owner, const uint32_t* a, int n, const uint8_t* skip, const int* ps, float mx, float my, float mz, const float* pp) {
    GhFor(owner); float view[4] = {0, 0, 0, 0}; if (ElHomed(owner, 0) && hypotf(mx - pp[0], mz - pp[2]) >= PP_VIEW * ((uint32_t)g_ps_place ? 0.7f : 1.0f)) { float v_[2]; PpView(CurWorld(), owner, mx, mz, v_); view[0] = v_[0]; view[1] = my; view[2] = v_[1]; pp = view; }
    float ang[PL_MAXA], rad[PL_MAXA]; int put = 0; if (n > PL_MAXA) n = PL_MAXA; PlAngles(a, n, sqrtf((mx - pp[0]) * (mx - pp[0]) + (mz - pp[2]) * (mz - pp[2])) / ((uint32_t)g_ps_place ? 0.7f : 1.0f), ang, rad); 
    __typeof__(g_fit[0])* fb = 0; if (owner < GV_CAMP && g_sc_on && !(ps && FxWant(ps[0]))) { for (int i = 0; i < EL_FITS && !fb; ++i) if (!g_fit[i].n) fb = &g_fit[i]; if (fb) { memset(fb, 0, sizeof *fb); fb->owner = owner; fb->t = GetTickCount64(); fb->my = my; fb->j.form = PlForm(a, n); fb->j.lead = PlLead(a, n); fb->j.c0[0] = mx; fb->j.c0[1] = my; fb->j.c0[2] = mz; } }
    for (int k = 0; k < n && g_elq_n < EL_QMAX; ++k) { if (skip && skip[k]) continue;
        float ox, oz; __typeof__(g_elqa[0])* q = &g_elqa[g_elq_n]; ElSpotAng(mx, mz, pp[0], pp[2], rad[k], ang[k], &ox, &oz); q->hasO = q->tries = q->tp = q->bl = 0;
        q->chr = a[k]; q->p[1] = ElSnapNear(&ox, &oz, my, owner < GV_CAMP); if (g_pp_st) q->p[1] = my;   /* greater.h: his floor, whatever the nearest known ground is */ q->p[0] = ox; q->p[2] = oz; q->camp = owner; q->hp = 0; q->add = 1; q->ps = ps ? ps[k] : 0; q->yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n; ++put;
        if (fb) { const int i = fb->n++; fb->a[i] = a[k]; fb->in[i] = 1; memcpy(fb->q[i], q->p, 12); fb->j.ang[i] = ang[k]; fb->j.ring[i] = rad[k]; PlBody(a[k], &fb->j.b[i].rad, &fb->j.b[i].high); fb->j.n = fb->n; if (fb->j.lead == k) fb->j.lead = 100 + i; } }
    if (fb) fb->j.lead = fb->j.lead >= 100 ? fb->j.lead - 100 : -1;
    return put;
}
// ---- where and when a spawn of a group may appear (popin.h) ----
static int ElPopRule(int q) { return g_elqa[q].camp < GV_CAMP && g_elqa[q].add != 2 && !ElRises(q); }   // not one with the wave entrance
#define EL_WITH 2200.0f
static int ElOwnNear(const float* p, float r, int* aware); static int ElAway(int q);
// p = 35 to 50 m from you, but is one of his group within EL_WITH of it? If not: as far from you, but straight behind one of them. 2026-12-25 (stand-in, respawned beside a base): a spot a few metres beside the group ended
// too far from everybody when it was moved away from you, and was planned again and again; he never came. 0 = behind none of them either: he waits until you are somewhere else
// 2026-12-26: the same beside a shrine: away from it and away from you together went more than PP_PUSH from the plan, for ever
static int ElPlanOk(int q, const float* p) { return ScD2(p, g_elqa[q].g) <= PP_PUSH * PP_PUSH && !PpHome(p[0], p[2], PP_SHRINE * g_pp_k) && !PpShrine(CurWorld(), p[0], p[2], PP_SHRINE, 0); }
static int ElPlanWith(int q, const float* pl, float p[3]) {
    __typeof__(g_elqa[0])* e = &g_elqa[q]; int aw; if (ElPlanOk(q, p) && (ElOwnNear(p, EL_WITH - 50.0f, &aw) || ElAway(q))) return 1; const uint64_t me = PlayerChar(); if (!me) return 0;
    const float far_ = sqrtf(ScD2(p, pl)); float b[3] = {0, p[1], 0}, bd = 1e30f; uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float m[3] = {0, 0, 0}; if (!RxRdF(l[i] + 0x110, &m[0]) || !RxRdF(l[i] + 0x118, &m[2]) || ScD2(m, e->g) > 5000.0f * 5000.0f || !RxAliveEnemy(l[i], me) || ElNotOriginal(l[i])) continue; const int tm = ActorTeam(l[i]); if (tm == ActorTeam(me) || tm == 2 || ElAmbient(l[i])) continue;
        const float d = sqrtf(ScD2(m, pl)); if (d < 100.0f || fabsf(far_ - d) > EL_WITH - 150.0f) continue; const float c[3] = {pl[0] + (m[0] - pl[0]) / d * far_, p[1], pl[2] + (m[2] - pl[2]) / d * far_}; if (ScD2(c, p) >= bd || !ElPlanOk(q, c)) continue; bd = ScD2(c, p); memcpy(b, c, 12); }
    if (bd > 1e29f) return 0; memcpy(p, b, 12); return 1; }
static int ElPlanAt(int q, const float* pl, float p[3]) { const int t = PpPlan(g_elqa[q].o, pl, g_elqa[q].tries, p); return t && ElPlanWith(q, pl, p) ? t : 0; }
// the plan for the next try, from where you are now. 0 = nothing to look for at the moment
static int ElHomeMay(uint32_t chr, const float* p, ULONGLONG due, float* d, const char** how) { if (!PpOkHome(p, PlayerChar(), due, d, how)) { if (*d * 100.0f >= 4500.0f * g_pp_k && due && GetTickCount64() - due > 1000 && !ElSlow(chr) && !PpHome(p[0], p[2], PP_SHRINE * g_pp_k)) { *how = "his own place, as far off as the game's own appear"; return 1; } if (!ElSlow(chr) || *d * 100.0f < 3500.0f || *d * 100.0f > EL_SLOWCM) return 0; *how = "his own place, his kind is never seen farther off"; return 1; } return !ElSlow(chr) || *d * 100.0f <= EL_SLOWCM; }   // a kind the game gives no place farther off comes when you are near enough, as its own do
static int ElPopPlan(int q, const float* pl) { __typeof__(g_elqa[0])* e = &g_elqa[q]; g_pp_k = (uint32_t)g_ps_place ? 0.7f : 1.0f; GhFor(e->camp);
    if (e->hm) {
        const float* own = PsHomeOf(e->ps); if (!own) { const int w_ = FxWant(e->ps); if (w_ == 2) return e->tp = 0; if (w_) own = PsHomeOf(e->ps); } if (!e->due) e->due = GetTickCount64();
        if (own) { float d_; const char* h_; memcpy(e->p, own, 12); memcpy(e->bp, own, 12); if (e->hasO != 3) { e->near_ = 0; e->goneT = 0; e->hasO = 3; memcpy(e->g, own, 12); memcpy(e->o, own, 12); } return e->tp = ElHomeMay(e->chr, own, e->due, &d_, &h_) ? 1 : 0; }
        e->alone = ScD2(e->hasO ? e->o : e->p, pl) >= PP_VIEW * PP_VIEW * g_pp_k * g_pp_k;
        if (e->alone && !e->hasO) { e->near_ = 0; e->goneT = 0; memcpy(e->g, e->p, 12); memcpy(e->o, e->p, 12); e->hasO = 1; float s[2]; for (int k = 0; k < 2 && PpShrine(CurWorld(), e->o[0], e->o[2], PP_SHRINE, s); ++k) PpAway(e->o, s, PP_SHRINE + 300.0f); if (ScD2(e->o, e->g) > PP_PUSH * PP_PUSH || PpShrine(CurWorld(), e->o[0], e->o[2], PP_SHRINE, 0)) e->hasO = 2; }
        if (e->hasO == 2) return 0; if (e->alone && e->tries < 24) { memcpy(e->p, e->o, 12); return e->tp = 1; } }   // his place is not known yet: looked for now. You are near, or there was no ground for him: by the rules for everybody below, and where he comes out is his place
    if (e->fx == 1) { memcpy(e->p, e->bp, 12); if (!e->hasO) { e->near_ = 0; e->goneT = 0; e->hasO = PpShrine(CurWorld(), e->bp[0], e->bp[2], PP_SHRINE, 0) ? 2 : 1; memcpy(e->g, e->bp, 12); memcpy(e->o, e->bp, 12); } if (e->hasO == 2) return 0;
        float d_; const char* h_; if (ScD2(e->bp, pl) >= (PP_FAR * g_pp_k + 200.0f) * (PP_FAR * g_pp_k + 200.0f)) return e->tp = 1; return e->tp = PpOk(e->bp, PlayerChar(), &d_, &h_) ? 2 : 0; }   // near a boss: only there, and only while you cannot see it (boss_limit.h)
    if (!e->hasO) { e->near_ = 0; e->goneT = 0; memcpy(e->g, e->p, 12); memcpy(e->o, e->p, 12); e->hasO = 1; float s[2]; for (int k = 0; k < 2 && PpShrine(CurWorld(), e->o[0], e->o[2], PP_SHRINE, s); ++k) PpAway(e->o, s, PP_SHRINE + 300.0f); if (PpHome(e->o[0], e->o[2], PP_SHRINE * g_pp_k)) PpAway(e->o, g_pp_home, PP_SHRINE * g_pp_k + 300.0f);
        if (ScD2(e->o, e->p) > PP_PUSH * PP_PUSH || PpShrine(CurWorld(), e->o[0], e->o[2], PP_SHRINE, 0)) e->hasO = 2; }   // 2 = the group stands at a shrine: nobody of ours there
    if (e->hasO == 2) return 0; float p[3]; e->tp = ElPlanAt(q, pl, p); if (e->tp == 2) { float d_; const char* h_; const float at[3] = {p[0], e->o[1], p[2]}; if (!PpOk(at, PlayerChar(), &d_, &h_)) { ++e->tries; e->tp = ElPlanAt(q, pl, p); if (e->tp == 2) return 0; } }   // nothing hides him there: no search for it
    if (!e->tp || ScD2(p, e->g) > PP_PUSH * PP_PUSH) { ++e->tries; return 0; } memcpy(e->p, p, 12); return e->tp; }   // both moves together: he still belongs to his group
// how many of the game's own stand within r of p; does one of them know about you
static int ElOwnNear(const float* p, float r, int* aware) { uint64_t l[RX_LIST_GUARD]; const uint64_t me = PlayerChar(); int k = 0; *aware = 0; if (!me) return 0; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float q[3]; if (!RxRdF(l[i] + 0x110, &q[0]) || !RxRdF(l[i] + 0x118, &q[2]) || ScD2(q, p) > r * r || !RxAliveEnemy(l[i], me) || ElNotOriginal(l[i]) || ElNewBoss(l[i])) continue; const int tm = ActorTeam(l[i]); if (tm == ActorTeam(me) || tm == 2 || ElAmbient(l[i])) continue; ++k; *aware |= RxAwareRead(l[i]) == 1; } return k; }
// nobody of his group is there, but you have not been near it since it was decided: they are only out of the game's range (ElGroupDead)
static int ElAway(int q) { int aw; return g_elqa[q].hasO && !g_elqa[q].near_ && !ElOwnNear(g_elqa[q].o, 5000.0f, &aw); }
// a spawn of a group belongs beside somebody of that group: 22 m at the most from one of the game's own who lives. 167 of the 193 adds of his session of 2026-12-24 20:33 did, the others stood 23-140 m off
static int ElWithOwn(int q) { int aw; const float* p = g_elqa[q].p; return ElOwnNear(p, EL_WITH, &aw) > 0 || (ElAway(q) && ScD2(p, g_elqa[q].g) <= EL_WITH * EL_WITH); }
// is his group dead? Gone is not dead: after a load the game builds everybody and puts away again who stands beyond his kind's distance (48-87 m), and at a run they come and go at that edge. 26 of the 30 spawns dropped as
// "his group is dead" in his session of 2026-12-24 22:48 had been decided less than 3 s before, an elite among them (user 23:34: "I persisted the spawns but after a few rests he no longer spawned"). Dead only when nobody of
// them is there for 1.5 s and you have been within 30 m of the place
static int ElGroupDead(int near_, int own, ULONGLONG now, ULONGLONG* goneT) { if (!near_ || own) { *goneT = 0; return 0; } if (!*goneT) *goneT = now ? now : 1; return now - *goneT >= 1500; }
// ---- how strong they are: one line per event, 1.5 s after its last add stood. The game scales the HP of an area by one factor; does it do so for types that do not belong there? ----
static struct { uint32_t h, chr; int camp; ULONGLONG t; } g_el_str[24]; static int g_el_strn;
static void ElStrNote(uint32_t h, uint32_t chr, int camp) { if (g_el_strn < 24) { g_el_str[g_el_strn].h = h; g_el_str[g_el_strn].chr = chr; g_el_str[g_el_strn].camp = camp; g_el_str[g_el_strn++].t = GetTickCount64(); } }
// The level is the game's own number for how strong an enemy is ([[actor+3A0]+34], written at 8A319C / 6F5426 from the place and the difficulty; HP comes from it, damage LIKELY too), the four after it are
// its extra factors (+378C ..: reinforced enemies of a base)
static int ElStrOf(uint64_t a, uint32_t chr, char* out, int cap, int w) {   // "Gaki 3560 = 3.56x [L143 1.00 1.00 0.00 1.00]"
    const int t = PlFind(chr); uint64_t c = 0, m = 0, st = 0; uint32_t key = 0, lv = 0; float f[4] = {0, 0, 0, 0}; if (t < 0 || !kPlType[t].hp || w >= cap - 1 || !RxRd32(a, &key) || key >> 4 != chr || !ActorHp(a, &c, &m) || !m) return w;   // his handle may be somebody else's by now
    if (Rd64(a + 0x3A0, &st) && st) { RxRd32(st + 0x34, &lv); for (int i = 0; i < 4; ++i) RxRdF(st + 0x378C + 4 * i, &f[i]); }
    if (cap - w > 60) return w + snprintf(out + w, (size_t)(cap - w), "%s%s %llu = %.2fx [L%u %.2f %.2f %.2f %.2f]", w ? ", " : "", kPlName[kPlType[t].name], (unsigned long long)m, (double)m / kPlType[t].hp, lv, f[0], f[1], f[2], f[3]);
    return w + snprintf(out + w, (size_t)(cap - w), "%s%s %llu = %.2fx", w ? ", " : "", kPlName[kPlType[t].name], (unsigned long long)m, (double)m / kPlType[t].hp); }
// ours come without a placement, so the game leaves out the 0.85 its ordinary field enemies have (177 of 206 events: ours had 1 / 0.85 of the HP of the same enemy beside him). They get the factor of the
// weakest of the game's own around them, never more than they have. own / our = HP over base HP. 0 = leave him
static int ElFitPct(float own, float our) { if (!(own > 0) || !(our > 0)) return 0; const int p = (int)(100.0f * own / our + 0.5f); return p >= 70 && p <= 97 ? p : 0; }
static uint64_t g_el_fitp; static float g_el_fitr;   // [Spawns] AddHpFit; the last factor of this map, for a group whose own are dead already
static float ElRatio(uint64_t a) { uint32_t k = 0; uint64_t c = 0, m = 0; if (!RxRd32(a, &k)) return 0; const int t = PlFind(k >> 4); return t >= 0 && kPlType[t].hp && ActorHp(a, &c, &m) && m ? (float)m / kPlType[t].hp : 0; }
static __attribute__((noinline)) int ElFitHp(uint64_t a, int pct) {   // the part he has lost stays lost
    uint64_t h = 0, cur = 0, mx = 0; __try { if (!Rd64(a + 0x3A0, &h) || !h || !Rd64(h + 0x58, &cur) || !Rd64(h + 0x50, &mx) || !mx || !cur || cur > mx) return 0;
        *(volatile uint64_t*)(h + 0x58) = (uint64_t)ElHpMax(cur, pct); *(volatile uint64_t*)(h + 0x50) = (uint64_t)ElHpMax(mx, pct); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void ElStrTick(ULONGLONG now) {
    if (!g_el_strn) return; const int camp = g_el_str[0].camp; ULONGLONG last = 0; for (int i = 0; i < g_el_strn; ++i) if (g_el_str[i].camp == camp && g_el_str[i].t > last) last = g_el_str[i].t;
    if (now - last < 1500) return; if (now - last < 3500 /* 20 s until 2026-12-28: one who waits for his place must not keep the others 18 % too strong; he is an event of his own then */) for (int q = 0; q < g_elq_n; ++q) if (g_elqa[q].camp == camp && g_elqa[q].add == 1) return;   // the rest of the event is still to come
    char our[420] = "", nat[260] = ""; int wo = 0, wn = 0, k = 0, nn = 0, have = 0, no = 0; float at[3] = {0, 0, 0}, own = 0; uint32_t seen[3]; uint64_t oa[24];
    for (int i = 0; i < g_el_strn; ++i) { if (g_el_str[i].camp != camp) { g_el_str[k++] = g_el_str[i]; continue; } const uint64_t a = ActorByHandle(g_el_str[i].h); if (!a) continue; wo = ElStrOf(a, g_el_str[i].chr, our, sizeof our, wo); oa[no++] = a; if (!have) { have = 1; for (int j = 0; j < 3; ++j) have &= RxRdF(a + 0x110 + 4 * j, &at[j]); } }
    g_el_strn = k; const uint64_t pl = PlayerChar(); if (!wo || !have || !pl) return;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n && nn < 3; ++i) { uint32_t ck = 0; float p[3]; if (!RxAliveEnemy(list[i], pl) || !RxRd32(list[i], &ck) || PlFind(ck >> 4) < 0 || ElNotOriginal(list[i])) continue; int ok = 1; for (int j = 0; j < 3; ++j) ok &= RxRdF(list[i] + 0x110 + 4 * j, &p[j]); for (int j = 0; j < nn; ++j) ok &= seen[j] != ck >> 4;
        if (!ok || (p[0] - at[0]) * (p[0] - at[0]) + (p[2] - at[2]) * (p[2] - at[2]) > 5000.0f * 5000.0f) continue; const int w2 = ElStrOf(list[i], ck >> 4, nat, sizeof nat, wn); if (w2 > wn) { wn = w2; seen[nn++] = ck >> 4; } }
    int fit = 0, nf = 0; if (g_el_fit && camp < GV_CAMP) {
        for (int i = 0; i < n; ++i) { float x, z; if (!RxAliveEnemy(list[i], pl) || ElNotOriginal(list[i]) || !RxRdF(list[i] + 0x110, &x) || !RxRdF(list[i] + 0x118, &z) || (x - at[0]) * (x - at[0]) + (z - at[2]) * (z - at[2]) > 5000.0f * 5000.0f) continue; const float r = ElRatio(list[i]); if (r > 0 && (!own || r < own)) own = r; }
        if (own > 0) { g_el_fitp = g_ps_place; g_el_fitr = own; } else if (g_el_fitp == g_ps_place) own = g_el_fitr;
        for (int i = 0; i < no; ++i) { const int p = ElFitPct(own, ElRatio(oa[i])); if (p && ElFitHp(oa[i], p)) { fit = p; ++nf; } } }
    if (nf) ElLog("STRENGTH %s %d: %d of ours now have %d%% of that, like the game's own", camp < EL_NCAMP ? "camp" : "pocket", camp < EL_NCAMP ? camp : camp - EL_NCAMP, nf, fit);
    ElLog("STRENGTH %s %d: added %s | the game's own: %s", camp < EL_NCAMP ? "camp" : "pocket", camp < EL_NCAMP ? camp : camp - EL_NCAMP, our, wn ? nat : "nobody left to compare");
}
static int ElOursNear(float x, float z) {   // ours who live or are about to appear within EL_FA_R
    uint64_t l[RX_LIST_GUARD]; const uint64_t pl = PlayerChar(); int k = 0; if (!pl) return 0; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float a, b; if (RxRdF(l[i] + 0x110, &a) && RxRdF(l[i] + 0x118, &b) && (a - x) * (a - x) + (b - z) * (b - z) < EL_FA_R * EL_FA_R) { uint32_t h_ = 0; k += RxAliveEnemy(l[i], pl) && ElNotOriginal(l[i]) && !(RxRd32(l[i] + 4, &h_) && (FbMember(h_) || AdGuest(h_))); } }
    for (int q = 0; q < g_elq_n; ++q) { const float a = g_elqa[q].p[0] - x, b = g_elqa[q].p[2] - z; k += a * a + b * b < EL_FA_R * EL_FA_R; }
    return k; }
static uint64_t SdSeedAt(int fixed); static int SdFixedPlace(void);   // spawn_seed_game.h
static int g_lw_new; static uint32_t g_lw_newc[LW_ADDS];   // the late ones of the event just rolled
static int ElAddsRoll(int owner, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {   // 0 = not decided, 1 = decided (what was queued is the result), 2 = this group was already decided under another name
    const int kind = ElAddsKind(live, hum, yok, g_el_ya); const int human = kind == 1; const char* kn = human ? "human" : "yokai";
    if (!g_el_ha || g_el_dry || !kind || !ElQueueFor(owner, PL_MAXA)) return 0;   // the queue is full: asked again, nothing is lost
    for (int i = 0; i < EL_HA_N; ++i) if (g_el_ha_t[i] && now - g_el_ha_t[i] < (ULONGLONG)g_el_reset) { const float dx = g_el_ha_p[i][0] - mx, dz = g_el_ha_p[i][1] - mz, d2 = dx * dx + dz * dz, m = PsSame(g_el_ha_n[i]);
        if (d2 < m * m) { ElLog("%s adds %d: %d live, the group %.0f m away was decided already (%d add(s)) -> one event for both", kn, owner, live, sqrtf(d2) / 100.0f, g_el_ha_n[i]); return 2; } }   // this group was already decided (camp or pocket)
    const int hi = g_el_ha_ring_n++ & (EL_HA_N - 1); g_el_ha_p[hi][0] = mx; g_el_ha_p[hi][1] = mz; g_el_ha_t[hi] = now; g_el_ha_n[hi] = 0;
    if (NbOwner(owner) >= 0) { NbSay(NbOwner(owner), 0, "this group is in no table: nobody is rolled here"); return 1; }
    if (NwSay(owner, mx, mz)) return 1;   // new_boss.h
    if (AbSolo(mx, mz)) { ElLog("%s adds %d: %d live, a lone enemy within 30 m is a trap (bait or an empty spot) -> nobody is added", kn, owner, live); return 1; }
    const int pct = human ? ElAddPct(live, g_el_ha2, g_el_ha3, g_el_ha4, g_el_ha5) : ElAddPct(live, g_el_yp2, g_el_yp3, g_el_yp4, g_el_yp5); const int roll = (int)(ElRnd() % 100u);
    if (roll >= pct) { ElLog("%s adds %d: %d live, %d human(s): roll %d >= %d%% -> none", kn, owner, live, hum, roll, pct); return 1; }
    const int thin = AbThin(mx, mz), near_ = ElOursNear(mx, mz), field = !(uint32_t)g_ps_place, room = ElFieldRoom(near_, field), keep = thin ? SdThinN(live) : 0, want = thin ? keep : ElFieldAddCount(live, (int)(ElRnd() % 100u) < g_el_yextra, g_el_hamax, field), n = want < room ? want : room; if (n <= 0) return 0;
    PlOut o; if (owner >= EL_NCAMP + EL_NPOCKET && SdSeedAt(SdFixedPlace() || SdCruHere())) {   // a group found while you play is in no table: from the seed and its place, the same for everybody
        memset(&o, 0, sizeof o); const ElPocket* k = ElPk(owner - EL_NCAMP); const uint32_t id = 0x80000000u | (uint32_t)(k->cx / 100) << 15 | (uint32_t)(k->cz / 100 & 0x7FFF);
        o.n = SdLocal(SdSeedAt(SdFixedPlace() || SdCruHere()), id, CurWorld(), (float)k->cx, (float)k->cz, human, n, n, live, g_el_nat, g_el_nn, o.a); }
    else ElPlan(owner, human, 0, live, n, thin ? n : room < g_el_hamax ? room : g_el_hamax, mx, mz, &o); if (!thin && o.n > room) { ElLog("%s adds %d: %d of ours within 50 m already -> room for %d of these %d", kn, owner, near_, room, o.n); PlFit(&o, room); } if (thin && o.n > n) { ElLog("%s adds %d: an ambush waits near by -> %d of these %d", kn, owner, n, o.n); PlFit(&o, n); }
    ElLog("%s adds %d: %d live, %d human(s): roll %d < %d%% -> %d add(s), %d of them later", kn, owner, live, hum, roll, pct, o.n, o.late);
    for (int k = 0; k < o.n; ++k) ElLog("%s adds %d: add %d/%d = type %u, role class %d (0 presser, 1 skirmisher, 2 control, 3 core)%s", kn, owner, k + 1, o.n, o.a[k], ElRole(o.a[k]), ElPlTag(&o, k));
    ElRcSent(&o); ElQueueAdds(owner, o.a, o.n - o.late, 0, 0, mx, my, mz, pp); g_el_ha_n[hi] = (uint8_t)o.n;
    g_lw_new = o.late; memcpy(g_lw_newc, o.a + (o.n - o.late), sizeof(uint32_t) * (size_t)o.late); if (o.late) LwAdd(owner, g_lw_newc, 0, o.late, mx, my, mz, now);   // ElHumanAdds writes them into the memory
    return 1;
}
// ---- the memory of persist.h, game side ----
static int g_ps_load = 1;   // a load since the last look
static void PsPlaceTick(void) {   // which map and mission we are in (mission state +28, common/boss_hud_read.h)
    uint64_t mm = 0, ms = 0; uint32_t mi = 0; const int w = CurWorld(); if (w <= 0) return;
    // 0 = the open field. Unreadable for a moment: the last one of this map, but never across a load (2026-12-23: back from a battle scroll the field kept its number)
    if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms || !RxRd32(ms + 0x28, &mi)) { g_ps_known = 0; mi = !g_ps_load && (uint32_t)(g_ps_place >> 32) == (uint32_t)w ? (uint32_t)g_ps_place : 0; } else g_ps_known = 1;
    g_ps_load = 0;
    const uint64_t p = (uint64_t)(uint32_t)w << 32 | mi; if (p == g_ps_place) return;
    g_ps_place = p; int k = 0; for (int i = 0; i < g_ps_n; ++i) k += g_ps[i].place == p; ElLog("PERSIST %s: map 0x%X mission 0x%X, %d group(s) remembered here, %d in all", g_ps_on ? "on" : "off", (unsigned)w, mi, k, g_ps_n);
}
static void PsPos(int owner, float* x, float* z) { *x = (float)(owner < EL_NCAMP ? kElCamp[owner].cx : ElPk(owner - EL_NCAMP)->cx); *z = (float)(owner < EL_NCAMP ? kElCamp[owner].cz : ElPk(owner - EL_NCAMP)->cz); }
static void SdSeen(const PsRec* r); static void LwPs(int owner, const int* ps, int n);
// remember one part of a decision: the queue entries from q0 on (none = "nothing here")
static void PsNote(int owner, int base, int part, int kind, int q0, ULONGLONG now) {
    uint32_t c[PS_MAXA]; int q[PS_MAXA], n = 0; const int max = part == PS_ADDS ? PS_MAXA : PS_MAXB; float x, z; if (!g_ps_place) return;
    for (int i = q0; i < g_elq_n && n < max; ++i) if (g_elqa[i].camp == owner && g_elqa[i].add == (part == PS_ADDS)) { c[n] = g_elqa[i].chr; q[n++] = i; }
    PsPos(owner, &x, &z); PsRec* r = PsPut(g_ps_place, owner, x, z, base, part, kind, c, n, now);
    if (!r) { static int once; if (!once++) ElLog("PERSIST memory full (%d groups): new groups are not remembered", PS_N); return; }
    for (int i = 0; i < n; ++i) g_elqa[q[i]].ps = PsRef(r, part, i);
    SdSeen(r);
}
static int PsAlive(uint32_t h, uint32_t chr) { uint32_t k = 0; const uint64_t a = h ? ActorByHandle(h) : 0; return a && RxRd32(a, &k) && k >> 4 == chr && BxExtraAlive(a, PlayerChar()); }
// place what is remembered for this group. want = the parts that would be decided now. Returns the parts the memory answers for ("nothing" is an answer too), -1 = wait
static int PsPlay(int owner, int base, int want, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {
    if (g_el_dry || live < 1) return 0;
    { const PsRec* e = PsExact(g_ps_place, owner); if ((!e || e->src != SD_SRC_PIN) && NwSay(owner, mx, mz)) return PS_ADDS | PS_BOSS; }   // new_boss.h: nobody of ours round a new boss. A saved encounter you typed in wins
    if (!base && GhNb(owner) < 0 && AbSolo(mx, mz)) { const PsRec* e = PsExact(g_ps_place, owner); if (!e || e->src != SD_SRC_PIN) { static int said[8], sn; int q = 0; while (q < 8 && said[q] != owner + 1) ++q; if (q == 8) { said[sn++ & 7] = owner + 1; ElLog("group %d: a lone enemy within 30 m is a trap (bait or an empty spot) -> no adds, no boss", owner); } return PS_ADDS | PS_BOSS; } }   // a saved encounter you typed in wins
    float x, z; PsPos(owner, &x, &z); PsRec* r[2] = {0, 0}; int out = 0, need = 0; static const int kPart[2] = {PS_ADDS, PS_BOSS};
    for (int p = 0; p < 2; ++p) { if (!(want & kPart[p])) continue; PsRec* e = PsFind(g_ps_place, owner, x, z, base, kPart[p]); if (!e) continue;
        out |= kPart[p]; if (e->used & kPart[p]) continue;
        const uint64_t m0 = e->mis[p]; const int fit = PsFits(e, kPart[p], ElAddsKind(live, hum, yok, 1), hum, now);
        if (!fit) { if (!m0) ElLog("PERSIST %s %d: the group looks different (%d live, %d human(s), %d yokai) -> waiting for the rest of it", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, live, hum, yok); return -1; }
        if (fit < 0 && e->owner != owner) { out &= ~kPart[p]; continue; }   // another group's memory that still does not fit us: his stays his, we decide for ourselves
        if (fit < 0) { e->used |= (uint8_t)kPart[p]; e->mis[p] = 0; ElLog("PERSIST %s %d: still a different kind of group -> nothing this visit", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP); continue; }
        r[p] = e; need += p ? e->nb : e->na - e->nl; }
    if (need && !ElQueueFor(owner, need)) return -1;
    ElCluster* cl = base && need ? ElClusterAt(x, z, now) : 0;
    for (int p = 1; p >= 0; --p) { PsRec* e = r[p]; if (!e) continue; e->used |= (uint8_t)kPart[p]; e->seen = now; const int n = p ? e->nb : e->na - e->nl; int put = 0;
        if (!p) { uint8_t sk[PS_MAXA]; int ps[PS_MAXA]; for (int k = 0; k < n; ++k) { sk[k] = (uint8_t)(PsAlive(e->ha[k], e->a[k]) || HcKilled(e->ha[k])); ps[k] = PsRef(e, PS_ADDS, k); if (sk[k]) continue; if (GvBiwaKey(e->a[k])) GvNote(mx, mz);
                ElLog("PERSIST %s %d: add %d/%d again = %u ", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, k + 1, n, e->a[k]); }
            put = ElQueueAdds(owner, e->a, n, sk, ps, mx, my, mz, pp);
            if (e->nl) { int q[LW_ADDS] = {0}; for (int k = 0; k < e->nl && k < LW_ADDS; ++k) q[k] = PsRef(e, PS_ADDS, n + k); LwAdd(owner, e->a + n, q, e->nl, mx, my, mz, now); } }
        for (int k = 0; p && k < n; ++k) { const uint32_t chr = e->b[k]; if (PsAlive(e->hb[k], chr) || HcKilled(e->hb[k])) continue;   // still standing, or you killed him: he is back after a rest or a load, not before
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, n == 1 ? 0.0f : -40.0f + 80.0f * (float)k / (float)(n - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = chr; g_elqa[g_elq_n].p[1] = ElSnapNear(&ox, &oz, my, 1); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = owner; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = g_elqa[g_elq_n].hasO = g_elqa[g_elq_n].tries = g_elqa[g_elq_n].tp = g_elqa[g_elq_n].bl = 0; g_elqa[g_elq_n].ps = PsRef(e, kPart[p], k);
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n; ++put;
            ElLog("PERSIST %s %d: boss %d/%d again = %u %s", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, k + 1, n, chr, ElFindChr(chr) >= 0 ? kEl[ElFindChr(chr)].name : ""); }
        if (!n && (p || !e->nl)) ElLog("PERSIST %s %d: %s as before: none", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, p ? "bosses" : "adds"); else if (!put) ElLog("PERSIST %s %d: its %d %s still stand", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, n, p ? "boss(es)" : "add(s)");
        if (p) { for (int k = 0; k < n; ++k) ElBossAdd(mx, mz, now); if (n) { if (base) g_el_basecd_until = now + (ULONGLONG)g_el_basecd; else ElBossNote(mx, mz, now); if (owner >= EL_NCAMP) g_el_cd_until = now + (ULONGLONG)g_el_cd; } if (cl) cl->boss += n; }
        else { if (cl) cl->adds += n; const int i = g_el_ha_ring_n++ & (EL_HA_N - 1); g_el_ha_p[i][0] = mx; g_el_ha_p[i][1] = mz; g_el_ha_t[i] = now; g_el_ha_n[i] = (uint8_t)e->na; }
        if (put) SdSeen(e); }
    return out;
}
#include "late_tick.h"         // late arrivals
#include "fixed_nat_gen.h"     // where the game's own stand and look
#include "fixed_tick.h"        // the fixed places: ahead, and written down
#include "spawn_seed_game.h"   // spawn codes: saved encounters, the world code, the last encounters
static uint64_t ElRegionSeed(void) { static uint64_t ses; if (g_sd_on) return g_sd_seed; if (!ses) ses = SdNewSeed() | 1; return ses; }
static int ElHumanAdds(int owner, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {
    g_lw_new = 0; const int q0 = g_elq_n, r = ElAddsRoll(owner, live, hum, yok, mx, my, mz, pp, now); if (!r) return 0;   // 0 = not decided yet
    if (r == 2) { PsRec* e = PsExact(g_ps_place, owner); if (e && !e->src) e->done &= (uint8_t)~PS_ADDS; return 1; }   // the other name of this group holds the adds: what this one held before is out of date.
    // Until 2026-12-23 "none" was written here and stayed for the whole session
    PsNote(owner, 0, PS_ADDS, ElAddsKind(live, hum, yok, 1), q0, now);
    if (g_lw_new) { PsRec* e = PsExact(g_ps_place, owner); if (e && (e->done & PS_ADDS)) { const int k0 = PsLate(e, g_lw_newc, g_lw_new); int ps[LW_ADDS]; for (int k = 0; k < g_lw_new && k < LW_ADDS; ++k) ps[k] = k0 + k < PS_MAXA ? PsRef(e, PS_ADDS, k0 + k) : 0; LwPs(owner, ps, g_lw_new); SdSeen(e); } }
    return 1;
}
// reinforcements of a base: one plan, as in the open field; four names, and what is left of the base's allowance (a brute may go one over it). Stock HP. Its size is what stands there, or
// what the game's tables put there if less has loaded yet (as in the spawn codes). 0 = not decided yet (queue full)
static int ElBaseAdds(int c, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {
    if (g_el_dry || live < 1 || !ElQueueFor(c, PL_MAXA)) return 0; if (NbOwner(c) >= 0 || NwSay(c, mx, mz)) return 1;   // boss_limit.h, new_boss.h: nobody is rolled there
    const float cx = (float)kElCamp[c].cx, cz = (float)kElCamp[c].cz; ElCluster* cl = ElClusterAt(cx, cz, now); const int size = live > SdSize(g_el_area[c]) ? live : SdSize(g_el_area[c]);
    const int room = cl ? ElRoom(99, EL_CL_ADDS, cl->adds + PsWaiting(g_ps_place, cx, cz, EL_CL_R, PS_ADDS, 1)) : 99, human = ElAddsKind(live, hum, yok, 1) == 1, q0 = g_elq_n;   // PsWaiting: remembered at the other camps of this base, not standing yet
    int nadd = ElBaseAddCount(size, !hum && yok ? g_el_ybase : g_el_baseadd, g_el_baseaddmax); if (nadd > room) nadd = room;
    ElLog("camp %d (%s, BASE): %d live, size %d -> %d reinforcement(s)%s", c, kElCamp[c].stem, live, size, nadd, cl && cl->adds ? ", the rest of this base's allowance" : "");
    if (nadd > 0) { PlOut o; ElPlan(c, human, 1, live, nadd, room < g_el_baseaddmax ? room : g_el_baseaddmax, mx, mz, &o);
        for (int k = 0; k < o.n; ++k) ElLog("camp %d (BASE): add %d/%d = type %u, role class %d (0 presser, 1 skirmisher, 2 control, 3 core)%s", c, k + 1, o.n, o.a[k], ElRole(o.a[k]), ElPlTag(&o, k));
        ElRcSent(&o); const int put = ElQueueAdds(c, o.a, o.n, 0, 0, mx, my, mz, pp); if (cl) cl->adds += put; }
    PsNote(c, 1, PS_ADDS, human ? 1 : 2, q0, now); return 1;
}
#include "greater.h"    // the places of the greater Crucibles
#include "dojo.h"       // nobody of ours in the dojo
#include "base_tick.h"  // a base comes one section at a time
#include "graves.h"   // red graves: the log and the Biwa Boku-boku at grave groups
#include "found_tick.h"
#include "crucible.h"    // the waves of lesser crucibles and battle scrolls
#include "jailer.h"      // somebody else for the Jailer Oni
#include "grudge.h"      // fewer Grudge Spirits in the greater Crucibles
#include "boss_swap.h"   // [Spawns] BossSwaps
static int NbFind(uint32_t pid);
static int ElNewBoss(uint64_t c) { uint32_t id = 0; return RxRd32(c + 4, &id) && id && ((g_bs_on && BsFind(id) >= 0) || (RxHasBossBar(c) && NbFind(id) < 0)); }   // or a boss with a bar where the game itself has none: whoever puts more of them somewhere, they block nothing and bring nobody
#include "field_return.h"   // [Spawns] FieldBossesReturn
#include "boss_limit.h"     // [Spawns] NearBossMax: few of ours near a boss of the game, always the same
#include "hell_keep.h"      // nobody of ours in a lesser crucible before its waves
#include "new_boss.h"       // nobody of ours round the bosses the mod adds
static int ElIsFront(int q) { return g_elqa[q].front && g_elqa[q].camp == GV_CAMP + 1 && g_elqa[q].add == 1; }   // the slots of the queue are not cleared: another group's spawn may carry an old mark
static int ElNextFront(void) { for (int q = 0; q < g_elq_n; ++q) if (ElIsFront(q)) return q; return -1; }
// spawns that never found their ground, of a group you have left: out of the queue. The memory (persist.h) places them on the next visit
static void ElQDropAt(int q) { const int ps = g_elqa[q].ps - 1; if (ps >= 0 && ps / 32 < g_ps_n) g_ps[ps / 32].used &= (uint8_t)~(ps % 32 >= 16 ? PS_BOSS : PS_ADDS); memmove(&g_elqa[q], &g_elqa[q + 1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1 - q)); --g_elq_n; }
static void ElQDrop(int owner) { for (int q = g_elq_n - 1; q >= 0; --q) if (g_elqa[q].camp == owner) { ElLog("held spawn chr %u of %s %d dropped: its group starts over", g_elqa[q].chr, owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP); ElQDropAt(q); } }
static int ElDecided(int owner) { return owner < EL_NCAMP ? g_elc[owner].st != AD_ST_IDLE || g_elc[owner].adone : owner < GV_CAMP && g_elp[owner - EL_NCAMP].st != AD_ST_IDLE; }
// he looks where the enemy of the game next to him looks, not at you (2026-12-24: every added enemy stood turned to the player before anybody had noticed him, which gave them away). Is one of them aware of
// you, or nobody left: to you, as before
static int ElFaceOf(int aware, float fx, float fz, uint32_t rnd, float* yaw) { if (aware || !(fx * fx + fz * fz > 0.25f)) return 0; *yaw = atan2f(fx, fz) * 57.2957795f + (float)(int)(rnd % 51u) - 25.0f; return 1; }
static int ElFace(const float* p, float* yaw) {   // 1 = somebody there knows about you: he looks at you
    uint64_t l[RX_LIST_GUARD]; const uint64_t me = PlayerChar(); float pp[4], bd = 3000.0f * 3000.0f, fx = 0, fz = 0; int aware = 0; if (!me || !PlayerPos(pp)) return 0; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float a, b, x, z; if (!RxRdF(l[i] + 0x110, &a) || !RxRdF(l[i] + 0x118, &b)) continue; const float d = (a - p[0]) * (a - p[0]) + (b - p[2]) * (b - p[2]); if (d > 3000.0f * 3000.0f || !RxAliveEnemy(l[i], me) || ElNotOriginal(l[i])) continue;
        aware |= RxAwareRead(l[i]) == 1; if (d < bd && RxRdF(l[i] + 0x140, &x) && RxRdF(l[i] + 0x148, &z)) { bd = d; fx = x; fz = z; } }
    if (!ElFaceOf(aware, fx, fz, ElRnd(), yaw)) *yaw = atan2f(pp[0] - p[0], pp[2] - p[2]) * 57.2957795f; return aware; }
// Who had no place before the fight began joins it (user 2026-12-28 07:54: "sometimes only encountering adds after you start fighting the regular enemies a bit is cool"; "Adds should be guaranteed"). Until then somebody still
// waiting for ground out of your sight was given up when his group noticed you or died. Now, 1.5 s after it has, one every 0.9 s: yokai with a wave entrance rise near you, everybody else runs in from behind, as after a fall
// through the floor (ElFell)
static void ElJoin(const float* pp, ULONGLONG now) {
    static ULONGLONG last, since; static int of = -1; if (g_elj.on || now - last < 450) return; int any = 0;
    static int16_t jo[EL_QMAX]; static float jd[EL_QMAX]; for (int i = 0; i < g_elq_n; ++i) { const float d = ScD2(g_elqa[i].hasO ? g_elqa[i].o : g_elqa[i].p, pp); int k = i; while (k > 0 && jd[k - 1] > d) { jd[k] = jd[k - 1]; jo[k] = jo[k - 1]; --k; } jd[k] = d; jo[k] = (int16_t)i; }
    for (int i_ = 0; i_ < g_elq_n; ++i_) { const int q = jo[i_]; __typeof__(g_elqa[0])* e = &g_elqa[q]; int aw = 0; if (!ElPopRule(q) || !e->hasO || e->hasO == 2 || (e->fx == 1 && !ElEnt(e->chr)) || ScD2(e->o, pp) > (e->hm && PsHomeOf(e->ps) ? 5500.0f * 5500.0f : 4500.0f * 4500.0f) /* 45 to 50 m off and in your sight he could neither appear nor join */) continue; const int own = ElOwnNear(e->o, 3500.0f, &aw); if (own ? !aw : !e->near_) continue; if (SnBusy(e->camp)) continue;   /* a base: when there is room for him */ if (e->hm && !PsHomeOf(e->ps) && FxWant(e->ps) == 2) continue;   /* his place is being looked for */ if (e->hm && !ElEnt(e->chr) && PsHomeOf(e->ps) && now - e->due < 2500) continue;   /* a man has no entrance: he gets the time to appear at his place while you look elsewhere */
        any = 1; if (of != e->camp) { of = e->camp; since = now; return; } if (now - since < 1500) return;
        const int ent = ElEnt(e->chr); float at[3]; memcpy(at, e->o, 12); at[1] = pp[1]; int his = e->fx == 1 || (e->hm && ent && PsHomeOf(e->ps)); if (his && ScD2(e->hm && PsHomeOf(e->ps) ? PsHomeOf(e->ps) : e->bp, pp) < EL_JOINMIN * EL_JOINMIN) his = 0;   /* you stand at his place */
        if (his) memcpy(at, e->hm && PsHomeOf(e->ps) ? PsHomeOf(e->ps) : e->bp, 12); else ElJoinAt(pp, 0, at); memcpy(e->p, at, 12); e->hp = e->add == 1 ? LW_HP : EL_RISE + ElHpOf(e->hp); e->near_ = 1; e->goneT = now; e->tries = e->tp = 0; last = now;
        const int t = PlFind(e->chr); ElLog("JOIN %s of %s %d had no place before the fight (%s): he %s", t >= 0 ? kPlName[kPlType[t].name] : ElFindChr(e->chr) >= 0 ? kEl[ElFindChr(e->chr)].name : "?", e->camp < EL_NCAMP ? "camp" : "pocket", e->camp < EL_NCAMP ? e->camp : e->camp - EL_NCAMP, own ? "his group knows about you" : "his group is dead", his ? "rises at his place" : ent ? "rises behind you, 24 m off" : "runs in from 24 m off"); return; }
    if (!any) of = -1; }
// he comes to a place that is known. 1 = now: its ground is there, nobody else stands on it (after ten tries a neighbour does not matter any more). 0 = not yet
static int ElAtHome(float p[3]) {
    const uint64_t me = PlayerChar(); if (!me) return 0; ScInstall(); g_elj.on = 0; g_el_isle.on = 0; float g; if (g_sc_on && g_sc_fn) { if (!ScGround(ScGameRay, p[0], p[1], p[2], &g) || fabsf(g - p[1]) > 120.0f) return 0; p[1] = g; }
    if (g_pp_tries < 10) { uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); for (int i = 0; i < n; ++i) { float q[3]; int ok = 1; for (int k = 0; k < 3 && ok; ++k) ok = RxRdF(l[i] + 0x110 + 4 * k, &q[k]); if (ok && ScD2(q, p) < 120.0f * 120.0f && fabsf(q[1] - p[1]) < 200.0f && RxAliveEnemy(l[i], me)) return 0; } }
    ElUsed(p); return 1; }
// somebody of an ambush who does not come from the front: a man never nearer than 11 m, never within 16 m where you look; a yokai rises out of the ground, 5 m will do. Asked when his spot has been found, for where you will be
// by then: the search takes up to half a second and you run 5 m in it (user 2027-01-01, 21:54: "ninjas just appeared 3m in front of me"). 0 = not there: behind you, wherever you look now; after 8 tries he takes what there is beyond 8 m
static int ElAmbMay(float d, float off, int man, int tries) { if (!man) return d >= 500.0f; if (tries >= 8) return d >= 800.0f; return d >= 1100.0f && (d >= 1600.0f || fabsf(off) >= 70.0f); }
static int ElAmbSpot(int q) {
    __typeof__(g_elqa[0])* e = &g_elqa[q]; const uint64_t me = PlayerChar(); float c[3]; if (!me) return 0; for (int k = 0; k < 3; ++k) if (!RxRdF(me + 0x110 + 4 * k, &c[k])) return 0; const int t = PlFind(e->chr), man = t < 0 || kPlType[t].human; const float y = c[1]; c[0] += g_el_vel[0] * EL_LEAD; c[2] += g_el_vel[1] * EL_LEAD;
    const float yaw = ElCamYaw(me), d = sqrtf(ScD2(e->p, c)), off = remainderf(atan2f(e->p[0] - c[0], e->p[2] - c[2]) * 57.2957795f - yaw, 360.0f); if (ElAmbMay(d, off, man, e->tries)) { ElLog("AMBUSH chr %u comes %.0f m from you, %.0f degrees off the middle of the picture", e->chr, d / 100.0f, off); return 1; }
    ++e->tries; const float a = (yaw + 180.0f + (float)((e->tries & 1 ? 1 : -1) * (15 * (e->tries % 5)))) / 57.2957795f; e->p[0] = c[0] + sinf(a) * 1800.0f; e->p[1] = y; e->p[2] = c[2] + cosf(a) * 1800.0f; return 0; }
// the next ones of the queue are loaded while the first is built (summon_abi.h enemy_preload): a body not in memory yet takes 0.1 to 0.4 s, and there are up to 20 after a rest. A list of its own, beside that of the ambush ahead
static void ElAhead(const int16_t* ord, int n) {
    static uint32_t was[N3_EN_PRELOAD]; static int nw; uint32_t c[N3_EN_PRELOAD]; int k = 0; for (int i = 0; i < n && k < N3_EN_PRELOAD; ++i) { const uint32_t q = g_elqa[ord[i]].chr; int dup = !q; for (int j = 0; j < k; ++j) dup |= c[j] == q; if (!dup) c[k++] = q; }
    if (k == nw && !memcmp(c, was, sizeof c[0] * (size_t)k)) return; const N3SummonApi* s = AiSummon(); if (!N3_SVC_HAS(s, N3SummonApi, enemy_preload)) return; s->enemy_preload(AI_TAG "Queue", c, k); memcpy(was, c, sizeof c[0] * (size_t)k); nw = k; }
static int ElByPlan(int q) { return g_elqa[q].goneT && ElRises(q) && g_elqa[q].camp < GV_CAMP; }   // ElJoin, ElFell: his plan says on which floor
static int ElNearest(const float* pp, int16_t* o, float* d) {   // every group that has something to do: near enough, or still on the books
    const float far_ = (float)(g_el_max + 4000); const int wo = CurWorld(); int n = 0;
    for (int i = 0; i < EL_NCAMP + EL_NPK; ++i) { const int q = i - EL_NCAMP; if (q < 0 ? !ElCampHere(i) : !((g_el_pockets || (g_gh_tab >= 0 && q >= EL_NGH0)) && ElPkHere(q, wo))) continue;
        const float x = (float)(q < 0 ? kElCamp[i].cx : ElPk(q)->cx) - pp[0], z = (float)(q < 0 ? kElCamp[i].cz : ElPk(q)->cz) - pp[2], r = x * x + z * z; if (r > far_ * far_ + 1e6f && (q < 0 ? g_elc[i].st == AD_ST_IDLE && !g_elc[i].adone : g_elp[q].st == AD_ST_IDLE)) continue;
        int k = n++; while (k > 0 && d[k - 1] > r) { d[k] = d[k - 1]; o[k] = o[k - 1]; --k; } d[k] = r; o[k] = (int16_t)i; }
    return n; }
static void ElTick(void) {
    { static int ld, rs; const int l = AiLoading(), r = RestNew(&rs); if (r || (l && !ld)) BxLost(r ? "you rest" : "a load"); ld = l; }   // before anything below sees that they are gone
    DojoTick(); const int noAdd = ElNoOurs();
    AiSpawnPoll(ElDone, ElFell); LwEnterTick(); ElHpTick(); BxTick(); HcTick(); const int may = g_el_extras && !noAdd && !AiSession(); GvParam(g_el_camps && may); GvInstall(); g_gv_live = g_el_camps && !g_el_dry && may;
    if (!g_el_extras) for (int q = g_elq_n - 1; q >= 0; --q) if (g_elqa[q].camp != GV_CAMP + 1) ElQDropAt(q);   // switched off: who has not come yet stays away
    { static int was = -1, why = 0; const int dj = noAdd == 4 ? g_do_here : 0; if (was != noAdd || (dj && dj != why)) { why = dj; if (noAdd != 3 && (noAdd || was > 0) && !(was == 3 && !noAdd)) ElLog("%s", noAdd == 1 ? "DEMON SCROLL: no adds, bosses, reinforcements or Biwa of ours in here" : noAdd == 4 ? g_do_here == 1 ? "DOJO: a dojo mission, no spawns of ours in here" : g_do_here == 2 ? "DOJO: training, no spawns of ours in here" : "DOJO: the dojo itself, no spawns of ours in here" : noAdd ? "BATTLEFIELD OF CARNAGE: no spawns of ours in here" : "demon scroll / carnage / dojo left: spawn rules back on"); was = noAdd; } }
    { static int cov; const int cv = AiLoading(); if (cv && !cov) g_el_t = 0; cov = cv; }   // a load is seen in its first frame, however short it is
    ElLoadKeep(AiLoading());
    static int missed, restSeen; static ULONGLONG sweep; const int rest = RestNew(&restSeen);   // a rest: at once, or what is still queued would stand at the shrine
    if (rest) { missed = 1; g_elq_n = 0; g_elj.on = 0; g_el_cur_camp = -1; AiSpawnDrop(); LwReset(); g_el_t = 0; g_mr_rest = GetTickCount64() + 1600; g_pp_fresh = g_mr_rest + 2900; sweep = GetTickCount64() + 1200; HcClear(); }   // held: the old enemies stand there for another 0.1 s, the new ones come after 0.7 s
    if (rest || AiLoading()) NbReset();
    if (sweep && GetTickCount64() >= sweep) { sweep = 0; const int k = AiSpawnSweep(); g_ours_n = g_ours_w = 0; /* the new ones come later (g_mr_rest) */ if (k) ElLog("REST: %d of ours the game had left standing are removed", k); }
    if (noAdd) { missed = 1; LwReset(); if (g_elq_n || g_ai_cur) AiSpawnDrop(); g_elq_n = 0; g_el_cur_camp = -1; return; }   // nothing is rolled, and nothing queued before the scroll began may appear in it
    if (!g_el_camps) { missed |= AiLoading(); return; }   // a load while the switch is off counts once it is on again
    // one enemy at a time goes to the summon service (ai_host.h), the next when the game has taken it
    { int w_ = 0; for (int q = 0; q < g_elq_n; ++q) { if (AddBlocked(g_elqa[q].chr)) { ElLog("queued type %u is never added -> dropped", g_elqa[q].chr); continue; }
        if (DlcShut(g_elqa[q].chr)) { const uint32_t s = g_elqa[q].add ? SdInstead(g_elqa[q].chr, g_elqa[q].camp, g_elqa[q].ps) : 0; ElLog("queued type %u is from a DLC that is not owned -> %u", g_elqa[q].chr, s); if (!s || DlcShut(s)) continue; g_elqa[q].chr = s; } if (w_ != q) g_elqa[w_] = g_elqa[q]; ++w_; } g_elq_n = w_; }   // the last gate, whatever list a type came from
    FxTick(GetTickCount64(), may && AiStop() >= 0); ElHomeGate(); NbGate();
    if (g_elq_n && AiStop() >= 0 && !AiLoading()) ElFitTick(GetTickCount64());
    for (int q = 0; q < g_elq_n; ++q) if (g_elqa[q].goneT && ElRises(q) && g_elqa[q].camp < GV_CAMP && !g_elj.on && GetTickCount64() - g_elqa[q].goneT > EL_RISEMS) {   // no ground for his entrance: he comes like everybody else, at his group
        __typeof__(g_elqa[0])* e = &g_elqa[q]; e->hp = e->hp == LW_HP ? 0 : ElHpOf(e->hp); e->goneT = 0; e->near_ = e->hasO = e->tries = e->tp = 0; memcpy(e->p, e->g, 12); ElLog("chr %u found no ground for his entrance: the ordinary way", e->chr); }
    int qi = -1;   // 2026-12-21: a spot with no walkable sample within 40 m is not spawned yet: it waits in the queue until you have been near it
    if (g_elq_n && g_el_cur_camp < 0 && !g_ai_cur && AiStop() >= 0 && !AiLoading() && !MrHold(GetTickCount64())) {
        if (g_elj.on) { for (int q = 0; q < g_elq_n && qi < 0; ++q) if (g_elqa[q].add != 2 && g_elqa[q].chr == g_elj.chr && g_elqa[q].camp == g_elj.camp && !memcmp(g_elqa[q].p, g_elj.plan, 12)) qi = q; if (qi < 0) g_elj.on = 0; }   // the search goes on for the same one
        else if ((qi = ElNextFront()) >= 0) {}   // an ambush waits for nobody
        else if (GetTickCount64() >= g_el_plnext) { float pl[3]; const uint64_t me_ = PlayerChar(); int ok = me_ != 0; for (int k = 0; k < 3 && ok; ++k) ok = RxRdF(me_ + 0x110 + 4 * k, &pl[k]);
            // whoever is nearest to you first (user 2027-01-01, 19:57: the adds he had fought for ten minutes were gone: 13 others, up to 88 m away, were built before them, and when their turn came he could see their places)
            static int16_t ord[EL_QMAX]; static float od[EL_QMAX]; const int no_ = ok ? g_elq_n : 0; for (int i = 0; i < no_; ++i) { __typeof__(g_elqa[0])* e = &g_elqa[i]; if (!e->due) e->due = GetTickCount64(); const float* w = e->hm ? PsHomeOf(e->ps) : 0; const float d = e->add == 2 ? -1.0f : ScD2(w ? w : e->hasO ? e->o : e->p, pl); int k = i; while (k > 0 && od[k - 1] > d) { od[k] = od[k - 1]; ord[k] = ord[k - 1]; --k; } od[k] = d; ord[k] = (int16_t)i; }
            ElAhead(ord, no_);
            for (int i_ = 0; i_ < no_ && qi < 0; ++i_) { const int q = ord[i_]; if (g_elqa[q].add == 2) { qi = q; break; } if (ElFitFind(q, 0) >= 0) continue; if (ElPopRule(q)) { int aw; if (!ElPopPlan(q, pl) || !ElReady(g_elqa[q].p)) continue; if (!(g_elqa[q].hm && PsHomeOf(g_elqa[q].ps)) && ((!ElOwnNear(g_elqa[q].o, 3500.0f, &aw) && !ElAway(q)) || aw)) continue; } else { g_el_by = ElByPlan(q); const int rd_ = ElReady(g_elqa[q].p); g_el_by = 0; if (!rd_) continue; } qi = q; }
            if (qi < 0) g_el_plnext = GetTickCount64() + 100; }   /* somebody came: the next one in the next frame (100 ms in between until 2027-01-01) */ }
    if (!g_elq_n) ElAhead(0, 0);
    if (qi >= 0 && !g_elj.on) { const uint64_t me_ = PlayerChar(); float q3[3]; int ok = me_ != 0; for (int k = 0; k < 3 && ok; ++k) ok = RxRdF(me_ + 0x110 + 4 * k, &q3[k]); if (ok) memcpy(g_trl_pp, q3, sizeof q3); const int t_ = PlFind(g_elqa[qi].chr); g_el_close = (g_elqa[qi].hp == LW_HP && g_elqa[qi].add == 1 && t_ >= 0 && !kPlType[t_].human) || (g_elqa[qi].hp >= EL_RISE && ElEnt(g_elqa[qi].chr)); if (ElByPlan(qi)) g_el_close = 0; /* ElJoin: not beside you */ }   // where you are now, not up to 250 ms ago
    GhFor(qi >= 0 ? g_elqa[qi].camp : -1); int pl_ = 1; const int ghHome = qi >= 0 && g_elqa[qi].hm && PsHomeOf(g_elqa[qi].ps) != 0;   /* he had his spot already: it stays his, however far (the same place at every visit) */ if (qi >= 0 && ElIsFront(qi) && (pl_ = ElFront(qi)) != 0) { if (pl_ < 0) { g_elj.chr = g_elqa[qi].chr; g_elj.camp = g_elqa[qi].camp; qi = -1; } }
    else if (qi >= 0 && g_elqa[qi].add != 2) { const float* own_ = g_elqa[qi].hm && (ElPopRule(qi) || ElByPlan(qi)) ? PsHomeOf(g_elqa[qi].ps) : 0; if (own_ && !ElPopRule(qi) && memcmp(own_, g_elqa[qi].p, 12)) own_ = 0; g_el_by = ElByPlan(qi); g_el_forhome = !own_ && g_elqa[qi].hm && ElPopRule(qi) && g_elqa[qi].alone && g_elqa[qi].tries < 24; g_el_homernd = (uint32_t)g_elqa[qi].camp * 2654435761u + (uint32_t)(g_elqa[qi].ps % 32) * 40503u + (uint32_t)g_elqa[qi].tries;
        g_pp_mode = ElPopRule(qi) ? g_elqa[qi].tp : 0; g_pp_tries = g_elqa[qi].tries; if (g_pp_tries < 8 && !ElRises(qi)) PlBody(g_elqa[qi].chr, &g_sc_rad, &g_sc_high); pl_ = own_ ? ElAtHome(g_elqa[qi].p) : ElPlace(g_elqa[qi].p); g_el_by = 0; g_sc_rad = 80.0f; g_sc_high = 230.0f;   /* a big one needs more room; after 8 tries that of a man will do, as before 2026-12-26 */ if (pl_ > 0 && g_el_forhome) { if (ScD2(g_elqa[qi].p, g_elqa[qi].g) > EL_WITH * EL_WITH || PpShrine(CurWorld(), g_elqa[qi].p[0], g_elqa[qi].p[2], PP_SHRINE, 0)) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; } else PsHomeSet(g_elqa[qi].ps, g_elqa[qi].p); } g_el_forhome = 0;
        if (pl_ < 0) { g_elj.chr = g_elqa[qi].chr; g_elj.camp = g_elqa[qi].camp; qi = -1; } }
    float ppd = 0; const char* pph = ""; if (qi >= 0 && pl_ > 0 && ElPopRule(qi) && (!(g_elqa[qi].hm ? ElHomeMay(PsHomeOf(g_elqa[qi].ps) ? g_elqa[qi].chr : 0, g_elqa[qi].p, g_elqa[qi].due, &ppd, &pph) : PpOk(g_elqa[qi].p, PlayerChar(), &ppd, &pph)) || ((g_elqa[qi].hm ? !PsHomeOf(g_elqa[qi].ps) : !g_elqa[qi].fx) && !ElWithOwn(qi)))) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; }   // you have come nearer, or the spot can be seen, or it is too far from his group
    if (qi >= 0 && pl_ > 0 && g_elqa[qi].goneT && ElRises(qi) && g_elqa[qi].camp < GV_CAMP && ((!g_elqa[qi].near_ && PpHome(g_elqa[qi].p[0], g_elqa[qi].p[2], PP_SHRINE * g_pp_k)) || PpShrine(CurWorld(), g_elqa[qi].p[0], g_elqa[qi].p[2], PP_SHRINE, 0))) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; }   // nobody rises at a shrine, nor where you came in (you are in a fight with him there: he may)
    if (qi >= 0 && pl_ > 0 && !ghHome && GhOf(g_elqa[qi].camp) && ElPopRule(qi) && g_elqa[qi].tries < 60 && GhFar(GhOf(g_elqa[qi].camp), g_elqa[qi].p)) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; if (g_elqa[qi].hm) PsHomeSet(g_elqa[qi].ps, 0); }
    if (qi >= 0 && pl_ > 0 && ElPopRule(qi) && HlAt(g_elqa[qi].p[0], g_elqa[qi].p[1], g_elqa[qi].p[2], 2200.0f, 0)) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; if (g_elqa[qi].hm) PsHomeSet(g_elqa[qi].ps, 0); }   // hell_keep.h
    if (qi >= 0 && pl_ > 0 && g_elqa[qi].camp == GV_CAMP + 1 && !ElIsFront(qi) && !ElAmbSpot(qi)) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; }
    if (qi >= 0 && pl_ > 0 && ElByPlan(qi) && !ElJoinSpot(qi)) { pl_ = 0; if (g_el_usedn > 0) --g_el_usedn; }
    else if (qi >= 0 && !pl_ && ElByPlan(qi)) { float c_[4]; ++g_elqa[qi].tries; if (PlayerPos(c_)) ElJoinAt(c_, g_elqa[qi].tries, g_elqa[qi].p); }   // no ground there: further round you
    if (qi >= 0 && !pl_ && ElPopRule(qi)) ++g_elqa[qi].tries;
    if (qi >= 0 && !pl_) {   // no free spot: to the back of the queue, next try in half a second
        __typeof__(g_elqa[0]) t_ = g_elqa[qi]; memmove(&g_elqa[qi], &g_elqa[qi + 1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1 - qi)); g_elqa[g_elq_n - 1] = t_; g_el_plnext = GetTickCount64() + (ElPopRule(g_elq_n - 1) ? 150 : g_elqa[g_elq_n - 1].camp == GV_CAMP + 1 || ElByPlan(g_elq_n - 1) ? 50 : 500); qi = -1; }
    if (qi >= 0) {
        if (g_elqa[qi].add == 1 && g_elqa[qi].fx != 1 && !(g_elqa[qi].hm && PsHomeOf(g_elqa[qi].ps)) && ElPopRule(qi) && ppd * 100.0f > EL_SLOWCM && ElSlow(g_elqa[qi].chr)) { const uint32_t o_ = ElNotSlow(g_elqa[qi].chr, g_elqa[qi].camp, g_elqa[qi].ps); if (o_) { ElLog("chr %u gets no place that far from you -> %u comes", g_elqa[qi].chr, o_); g_elqa[qi].chr = o_; } }
        if (ElPopRule(qi) && g_elqa[qi].hm && !PsHomeOf(g_elqa[qi].ps)) PsHomeSet(g_elqa[qi].ps, g_elqa[qi].p);
        if (ElPopRule(qi)) Log("ADD chr %u: %.0f m from you, %s", g_elqa[qi].chr, ppd, pph);
        else if (g_elqa[qi].goneT && ElRises(qi)) ElLog("chr %u comes again with the entrance at %.0f %.0f %.0f", g_elqa[qi].chr, g_elqa[qi].p[0], g_elqa[qi].p[1], g_elqa[qi].p[2]);
        if (qi) { __typeof__(g_elqa[0]) t_ = g_elqa[qi]; memmove(&g_elqa[1], &g_elqa[0], sizeof g_elqa[0] * (size_t)qi); g_elqa[0] = t_; }
        if (g_elqa[0].add != 2 && g_elqa[0].camp < GV_CAMP && !ElFace(g_elqa[0].p, &g_elqa[0].yaw)) { const int own_ = g_elqa[0].hm && PsHomeOf(g_elqa[0].ps) != 0; if (!own_ || !FxYaw(g_elqa[0].ps, &g_elqa[0].yaw)) FxTurn(g_elqa[0].p, &g_elqa[0].yaw); if (own_ && ElPopRule(0)) FxNote(g_elqa[0].ps, g_elqa[0].p, g_elqa[0].yaw); }
        if (NbAtSpot()) { if (g_el_usedn > 0) --g_el_usedn; }
        else if (AiSpawn(g_elqa[0].chr, g_elqa[0].p, g_elqa[0].yaw)) { NbSend(g_elqa[0].bp, g_elqa[0].p, g_elqa[0].camp, g_elqa[0].bl);   // refused (no room, tool not there): it stays first in the queue
            g_el_cur_camp = g_elqa[0].camp; g_el_cur_hp = g_elqa[0].hp; g_el_cur_add = g_elqa[0].add; g_el_cur_ps = g_elqa[0].ps; g_el_cur_knew = ElRises(0) && g_elqa[0].near_; g_el_cur_chr = g_elqa[0].chr; g_el_cur_row = g_elqa[0].add ? -1 : ElFindChr(g_elqa[0].chr);
            memcpy(g_el_cur_p, g_elqa[0].p, 12); memcpy(g_el_cur_g, g_elqa[0].goneT && ElRises(0) ? g_elqa[0].g : g_elqa[0].p, 12); g_el_cur_yaw = g_elqa[0].yaw;
            memmove(&g_elqa[0], &g_elqa[1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1)); --g_elq_n;
        }
    }
    const ULONGLONG now = GetTickCount64(); if (now - g_el_t < 250) return; g_el_t = now;
    { const int w_ = CurWorld(), m_ = w_ <= 0 ? -1 : w_ == 0xEA; if (m_ != g_el_map2) { g_el_map2 = m_; ElLog("map 0x%X: %s", (unsigned)w_ & 255u, m_ < 0 ? "unknown, every known group counts" : m_ ? "DLC 2, its own enemy groups" : "not DLC 2, the older enemy groups"); } }
    if (g_el_areaw < 0) for (int i = 0; i < EL_NCAMP; ++i) g_el_area[i] = kElCamp[i].area;
    ElAreaMap(CurWorld());
    MrPoll(now); if (!AiLoading()) PsPlaceTick();
    {   // a held spawn whose spot you have left far behind (150 m) is dropped when the queue runs full or its group no longer knows it. Until 2026-12-23 always: you came back and the group stayed as it was
        float hp_[4] = {0, 0, 0, 0}; if (g_elq_n && PlayerChar() && PlayerPos(hp_)) {
            for (int q = 0; q < g_elq_n; ++q) { const float dx = g_elqa[q].p[0] - hp_[0], dz = g_elqa[q].p[2] - hp_[2];
                GhFor(g_elqa[q].camp); if (dx * dx + dz * dz > EL_LEFT_CM * EL_LEFT_CM && (g_elq_n > EL_QMAX * 2 / 3 || !ElDecided(g_elqa[q].camp))) { ElLog("held spawn chr %u dropped: you are over 150 m away", g_elqa[q].chr); ElQDropAt(q--); continue; }
                int aw; if (ElPopRule(q) && g_elqa[q].hasO == 2) { ElLog("held spawn chr %u dropped: a shrine is within %.0f m of his group", g_elqa[q].chr, PP_SHRINE / 100); ElQDropAt(q--); continue; }
                if (ElPopRule(q) && g_elqa[q].hasO && ScD2(g_elqa[q].o, hp_) < 3000.0f * 3000.0f) g_elqa[q].near_ = 1;
                if (ElPopRule(q) && g_elqa[q].hasO && ScD2(g_elqa[q].o, hp_) > 4500.0f * 4500.0f && ElGroupDead(g_elqa[q].near_, ElOwnNear(g_elqa[q].o, 5000.0f, &aw), now, &g_elqa[q].goneT)) {   /* while you are there he joins you instead: ElJoin */  ElLog("held spawn chr %u dropped: his group is dead", g_elqa[q].chr); ElQDropAt(q--); } } } }
    // shrine rest / death / warp / reload = the load cover (GameState[2]) rises: same signal adds.h uses. Without this, camp/base/pocket
    // per-visit state ("done") only re-armed via the live-count-jump heuristic below, which a normal rest/reload does not reliably trigger
    // (natives can trickle back over several ticks instead of jumping by >= 3 in one 500 ms tick) - so reinforcements / elite bosses
    // never came back after a rest even though the native enemies did (user 2026-12-07 22:40: "kill, rest, no more than the original").
    {   static int gsPrev = 0; const int cover = AiLoading();
        if ((cover && !gsPrev) || missed) { missed = 0; int live = 0; for (int c = 0; c < EL_NCAMP; ++c) if (g_elc[c].st != AD_ST_IDLE) ++live; for (int q = 0; q < EL_NPK; ++q) if (g_elp[q].st != AD_ST_IDLE) ++live;
            memset(g_elc, 0, sizeof g_elc); memset(g_elp, 0, sizeof g_elp); memset(g_el_cl, 0, sizeof g_el_cl); memset(g_el_bs, 0, sizeof g_el_bs); memset(g_el_last, 0, sizeof g_el_last); memset(g_fit, 0, sizeof g_fit); BxForget(); memset(&g_cr, 0, sizeof g_cr); if (cover) { memset(g_ai_ids, 0, sizeof g_ai_ids); sweep = 0; } g_pp_hashome = 0; g_elj.on = 0; g_el_isle.on = 0; g_el_nroof = 0; g_el_usedn = 0; g_el_plfail = 0; g_elq_n = 0; g_el_strn = 0; g_el_cur_camp = -1; AiSpawnDrop(); memset(g_el_bt, 0, sizeof g_el_bt); memset(g_el_ha_t, 0, sizeof g_el_ha_t); g_el_cd_until = g_el_basecd_until = 0; memset(g_sd_wait, 0, sizeof g_sd_wait); GvReset(); LwReset(); PsLoad();
            ElLog("%s: %d camp/pocket state(s) cleared, queue dropped - %s after it", cover ? "LOAD COVER up (death / warp / reload)" : "REST or missed load", live, g_ps_on || g_sd_on ? "every group gets the same spawns again" : "camps and pockets roll again"); }
        gsPrev = cover; if (cover) { g_ps_load = 1; g_pp_fresh = GetTickCount64() + 1200; return; } }
    if (MrHold(now)) return;
    if (AiSession()) return;   // never inside a Training / Boss Match session
    float pp[4] = {0, 0, 0, 0}; const uint64_t me = PlayerChar(); if (!me || !PlayerPos(pp)) return;
    g_el_ppx = pp[0]; g_el_ppz = pp[2]; if (!g_pp_hashome) { g_pp_hashome = 1; g_pp_homet = now; g_pp_home[0] = pp[0]; g_pp_home[1] = pp[2]; g_pp_homey = pp[1]; }
    if (now < g_el_see_until) { float a1, b1, c1; ElCampLive((int)pp[0], (int)pp[2], g_el_see_r, &a1, &b1, &c1); }
    if (g_el_map2 != 1 && EL_INRIFT(pp[0], pp[2])) {   /* not on the DLC 2 map: seven of its groups stand at the same coordinates */ static int rl; if (!rl) { rl = 1; ElLog("Eternal Rift (Hazama): all elite / base rules off while here"); } return; }
    {   // heartbeat every 10 s: where the player is and which camp is nearest (answers "why did nothing happen")
        static ULONGLONG hb = 0; if (now - hb >= 10000) {
            hb = now; int bc = -1, bd = 1 << 30;
            for (int c = 0; c < EL_NCAMP; ++c) { if (kElCamp[c].records < g_el_minrec || !ElCampHere(c)) continue;
                const float ex = (float)kElCamp[c].cx - pp[0], ez = (float)kElCamp[c].cz - pp[2]; const int dd = (int)sqrtf(ex * ex + ez * ez); if (dd < bd) { bd = dd; bc = c; } }
            if (bc >= 0) { float a = 0, b = 0, d2 = 0; const int lv = ElCampLive(kElCamp[bc].cx, kElCamp[bc].cz, g_el_countr, &a, &b, &d2);
                // who costs frame time: every living enemy does. Ours that were left behind too? (nothing removes them before the next load)
                uint64_t l_[RX_LIST_GUARD]; const int n_ = RxList(l_, RX_LIST_GUARD); int al = 0, near_ = 0, our = 0, far_ = 0; float fd = 0; for (int i = 0; i < n_; ++i) { float q[3]; uint32_t h_ = 0; if (!RxAliveEnemy(l_[i], me) || !RxRdF(l_[i] + 0x110, &q[0]) || !RxRdF(l_[i] + 0x118, &q[2])) continue; const float d_ = sqrtf(ScD2(q, pp)) / 100.0f; ++al; near_ += d_ < 40.0f;
                    RxRd32(l_[i] + 4, &h_); int o_ = 0; for (int k = 0; k < g_ours_n && !o_; ++k) o_ = g_ours_h[k] == h_; if (!o_) continue; ++our; if (d_ > 100.0f) { ++far_; if (d_ > fd) fd = d_; } }
                ElLog("heartbeat: player %.0f %.0f %.0f, nearest camp %d (%s) %.1f m away, %d live enemies within %d m of it (our own spawns excluded), window %d-%d m | characters %d, living enemies %d (%d within 40 m), ours %d (%d over 100 m away, the farthest %.0f m)", pp[0], pp[1], pp[2], bc, kElCamp[bc].stem, bd / 100.0f, lv, g_el_countr / 100, g_el_min / 100, g_el_max / 100, n_, al, near_, our, far_, fd); } }
    }
    if (g_sd_nnew) SdRecents();
    if (!g_el_extras) return;
    ElStrTick(now);
    g_gh_tab = GhHere(); GvTick(pp, me, now); LwTick(pp, me, now); FgTick(pp, me, now); CrTick(pp, me, now); ElJoin(pp, now);
    ElClusterTick(pp[0], pp[2], (float)g_el_max, now, (uint64_t)g_el_reset); ElBossTick(pp[0], pp[2], now, (uint64_t)g_el_reset); PsTick(g_ps_place, pp[0], pp[2], now, (uint64_t)g_el_reset);
    // the group nearest to you is decided first, camps and pockets in one list (user 2027-01-01 23:38: "everything closest to player should be handled first"). In the order of the table until then: of two that share an event, a base's
    // allowance, a cooldown or the cap of 3 bosses the first number got it
    static int16_t near_o[EL_NCAMP + EL_NPK]; static float near_d[EL_NCAMP + EL_NPK]; const int near_n = ElNearest(pp, near_o, near_d);
    for (int i_ = 0; i_ < near_n; ++i_) { if (near_o[i_] < EL_NCAMP) { const int c = near_o[i_];
        const int small = kElCamp[c].records < g_el_minrec;   // 2026-12-21: too small for a human boss, but it still rolls adds
        const float dx = (float)kElCamp[c].cx - pp[0], dz = (float)kElCamp[c].cz - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
        if (g_elc[c].adone && g_elc[c].st == AD_ST_IDLE && now - g_elc[c].lastLive >= (ULONGLONG)g_el_reset) { g_elc[c].adone = g_elc[c].defLog = 0; ElQDrop(c); }   // left while the boss part still waited: a new visit
        if (d > g_el_max + 4000 && g_elc[c].st == AD_ST_IDLE) continue;   // far away and nothing to track
        float my = 0, mx = 0, mz = 0; const int live = d <= g_el_max + 4000 ? ElCampLive(kElCamp[c].cx, kElCamp[c].cz, g_el_countr, &my, &mx, &mz) : 0;
        ElNatKeep(); const int hum = g_el_lasthum, yok = g_el_lastyok;   // live humans in this camp right now (human bosses need >= EliteBaseMinHumans / ElitePocketMinHumans)
        const int isLive = live >= 1;   // 2026-12-14: a lone enemy (1v1) is a group too: it rolls adds at the size-2 chance (it never gets an elite: that needs >= 2 humans)
        if (g_el_bases && live >= 1 && live != g_elc[c].cnt && g_el_area[c] < g_el_basearea) { const uint32_t ar = HcBaseAt((float)kElCamp[c].cx, (float)kElCamp[c].cz, 3000.0f);   // not in kElBaseMap, but the game itself counts them as a base
            if (ar) { g_el_area[c] = (uint8_t)(g_el_basearea > 200 ? 200 : g_el_basearea); ElLog("camp %d (%s): its enemies belong to the enemy base %u, which the list does not know -> treated as a base", c, kElCamp[c].stem, ar); } }
        const int isBase = g_el_bases && g_el_area[c] >= g_el_basearea;
        if (isLive) g_elc[c].lastLive = now;
        int inBase = 0;   // a small camp within 40 m of a base is part of that base: the base's allowance covers it (same rule as pockets)
        if (!isBase && g_el_bases) for (int c2 = 0; c2 < EL_NCAMP && !inBase; ++c2) if (g_el_area[c2] >= g_el_basearea && ElCampHere(c2)) { const float bx = (float)(kElCamp[c2].cx - kElCamp[c].cx), bz = (float)(kElCamp[c2].cz - kElCamp[c].cz); inBase = bx * bx + bz * bz < EL_CL_R * EL_CL_R; }
        // Only a rest or a load (fast travel, recalling a base) deals enemies anew (user 2026-12-07 23:26). Until 2026-12-23 a count that jumped by 3 counted
        // too: 3 of its 5 times that day (13:19:38, 13:19:57, 13:42:44) they had only walked back into the circle, and the group got its adds a second time.
        // 2026-12-07 (BaseHold group-id fix): TE4 showed the old one-shot sample at spawn time finding 0 candidates
        // because the player had already thinned the camp from 7 to 2 natives by the time our boss/reinforcement roll
        // fired (elites only roll once a camp is already isLive, i.e. already engaged). Register as soon as the camp
        // FIRST goes live instead - while the garrison is likely still close to full strength - rather than waiting
        // for our own spawn to happen. bxReg is cleared below on camp reset so a later re-engagement resamples fresh.
        if (isBase && isLive && g_bx_on && !g_elc[c].bxReg) { BxRegister(c, mx, mz); g_elc[c].bxReg = 1; }
        int go = 0; const int tfc = g_el_tfChr && g_el_tfCamp == c;   /* d83 TEST: the forced camp ignores the 25 m pop-in rule and re-arms the moment the camp unloads (shrine save / reload), not after the 120 s reset */
        const int st = AdDecide(g_elc[c].st, isLive, d, tfc ? 0 : g_el_min, g_el_max, 0, now, g_elc[c].lastLive, tfc ? 0 : g_el_reset, &go);
        const int closeNow = st == AD_ST_CLOSE && g_elc[c].st != AD_ST_CLOSE, wantP = small && !isBase ? PS_ADDS : PS_ADDS | PS_BOSS;
        int mem = 0; if ((go || closeNow) && !tfc && !inBase) { mem = !g_el_dry && SdPrime(c, hum, yok, d, now) < 0 ? -1 : PsPlay(c, isBase, wantP, live, hum, yok, mx, my, mz, pp, now); if (mem < 0) { g_elc[c].st = AD_ST_IDLE; continue; } }   // decided earlier in this session: the same again
        if (live != g_elc[c].cnt) { g_elc[c].cnt = live; g_elc[c].cntT = now; }
        const int memP = mem; if (g_elc[c].adone) mem |= PS_ADDS;   // its adds are decided, the boss part still waits for the humans
        if (closeNow && mem == wantP) { g_elc[c].st = (uint8_t)st; continue; }
        if (closeNow) { ElLog("camp %d (%s): first seen %.1f m away, closer than %d m: no boss this visit; adds still roll", c, kElCamp[c].stem, d / 100.0f, g_el_min / 100);
            if (isBase ? !(mem & PS_ADDS) : !inBase && !(mem & PS_ADDS)) g_elc[c].adone = (uint8_t)(isBase ? ElBaseAdds(c, live, hum, yok, mx, my, mz, pp, now) : ElHumanAdds(c, live, hum, yok, mx, my, mz, pp, now)); }
        if (st == AD_ST_IDLE && g_elc[c].st != AD_ST_IDLE) { ElLog("camp %d (%s) reset", c, kElCamp[c].stem); g_elc[c].bxReg = 0; g_elc[c].defLog = 0; g_elc[c].adone = 0; ElQDrop(c); }
        g_elc[c].st = (uint8_t)st;
        if (!go) continue;
        if (mem == wantP || (isBase && (memP & PS_BOSS))) { g_elc[c].defLog = 0; continue; }
        // 2026-12-08 (user 11:01: "droves and droves of human spawns" yet 47 of 63 passed rolls died on the human gate, 22 of them at live=2 hum=0):
        // the visit used to be spent the FIRST tick 2 enemies were loaded, while the rest of the group was still streaming in / walking into the
        // count radius. Now a camp that is below its human minimum is NOT decided while the player is still far (> EliteMinM + 15 m): it stays armed
        // and is re-counted every tick as the group fills in; the roll (and the gate) is only taken once the minimum is met, or at the latest when the
        // player is inside EliteMinM + 15 m (then below the minimum = no human boss, as before). A base below the minimum still gets its own-type
        // reinforcements at that point.
        // Same for the BASE COOLDOWN: TEB1 / TEB2 showed 14 base visits lost to "base cooldown 45 s, another base added bosses recently" (0 lost to the
        // chance roll - bases roll 100 %), several at 60-69 m with only 2 live, and the visit was spent. A base is now held back (not spent) while a
        // cooldown runs, and at the decision point the cooldown is WAIVED for a base that meets its human minimum (user 2026-12-08: a base with 2+ humans
        // gets its bosses every single time). A base below its human minimum still obeys the cooldown for its reinforcements.
        const int forced = g_el_tfChr && g_el_tfCamp == c && ElFindChr((uint32_t)g_el_tfChr) >= 0;
        { const int need = isBase ? g_el_minhum : g_el_pminhum; const int cdNow = isBase && now < g_el_basecd_until;
          if (!forced && (hum < need || cdNow) && d > g_el_min + 1500) {
              g_elc[c].st = AD_ST_IDLE;
              // 2026-12-23 (user: "is there something stopping adds when the enemy spawn is close to a shrine"): that wait is a rule for human bosses, but the adds waited with it. A group
              // 40-70 m from a shrine, with fewer than 2 humans, never rolled at all while you stood there. Adds are decided as soon as the group has stopped growing for EL_SETTLE.
              if (!inBase && !(mem & PS_ADDS) && live > 0 && now - g_elc[c].cntT >= EL_SETTLE) g_elc[c].adone = (uint8_t)(isBase ? ElBaseAdds(c, live, hum, yok, mx, my, mz, pp, now) : ElHumanAdds(c, live, hum, yok, mx, my, mz, pp, now));
              if (!g_elc[c].defLog) { g_elc[c].defLog = 1; ElLog("camp %d (%s%s): %d live, %d human(s) (need %d)%s at %.1f m -> waiting (humans still loading in / base cooldown), decision by %d m", c, kElCamp[c].stem, isBase ? ", BASE" : "", live, hum, need, cdNow ? ", base cooldown running" : "", d / 100.0f, (g_el_min + 1500) / 100); }
              continue; } }
        g_elc[c].defLog = 0;   // user 2026-12-12 20:08: every non-base spawn (camp or pocket) rolls by group size 2 / 3 / 4+ = EliteChance2/3/4
        if (inBase && !forced) { ElLog("camp %d (%s): %d live, stands beside an enemy base: the reinforcements of the base cover it", c, kElCamp[c].stem, live); continue; }
        if (!isBase && !forced && !(mem & PS_ADDS)) ElHumanAdds(c, live, hum, yok, mx, my, mz, pp, now);
        if (small && !isBase && !forced) continue;
        if (small && isBase) { if (!(mem & PS_ADDS)) ElBaseAdds(c, live, hum, yok, mx, my, mz, pp, now); continue; }   // too small for a boss
        if (mem & PS_BOSS) continue;
        if (!isBase && !forced && ElBossNear(mx, mz, now, (ULONGLONG)g_el_reset)) { ElLog("camp %d (%s): a boss was already added to this group (camp or pocket roll) -> one boss per group", c, kElCamp[c].stem); { const PsRec* e = PsExact(g_ps_place, c); if (!e || !(e->done & PS_BOSS) || (!g_ps_on && !e->src && e->nb)) PsNote(c, 0, PS_BOSS, 0, g_elq_n, now); } continue; }
        const int pct = isBase ? g_el_basepct : ElSizePct(live < 2 ? 2 : live, g_el_p2, g_el_p3, g_el_p4) / (AbThin(mx, mz) ? 2 : 1); const int roll = (int)(ElRnd() % 100u);
        if (!forced && roll >= pct) { ElLog("camp %d (%s%s): %d live, %.1f m away -> no elite this visit (roll %d >= %d%%)", c, kElCamp[c].stem, isBase ? ", BASE" : "", live, d / 100.0f, roll, pct); if (!g_el_dry) { PsNote(c, isBase, PS_BOSS, 0, g_elq_n, now); if (isBase) PsNote(c, 1, PS_ADDS, 0, g_elq_n, now); } continue; }
        // user 2026-12-07 (TE4): a pocket of 4 gaki got Hattori Takeo as an elite. Human bosses only join a camp that already has
        // >= 2 live humans; a yokai-only pocket gets nothing, a yokai-only BASE gets no boss but still its own-type reinforcements.
        if (!isBase && !forced && hum < g_el_pminhum) { ElLog("camp %d (%s): %d live but only %d human(s) (< %d) -> no human boss for a yokai pocket", c, kElCamp[c].stem, live, hum, g_el_pminhum); continue; }
        const int cdSkip = isBase && now < g_el_basecd_until && hum < g_el_minhum;   // waived for a base that has its humans (2026-12-08)
        int rows[4]; int nr = 0;
        if (forced) { rows[0] = ElFindChr((uint32_t)g_el_tfChr); nr = 1; ElLog("camp %d: TEST OVERRIDE forces chr %d", c, g_el_tfChr); }
        else if (cdSkip) {
            ElLog("camp %d (%s, BASE): %d live, %.1f m away -> no boss this visit (base cooldown %d s, another base added bosses recently)", c, kElCamp[c].stem, live, d / 100.0f, g_el_basecd / 1000);
        } else if (isBase && hum < g_el_minhum) {
            ElLog("camp %d (%s, BASE): %d live, only %d human(s) (< %d) -> no human boss (yokai base: own-type reinforcements only)", c, kElCamp[c].stem, live, hum, g_el_minhum);
        } else {
            rows[0] = ElPickDistinct(&g_el_rng, g_el_set, rows, 0); nr = 1;
            // bases: EliteBaseMin..EliteBaseMax human bosses, never more than 2 (user 2026-12-05: 2-3 with no tier check was a mess; user 2026-12-08: "1-2")
            if (isBase) { nr = ElBaseCount(ElRnd(), g_el_basemin > 2 ? 2 : g_el_basemin, g_el_basemax > 2 ? 2 : g_el_basemax); if (nr >= 2) { rows[1] = ElBaseSecondRow(&g_el_rng, g_el_set, rows[0], g_el_basetier1); nr = 2;
                  for (int t = 0; t < 16; ++t) { const int tt[2] = {ElTier(rows[0]), ElTier(rows[1])}; if (rows[1] != rows[0] && ElTierSetOk(tt, 2, g_el_pairsum)) break; rows[1] = ElPickDistinct(&g_el_rng, g_el_set, rows, 1); if (t == 15) nr = 1; } } else nr = 1; }
        }
        ElCluster* cl = isBase && !forced ? ElClusterAt((float)kElCamp[c].cx, (float)kElCamp[c].cz, now) : 0;
        const int wB = cl ? PsWaiting(g_ps_place, (float)kElCamp[c].cx, (float)kElCamp[c].cz, EL_CL_R, PS_BOSS, 1) : 0;   // remembered at the other camps of this base, not standing yet
        if (cl) nr = ElRoom(nr, EL_CL_BOSS, cl->boss + wB);
        if (nr && !forced) { const int br = ElBossRoom(mx, mz); if (nr > br) { ElLog("camp %d: boss cap (%d within 100 m) -> %d of %d boss(es)", c, EL_BS_MAX, br, nr); nr = br; } }
        if (nr) InterlockedIncrement(&g_el_n_would);
        for (int k = 0; k < nr; ++k)
            ElLog("camp %d (%s, %d records, %d base records%s): %d live enemies at %.0f %.0f %.0f, %.1f m away -> %s %d/%d %s (chr %u) at HP %d%%", c, kElCamp[c].stem, kElCamp[c].records, g_el_area[c], isBase ? ", BASE" : "",
                  live, mx, my, mz, d / 100.0f, g_el_dry ? "DRY RUN, would add" : "adding", k + 1, nr, kEl[rows[k]].name, kEl[rows[k]].chr, g_el_hp);
        if (g_el_dry) continue;
        if (!ElQueueFor(c, nr + PL_MAXA)) {   // another group's spawns are still queued: bases wait (re-armed, decided again next tick), field groups lose this boss roll
            if (isBase) g_elc[c].st = AD_ST_IDLE;
            ElLog("camp %d (%s%s): spawn queue busy with another group -> %s", c, kElCamp[c].stem, isBase ? ", BASE" : "", isBase ? "retry next tick" : "no boss this visit");
            continue; }
        const int psq = g_elq_n;
        // fallback only: the early-engagement registration above (bxReg) normally already did this while the garrison
        // was fuller. Re-register here too only if that somehow never fired (e.g. BaseHold switched on mid-engagement).
        if (isBase && g_bx_on && !g_elc[c].bxReg) { BxRegister(c, mx, mz); g_elc[c].bxReg = 1; }
        if (!isBase && nr) ElBossNote(mx, mz, now);
        for (int k = 0; k < nr && !forced; ++k) ElBossAdd(mx, mz, now);
        if (isBase && nr) g_el_basecd_until = now + (ULONGLONG)g_el_basecd;   // this base just added bosses: nearby bases hold off for EliteBaseCooldownS
        for (int k = 0; k < nr; ++k) {
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, nr == 1 ? 0.0f : -40.0f + 80.0f * (float)k / (float)(nr - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = kEl[rows[k]].chr; g_elqa[g_elq_n].p[1] = ElSnapNear(&ox, &oz, my, 1); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = c; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = g_elqa[g_elq_n].hasO = g_elqa[g_elq_n].tries = g_elqa[g_elq_n].tp = g_elqa[g_elq_n].bl = 0; g_elqa[g_elq_n].ps = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
        if (cl) cl->boss += nr;
        if (!forced) PsNote(c, isBase, PS_BOSS, 0, psq, now);
        if (isBase && !forced && !(mem & PS_ADDS)) ElBaseAdds(c, live, hum, yok, mx, my, mz, pp, now);   // the bosses stand first in the queue
    continue; }
    // host pockets (group-size roll). Same window / visit logic as camps; one roll per visit, a global cooldown after a pocket boss.
        const int q = near_o[i_] - EL_NCAMP;
        const float dx = (float)ElPk(q)->cx - pp[0], dz = (float)ElPk(q)->cz - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
        if (d > g_el_max + 4000 && g_elp[q].st == AD_ST_IDLE) continue;
        float my = 0, mx = 0, mz = 0; const int live = d <= g_el_max + 4000 ? GhCount(q, &my, &mx, &mz) : 0;
        ElNatKeep(); const int phum = g_el_lasthum, pyok = g_el_lastyok;
        const int isLive = live >= 1; if (isLive) g_elp[q].lastLive = now;
        if (live != g_elp[q].cnt) { g_elp[q].cnt = live; g_elp[q].cntT = now; }
        int go = 0; const int st = AdDecide(g_elp[q].st, isLive, d, g_el_min, g_el_max, 0, now, g_elp[q].lastLive, g_el_reset, &go);
        const int closeNow = st == AD_ST_CLOSE && g_elp[q].st != AD_ST_CLOSE;
        if (go && now - g_elp[q].cntT < EL_SETTLE && d > g_el_min + 500) continue;   // the rest of the group is still loading in
        if (st == AD_ST_IDLE && g_elp[q].st != AD_ST_IDLE) ElQDrop(EL_NCAMP + q);
        g_elp[q].st = (uint8_t)st;
        if (!go && !(closeNow && live > 0)) continue;
        { int nb = 0; for (int c2 = 0; c2 < EL_NCAMP && q < EL_NGH0; ++c2) if (g_el_area[c2] >= 2 && ElCampHere(c2)) { const float bx = (float)kElCamp[c2].cx - (float)ElPk(q)->cx, bz = (float)kElCamp[c2].cz - (float)ElPk(q)->cz; if (bx * bx + bz * bz < 4000.0f * 4000.0f) { nb = 1; break; } }
          if (nb) { ElLog("pocket %d (size %d): a base is within 40 m -> the base's own elite / BaseHold path handles this area, no pocket elite", q, ElPk(q)->size); continue; } }   // 2026-12-12: a pocket elite is not tracked by BaseHold, so none may stand inside a base
        const int mem = !g_el_dry && live > 0 && SdPrime(EL_NCAMP + q, phum, pyok, d, now) < 0 ? -1 : PsPlay(EL_NCAMP + q, 0, q >= EL_POCKET_PAIRS ? PS_ADDS : PS_ADDS | PS_BOSS, live, phum, pyok, mx, my, mz, pp, now); if (mem < 0) { g_elp[q].st = AD_ST_IDLE; continue; }   // decided earlier in this session: the same again
        if (live > 0 && !(mem & PS_ADDS)) ElHumanAdds(EL_NCAMP + q, live, phum, pyok, mx, my, mz, pp, now);   // human or yokai adds, by the group's makeup
        if (!go || (mem & PS_BOSS) || q >= EL_POCKET_PAIRS) continue;   // first seen close, or a pair: adds only
        if (phum < g_el_pminhum) { ElLog("pocket %d (size %d, %d live): only %d human(s) (< %d) -> no human boss for a yokai pocket", q, ElPk(q)->size, live, phum, g_el_pminhum); continue; }
        if (live > 0 && ElBossNear(mx, mz, now, (ULONGLONG)g_el_reset)) { ElLog("pocket %d (size %d): a boss was already added to this group (camp or pocket roll) -> one boss per group", q, ElPk(q)->size); { const PsRec* e = PsExact(g_ps_place, EL_NCAMP + q); if (!e || !(e->done & PS_BOSS) || (!g_ps_on && !e->src && e->nb)) PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, g_elq_n, now); } continue; }
        if (now < g_el_cd_until) { ElLog("pocket %d (size %d): cooldown, no roll", q, ElPk(q)->size); continue; }
        const int size = live > ElPk(q)->size ? live : ElPk(q)->size; const int pct = ElSizePct(size, g_el_p2, g_el_p3, g_el_p4) / (AbThin(mx, mz) ? 2 : 1); const int roll = (int)(ElRnd() % 100u);
        if (roll >= pct) { ElLog("pocket %d (size %d, %d live): roll %d >= %d%% -> no elite", q, size, live, roll, pct); if (!g_el_dry) PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, g_elq_n, now); continue; }
        int rows[3]; int nr = 1; rows[0] = ElPickDistinct(&g_el_rng, g_el_set, rows, 0);
        if ((int)(ElRnd() % 100u) < g_el_second) { for (int t = 0; t < 12; ++t) { const int r2 = ElPickDistinct(&g_el_rng, g_el_set, rows, 1); if (ElPairOk(rows[0], r2, g_el_pairsum) && r2 != rows[0]) { const int tt[2] = {ElTier(rows[0]), ElTier(r2)}; if (ElTierSetOk(tt, 2, g_el_pairsum)) { rows[nr++] = r2; break; } } } }
        // third elite (user 2026-12-12: three tier-1 elites are fine): only after a second one and only when all three are tier 1; a tier 2 / 3 elite never gets a third
        if (nr == 2 && ElTier(rows[0]) == 1 && ElTier(rows[1]) == 1 && (int)(ElRnd() % 100u) < g_el_third) { for (int t = 0; t < 16; ++t) { const int r3 = ElPickDistinct(&g_el_rng, g_el_set, rows, 2); const int tt[3] = {1, 1, ElTier(r3)}; if (r3 != rows[0] && r3 != rows[1] && ElTierSetOk(tt, 3, g_el_pairsum)) { rows[nr++] = r3; break; } } }
        { const int br = ElBossRoom(mx, mz); if (nr > br) { ElLog("pocket %d: boss cap (%d within 100 m) -> %d of %d boss(es)", q, EL_BS_MAX, br, nr); nr = br; } }
        if (!nr) { if (!g_el_dry) PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, g_elq_n, now); continue; }
        InterlockedIncrement(&g_el_n_would);
        for (int k = 0; k < nr; ++k)
            ElLog("pocket %d (size %d, %d live): %.1f m away -> %s %d/%d %s (chr %u, tier %d) at HP %d%%", q, size, live, d / 100.0f, g_el_dry ? "DRY RUN, would add" : "adding", k + 1, nr, kEl[rows[k]].name, kEl[rows[k]].chr, ElTier(rows[k]), g_el_hp);
        if (g_el_dry) continue;
        if (!ElQueueFor(EL_NCAMP + q, nr)) { ElLog("pocket %d: spawn queue busy with another group -> no boss this visit", q); continue; }
        g_el_cd_until = now + (ULONGLONG)g_el_cd; ElBossNote(mx, mz, now);
        for (int k = 0; k < nr; ++k) ElBossAdd(mx, mz, now);
        const int psq = g_elq_n;
        for (int k = 0; k < nr; ++k) {
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, nr == 1 ? 0.0f : -50.0f + 100.0f * (float)k / (float)(nr - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = kEl[rows[k]].chr; g_elqa[g_elq_n].p[1] = ElSnapNear(&ox, &oz, my, 1); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = EL_NCAMP + q; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = g_elqa[g_elq_n].hasO = g_elqa[g_elq_n].tries = g_elqa[g_elq_n].tp = g_elqa[g_elq_n].bl = 0; g_elqa[g_elq_n].ps = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
        PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, psq, now);
    }
}
#endif  // RX_PURE_ONLY
#endif  // ELITE_H
