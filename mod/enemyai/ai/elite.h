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
#include "dlc_gen.h"           // 2026-12-16 DLC / new-patch regular enemy types: kind, role, placements (name-classified offline)
#include "elite_kind_gen.h"   // kElKindKey/Val: human / yokai / EXCLUDED per type (user 2026-12-16: no ally NPC, no story NPC, no humans among yokai)
#include "elite_types_gen.h"   // kElHumKeys: base own-types that are human (key64), see FINDINGS 2026-12-07
#include "elite_role_gen.h"    // ElRoleOf: coarse role class per base add type (composition-aware adds)
#include "adds.h"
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
    int n = 0; for (int i = 0; i < EL_N; ++i) if ((set || ElFieldOk(i)) && !SpawnDenied(kEl[i].chr)) ++n;
    if (!n) { n = EL_N; set = 1; }
    int k = (int)(r % (uint32_t)n);
    for (int i = 0; i < EL_N; ++i) if ((set || ElFieldOk(i)) && !SpawnDenied(kEl[i].chr)) { if (!k--) return i; }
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
#define EL_CL_ADDS 5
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
static int ElBossCount(float x, float z) { int n = PsWaiting(g_ps_place, x, z, EL_BS_R, PS_BOSS, 0); for (int i = 0; i < EL_BS_N; ++i) { if (!g_el_bs[i].seen) continue; const float dx = g_el_bs[i].x - x, dz = g_el_bs[i].z - z; if (dx * dx + dz * dz <= EL_BS_R * EL_BS_R) ++n; } return n; }
static int ElBossRoom(float x, float z) {
    int room = EL_BS_MAX - ElBossCount(x, z);
    for (int i = 0; i < EL_BS_N; ++i) { if (!g_el_bs[i].seen) continue; const float dx = g_el_bs[i].x - x, dz = g_el_bs[i].z - z; if (dx * dx + dz * dz > EL_BS_R * EL_BS_R) continue;
        const int r = EL_BS_MAX - ElBossCount(g_el_bs[i].x, g_el_bs[i].z); if (r < room) room = r; }
    for (int i = 0; g_ps_on && i < g_ps_n; ++i) { const PsRec* p = &g_ps[i]; if (p->place != g_ps_place || !(p->done & PS_BOSS) || (p->used & PS_BOSS) || !p->nb || PsD2(p, x, z) > EL_BS_R * EL_BS_R) continue;   // remembered bosses that do not stand there yet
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
static int ElFieldAddCount(int live, int extra, int max) { if (live < 1) return 0; const int n = 2 + (live >= 5) + (extra != 0 && live >= 3); return n > max ? max : n; }   // field adds (user 2026-12-22): groups of 1-4 get 2, 5+ get 3; extra = the yokai bonus add, groups of 3+ only
static int ElAddPct(int size, int p2, int p3, int p4, int p5) { return size >= 5 ? p5 : size < 1 ? 0 : size <= 2 ? p2 : size == 3 ? p3 : p4; }   // add chance for a group of 1-2 / 3 / 4 / 5+
static int ElBaseAddCount(int live, int pct, int max) { if (live < 1 || pct <= 0 || max <= 0) return 0; int n = (live * pct + 99) / 100; if (n < 1) n = 1; if (n > max) n = max; return n > 12 ? 12 : n; }
// the k-th reinforcement uses the base's own types round-robin (0 = the base has none); types are key64, 0 ends the list
static __attribute__((unused)) uint32_t ElBaseAddType(const uint32_t* ty, int nty, int k) { int n = 0; while (n < nty && ty[n]) ++n; return n ? ty[k % n] : 0; }
// composition-aware base adds (user 2026-12-08, approach A): per add event, never more than ElAddCapType (2) of one type, and each pick takes the type whose role class
// (0 melee, 1 skirmisher, 2 ranged/caster; elite_role_gen.h) is least represented so far in this event; ties go to the type picked least, then to the base's own frequency order.
// Returns an index into keep[] or -1 when every type is capped. cnt[] / ccnt[] are the caller's per-event counters.
// d137 NINJA SQUADS (user 2026-12-18 21:05): ninjas are among the most common human adds and always come at least two at a time.
// kElNinja = every spawnable ninja placement key of kind 1 (TMN1 spawned them): 12014 / 226987 / 952527 sword (952527 + hand cannon), 931704 dual swords,
// 168877 / 268122 claws, 317568 tonfa, 646459 staff. Left out: 529514 kusarigama (kind 2 = excluded), 674035 tonfa (no kind entry = excluded),
// 79941 / 112332 (training ninjas, SpawnDenied), 383854 Ninja Yoki, Fuma 319859 / 826751 (no kind entry), Hanzo (boss). Many ninja keys have no role entry,
// so ElRole forces role class 1 (skirmisher) for all of them.
#define EL_NNINJA 8
static const uint32_t kElNinja[EL_NNINJA] = {12014, 226987, 952527, 931704, 168877, 268122, 317568, 646459};
static int ElIsNinja(uint32_t k) { for (int i = 0; i < EL_NNINJA; ++i) if (kElNinja[i] == k) return 1; return 0; }
// CASTERS (user 2026-12-21): alchemists and Onmyo mages are second only to ninjas among the human adds. CasterPct of the human add events take ONE of them.
// Mages = the 14 keys spawned in TMN1 (move files A2356ED4 / A2975C9B); alchemists: 2026-12-22 all 14 of the chara table (10 were missing here and
// counted as plain soldiers), on every map: models are loaded on demand (DLC keys spawned on the Sengoku map 2026-12-22 10:31). The first EL_NALCHW are the full-size ones, the last four (base HP 500) only come where they are native.
#define EL_NMAGE 14
static const uint32_t kElMage[EL_NMAGE] = {626769, 835188, 477936, 183178, 60140, 416882, 188177, 936488, 192469, 742079, 225591, 573959, 474184, 505864};
#define EL_NALCH 14
#define EL_NALCHW 10
static const uint32_t kElAlch[EL_NALCH] = {240622, 841488, 715969, 384489, 201350, 445508, 829851, 935409, 955921, 6150, 798417, 916093, 63693, 881955};
// DLC GUESTS (user 2026-12-22 11:17: "make sure enemies from both dlc 1 and dlc 2 still make it into our general spawn tables"): regular DLC types that may take a normal add slot on every map (DlcAddPct).
// Every regular enemy that belongs to the DLCs (all or most of its placements there, base HP over 1000, enemy placements by word +98), no bosses, no NPCs, no weak story variants. Open field and battle scrolls
// share this code. Doubles = double weight. Humans: DLC 1 or 2 at even odds.
#define EL_NDH1 19
#define EL_NDH2 25
#define EL_NDY 16
static const uint32_t kElDlcH1[EL_NDH1] = {345505 /* Yagyu soldier */, 863964, 412903, 587292, 123232, 698145, 97344, 48041, 316202, 977921, 367292, 353008, 315104, 664083, 389942, 705732, 39499, 836952, 562295 /* Rebel Ronin */};
static const uint32_t kElDlcH2[EL_NDH2] = {766841, 743166, 65438, 766841, 743166, 65438 /* Black Knight */, 278238, 60469, 521423, 77891, 39022, 604933, 682946, 704208, 271960, 651974, 322604, 576149, 25701, 881869, 563516, 218579, 326026 /* Rebel Member */,
    660021, 890939 /* Yamatai Soldier */};
static const uint32_t kElDlcY[EL_NDY] = {859974, 859974 /* Gamatsuki, the toad */, 149808, 149808 /* Abura-sumashi */, 766716, 766716 /* Takurobi */, 272983, 774101 /* Garappa */, 279367, 512025 /* Doronyudo */, 97403, 97403 /* Tesso */,
    356127 /* Akaname */, 572468 /* Koroka */, 714984 /* Aberrant Soldier */, 808646 /* Fuku Kappa */};
static uint32_t ElDlcPick(int human, uint32_t r) { const uint32_t q = r / 2u; return !human ? kElDlcY[r % EL_NDY] : r & 1u ? kElDlcH2[q % EL_NDH2] : kElDlcH1[q % EL_NDH1]; }
static int ElIsMage(uint32_t k) { for (int i = 0; i < EL_NMAGE; ++i) if (kElMage[i] == k) return 1; return 0; }
static int ElIsAlch(uint32_t k) { for (int i = 0; i < EL_NALCH; ++i) if (kElAlch[i] == k) return 1; return 0; }
static int ElIsCaster(uint32_t k) { return ElIsMage(k) || ElIsAlch(k); }
static int ElIsDlcType(uint32_t k) { if (ElIsAlch(k)) return 1; for (int i = 0; i < EL_NDH1; ++i) if (kElDlcH1[i] == k) return 1; for (int i = 0; i < EL_NDH2; ++i) if (kElDlcH2[i] == k) return 1; for (int i = 0; i < EL_NDY; ++i) if (kElDlcY[i] == k) return 1; return 0; }
static int ElRole(uint32_t k) { return ElIsNinja(k) ? 1 : ElIsCaster(k) ? 2 : ElRoleOf(k); }
#define ElAddCapType 2
static int ElPickAdd(const uint32_t* keep, int nk, int* cnt, int* ccnt) {
    int best = -1, bc = 0, bt = 0;
    for (int i = 0; i < nk; ++i) {
        if (cnt[i] >= ElAddCapType) continue;
        const int c = ccnt[ElRole(keep[i])];
        if (best < 0 || c < bc || (c == bc && cnt[i] < bt)) { best = i; bc = c; bt = cnt[i]; }
    }
    if (best >= 0) { ++cnt[best]; ++ccnt[ElRole(keep[best])]; }
    return best;
}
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
// Any identified human = human adds (a lone soldier among yokai too); else any identified yokai = yokai adds (d152: human groups never get yokai;
// an unidentified enemy no longer blocks them); a group of only unidentified enemies (farmers, crows) = human adds. Only YokaiAdds=0 returns 0 for yokai.
static int ElAddsKind(int live, int hum, int yok, int yokaiAddsOn) {
    if (live < 1) return 0;
    if (hum >= 1 || yok < 1) return 1;
    return yokaiAddsOn ? 2 : 0;
}
// move files the census left 'unknown' but whose regular enemies are HUMAN (DLC_ENEMIES.md, 2026-12-16 census): counted as humans by the camp count
static const uint32_t kElHumanFileExtra[] = {0xF18404FBu, 0x19C1FE61u, 0x37F8A93Fu, 0x45D2ACC0u, 0x6857325Bu};
static int ElFileHumanExtra(uint32_t key) { for (unsigned i = 0; i < sizeof kElHumanFileExtra / sizeof kElHumanFileExtra[0]; ++i) if (kElHumanFileExtra[i] == key) return 1; return 0; }
#include "hud_count.h"   // the base label counts our spawns
#include "scatter.h"     // where a spawn stands
#include "harmless_gen.h" // crows, corpses, villagers: no fighters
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
#ifndef RX_PURE_ONLY
// ---- game side ----
static int g_el_tfChr, g_el_tfCamp = -1;   // d70 TEST OVERRIDE, dev ini only: [Spawns] TestForceChr / TestForceCamp - that camp always spawns exactly that boss (roll, human gate, one-boss-per-group, wait-for-humans all skipped); 0 = off
static int g_el_camps, g_el_dry = 1, g_el_chance = 30, g_el_hp = 100, g_el_set, g_el_minrec = 3, g_el_min = 2500, g_el_max = 7000, g_el_reset = 120000;
static struct { uint8_t st; ULONGLONG lastLive; uint8_t bxReg, hasPrev, defLog; int prev; ULONGLONG lastAdd; } g_elc[EL_NCAMP];   // bxReg: BaseHold group-id already sampled for this engagement (2026-12-07)
static struct { uint32_t h; int pct; DWORD t0; int row; } g_ehp[8];
#define EL_QMAX 48
static struct { uint32_t chr; float p[3], yaw; int camp, hp, add, ps; } g_elqa[EL_QMAX];   // add = 1: a base reinforcement of the base's own enemy type (not a boss); 2 = its spot is final already (graves.h); ps = its place in the memory (persist.h)
// 2026-12-22 (user 11:32: "Make sure Demon scrolls aren't touched with our spawn adds, I'm worried that would break them"): no spawn of ours in a Demon scroll (Hundred Demon Realms Picture Scroll, "Emaki").
// The game's own test Emaki::IsEmakiMission (exe+B0AD70) = byte [[exe+48EC650]]+2C38, set at every mission start (1E416D4) from bit 0 of mission record +43; one mission of 161 has it, battle scrolls do not.
// Same object +3026 = the Battlefield of Carnage (read by ShuraIkusaba::IsOpenFieldMode, exe+ADC630): floors that end when the enemies are dead, so off as well unless AddsInCarnage = 1.
static int g_el_carnage;   // [Spawns] AddsInCarnage
static __attribute__((noinline)) int ElNoAddMode(void) {   // 0 = adds allowed, 1 = Demon scroll, 2 = Battlefield of Carnage
    __try { uint64_t cm = 0, c0 = 0; Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
        if (*(volatile uint8_t*)(c0 + OFF_DEMON)) return 1; return !g_el_carnage && *(volatile uint8_t*)(c0 + OFF_CARNAGE) ? 2 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
#define GV_CAMP (EL_NCAMP + EL_NPOCKET)   // the "camp" of a Biwa Boku-boku at graves (graves.h)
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
static struct { uint64_t c; float y; } g_trl_en[RX_LIST_GUARD];
static int ElStill(float y, float prev) { return fabsf(y - prev) <= EL_STILL_DY; }
static int ElKeyIn(uint32_t key, const uint32_t* k, int n) { for (int i = 0; i < n; ++i) if (k[i] == key) return 1; return 0; }
static uint32_t ElFileKeyOf(uint64_t c) { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, (DWORD)GetTickCount64()) : -1; return f >= 0 && f < RX_NFILES ? kRxFileKey[f] : 0; }
static int ElFighter(uint64_t c) { const uint32_t k = ElFileKeyOf(c); return k && !ElKeyIn(k, kElNoAtk, (int)(sizeof kElNoAtk / sizeof *kElNoAtk)); }   // unknown move file: not proven, no
static int ElKindOf(uint32_t k);
static int ElChrKind(uint64_t c) { uint32_t k = 0; return RxRd32(c, &k) && k ? ElKindOf(k >> 4) : 2; }   // [chr+0] = character key * 16
static int ElAmbient(uint64_t c) { const uint32_t k = ElFileKeyOf(c); if (k == EL_BODYFILE && ElChrKind(c) == 2) return 1; const int f = k ? RxFileByKey(k) : -1; return ElNotEnemy(k, f >= 0 && f < RX_NFILES ? (unsigned)kSqFlags[f] : 0u); }
static void ElTrailTick(void) {
    const DWORD now = GetTickCount(); if (now - g_trl_t < 250) return; g_trl_t = now;
    const uint64_t pl = PlayerChar(); if (!pl) { g_trl_n = 0; g_trl_w = 0; g_trl_pn = 0; return; }
    float p[3]; int ok = 1; for (int q = 0; q < 3; ++q) ok &= RxRdF(pl + 0x110 + 4 * q, &p[q]); if (!ok) return;
    memcpy(g_trl_pp, p, sizeof p);
    const int still = g_trl_pn >= 2 && ElStill(p[1], g_trl_py[0]) && ElStill(p[1], g_trl_py[1]);   // three samples over 500 ms
    g_trl_py[1] = g_trl_py[0]; g_trl_py[0] = p[1]; if (g_trl_pn < 2) ++g_trl_pn;
    if (still) { const float dx = p[0] - g_trl_lastp[0], dz = p[2] - g_trl_lastp[2]; if (g_trl_n == 0 || dx * dx + dz * dz > 120.0f * 120.0f) { ElTrailAdd(p[0], p[1], p[2]); memcpy(g_trl_lastp, p, sizeof p); } }
    if (now - g_trl_tp < 1000) return; g_trl_tp = now;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; float q3[3]; int o2 = 1; for (int q = 0; q < 3; ++q) o2 &= RxRdF(c + 0x110 + 4 * q, &q3[q]); if (!o2) continue;
        const int held = g_trl_en[i].c == c && ElStill(q3[1], g_trl_en[i].y); g_trl_en[i].c = c; g_trl_en[i].y = q3[1]; if (!held) continue;   // same enemy, same height 1 s apart
        if (!ElFighter(c)) continue;   // a crow on a roof is no proof that a soldier can stand there
        const float dx = q3[0] - p[0], dz = q3[2] - p[2]; if (dx * dx + dz * dz > 6000.0f * 6000.0f) continue; ElTrailAdd(q3[0], q3[1], q3[2]); }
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
// final spot of a queued spawn, picked when it is really spawned: apart from every living enemy and every spot used since the last load (scatter.h)
#define EL_USED_N 48
static float g_el_used[EL_USED_N][3]; static int g_el_usedn;
static void ElUsed(const float p[3]) { if (g_el_usedn == EL_USED_N) { memmove(g_el_used, g_el_used + 1, sizeof g_el_used[0] * (EL_USED_N - 1)); --g_el_usedn; } memcpy(g_el_used[g_el_usedn++], p, 12); }
static uint32_t ElRnd(void);
static int g_el_plfail; static ULONGLONG g_el_plnext;   // failed placements in a row / next try
// the floor the group's own fighters stand on around (x, z): the lower third of their heights (archers on towers and roofs do not set it), within 25 m, else 40 m
// 2026-12-22 (user: "spawn adds never ever work off of our own spawns ... only the untouched original spawns"): an actor we put into the world (his handle, [chr+4], is in our ring) or a
// character raised from a grave (fixed ids 3A..3D: revenant, blue-grave helper, Mujina and his copy), or any revenant at all by his type (user 10:46: also those of the game's own Biwas). A revenant our Biwa raised had counted as "1 human" and got 2 ninjas
static int ElRaised(uint32_t id) { return id >= 0x3A && id <= 0x3D; }
static int ElIsRevenant(uint32_t key) { return key == 515343u || key == 222597u; }
static int ElNotOriginal(uint64_t c) { uint32_t h = 0, k = 0; if (RxRd32(c, &k) && ElIsRevenant(k >> 4)) return 1; if (!RxRd32(c + 4, &h) || !h) return 0; if (ElRaised(h)) return 1; for (int q = 0; q < g_ours_n; ++q) if (g_ours_h[q] == h) return 1; return 0; }
static __attribute__((noinline)) int ElFloor(float x, float z, float* fl) {
    const uint64_t pl = PlayerChar(); if (!pl) return 0; uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD); float y1[64], y2[64]; int n1 = 0, n2 = 0;
    for (int i = 0; i < n; ++i) { const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; const int tm = ActorTeam(c); if (tm == ActorTeam(pl) || tm == 2) continue;
        if (ElNotOriginal(c) || !ElFighter(c)) continue;
        float q3[3]; int ok = 1; for (int q = 0; q < 3; ++q) ok &= RxRdF(c + 0x110 + 4 * q, &q3[q]); if (!ok) continue;
        const float dx = q3[0] - x, dz = q3[2] - z, dd = dx * dx + dz * dz; if (dd <= 2500.0f * 2500.0f && n1 < 64) y1[n1++] = q3[1]; if (dd <= 4000.0f * 4000.0f && n2 < 64) y2[n2++] = q3[1]; }
    return ElLowThird(n1 ? y1 : y2, n1 ? n1 : n2, fl);
}
static void ElBand(const float p[3], float* lo, float* hi, float* fl) { if (!ElFloor(p[0], p[2], fl)) *fl = p[1]; *lo = *fl - EL_FL_DOWN; *hi = *fl + EL_FL_UP; }
// can this queued spawn be placed now? a sample on the right floor within 40 m
static int ElReady(const float p[3]) {
    if (!g_sc_on) return ElNearSample((const float (*)[3])g_trl, g_trl_n, p[0], p[2], p[1], g_trl_pp[0], g_trl_pp[2], 0) >= 0;
    float lo, hi, fl; ElBand(p, &lo, &hi, &fl);
    for (int i = 0; i < g_trl_n; ++i) if (g_trl[i][1] >= lo && g_trl[i][1] <= hi && ScD2(g_trl[i], p) <= 2500.0f * 2500.0f) return 1;
    return 0;
}
static __attribute__((noinline)) int ElPlace(float p[3]) {   // 0 = no good spot yet: the spawn stays in the queue
    static float busy[EL_USED_N + RX_LIST_GUARD][3]; int nb = 0; const uint64_t pl = PlayerChar();
    ScInstall();
    if (!g_sc_on || !pl) { p[1] = ElSnap(&p[0], &p[2], p[1]); return 1; }
    float lo, hi, fl; ElBand(p, &lo, &hi, &fl); const float want[3] = {p[0], fl, p[2]};
    memcpy(busy, g_el_used, sizeof g_el_used[0] * (size_t)g_el_usedn); nb = g_el_usedn;
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { if (!RxAliveEnemy(list[i], pl)) continue; float q[3]; int ok = 1; for (int k = 0; k < 3; ++k) ok &= RxRdF(list[i] + 0x110 + 4 * k, &q[k]); if (ok) memcpy(busy[nb++], q, 12); }
    LARGE_INTEGER qf, q0, q1; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0);
    float o[3]; const LONG r0 = g_sc_rays; const float gap = g_el_plfail >= 10 ? 150.0f : SC_GAP;   // 5 s without a spot: closer together is fine, on top of each other never
    const int r = ScPick(g_sc_fn ? ScGameRay : 0, (const float (*)[3])g_trl, g_trl_n, (const float (*)[3])busy, nb, g_trl_pp, want, gap, lo, hi, ElRnd(), o);
    QueryPerformanceCounter(&q1);
    if (!r) { if (g_el_plfail++ % 20 == 0 && InterlockedIncrement(&g_sc_nlog) <= 400) Log("SCATTER no free spot near %.0f %.0f on the floor at %.0f (%d samples): waiting", p[0], p[2], fl, g_trl_n); return 0; }
    g_el_plfail = 0; memcpy(p, o, 12);
    float nn = 1e9f; for (int i = 0; i < nb; ++i) { const float d = sqrtf(ScD2(p, busy[i])); if (d < nn) nn = d; }
    if (InterlockedIncrement(&g_sc_nlog) <= 400) Log("SCATTER spot %.0f %.0f %.0f: %s, floor %.0f (%+.1f m), %.1f m from the plan, nearest enemy or spawn %.1f m (%ld line tests, %.1f ms)", p[0], p[1], p[2],
        r == 2 ? "tested ground" : "known sample", fl, (p[1] - fl) / 100.0f, sqrtf(ScD2(p, want)) / 100.0f, nn > 1e8f ? -1.0f : nn / 100.0f, (long)(g_sc_rays - r0), (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart);
    ElUsed(p); return 1;
}
// a spot the game could not ground: forget every sample within 3 m of it
static void ElForget(float x, float z) { for (int i = 0; i < g_trl_n; ++i) { const float dx = g_trl[i][0] - x, dz = g_trl[i][2] - z; if (dx * dx + dz * dz <= 300.0f * 300.0f) g_trl[i][1] = 1e9f; } }
static int g_el_bases = 1, g_el_basemin = 2, g_el_basemax = 2, g_el_basepct = 100, g_el_basearea = 2, g_el_pockets, g_el_p2 = 30, g_el_p3 = 25, g_el_p4 = 20, g_el_second = 10, g_el_pairsum = 4, g_el_third = 30, g_el_cd = 90000;
static ULONGLONG g_el_cd_until;
static int g_el_ya = 1, g_el_ha = 1, g_el_ha2 = 50, g_el_ha3 = 40, g_el_ha4 = 30, g_el_hamax = 3, g_el_caster = 50, g_el_dlcpct = 30, g_el_dlcok, g_el_dlcbad, g_el_ha_ring_n; static float g_el_ha_p[16][2]; static ULONGLONG g_el_ha_t[16];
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
static int g_el_ninjasq = 50, g_el_ninjasq3 = 35, g_el_nnatw = 1;   // d137 [Spawns] NinjaSquadPct (share of successful human add rolls / human base reinforcements that are a ninja squad),
                                                                  // NinjaSquad3Pct (chance the squad is 3 when the group allows 3 adds), NinjaNativeWeight (extra weight of area-native ninja types)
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
static int g_el_yp2 = 50, g_el_yp3 = 40, g_el_yp4 = 30, g_el_yp5 = 30, g_el_ha5 = 30, g_el_yextra = 0, g_el_ybase = 50;   // 2026-12-22 (user: "yokai need a slight buff"): YokaiAddChance2/3/4, YokaiAddExtraPct, YokaiBaseAddsPct
static int g_el_baseadd = 50, g_el_baseaddmax = 6;   // [Spawns] BaseAddsPct / BaseAddsMax: reinforcements = pct % of the live enemies of a base, own types
static void* g_eamgr;
static int g_bx_on;   // [Spawns] BaseHold: the base's conquest waits for our bosses / reinforcements (hooks the game's group-dead check)
static struct { uint8_t st; ULONGLONG lastLive; } g_elp[EL_NPOCKET];
static int g_el_cur_camp = -1, g_el_cur_hp, g_el_cur_row = -1, g_el_nlog, g_el_cur_add, g_el_cur_ps; static uint32_t g_el_cur_chr;
static uint32_t g_el_rng = 0x9E3779B9u;
static volatile LONG g_el_n_would, g_el_n_spawned, g_el_n_refused;
static ULONGLONG g_el_t;
static uint32_t ElRnd(void) { g_el_rng ^= g_el_rng << 13; g_el_rng ^= g_el_rng >> 17; g_el_rng ^= g_el_rng << 5; return ElMix(g_el_rng); }
static void ElLog(const char* fmt, ...) { if (g_el_nlog >= 6000) return; ++g_el_nlog; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("ELITE %s", m); }
static int ElNBases(void) { int n = 0; for (int i = 0; i < EL_NCAMP; ++i) n += kElCamp[i].area >= g_el_basearea; return n; }
static int ElNField(void) { int n = 0; for (int i = 0; i < EL_N; ++i) n += ElFieldOk(i); return n; }
static void ElLoadIni(const char* ini) {
    g_el_camps = GetPrivateProfileIntA("Spawns", "EliteCamps", 0, ini) != 0;
    g_el_tfChr = DevIniInt("Spawns", "TestForceChr", 0); g_el_tfCamp = DevIniInt("Spawns", "TestForceCamp", -1); if (g_el_tfChr) Log("ELITE TEST OVERRIDE ON: camp %d always spawns chr %d (TestForceChr / TestForceCamp)", g_el_tfCamp, g_el_tfChr);
    g_el_dry = GetPrivateProfileIntA("Spawns", "EliteDryRun", 1, ini) != 0;
    g_el_chance = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChancePct", 30, ini), 0, 100);
    g_el_hp = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteHpPct", 100, ini), 1, 1000);
    g_el_set = GetPrivateProfileIntA("Spawns", "EliteSet", 1, ini) != 0;
    g_el_minrec = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteMinRecords", 3, ini), 1, 20);
    g_el_min = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteMinM", 25, ini), 5, 200) * 100;
    g_el_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteMaxM", 70, ini), 10, 300) * 100; if (g_el_max < g_el_min) g_el_max = g_el_min;
    g_el_reset = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteResetS", 120, ini), 10, 3600) * 1000;
    g_el_bases = GetPrivateProfileIntA("Spawns", "EliteBases", 1, ini) != 0;
    g_el_basemin = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMin", 2, ini), 1, 3); g_el_basemax = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMax", 2, ini), g_el_basemin, 3);
    g_el_basepct = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseChancePct", 100, ini), 0, 100); g_el_basearea = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMinArea", 2, ini), 1, 20);
    g_el_basetier1 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseTier1Pct", 70, ini), 0, 100);
    g_el_basecd = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseCooldownS", 45, ini), 0, 3600) * 1000;
    g_el_countr = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteCountM", 30, ini), 15, 100) * 100;
    g_el_baseadd = EcClamp((int)GetPrivateProfileIntA("Spawns", "BaseAddsPct", 50, ini), 0, 300); g_el_baseaddmax = EcClamp((int)GetPrivateProfileIntA("Spawns", "BaseAddsMax", 6, ini), 0, 12);
    g_bx_on = GetPrivateProfileIntA("Spawns", "BaseHold", 0, ini) != 0; g_hc_on = GetPrivateProfileIntA("Spawns", "HudCount", 1, ini) != 0; g_sc_on = GetPrivateProfileIntA("Spawns", "Scatter", 1, ini) != 0;
    g_el_minhum = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMinHumans", 2, ini), 0, 8); g_el_pminhum = EcClamp((int)GetPrivateProfileIntA("Spawns", "ElitePocketMinHumans", 2, ini), 0, 8);
    g_el_pockets = GetPrivateProfileIntA("Spawns", "ElitePockets", 0, ini) != 0;
    g_el_p2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance2", 30, ini), 0, 100); g_el_p3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance3", 25, ini), 0, 100);
    g_el_p4 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance4", 20, ini), 0, 100); g_el_second = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteSecondPct", 10, ini), 0, 100);
    g_el_pairsum = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteTierSum", 4, ini), 2, 6); g_el_third = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteThirdPct", 30, ini), 0, 100); g_el_cd = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteCooldownS", 90, ini), 0, 3600) * 1000;
    Log("ELITE rules: bases (>= %d ENEMYAREA records) %s: %d-%d bosses at %d%% (tier-1 pair bias %d%%, base cooldown %d s) | pockets %s: group of 2 / 3 / 4+ rolls %d / %d / %d%%, second boss %d%% (tier sum <= %d), cooldown %d s | %d bases, %d host pockets", g_el_basearea,
        g_el_bases ? "ON" : "off", g_el_basemin, g_el_basemax, g_el_basepct, g_el_basetier1, g_el_basecd / 1000, g_el_pockets ? "ON" : "off", g_el_p2, g_el_p3, g_el_p4, g_el_second, g_el_pairsum, g_el_cd / 1000, ElNBases(), EL_NPOCKET);
    g_el_ha = GetPrivateProfileIntA("Spawns", "HumanAdds", 1, ini) != 0; g_el_ha2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "HumanAddChance2", 50, ini), 0, 100); g_el_ha3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "HumanAddChance3", 40, ini), 0, 100);
    g_mr_on = GetPrivateProfileIntA("Spawns", "MissionReloadHold", 1, ini) != 0; g_mr_ms = EcClamp((int)GetPrivateProfileIntA("Spawns", "MissionReloadHoldMs", 6000, ini), 500, 30000);
    g_ps_on = GetPrivateProfileIntA("Spawns", "PersistSpawns", 0, ini) != 0; Log("PERSIST spawns during the session: %s", g_ps_on ? "ON (every group keeps what it got until the game is closed)" : "off (groups roll again after a rest, death or warp)");
    g_el_carnage = GetPrivateProfileIntA("Spawns", "AddsInCarnage", 0, ini) != 0; g_el_caster = EcClamp((int)GetPrivateProfileIntA("Spawns", "CasterPct", 50, ini), 0, 100); g_el_dlcpct = EcClamp((int)GetPrivateProfileIntA("Spawns", "DlcAddPct", 30, ini), 0, 100);
    Log("ELITE casters %d%% of human add events (half alchemists, half mages, every map); DLC types take %d%% of the normal add slots on every map", g_el_caster, g_el_dlcpct);
    g_el_yp2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "YokaiAddChance2", 50, ini), 0, 100); g_el_yp3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "YokaiAddChance3", 40, ini), 0, 100); g_el_yp4 = EcClamp((int)GetPrivateProfileIntA("Spawns", "YokaiAddChance4", 30, ini), 0, 100);
    g_el_yp5 = EcClamp((int)GetPrivateProfileIntA("Spawns", "YokaiAddChance5", g_el_yp4, ini), 0, 100); g_el_ha5 = EcClamp((int)GetPrivateProfileIntA("Spawns", "HumanAddChance5", 30, ini), 0, 100);
    g_el_yextra = EcClamp((int)GetPrivateProfileIntA("Spawns", "YokaiAddExtraPct", 0, ini), 0, 100); g_el_ybase = EcClamp((int)GetPrivateProfileIntA("Spawns", "YokaiBaseAddsPct", 50, ini), 0, 300);
    Log("ELITE yokai adds: group of 1-2 / 3 / 4 / 5+ rolls %d / %d / %d / %d%%, one more add %d%% of the time (groups of 3+), yokai bases reinforce with %d%%", g_el_yp2, g_el_yp3, g_el_yp4, g_el_yp5, g_el_yextra, g_el_ybase);
    g_el_ya = GetPrivateProfileIntA("Spawns", "YokaiAdds", 1, ini) != 0; g_el_ninjasq = EcClamp((int)GetPrivateProfileIntA("Spawns", "NinjaSquadPct", 50, ini), 0, 100); g_el_ninjasq3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "NinjaSquad3Pct", 35, ini), 0, 100); g_el_nnatw = EcClamp((int)GetPrivateProfileIntA("Spawns", "NinjaNativeWeight", 1, ini), 1, 10); g_el_ha4 = EcClamp((int)GetPrivateProfileIntA("Spawns", "HumanAddChance4", 30, ini), 0, 100); g_el_hamax = EcClamp((int)GetPrivateProfileIntA("Spawns", "HumanAddMax", 3, ini), 1, 6);
    Log("ELITE human adds: %s, group of 1-2 / 3 / 4 / 5+ rolls %d / %d / %d / %d%%, 2-%d role-balanced adds of the area's native human types", g_el_ha ? "ON" : "off", g_el_ha2, g_el_ha3, g_el_ha4, g_el_ha5, g_el_hamax);
    Log("ELITE ninja squads (d137): %d%% of human adds / human base reinforcements are a ninja squad of 2 (3: %d%% when the group allows 3), never a lone ninja; all 8 ninja types rotate (recent types 1/4 weight, natives x%d)", g_el_ninjasq, g_el_ninjasq3, g_el_nnatw);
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
static struct { uint32_t gid[3]; int camp, n; uint32_t h[BX_H]; volatile LONG alive; ULONGLONG t; } g_bx[BX_N];
static volatile LONG g_bx_n_held, g_bx_hooked; static ULONGLONG g_bx_t;
static int g_bxra_nlog;   // TODO C2 HUD-counter research (user 2026-12-07 22:5x, POSTSCRIPT_camp_adds_and_counter.md step 1): log every +2BE394 caller's return address so a HUD-reading caller can be spotted by correlating BXPROBE lines against the on-screen N/N at a fresh (unthinned) base
static uint8_t (*o_bx_dead)(uint32_t gid);
// 2026-12-07 (TE4 retest 14:22): every registry actor reads group slots [chr+0xF8]+0x24 as EMPTY (campwatch prints 'groups -' for all 218 lines),
// so the id could never be guessed from actors (BxFindGroups finds 0 candidates, always). New approach: LEARN the conquest group from the game's own
// queries. Every gid passed to +2BE394 is tracked (g_bxq): result 0 = placements still alive, a 0 -> 1 flip = that group just died. If a flip
// happens while some base's extras are alive, the answer is forced back to 0 and that gid stays held until the extras are all dead. Logged by BxTick.
#define BXQ_N 96
static struct { uint32_t gid; uint8_t last, held, pend, lr; uint32_t lc; } g_bxq[BXQ_N]; static volatile LONG g_bxq_n;
static int BxAnyAlive(void) { for (int i = 0; i < BX_N; ++i) if (g_bx[i].alive) return 1; return 0; }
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
    if (g_bxq[k].held) { if (BxAnyAlive()) { InterlockedIncrement(&g_bx_n_held); return 0; } g_bxq[k].held = 0; g_bxq[k].pend = 2; return r; }
    if (r && !g_bxq[k].last && BxAnyAlive()) { g_bxq[k].held = 1; g_bxq[k].last = 1; g_bxq[k].pend = 3; InterlockedIncrement(&g_bx_n_held); return 0; }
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
    if (g_bxe[k].held) { if (BxAnyAlive()) { InterlockedIncrement(&g_bx_n_held); return 0; } g_bxe[k].held = 0; g_bxe[k].pend = 2; return r; }
    if (r && !g_bxe[k].last && BxAnyAlive()) { g_bxe[k].held = 1; g_bxe[k].last = 1; g_bxe[k].pend = 3; InterlockedIncrement(&g_bx_n_held); return 0; }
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
static void (*o_area_done)(uint32_t id); static uint32_t g_adp_id[8]; static int g_adp_n; static ULONGLONG g_adp_rel, g_adp_t0; static volatile LONG g_adp_cnt;
static void h_area_done(uint32_t id) {
    if (g_bx_on && g_eamgr && BxAnyAlive() && !o_ea_clear(g_eamgr, id)) {
        int have = 0; for (int q = 0; q < g_adp_n; ++q) if (g_adp_id[q] == id) have = 1;
        if (!have && g_adp_n < 8) g_adp_id[g_adp_n++] = id;
        if (InterlockedIncrement(&g_adp_cnt) <= 40) Log("AREADONE vetoed conquer of area %u (our extras alive; %d pending)", id, g_adp_n);
        InterlockedIncrement(&g_bx_n_held); return;
    }
    o_area_done(id);
}
static void BxInstallAd(void) {
    static const uint8_t pro[5] = {0x48,0x89,0x5C,0x24,0x08}; const uint32_t f = Grva(0x1C24E54);
    AI_HOOK(o_area_done, f ? B + f : 0, pro, 5, h_area_done, "ELITE BaseHold area conquest (1C24E54)");
}
static void BxReleaseAd(void) {   // called from BxTick: extras all dead -> let the pending conquests happen
    if (!g_adp_n) { g_adp_t0 = 0; return; }
    const ULONGLONG now0 = GetTickCount64(); if (!g_adp_t0) g_adp_t0 = now0;
    if (BxAnyAlive()) { g_adp_rel = 0;
        // 2026-12-08 THB1 run 4: the conquer was vetoed but BxAnyAlive stayed 1 for minutes although the user killed every add. Log every extra's state, and fail safe:
        // after 120 s of waiting with no live extra within 80 m of the player, release (an add stuck / out of reach must not block the base forever).
        static ULONGLONG lt; const uint64_t pl = PlayerChar(); int near_ = 0;
        const int dolog = now0 - lt >= 5000; if (dolog) lt = now0;
        for (int i = 0; i < BX_N; ++i) for (int k = 0; k < g_bx[i].n; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); uint64_t hc_ = 0, hm_ = 0; if (a) ActorHp(a, &hc_, &hm_); const int al = a && BxExtraAlive(a, pl); float xyz[4] = {0,0,0,0}, pp[4] = {0,0,0,0};
            if (a) memcpy(xyz, (void*)(a + 0x110), 16); if (pl) memcpy(pp, (void*)(pl + 0x110), 16); const float dx = xyz[0] - pp[0], dz = xyz[2] - pp[2]; const int dist = (int)(sqrtf(dx * dx + dz * dz) / 100.0f);
            if (al && dist <= 80) near_ = 1;
            if (dolog) ElLog("AREADONE waiting: camp %d extra %u actor %p alive %d (ai-alive %d, hp %llu/%llu) at %.0f %.0f %.0f (%d m from you)", g_bx[i].camp - 1, g_bx[i].h[k], (void*)a, al, (int)(a && RxAliveEnemy(a, pl)), (unsigned long long)hc_, (unsigned long long)hm_, xyz[0], xyz[1], xyz[2], dist); }
        if ((!near_ && now0 - g_adp_t0 > 60000) || now0 - g_adp_t0 > 600000) { ElLog("AREADONE fail-safe: %s: releasing the veto", near_ ? "10 minutes waiting" : "60 s waiting, no live extra within 80 m of you"); for (int i = 0; i < BX_N; ++i) { g_bx[i].alive = 0; g_bx[i].n = 0; } HcDropLive(); }
        else return; }
    if (AiLoading()) { g_adp_rel = 0; return; }   // 2026-12-12: never perform the held conquer while a load cover (rest / death / warp) is up; the 1.5 s timer restarts after it drops
    const ULONGLONG now = GetTickCount64(); if (!g_adp_rel) { g_adp_rel = now; return; }
    if (now - g_adp_rel < 1500) return;   // give the game's own retry a moment first
    for (int q = 0; q < g_adp_n; ++q) { const uint32_t id = g_adp_id[q];
        if (g_eamgr && !o_ea_clear(g_eamgr, id)) { Log("AREADONE extras dead: performing the held conquer of area %u now", id); o_area_done(id); } else Log("AREADONE extras dead: area %u already conquered by the game's own retry", id); }
    g_adp_n = 0; g_adp_rel = 0;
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
    int best = 0; for (int i = 0; i < BX_N; ++i) { if (g_bx[i].camp == camp + 1) return i; if (g_bx[i].t < g_bx[best].t) best = i; }
    memset(&g_bx[best], 0, sizeof g_bx[best]); g_bx[best].camp = camp + 1; g_bx[best].t = now; return best;
}
static void BxRegister(int camp, float cx, float cz) {   // a base visit starts: learn its group ids (once per slot)
    if (!g_bx_on || camp < 0 || camp >= EL_NCAMP) return;
    BxInstall(); const int i = BxSlot(camp, GetTickCount64()); g_bx[i].n = 0; g_bx[i].alive = 0;
    uint32_t ids[3] = {0, 0, 0}; const int k = BxFindGroups(cx, cz, 3000.0f, ids); for (int j = 0; j < 3; ++j) g_bx[i].gid[j] = j < k ? ids[j] : 0;
    ElLog("BaseHold: camp %d -> %d local group id(s) %u %u %u", camp, k, g_bx[i].gid[0], g_bx[i].gid[1], g_bx[i].gid[2]);
}
static void BxAdd(int camp, uint32_t h) {
    if (!g_bx_on || !h || camp < 0 || camp >= EL_NCAMP) return;
    for (int i = 0; i < BX_N; ++i) if (g_bx[i].camp == camp + 1) { if (g_bx[i].n < BX_H) g_bx[i].h[g_bx[i].n++] = h; g_bx[i].alive = 1; HcAddRaw(h, camp, HcAreaAt((float)kElCamp[camp].cx, (float)kElCamp[camp].cz), GetTickCount64()); return; }
}
static int HcPending(uint32_t area) { int n = 0;
    for (int q = 0; q < g_elq_n + (g_el_cur_camp >= 0); ++q) { const int c = q < g_elq_n ? g_elqa[q].camp : g_el_cur_camp;
        for (int i = 0; i < HC_N; ++i) if (g_hc[i].h && g_hc[i].camp == c && g_hc[i].area == area) { ++n; break; } }
    return n; }
static void HcTick(void) {   // every 150 ms: follow our base spawns; the label is refreshed at once for a kill, and 600 ms after the last new spawn
    static ULONGLONG last, chg; const ULONGLONG now = GetTickCount64(); if (now - last < 150) return; last = now;
    if (g_bx_on && PlayerChar()) HcInstall();   // once, in the world: before the first label is built
    if (!g_hc_ok) return;
    if (AiLoading()) { HcClear(); return; }   // rest / death / warp: the natives come back, ours are gone
    const uint64_t pl = PlayerChar(); if (!pl) return;
    for (int i = 0; i < HC_N; ++i) { HcSpawn* s = &g_hc[i]; if (!s->h || s->st == HC_DEAD || s->st == HC_GONE) continue;
        const uint64_t a = ActorByHandle(s->h); const int ns = HcNext(s->st, a != 0, a && BxExtraAlive(a, pl), now - s->t0);
        if (!s->area && ns == HC_ALIVE) s->area = HcAreaAt((float)kElCamp[s->camp].cx, (float)kElCamp[s->camp].cz);
        if (ns == s->st) continue;
        if (ns == HC_ALIVE) chg = now;
        HCLOG("HUDCOUNT spawn 0x%X (camp %d, area %u): %s", s->h, s->camp, s->area, ns == HC_ALIVE ? "in" : ns == HC_DEAD ? "killed" : "gone, no longer counted"); s->st = (uint8_t)ns; }
    if (!g_hc_sa) return; int k, t; HcSum(g_hc_sa, &k, &t);
    if ((k != g_hc_sk) || (t != g_hc_st && now - chg >= 600)) InterlockedExchange(&g_hc_want, (LONG)g_hc_sa);   // done by the game's own area update (hud_count.h)
}
static void BxTick(void) {   // every 500 ms: is any extra of a tracked base still alive?
    if (!g_bx_on || GetTickCount64() - g_bx_t < 500) return; g_bx_t = GetTickCount64();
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
        if (!g_bx[i].n) continue; int any = 0;
        for (int q = 0; q < g_elq_n && !any; ++q) if (g_elqa[q].camp == g_bx[i].camp - 1) any = 1;   // still queued (or queued again after an under-floor spawn): the base is not cleared
        if (g_el_cur_camp == g_bx[i].camp - 1) any = 1;   // being spawned right now
        for (int k = 0; k < g_bx[i].n && !any; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); if (a && BxExtraAlive(a, pl)) any = 1; }
        const int was = (int)g_bx[i].alive, now = any;
        if (was != now) ElLog("BaseHold: camp %d extras %s (%d tracked), held answers so far %ld", g_bx[i].camp - 1, now ? "alive: conquest waits" : "all dead: conquest released", g_bx[i].n, (long)g_bx_n_held);
        InterlockedExchange(&g_bx[i].alive, now);
    }
}
// the last camp spawns (boss or add), so one that fell through the floor can go back into the queue and be tracked like any other (ElDone: base hold, boss registration, HP, "ours")
static struct ElLast { uint32_t h, chr; int camp, hp, add, ps; float p[3], yaw; } g_el_last[8]; static int g_el_lastw;
static float g_el_cur_p[3], g_el_cur_yaw;
static uint32_t g_el_rt_chr; static int g_el_rt_camp = -1, g_el_rt_n; static DWORD g_el_rt_t;
// the summon service found h under the floor and has deleted it: queue it again at another walkable spot, four times at most
static void ElFell(uint32_t h) {
    struct ElLast* l = 0; for (int i = 0; h && i < 8 && !l; ++i) if (g_el_last[i].h == h) l = &g_el_last[i];
    if (!l) return;
    HcDrop(h); l->h = 0;
    if (l->camp == GV_CAMP) { GvAgain("he fell through the floor"); return; }
    const DWORD now = GetTickCount();
    g_el_rt_n = (g_el_rt_camp == l->camp && g_el_rt_chr == l->chr && now - g_el_rt_t < 10000) ? g_el_rt_n + 1 : 1;
    g_el_rt_camp = l->camp; g_el_rt_chr = l->chr; g_el_rt_t = now;
    ElForget(l->p[0], l->p[2]);
    float ox = l->p[0], oz = l->p[2]; const float ny = ElSnap(&ox, &oz, l->p[1]);
    if (g_el_rt_n > 4 || !g_el_snapped) { ElLog("camp %d chr %u fell through the floor: %s, given up", l->camp, l->chr, g_el_snapped ? "4 retries used up" : "no other walkable spot"); return; }
    if (g_elq_n >= EL_QMAX) g_elq_n = EL_QMAX - 1;
    memmove(&g_elqa[1], &g_elqa[0], sizeof g_elqa[0] * (size_t)g_elq_n); ++g_elq_n;   // front of the queue
    g_elqa[0].chr = l->chr; g_elqa[0].p[0] = ox; g_elqa[0].p[1] = ny; g_elqa[0].p[2] = oz; g_elqa[0].yaw = l->yaw; g_elqa[0].camp = l->camp; g_elqa[0].hp = l->hp; g_elqa[0].add = l->add; g_elqa[0].ps = l->ps;
    ElLog("camp %d chr %u fell through the floor: retry %d at %.0f %.0f %.0f", g_el_rt_camp, g_el_rt_chr, g_el_rt_n, ox, ny, oz);
}
static void ElDone(uint32_t h, uint32_t owner) {   // camp elite: result of our absolute spawn
    InterlockedIncrement(h ? &g_el_n_spawned : &g_el_n_refused);
    ElLog("camp %d %s (chr %u) -> 0x%X owner %u%s", g_el_cur_camp, g_el_cur_add ? "reinforcement" : g_el_cur_row >= 0 ? kEl[g_el_cur_row].name : "?", g_el_cur_chr, h, owner, h ? "" : " (refused / gave up)");
    if (g_el_cur_add == 1 && ElIsDlcType(g_el_cur_chr)) { if (h) ++g_el_dlcok; else if (++g_el_dlcbad == 2 && !g_el_dlcok) ElLog("DLC types do not load here: none for the rest of the session"); }
    if (h && !g_el_cur_add) ElSpawned(h, g_el_cur_hp, g_el_cur_row);   // a reinforcement is a plain enemy: no boss registration, stock HP
    if (h) { BxAdd(g_el_cur_camp, h); AdNoteOurs(h); }
    if (g_el_cur_camp == GV_CAMP) GvDone(h);
    { struct ElLast* l = &g_el_last[g_el_lastw++ & 7]; l->h = h; l->chr = g_el_cur_chr; l->camp = g_el_cur_camp; l->hp = g_el_cur_hp; l->add = g_el_cur_add; l->ps = g_el_cur_ps; PsHandle(g_el_cur_ps, h); memcpy(l->p, g_el_cur_p, 12); l->yaw = g_el_cur_yaw; }
    g_el_cur_camp = -1;
}
// live enemies within radius cm of (cx, cz): count, mean y, mean x / z
static __attribute__((noinline)) int ElCampLive(int cx, int cz, int radius, float* my, float* mx, float* mz) {
    int n = 0, nh = 0, ny = 0; float sy = 0, sx = 0, sz = 0; const uint64_t pl = PlayerChar(); g_el_lasthum = 0; g_el_lastyok = 0; if (!pl) return 0;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); const DWORD now32 = (DWORD)GetTickCount64();
    for (int i = 0; i < cnt; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        { const int tm = ActorTeam(c); if (tm == ActorTeam(pl) || tm == 2) continue; }   // friendly NPCs (team 0 = the player's team) and neutrals (team 2) never count (user 2026-12-08; hostile enemies are team 1, FINDINGS 12:50)
        if (ElNotOriginal(c)) continue;   // only original enemies count: never our own spawns, never a raised revenant
        if (ElAmbient(c)) continue;   // 2026-12-22: crows, corpses and villagers are team 1 too; they inflated the count and pulled the mean height up to the roofs
        float xyz[4];
        __try { memcpy(xyz, (void*)(c + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        const float dx = xyz[0] - (float)cx, dz = xyz[2] - (float)cz;
        if (dx * dx + dz * dz > (float)radius * (float)radius) continue;
        ++n; sy += xyz[1]; sx += xyz[0]; sz += xyz[2];
        { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, now32) : -1; const int fk = f >= 0 && f < RX_NFILES, as = ElCountAs(ElChrKind(c), fk ? kRxFileKey[f] : 0u, fk ? (unsigned)kSqFlags[f] : 0u, fk && ElFileHumanExtra(kRxFileKey[f])), isH = as == 1;
          nh += isH; ny += as == 0;
          {   // NPC probe v2 (user 2026-12-08 12:14): actor+0x2B8 is NOT a stable char id (drifting number ~1.2e9, FINDINGS 12:40), so log each distinct ACTOR once with its team (actor+0xB0 -> +0x10),
              // the player's team, move file key and flags: friendly NPCs should differ from hostile enemies in team.
              static uint64_t seenA[600]; static int seenN; int dup = 0; for (int q = 0; q < seenN; ++q) if (seenA[q] == c) { dup = 1; break; }
              if (!dup && seenN < 600) { seenA[seenN++] = c; { uint32_t ck = 0; RxRd32(c, &ck); ElLog("seen actor %p character %u kind %d (0 yokai, 1 human, 2 unknown) team %d (player %d) file %d key %08X sqflags 0x%X counted-human %d at %.0f %.0f %.0f (%.1f m from player)", (void*)c, ck >> 4, ElKindOf(ck >> 4), ActorTeam(c), ActorTeam(pl), f, (f >= 0 && f < RX_NFILES) ? kRxFileKey[f] : 0u, (f >= 0 && f < RX_NFILES) ? (unsigned)kSqFlags[f] : 0u, isH, xyz[0], xyz[1], xyz[2], sqrtf((xyz[0] - g_el_ppx) * (xyz[0] - g_el_ppx) + (xyz[2] - g_el_ppz) * (xyz[2] - g_el_ppz)) / 100.0f); } } } }
    }
    g_el_lasthum = nh; g_el_lastyok = ny;
    if (n) { *my = sy / (float)n; *mx = sx / (float)n; *mz = sz / (float)n; }
    return n;
}
// ---- field human adds (user 2026-12-12 20:11): EVERY non-base spawn (the game's "camp" or our "pocket", same thing) with >= ElitePocketMinHumans live humans rolls for role-balanced
// human adds by group size 1-2 / 3 / 4 / 5+ (HumanAddChance2/3/4/5). Types = the human types native to the area (human add types of the add pockets within 150 m +
// human own-types of the bases within 600 m), picked with the base-reinforcement role balancer (ElPickAdd: <= 2 of a type, least-represented role class first; ninjas =
// skirmisher, mages = ranged). Count 2, or 3 for a group of 5+ (2026-12-22), cap HumanAddMax. One decision per group (own ring, like the one-boss rule).
static int ElKindOf(uint32_t k) { if (ElKindFixYokai(k)) return 0; if (k == 367292u) return 1; /* Rebel Ronin of DLC 1, was "ambiguous" */ for (int q = 0; q < EL_NKIND; ++q) if (kElKindKey[q] == k) return kElKindVal[q]; return DlcKind(k); }   // 0 yokai, 1 human, 2 excluded (unknown = excluded)
static int ElTypeOk(uint32_t t, int human) { if (SpawnDenied(t)) return 0; const int kd = ElKindOf(t); return human ? kd == 1 : kd == 0; }
// d137 / d138 (user 2026-12-18 21:29 "a good variety of ninjas, not just sword"): one ninja type for a squad slot. Candidates = kElNinja that pass ElTypeOk
// (kind 1, not SpawnDenied); a type picked in the last 6 ninja picks weighs 1 against 4, area-native types weigh NinjaNativeWeight (1 = no bias), so squads
// rotate through all 8 ninja types. avoid = the type already taken for this squad (a mixed pair is preferred, a repeat is accepted when nothing else qualifies).
static int ElTypeOk(uint32_t t, int human);
static uint32_t g_el_nrecent[6]; static int g_el_nrecent_i;
static uint32_t ElNinjaPick(const uint32_t* nat, int nn, uint32_t avoid) {
    uint32_t c[EL_NNINJA]; int w[EL_NNINJA], n = 0, tot = 0;
    for (int pass = 0; pass < 2 && !n; ++pass)   // pass 0: any but avoid; pass 1: anything allowed
        for (int i = 0; i < EL_NNINJA; ++i) { const uint32_t t = kElNinja[i]; if (!ElTypeOk(t, 1)) continue; if (pass == 0 && t == avoid) continue;
            int nat_ = 0, rec = 0; for (int j = 0; j < nn; ++j) nat_ |= nat[j] == t; for (int j = 0; j < 6; ++j) rec |= g_el_nrecent[j] == t;
            c[n] = t; w[n] = (rec ? 1 : 4) * (nat_ ? g_el_nnatw : 1); tot += w[n]; ++n; }
    if (!n) return 0;
    uint32_t pick = c[n - 1]; int r = (int)(ElRnd() % (uint32_t)tot); for (int i = 0; i < n; ++i) { if (r < w[i]) { pick = c[i]; break; } r -= w[i]; }
    g_el_nrecent[g_el_nrecent_i++ % 6] = pick;
    return pick;
}
// DLC types are left out for the rest of the session when 2 of them failed to load and none ever did (DLC not installed)
static int ElDlcOn(void) { return g_el_dlcok || g_el_dlcbad < 2; }
static uint32_t ElDlcSlot(int human) { if (!ElDlcOn() || (int)(ElRnd() % 100u) >= g_el_dlcpct) return 0; const uint32_t t = ElDlcPick(human, ElRnd()); return ElTypeOk(t, human) ? t : 0; }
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
// one caster for an add event: half the time an alchemist (any full-size one; area-native ones weigh 3 against 1), else a mage (same weights)
static uint32_t ElCasterPick(const uint32_t* nat, int nn) {
    if (ElDlcOn() && ElRnd() % 100u < 50u) { int w[EL_NALCH], tot = 0;
        for (int i = 0; i < EL_NALCH; ++i) { int nv = 0; for (int j = 0; j < nn; ++j) nv |= nat[j] == kElAlch[i]; w[i] = !ElTypeOk(kElAlch[i], 1) ? 0 : nv ? 3 : i < EL_NALCHW ? 1 : 0; tot += w[i]; }
        if (tot) { int r = (int)(ElRnd() % (uint32_t)tot); for (int i = 0; i < EL_NALCH; ++i) { if (r < w[i]) return kElAlch[i]; r -= w[i]; } } }
    uint32_t c[EL_NMAGE]; int w[EL_NMAGE], n = 0, tot = 0;
    for (int i = 0; i < EL_NMAGE; ++i) { const uint32_t t = kElMage[i]; if (!ElTypeOk(t, 1)) continue; int nv = 0; for (int j = 0; j < nn; ++j) nv |= nat[j] == t; c[n] = t; w[n] = nv ? 3 : 1; tot += w[n]; ++n; }
    if (!n) return 0;
    int r = (int)(ElRnd() % (uint32_t)tot); for (int i = 0; i < n; ++i) { if (r < w[i]) return c[i]; r -= w[i]; }
    return c[n - 1];
}
static int ElAddsRoll(int owner, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {   // 0 = not decided, 1 = decided (what was queued is the result), 2 = this group was already decided under another name
    const int kind = ElAddsKind(live, hum, yok, g_el_ya); const int human = kind == 1;
    if (!g_el_ha || g_el_dry || !kind) return 0;
    for (int i = 0; i < 16; ++i) if (g_el_ha_t[i] && now - g_el_ha_t[i] < (ULONGLONG)g_el_reset) { const float dx = g_el_ha_p[i][0] - mx, dz = g_el_ha_p[i][1] - mz; if (dx * dx + dz * dz < 4000.0f * 4000.0f) return 2; }   // this group was already decided (camp or pocket)
    { const int i = g_el_ha_ring_n++ & 15; g_el_ha_p[i][0] = mx; g_el_ha_p[i][1] = mz; g_el_ha_t[i] = now; }
    const int pct = human ? ElAddPct(live, g_el_ha2, g_el_ha3, g_el_ha4, g_el_ha5) : ElAddPct(live, g_el_yp2, g_el_yp3, g_el_yp4, g_el_yp5); const int roll = (int)(ElRnd() % 100u);
    if (roll >= pct) { ElLog("%s adds %d: %d live, %d human(s): roll %d >= %d%% -> none", human ? "human" : "yokai", owner, live, hum, roll, pct); return 1; }
    int n = ElFieldAddCount(live, !human && (int)(ElRnd() % 100u) < g_el_yextra, g_el_hamax); if (g_elq_n + n > EL_QMAX) n = EL_QMAX - g_elq_n; if (n <= 0) return 0;
    if (!ElQueueFor(owner, n)) { ElLog("%s adds %d: roll %d < %d%% but another group's spawns are still queued -> none", human ? "human" : "yokai", owner, roll, pct); return 0; }
    uint32_t pool[64]; int np = ElHumPool(mx, mz, pool, 64, human);
    // d137 ninja squad: NinjaSquadPct of the successful HUMAN rolls are 2 ninjas (3 when the group allows 3 adds, NinjaSquad3Pct), never 1; the other adds of the event are
    // role-balanced non-ninja types. Ninjas are taken out of the normal pool, so a lone ninja can never be added. A pool of ninjas only = always a squad.
    uint32_t nat[EL_NNINJA], cnat[32], caster = 0; int nn = 0, nc = 0, nsq = 0;
    if (human) { int m = 0; for (int i = 0; i < np; ++i) { if (ElIsNinja(pool[i])) { if (nn < EL_NNINJA) nat[nn++] = pool[i]; } else if (ElIsCaster(pool[i])) { if (nc < 32) cnat[nc++] = pool[i]; } else pool[m++] = pool[i]; } np = m;
        const int sq = g_el_ninjasq > 0 && ((int)(ElRnd() % 100u) < g_el_ninjasq || np == 0);
        if (sq && g_elq_n + 2 <= EL_QMAX) { nsq = (n >= 3 && (int)(ElRnd() % 100u) < g_el_ninjasq3) ? 3 : 2; if (n < nsq) n = nsq; if (g_elq_n + n > EL_QMAX) n = EL_QMAX - g_elq_n; if (n < nsq) nsq = n; } }
    if (human && g_el_caster > 0 && ((int)(ElRnd() % 100u) < g_el_caster || (!np && !nsq))) {
        if (n <= nsq && n < g_el_hamax && live >= 3 && g_elq_n + n < EL_QMAX) ++n;   // the ninja squad filled the event: a group of 3+ gets the caster on top
        if (n > nsq) caster = ElCasterPick(cnat, nc);
    }
    if (!np && !nsq && !caster) { ElLog("%s adds %d: %d live, %d human(s): roll %d < %d%% but no %s type is native to this area -> none", human ? "human" : "yokai", owner, live, hum, roll, pct, human ? "human" : "yokai"); return 1; }
    for (int i = np - 1; i > 0; --i) { const int j = (int)(ElRnd() % (uint32_t)(i + 1)); const uint32_t t = pool[i]; pool[i] = pool[j]; pool[j] = t; }   // random order = variety among equally balanced picks
    int cnt[64] = {0}, cls[3] = {0, 0, 0}; if (ElRnd() % 100u < 50u) cls[0] = 1;   // half the time the first add fills the gap (mage) instead of another melee
    if (nsq) cls[1] += nsq;   // the squad already fills the skirmisher role
    ElLog("%s adds %d: %d live, %d human(s): roll %d < %d%% -> %d add(s) (%d ninja squad, %d native ninja type(s)), %d other native type(s) in the pool", human ? "human" : "yokai", owner, live, hum, roll, pct, n, nsq, nn, np);
    uint32_t sqPrev = 0;
    for (int k = 0; k < n; ++k) {
        uint32_t ty = 0;
        if (k < nsq) { ty = ElNinjaPick(nat, nn, sqPrev); sqPrev = ty; if (!ty) { ElLog("human adds %d: ninja squad slot %d/%d: no ninja type allowed -> squad dropped", owner, k + 1, nsq); if (k == 0) { nsq = 0; if (!np) return 1; } else break; } }
        if (!ty && caster && k == nsq) { ty = caster; ++cls[2]; }
        int dlc = 0; if (!ty) { ty = ElDlcSlot(human); if (ty) { dlc = 1; ++cls[ElRole(ty)]; } }
        if (!ty) { const int pi = np ? ElPickAdd(pool, np, cnt, cls) : -1; if (!np) break; ty = pool[pi >= 0 ? pi : (int)(ElRnd() % (uint32_t)np)]; }   // every type at the cap: repeat one rather than drop the add
        if (GvBiwaKey(ty)) { if (GvBiwaNear(mx, mz)) { ElLog("yokai adds %d: no second Biwa Boku-boku this close -> add %d skipped", owner, k + 1); continue; }
            GvNote(mx, mz); int m = 0; for (int i = 0; i < np; ++i) if (!GvBiwaKey(pool[i])) { cnt[m] = cnt[i]; pool[m++] = pool[i]; } if (m) np = m; }
        float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 850.0f, n == 1 ? 0.0f : -70.0f + 140.0f * (float)k / (float)(n - 1), &ox, &oz);
        ElLog("%s adds %d: add %d/%d = type %u, role class %d (0 melee, 1 skirmisher, 2 ranged)%s", human ? "human" : "yokai", owner, k + 1, n, ty, ElRole(ty), k < nsq ? " - NINJA SQUAD" : ElIsAlch(ty) ? " - ALCHEMIST" : ElIsMage(ty) ? " - MAGE" : dlc ? " - DLC GUEST" : "");
        g_elqa[g_elq_n].chr = ty; g_elqa[g_elq_n].p[1] = ElSnap(&ox, &oz, my); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = owner; g_elqa[g_elq_n].hp = 0; g_elqa[g_elq_n].add = 1; g_elqa[g_elq_n].ps = 0;
        g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
    }
    return 1;
}
// ---- the memory of persist.h, game side ----
static void PsPlaceTick(void) {   // which map and mission we are in (mission state +28, common/boss_hud_read.h)
    uint64_t mm = 0, ms = 0; uint32_t mi = 0; const int w = CurWorld(); if (w <= 0) return;
    if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms || !RxRd32(ms + 0x28, &mi) || !mi) mi = (uint32_t)(g_ps_place >> 32) == (uint32_t)w ? (uint32_t)g_ps_place : 0;   // unreadable for a moment: the last one of this map
    const uint64_t p = (uint64_t)(uint32_t)w << 32 | mi; if (p == g_ps_place) return;
    g_ps_place = p; int k = 0; for (int i = 0; i < g_ps_n; ++i) k += g_ps[i].place == p; ElLog("PERSIST %s: map 0x%X mission 0x%X, %d group(s) remembered here, %d in all", g_ps_on ? "on" : "off", (unsigned)w, mi, k, g_ps_n);
}
static void PsPos(int owner, float* x, float* z) { *x = (float)(owner < EL_NCAMP ? kElCamp[owner].cx : kElPocket[owner - EL_NCAMP].cx); *z = (float)(owner < EL_NCAMP ? kElCamp[owner].cz : kElPocket[owner - EL_NCAMP].cz); }
// remember one part of a decision: the queue entries from q0 on (none = "nothing here")
static void PsNote(int owner, int base, int part, int kind, int q0, ULONGLONG now) {
    uint32_t c[PS_MAXA]; int q[PS_MAXA], n = 0; const int max = part == PS_ADDS ? PS_MAXA : PS_MAXB; float x, z; if (!g_ps_place) return;
    for (int i = q0; i < g_elq_n && n < max; ++i) if (g_elqa[i].camp == owner && g_elqa[i].add == (part == PS_ADDS)) { c[n] = g_elqa[i].chr; q[n++] = i; }
    PsPos(owner, &x, &z); PsRec* r = PsPut(g_ps_place, owner, x, z, base, part, kind, c, n, now);
    if (!r) { static int once; if (!once++) ElLog("PERSIST memory full (%d groups): new groups are not remembered", PS_N); return; }
    for (int i = 0; i < n; ++i) g_elqa[q[i]].ps = PsRef(r, part, i);
}
static int PsAlive(uint32_t h, uint32_t chr) { uint32_t k = 0; const uint64_t a = h ? ActorByHandle(h) : 0; return a && RxRd32(a, &k) && k >> 4 == chr && BxExtraAlive(a, PlayerChar()); }
// place what is remembered for this group. want = the parts that would be decided now. Returns the parts the memory answers for ("nothing" is an answer too), -1 = wait
static int PsPlay(int owner, int base, int want, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {
    if (!g_ps_on || g_el_dry || live < 1) return 0;
    float x, z; PsPos(owner, &x, &z); PsRec* r[2] = {0, 0}; int out = 0, need = 0; static const int kPart[2] = {PS_ADDS, PS_BOSS};
    for (int p = 0; p < 2; ++p) { if (!(want & kPart[p])) continue; PsRec* e = PsFind(g_ps_place, owner, x, z, base, kPart[p]); if (!e) continue;
        out |= kPart[p]; if (e->used & kPart[p]) continue;
        const uint64_t m0 = e->mis; const int fit = PsFits(e, kPart[p], ElAddsKind(live, hum, yok, 1), hum, now);
        if (!fit) { if (!m0) ElLog("PERSIST %s %d: the group looks different (%d live, %d human(s), %d yokai) -> waiting for the rest of it", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, live, hum, yok); return -1; }
        if (fit < 0) { e->used |= (uint8_t)kPart[p]; e->mis = 0; ElLog("PERSIST %s %d: still a different kind of group -> nothing this visit", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP); continue; }
        r[p] = e; need += p ? e->nb : e->na; }
    if (need && !ElQueueFor(owner, need)) return -1;
    ElCluster* cl = base && need ? ElClusterAt(x, z, now) : 0;
    for (int p = 1; p >= 0; --p) { PsRec* e = r[p]; if (!e) continue; e->used |= (uint8_t)kPart[p]; e->seen = now; const int n = p ? e->nb : e->na; int put = 0;
        for (int k = 0; k < n; ++k) { const uint32_t chr = p ? e->b[k] : e->a[k]; if (PsAlive(p ? e->hb[k] : e->ha[k], chr)) continue;   // still standing
            float ox, oz; if (p) ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, n == 1 ? 0.0f : -40.0f + 80.0f * (float)k / (float)(n - 1), &ox, &oz); else ElSpotAng(mx, mz, pp[0], pp[2], 850.0f, n == 1 ? 0.0f : -70.0f + 140.0f * (float)k / (float)(n - 1), &ox, &oz);
            if (!p && GvBiwaKey(chr)) GvNote(mx, mz);
            g_elqa[g_elq_n].chr = chr; g_elqa[g_elq_n].p[1] = ElSnap(&ox, &oz, my); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = owner; g_elqa[g_elq_n].hp = p ? g_el_hp : 0; g_elqa[g_elq_n].add = !p; g_elqa[g_elq_n].ps = PsRef(e, kPart[p], k);
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n; ++put;
            ElLog("PERSIST %s %d: %s %d/%d again = %u %s", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, p ? "boss" : "add", k + 1, n, chr, p && ElFindChr(chr) >= 0 ? kEl[ElFindChr(chr)].name : ""); }
        if (!n) ElLog("PERSIST %s %d: %s as before: none", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, p ? "bosses" : "adds"); else if (!put) ElLog("PERSIST %s %d: its %d %s still stand", owner < EL_NCAMP ? "camp" : "pocket", owner < EL_NCAMP ? owner : owner - EL_NCAMP, n, p ? "boss(es)" : "add(s)");
        if (p) { for (int k = 0; k < n; ++k) ElBossAdd(mx, mz, now); if (n) { if (base) g_el_basecd_until = now + (ULONGLONG)g_el_basecd; else ElBossNote(mx, mz, now); if (owner >= EL_NCAMP) g_el_cd_until = now + (ULONGLONG)g_el_cd; } if (cl) cl->boss += n; }
        else { if (cl) cl->adds += n; const int i = g_el_ha_ring_n++ & 15; g_el_ha_p[i][0] = mx; g_el_ha_p[i][1] = mz; g_el_ha_t[i] = now; }
        if (put && owner < EL_NCAMP) g_elc[owner].lastAdd = now; }
    return out;
}
static void ElHumanAdds(int owner, int live, int hum, int yok, float mx, float my, float mz, const float* pp, ULONGLONG now) {
    const int q0 = g_elq_n, r = ElAddsRoll(owner, live, hum, yok, mx, my, mz, pp, now); if (!r) return;
    if (r == 2) { const PsRec* e = PsExact(g_ps_place, owner); if (e && (e->done & PS_ADDS)) return; }   // the other name of this group holds the adds
    PsNote(owner, 0, PS_ADDS, ElAddsKind(live, hum, yok, 1), q0, now);
}
#include "graves.h"   // red graves: the log and the Biwa Boku-boku at grave groups
static void ElTick(void) {
    const int noAdd = ElNoAddMode();
    AiSpawnPoll(ElDone, ElFell); ElHpTick(); BxTick(); HcTick(); GvParam(g_el_camps && !noAdd); GvInstall(); g_gv_live = g_el_camps && !g_el_dry && !noAdd;
    { static int was = -1; if (was != noAdd) { if (noAdd || was > 0) ElLog("%s", noAdd == 1 ? "DEMON SCROLL: no adds, bosses, reinforcements or Biwa of ours in here" : noAdd ? "BATTLEFIELD OF CARNAGE: no spawns of ours in here" : "demon scroll / carnage left: spawn rules back on"); was = noAdd; } }
    if (noAdd) { if (g_elq_n || g_ai_cur) AiSpawnDrop(); g_elq_n = 0; g_el_cur_camp = -1; return; }   // nothing is rolled, and nothing queued before the scroll began may appear in it
    static int missed; if (!g_el_camps) { missed |= AiLoading(); return; }   // a load while the switch is off counts once it is on again
    // one enemy at a time goes to the summon service (ai_host.h), the next when the game has taken it
    { int w_ = 0; for (int q = 0; q < g_elq_n; ++q) { if (SpawnDenied(g_elqa[q].chr)) { ElLog("queued type %u is never added -> dropped", g_elqa[q].chr); continue; } if (w_ != q) g_elqa[w_] = g_elqa[q]; ++w_; } g_elq_n = w_; }   // the last gate, whatever list a type came from
    int qi = -1;   // 2026-12-21: a spot with no walkable sample within 40 m is not spawned yet: it waits in the queue until you have been near it
    if (g_elq_n && g_el_cur_camp < 0 && !g_ai_cur && AiStop() >= 0 && !AiLoading() && !MrHold(GetTickCount64()))
        if (GetTickCount64() >= g_el_plnext) { g_el_plnext = GetTickCount64() + 100; for (int q = 0; q < g_elq_n && qi < 0; ++q) if (g_elqa[q].add == 2 || ElReady(g_elqa[q].p)) qi = q; }
    if (qi >= 0 && g_elqa[qi].add != 2 && !ElPlace(g_elqa[qi].p)) {   // no free spot: to the back of the queue, next try in half a second
        __typeof__(g_elqa[0]) t_ = g_elqa[qi]; memmove(&g_elqa[qi], &g_elqa[qi + 1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1 - qi)); g_elqa[g_elq_n - 1] = t_; g_el_plnext = GetTickCount64() + 500; qi = -1; }
    if (qi >= 0) {
        if (qi) { __typeof__(g_elqa[0]) t_ = g_elqa[qi]; memmove(&g_elqa[1], &g_elqa[0], sizeof g_elqa[0] * (size_t)qi); g_elqa[0] = t_; }
        if (AiSpawn(g_elqa[0].chr, g_elqa[0].p, g_elqa[0].yaw)) {   // refused (no room, tool not there): it stays first in the queue
            g_el_cur_camp = g_elqa[0].camp; g_el_cur_hp = g_elqa[0].hp; g_el_cur_add = g_elqa[0].add; g_el_cur_ps = g_elqa[0].ps; g_el_cur_chr = g_elqa[0].chr; g_el_cur_row = g_elqa[0].add ? -1 : ElFindChr(g_elqa[0].chr);
            memcpy(g_el_cur_p, g_elqa[0].p, 12); g_el_cur_yaw = g_elqa[0].yaw;
            memmove(&g_elqa[0], &g_elqa[1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1)); --g_elq_n;
        }
    }
    const ULONGLONG now = GetTickCount64(); if (now - g_el_t < 500) return; g_el_t = now;
    { const int w_ = CurWorld(), m_ = w_ <= 0 ? -1 : w_ == 0xEA; if (m_ != g_el_map2) { g_el_map2 = m_; ElLog("map 0x%X: %s", (unsigned)w_ & 255u, m_ < 0 ? "unknown, every known group counts" : m_ ? "DLC 2, its own enemy groups" : "not DLC 2, the older enemy groups"); } }
    MrPoll(now); if (!AiLoading()) PsPlaceTick();
    {   // a held spawn whose spot you have left far behind (150 m) is dropped, so it cannot fill the queue or keep its base unconquered
        float hp_[4] = {0, 0, 0, 0}; if (g_elq_n && PlayerChar() && PlayerPos(hp_)) { int w_ = 0;
            for (int q = 0; q < g_elq_n; ++q) { const float dx = g_elqa[q].p[0] - hp_[0], dz = g_elqa[q].p[2] - hp_[2];
                if (dx * dx + dz * dz > 15000.0f * 15000.0f) { ElLog("held spawn chr %u dropped: you are over 150 m away", g_elqa[q].chr); continue; } g_elqa[w_++] = g_elqa[q]; }
            g_elq_n = w_; } }
    // shrine rest / death / warp / reload = the load cover (GameState[2]) rises: same signal adds.h uses. Without this, camp/base/pocket
    // per-visit state ("done") only re-armed via the live-count-jump heuristic below, which a normal rest/reload does not reliably trigger
    // (natives can trickle back over several ticks instead of jumping by >= 3 in one 500 ms tick) - so reinforcements / elite bosses
    // never came back after a rest even though the native enemies did (user 2026-12-07 22:40: "kill, rest, no more than the original").
    {   static int gsPrev = 0; const int cover = AiLoading();
        if ((cover && !gsPrev) || missed) { missed = 0; int live = 0; for (int c = 0; c < EL_NCAMP; ++c) if (g_elc[c].st != AD_ST_IDLE) ++live; for (int q = 0; q < EL_NPOCKET; ++q) if (g_elp[q].st != AD_ST_IDLE) ++live;
            memset(g_elc, 0, sizeof g_elc); memset(g_elp, 0, sizeof g_elp); memset(g_el_cl, 0, sizeof g_el_cl); memset(g_el_bs, 0, sizeof g_el_bs); g_el_usedn = 0; g_el_plfail = 0; g_elq_n = 0; g_el_cur_camp = -1; AiSpawnDrop(); memset(g_el_bt, 0, sizeof g_el_bt); memset(g_el_ha_t, 0, sizeof g_el_ha_t); GvReset(); PsLoad();
            ElLog("LOAD COVER up (rest / death / warp / reload): %d camp/pocket state(s) cleared, queue dropped - %s after the load", live, g_ps_on ? "every group gets the same spawns again" : "camps and pockets roll again"); }
        gsPrev = cover; if (cover) return; }
    if (MrHold(now)) return;
    if (AiSession()) return;   // never inside a Training / Boss Match session
    float pp[4] = {0, 0, 0, 0}; const uint64_t me = PlayerChar(); if (!me || !PlayerPos(pp)) return;
    g_el_ppx = pp[0]; g_el_ppz = pp[2];
    if (now < g_el_see_until) { float a1, b1, c1; ElCampLive((int)pp[0], (int)pp[2], g_el_see_r, &a1, &b1, &c1); }
    if (EL_INRIFT(pp[0], pp[2])) { static int rl; if (!rl) { rl = 1; ElLog("Eternal Rift (Hazama): all elite / base rules off while here"); } return; }
    {   // heartbeat every 10 s: where the player is and which camp is nearest (answers "why did nothing happen")
        static ULONGLONG hb = 0; if (now - hb >= 10000) {
            hb = now; int bc = -1, bd = 1 << 30;
            for (int c = 0; c < EL_NCAMP; ++c) { if (kElCamp[c].records < g_el_minrec || !ElCampHere(c)) continue;
                const float ex = (float)kElCamp[c].cx - pp[0], ez = (float)kElCamp[c].cz - pp[2]; const int dd = (int)sqrtf(ex * ex + ez * ez); if (dd < bd) { bd = dd; bc = c; } }
            if (bc >= 0) { float a = 0, b = 0, d2 = 0; const int lv = ElCampLive(kElCamp[bc].cx, kElCamp[bc].cz, g_el_countr, &a, &b, &d2);
                ElLog("heartbeat: player %.0f %.0f %.0f, nearest camp %d (%s) %.1f m away, %d live enemies within %d m of it (our own spawns excluded), window %d-%d m", pp[0], pp[1], pp[2], bc, kElCamp[bc].stem, bd / 100.0f, lv, g_el_countr / 100, g_el_min / 100, g_el_max / 100); } }
    }
    GvTick(pp, me, now);
    ElClusterTick(pp[0], pp[2], (float)g_el_max, now, (uint64_t)g_el_reset); ElBossTick(pp[0], pp[2], now, (uint64_t)g_el_reset); PsTick(g_ps_place, pp[0], pp[2], now, (uint64_t)g_el_reset);
    for (int c = 0; c < EL_NCAMP; ++c) {
        if (!ElCampHere(c)) continue;
        const int small = kElCamp[c].records < g_el_minrec;   // 2026-12-21: too small for a human boss, but it still rolls adds
        const float dx = (float)kElCamp[c].cx - pp[0], dz = (float)kElCamp[c].cz - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
        if (d > g_el_max + 4000 && g_elc[c].st == AD_ST_IDLE) continue;   // far away and nothing to track
        float my = 0, mx = 0, mz = 0; const int live = d <= g_el_max + 4000 ? ElCampLive(kElCamp[c].cx, kElCamp[c].cz, g_el_countr, &my, &mx, &mz) : 0;
        const int hum = g_el_lasthum, yok = g_el_lastyok;   // live humans in this camp right now (human bosses need >= EliteBaseMinHumans / ElitePocketMinHumans)
        const int isLive = live >= 1;   // 2026-12-14: a lone enemy (1v1) is a group too: it rolls adds at the size-2 chance (it never gets an elite: that needs >= 2 humans)
        const int isBase = g_el_bases && kElCamp[c].area >= g_el_basearea;
        if (isLive) g_elc[c].lastLive = now;
        int inBase = 0;   // a small camp within 40 m of a base is part of that base: the base's allowance covers it (same rule as pockets)
        if (!isBase && g_el_bases) for (int c2 = 0; c2 < EL_NCAMP && !inBase; ++c2) if (kElCamp[c2].area >= g_el_basearea && ElCampHere(c2)) { const float bx = (float)(kElCamp[c2].cx - kElCamp[c].cx), bz = (float)(kElCamp[c2].cz - kElCamp[c].cz); inBase = bx * bx + bz * bz < EL_CL_R * EL_CL_R; }
        // user 2026-12-07 (TE2 recall, 14:20:36): recalling a base reloads the area (our extras are pruned, 'load started') and the natives come
        // back, but the camp's one-shot visit state stayed 'done' so the revived base never got new bosses / reinforcements. Re-arm a camp whose live
        // count jumps by >= 3 (to >= 4) between two ticks with no spawn of ours in the last 20 s: recall / manual respawn / any native repopulation.
        // REVERTED 2026-12-07 23:30: a 2026-12-07 23:2x attempt extended this to also re-arm on a gradual climb from a tracked low-water mark
        // (to catch a slow trickle-back, not just a sudden jump). User clarified (23:26) that in this game ONLY shrine rest / fast travel /
        // manually repopulating via Memories ever repopulates a base - nothing else should. A live-count climb with none of those happening is
        // far more likely explained by the base's OWN patrol members walking back within the 30 m counting radius after wandering out of it (no
        // death/respawn at all), or by an unrelated nearby camp/base's enemies wandering into this one's radius - not real repopulation. A
        // "gradual climb" heuristic is *more* exposed to exactly that false-positive than the original single-tick-jump version (which at least
        // requires a big, sudden, otherwise-unexplained change) - so it was reverted rather than kept. See FINDINGS "2026-12-07 23:30".
        if (d <= g_el_max + 4000) {
            if (g_elc[c].hasPrev && g_elc[c].st != AD_ST_IDLE && live >= g_elc[c].prev + 3 && live >= 4 && now - g_elc[c].lastAdd > 20000 && g_el_cur_camp < 0 && !g_elq_n) {
                ElLog("camp %d (%s): live count %d -> %d with no spawn of ours: natives came back (recall / respawn), re-armed for a fresh roll", c, kElCamp[c].stem, g_elc[c].prev, live); MrNote(now, "natives came back");
                g_elc[c].st = AD_ST_IDLE; g_elc[c].bxReg = 0; PsRearm(g_ps_place, (float)kElCamp[c].cx, (float)kElCamp[c].cz);
            }
            g_elc[c].prev = live; g_elc[c].hasPrev = 1;
        } else g_elc[c].hasPrev = 0;
        // 2026-12-07 (BaseHold group-id fix): TE4 showed the old one-shot sample at spawn time finding 0 candidates
        // because the player had already thinned the camp from 7 to 2 natives by the time our boss/reinforcement roll
        // fired (elites only roll once a camp is already isLive, i.e. already engaged). Register as soon as the camp
        // FIRST goes live instead - while the garrison is likely still close to full strength - rather than waiting
        // for our own spawn to happen. bxReg is cleared below on camp reset so a later re-engagement resamples fresh.
        if (isBase && isLive && g_bx_on && !g_elc[c].bxReg) { BxRegister(c, mx, mz); g_elc[c].bxReg = 1; }
        int go = 0; const int tfc = g_el_tfChr && g_el_tfCamp == c;   /* d83 TEST: the forced camp ignores the 25 m pop-in rule and re-arms the moment the camp unloads (shrine save / reload), not after the 120 s reset */
        const int st = AdDecide(g_elc[c].st, isLive, d, tfc ? 0 : g_el_min, g_el_max, 0, now, g_elc[c].lastLive, tfc ? 0 : g_el_reset, &go);
        const int closeNow = st == AD_ST_CLOSE && g_elc[c].st != AD_ST_CLOSE, wantP = small && !isBase ? PS_ADDS : PS_ADDS | PS_BOSS;
        int mem = 0; if ((go || closeNow) && !tfc && !inBase) { mem = PsPlay(c, isBase, wantP, live, hum, yok, mx, my, mz, pp, now); if (mem < 0) { g_elc[c].st = AD_ST_IDLE; continue; } }   // decided earlier in this session: the same again
        if (closeNow && mem == wantP) { g_elc[c].st = (uint8_t)st; continue; }
        if (closeNow) { ElLog("camp %d (%s): first seen %.1f m away, closer than %d m: no boss this visit; adds still roll", c, kElCamp[c].stem, d / 100.0f, g_el_min / 100);
            if (!isBase && !inBase && !(mem & PS_ADDS)) ElHumanAdds(c, live, hum, yok, mx, my, mz, pp, now); }
        if (st == AD_ST_IDLE && g_elc[c].st != AD_ST_IDLE) { ElLog("camp %d (%s) reset", c, kElCamp[c].stem); g_elc[c].bxReg = 0; g_elc[c].defLog = 0; }
        g_elc[c].st = (uint8_t)st;
        if (!go) continue;
        if (mem == wantP || (isBase && mem)) { g_elc[c].defLog = 0; continue; }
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
              if (!g_elc[c].defLog) { g_elc[c].defLog = 1; ElLog("camp %d (%s%s): %d live, %d human(s) (need %d)%s at %.1f m -> waiting (humans still loading in / base cooldown), decision by %d m", c, kElCamp[c].stem, isBase ? ", BASE" : "", live, hum, need, cdNow ? ", base cooldown running" : "", d / 100.0f, (g_el_min + 1500) / 100); }
              continue; } }
        g_elc[c].defLog = 0;   // user 2026-12-12 20:08: every non-base spawn (camp or pocket) rolls by group size 2 / 3 / 4+ = EliteChance2/3/4
        if (inBase && !forced) continue;
        if (!isBase && !forced && !(mem & PS_ADDS)) ElHumanAdds(c, live, hum, yok, mx, my, mz, pp, now);
        if (small && !isBase && !forced) continue;
        if (small && isBase) continue;
        if (mem & PS_BOSS) continue;
        if (!isBase && !forced && ElBossNear(mx, mz, now, (ULONGLONG)g_el_reset)) { ElLog("camp %d (%s): a boss was already added to this group (camp or pocket roll) -> one boss per group", c, kElCamp[c].stem); { const PsRec* e = PsExact(g_ps_place, c); if (!e || !(e->done & PS_BOSS)) PsNote(c, 0, PS_BOSS, 0, g_elq_n, now); } continue; }
        const int pct = isBase ? g_el_basepct : ElSizePct(live < 2 ? 2 : live, g_el_p2, g_el_p3, g_el_p4); const int roll = (int)(ElRnd() % 100u);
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
        const int wB = cl ? PsWaiting(g_ps_place, (float)kElCamp[c].cx, (float)kElCamp[c].cz, EL_CL_R, PS_BOSS, 1) : 0, wA = cl ? PsWaiting(g_ps_place, (float)kElCamp[c].cx, (float)kElCamp[c].cz, EL_CL_R, PS_ADDS, 1) : 0;   // remembered at the other camps of this base, not standing yet
        if (cl) nr = ElRoom(nr, EL_CL_BOSS, cl->boss + wB);
        if (nr && !forced) { const int br = ElBossRoom(mx, mz); if (nr > br) { ElLog("camp %d: boss cap (%d within 100 m) -> %d of %d boss(es)", c, EL_BS_MAX, br, nr); nr = br; } }
        if (nr) InterlockedIncrement(&g_el_n_would);
        for (int k = 0; k < nr; ++k)
            ElLog("camp %d (%s, %d records, %d base records%s): %d live enemies at %.0f %.0f %.0f, %.1f m away -> %s %d/%d %s (chr %u) at HP %d%%", c, kElCamp[c].stem, kElCamp[c].records, kElCamp[c].area, isBase ? ", BASE" : "",
                  live, mx, my, mz, d / 100.0f, g_el_dry ? "DRY RUN, would add" : "adding", k + 1, nr, kEl[rows[k]].name, kEl[rows[k]].chr, g_el_hp);
        // user 2026-12-07 (TE2 "crowded" finding): reinforcements used to ignore the base cooldown entirely, so a
        // NEIGHBORING base could still dump its own reinforcement batch even in the same visit its boss add was
        // skipped for being on cooldown (two adjacent bases' adds landing seconds apart, stacking on each other's
        // native defenders). Tie nadd to the same eligibility as the boss add (nr>0) so only one base's worth of
        // density lands in a shared area within EliteBaseCooldownS, instead of every nearby base piling on independently.
        const int room = cl ? ElRoom(99, EL_CL_ADDS, cl->adds + wA) : 99;   // what is left of this base's reinforcement allowance
        int nadd = isBase ? ElBaseAddCount(live, !hum && yok ? g_el_ybase : g_el_baseadd, g_el_baseaddmax) : 0;   // 2026-12-21: the base cooldown only holds back bosses
        if (nadd > room) nadd = room;
        if (cl && (cl->boss || cl->adds)) ElLog("camp %d (BASE): same base as an earlier camp (%d boss(es), %d reinforcement(s) already) -> %d boss(es), %d reinforcement(s) here", c, cl->boss, cl->adds, nr, nadd);
        if (nadd) ElLog("camp %d (%s, BASE): %d live -> %d reinforcement(s) of the base's own types (%u %u %u ...)%s", c, kElCamp[c].stem, live, nadd, kElBaseTy[c][0], kElBaseTy[c][1], kElBaseTy[c][2], g_el_dry ? " (DRY RUN)" : "");
        if (g_el_dry) continue;
        if (!ElQueueFor(c, nr + nadd + 3)) {   // another group's spawns are still queued: bases wait (re-armed, decided again next tick), field groups lose this boss roll
            if (isBase) g_elc[c].st = AD_ST_IDLE;
            ElLog("camp %d (%s%s): spawn queue busy with another group -> %s", c, kElCamp[c].stem, isBase ? ", BASE" : "", isBase ? "retry next tick" : "no boss this visit");
            continue; }
        g_elc[c].lastAdd = now; const int psq = g_elq_n;
        // fallback only: the early-engagement registration above (bxReg) normally already did this while the garrison
        // was fuller. Re-register here too only if that somehow never fired (e.g. BaseHold switched on mid-engagement).
        if (isBase && g_bx_on && !g_elc[c].bxReg) { BxRegister(c, mx, mz); g_elc[c].bxReg = 1; }
        if (!isBase && nr) ElBossNote(mx, mz, now);
        for (int k = 0; k < nr && !forced; ++k) ElBossAdd(mx, mz, now);
        if (isBase && nr) g_el_basecd_until = now + (ULONGLONG)g_el_basecd;   // this base just added bosses: nearby bases hold off for EliteBaseCooldownS
        for (int k = 0; k < nr; ++k) {
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, nr == 1 ? 0.0f : -40.0f + 80.0f * (float)k / (float)(nr - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = kEl[rows[k]].chr; g_elqa[g_elq_n].p[1] = ElSnap(&ox, &oz, my); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = c; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = 0; g_elqa[g_elq_n].ps = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
        int addCnt[EL_BASETY] = {0}, addCls[3] = {0, 0, 0};
        // d137 ninja squad for human bases: NinjaSquadPct of the reinforcement events start with 2 ninjas (3: NinjaSquad3Pct when 3+ reinforcements); ninjas never come alone,
        // so the role balancer below no longer takes ninja types. A base whose only human types are ninjas always gets the squad.
        int nadd2 = nadd, nbsq = 0, bnn = 0, bnon = 0; uint32_t bnat[EL_NNINJA], bprev = 0;
        const int wantH = ElAddsKind(live, hum, yok, 1) == 1;
        if (nadd && wantH && g_el_ninjasq > 0) {
            for (int t = 0; t < EL_BASETY && kElBaseTy[c][t]; ++t) { const uint32_t b_ = kElBaseTy[c][t]; if (ElIsNinja(b_)) { if (bnn < EL_NNINJA) bnat[bnn++] = b_; } else if (ElKindOf(b_) == 1) ++bnon; }
            if ((int)(ElRnd() % 100u) < g_el_ninjasq || (bnn && !bnon)) { nbsq = (nadd >= 3 && (int)(ElRnd() % 100u) < g_el_ninjasq3) ? 3 : 2; if (g_elq_n + nbsq > EL_QMAX) nbsq = 0; else if (nadd2 < nbsq) nadd2 = nbsq; }
            if (nbsq > room) nbsq = room >= 2 ? room : 0;   // never a lone ninja
            if (nbsq) ElLog("camp %d (BASE): ninja squad of %d (%d native ninja type(s), %d other human type(s)), %d reinforcement(s) in all", c, nbsq, bnn, bnon, nadd2);
        }
        uint32_t bcas = 0;
        if (nadd && wantH && g_el_caster > 0 && (int)(ElRnd() % 100u) < g_el_caster) {
            uint32_t area[64]; const int na = ElHumPool(mx, mz, area, 64, 1);
            if (nadd2 <= nbsq && live >= 3) ++nadd2;
            if (nadd2 > room) nadd2 = room;
            if (nadd2 > nbsq) bcas = ElCasterPick(area, na);
        }
        if (nadd2 > room) nadd2 = room;
        if (cl) cl->boss += nr;
        for (int k = 0; k < nadd2 && g_elq_n < EL_QMAX; ++k) {   // reinforcements: fanned +-70 deg on the far side, a little further out than the bosses, stock HP
            uint32_t ty = 0;
            if (k < nbsq) { ty = ElNinjaPick(bnat, bnn, bprev); bprev = ty; if (!ty && k > 0) break; }
            if (!ty && bcas && k == nbsq) { ty = bcas; ++addCls[2]; }
            int dlc = 0; if (!ty) { ty = ElDlcSlot(wantH); if (ty) { dlc = 1; ++addCls[ElRole(ty)]; } }
            if (!ty) { uint32_t keep[64]; int nk = 0, nh = 0, ny = 0;
                for (int t = 0; t < EL_BASETY && kElBaseTy[c][t]; ++t) { const uint32_t b_ = kElBaseTy[c][t]; const int kd_ = ElKindOf(b_); if (kd_ == 2 || SpawnDenied(b_) || (wantH && (ElIsNinja(b_) || ElIsCaster(b_))) || (!wantH && GvBiwaKey(b_) && GvBiwaNear(mx, mz))) continue;
                    const int isH = kd_ == 1; if (isH != wantH) { if (isH) ++nh; else ++ny; continue; } keep[nk++] = b_; }
                if (!nk) { uint32_t area[64]; const int na = ElHumPool(mx, mz, area, 64, wantH); for (int t = 0; t < na; ++t) if (!(wantH && (ElIsNinja(area[t]) || ElIsCaster(area[t])))) keep[nk++] = area[t]; }   // the base has none of the wanted kind: the area's
                if (k == 0) ElLog("camp %d (BASE): reinforcement types %d kept (%s), %d human and %d yokai base type(s) not used (%d humans live)", c, nk, wantH ? "human" : "yokai", nh, ny, hum);
                if (nk) { const int pi = ElPickAdd(keep, nk < EL_BASETY ? nk : EL_BASETY, addCnt, addCls); ty = keep[pi >= 0 ? pi : (int)(ElRnd() % (uint32_t)nk)]; } }
            if (!ty) { ElLog("camp %d (BASE): add %d/%d skipped (no spawnable type here)", c, k + 1, nadd2); break; }
            if (GvBiwaKey(ty)) GvNote(mx, mz);
            ElLog("camp %d (BASE): add %d/%d = type %u, role class %d (0 melee, 1 skirmisher, 2 ranged)%s", c, k + 1, nadd2, ty, ElRole(ty), k < nbsq ? " - NINJA SQUAD" : ElIsAlch(ty) ? " - ALCHEMIST" : ElIsMage(ty) ? " - MAGE" : dlc ? " - DLC GUEST" : "");
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 850.0f, nadd2 == 1 ? 0.0f : -70.0f + 140.0f * (float)k / (float)(nadd2 - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = ty; g_elqa[g_elq_n].p[1] = ElSnap(&ox, &oz, my); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = c; g_elqa[g_elq_n].hp = 0; g_elqa[g_elq_n].add = 1; g_elqa[g_elq_n].ps = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
            if (cl) ++cl->adds;
        }
        if (!forced) { PsNote(c, isBase, PS_BOSS, 0, psq, now); if (isBase) PsNote(c, 1, PS_ADDS, wantH ? 1 : 2, psq, now); }
    }
    // host pockets (group-size roll). Same window / visit logic as camps; one roll per visit, a global cooldown after a pocket boss.
    if (g_el_pockets && g_el_map2 != 1) for (int q = 0; q < EL_NPOCKET; ++q) {
        const float dx = (float)kElPocket[q].cx - pp[0], dz = (float)kElPocket[q].cz - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
        if (d > g_el_max + 4000 && g_elp[q].st == AD_ST_IDLE) continue;
        float my = 0, mx = 0, mz = 0; const int live = d <= g_el_max + 4000 ? ElCampLive(kElPocket[q].cx, kElPocket[q].cz, 2500, &my, &mx, &mz) : 0;
        const int phum = g_el_lasthum, pyok = g_el_lastyok;
        const int isLive = live >= 1; if (isLive) g_elp[q].lastLive = now;
        int go = 0; const int st = AdDecide(g_elp[q].st, isLive, d, g_el_min, g_el_max, 0, now, g_elp[q].lastLive, g_el_reset, &go);
        const int closeNow = st == AD_ST_CLOSE && g_elp[q].st != AD_ST_CLOSE;
        g_elp[q].st = (uint8_t)st;
        if (!go && !(closeNow && live > 0)) continue;
        { int nb = 0; for (int c2 = 0; c2 < EL_NCAMP; ++c2) if (kElCamp[c2].area >= 2 && ElCampHere(c2)) { const float bx = (float)kElCamp[c2].cx - (float)kElPocket[q].cx, bz = (float)kElCamp[c2].cz - (float)kElPocket[q].cz; if (bx * bx + bz * bz < 4000.0f * 4000.0f) { nb = 1; break; } }
          if (nb) { ElLog("pocket %d (size %d): a base is within 40 m -> the base's own elite / BaseHold path handles this area, no pocket elite", q, kElPocket[q].size); continue; } }   // 2026-12-12: a pocket elite is not tracked by BaseHold, so none may stand inside a base
        const int mem = PsPlay(EL_NCAMP + q, 0, PS_ADDS | PS_BOSS, live, phum, pyok, mx, my, mz, pp, now); if (mem < 0) { g_elp[q].st = AD_ST_IDLE; continue; }   // decided earlier in this session: the same again
        if (live > 0 && !(mem & PS_ADDS)) ElHumanAdds(EL_NCAMP + q, live, phum, pyok, mx, my, mz, pp, now);   // human or yokai adds, by the group's makeup
        if (!go || (mem & PS_BOSS)) continue;   // first seen close: adds only
        if (phum < g_el_pminhum) { ElLog("pocket %d (size %d, %d live): only %d human(s) (< %d) -> no human boss for a yokai pocket", q, kElPocket[q].size, live, phum, g_el_pminhum); continue; }
        if (live > 0 && ElBossNear(mx, mz, now, (ULONGLONG)g_el_reset)) { ElLog("pocket %d (size %d): a boss was already added to this group (camp or pocket roll) -> one boss per group", q, kElPocket[q].size); { const PsRec* e = PsExact(g_ps_place, EL_NCAMP + q); if (!e || !(e->done & PS_BOSS)) PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, g_elq_n, now); } continue; }
        if (now < g_el_cd_until) { ElLog("pocket %d (size %d): cooldown, no roll", q, kElPocket[q].size); if (!g_el_dry) PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, g_elq_n, now); continue; }
        const int size = live > kElPocket[q].size ? live : kElPocket[q].size; const int pct = ElSizePct(size, g_el_p2, g_el_p3, g_el_p4); const int roll = (int)(ElRnd() % 100u);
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
            g_elqa[g_elq_n].chr = kEl[rows[k]].chr; g_elqa[g_elq_n].p[1] = ElSnap(&ox, &oz, my); g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = EL_NCAMP + q; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = 0; g_elqa[g_elq_n].ps = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
        PsNote(EL_NCAMP + q, 0, PS_BOSS, 0, psq, now);
    }
}
#endif  // RX_PURE_ONLY
#endif  // ELITE_H
