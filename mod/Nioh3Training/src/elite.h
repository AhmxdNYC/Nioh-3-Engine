// elite.h - human bosses as barless "elite" spawns in the open world (2026-12-04; DESIGN 9, TODO Phase 4). CODE ONLY, not yet run in game.
// The id fix of 2026-12-04: Load::Character takes the placement key64 / boss CHARACTER id (Fuma Kotaro = 826751), not the census char_id. Boss
// character ids come from the arena table (elites_gen.h, tools_ce/gen_elites_header.py: DESIGN 9.3 Tier A list, Kunimatsu / Kajiwara never).
// An elite is Training's plain spawn path (SpStartPlain: Load::Character + CreateDynamic with a FREE owner, team + aware fixes, tracking,
// despawn / kill commands) with NO boss bar, NO boss mode, NO BGM, NO boss hold and NO infinite health, plus an optional HP scale after it exists.
//   command   elite <n|chr> [dist] [angle] [hp%]   n = 1..EL_N roster row (0 = random from [Spawns] EliteSet), > 1000 = a character id
//             ec <on> [dry] [chance] [hp]          live switch for camp elites (not saved), clears the per-camp visit state
//             eliteclear                           forget pending HP scales
//   camps     [Spawns] EliteCamps = 1 (default 0), EliteDryRun = 1 (default; logs "ELITE camp ... would add"), EliteChancePct 30, EliteHpPct 100,
//             EliteSet 0 = field bosses only / 1 = the whole roster, EliteMinRecords 3, window EliteMinM..EliteMaxM (25..70 m), EliteResetS 120.
//             A camp = a row of enemy_camps.tsv (centre in cm, >= EliteMinRecords placement records). It fires once per visit when the player enters the
//             window AND at least 2 live enemies stand within 30 m of the centre (the data holds coordinates only, so the live check keeps another
//             area's camp with the same x / z from firing). One elite per camp visit, on the far side of the enemies from the player, chance rolled once.
#ifndef ELITE_H
#define ELITE_H
#include <stdint.h>
#include "elites_gen.h"
#include "elite_types_gen.h"   // kElHumKeys: base own-types that are human (key64), see FINDINGS 2026-12-07
#include "adds.h"
// ---- pure logic (tests/elite_test.c) ----
static int ElHpMax(uint64_t max, int pct) { const uint64_t m = max * (uint64_t)(pct < 1 ? 1 : pct > 1000 ? 1000 : pct) / 100; return (int)(m < 1 ? 1 : m > 0x7FFFFFFF ? 0x7FFFFFFF : m); }
static int ElFindChr(uint32_t chr) { for (int i = 0; i < EL_N; ++i) if (kEl[i].chr == chr) return i; return -1; }
// pick a roster row from random word r; set 0 = field bosses only (falls back to all when there are none), 1 = all
static int ElPick(uint32_t r, int set) {
    int n = 0; for (int i = 0; i < EL_N; ++i) if (set || kEl[i].field) ++n;
    if (!n) { n = EL_N; set = 1; }
    int k = (int)(r % (uint32_t)n);
    for (int i = 0; i < EL_N; ++i) if (set || kEl[i].field) { if (!k--) return i; }
    return 0;
}
// command argument: 1..EL_N = roster row, 0 = random, > 1000 = raw character id. Returns the chr, 0 = bad; *row = roster row or -1.
static uint32_t ElResolve(long long v, uint32_t rnd, int set, int* row) {
    *row = -1;
    if (v == 0) { *row = ElPick(rnd, set); return kEl[*row].chr; }
    if (v >= 1 && v <= EL_N) { *row = (int)v - 1; return kEl[*row].chr; }
    if (v > 1000 && v < 0x10000000) { *row = ElFindChr((uint32_t)v); return (uint32_t)v; }
    return 0;
}
// the elite stands on the far side of the camp's enemies from the player: centre c, away from p, r cm beyond the farthest (clamped 300..1500)
static void ElSpot(float cx, float cz, float px, float pz, float r, float* ox, float* oz) {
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
// base reinforcements (user 2026-12-05: bigger bases): pct percent of the live enemy count, at least 1, at most max (and 12 = queue room)
static int ElBaseAddCount(int live, int pct, int max) { if (live < 1 || pct <= 0 || max <= 0) return 0; int n = (live * pct + 99) / 100; if (n < 1) n = 1; if (n > max) n = max; return n > 12 ? 12 : n; }
// the k-th reinforcement uses the base's own types round-robin (0 = the base has none); types are key64, 0 ends the list
static uint32_t ElBaseAddType(const uint32_t* ty, int nty, int k) { int n = 0; while (n < nty && ty[n]) ++n; return n ? ty[k % n] : 0; }
static int ElSizePct(int size, int p2, int p3, int p4) { return size < 2 ? 0 : size == 2 ? p2 : size == 3 ? p3 : p4; }
// enemy bases always get min..max human bosses (user 2026-12-04: 2-3; user 2026-12-05 21:53: dropped back to a flat 2 -
// 2-3 per base with no tier check, and several nearby bases firing in the same visit, produced "5-6+ human bosses,
// absolute mess" in TE2. See ElBaseSecondRow below for the tier-biased replacement for the pick loop in ElTick.)
static int ElBaseCount(uint32_t r, int mn, int mx) { if (mx < mn) mx = mn; return mn + (int)(r % (uint32_t)(mx - mn + 1)); }
// a pick that differs from the rows already taken (up to n of them); tries a few times, else accepts a repeat
static int ElPickDistinct(uint32_t* rng, int set, const int* taken, int n) {
    int row = 0;
    for (int t = 0; t < 12; ++t) { uint32_t r = *rng; r ^= r << 13; r ^= r >> 17; r ^= r << 5; *rng = r; row = ElPick(r, set); int dup = 0; for (int i = 0; i < n; ++i) dup |= taken[i] == row; if (!dup) return row; }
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
#ifndef RX_PURE_ONLY
// ---- game side ----
static int g_el_camps, g_el_dry = 1, g_el_chance = 30, g_el_hp = 100, g_el_set, g_el_minrec = 3, g_el_min = 2500, g_el_max = 7000, g_el_reset = 120000;
static struct { uint8_t st; ULONGLONG lastLive; uint8_t bxReg, hasPrev; int prev; ULONGLONG lastAdd; } g_elc[EL_NCAMP];   // bxReg: BaseHold group-id already sampled for this engagement (2026-12-07)
static struct { uint32_t h; int pct; DWORD t0; int row; } g_ehp[8];
static struct { uint32_t chr; float p[3], yaw; int camp, hp, add; } g_elqa[16];   // add = 1: a base reinforcement of the base's own enemy type (not a boss)
static int g_elq_n;
static int g_el_bases = 1, g_el_basemin = 2, g_el_basemax = 2, g_el_basepct = 100, g_el_basearea = 2, g_el_pockets, g_el_p2 = 30, g_el_p3 = 25, g_el_p4 = 20, g_el_second = 10, g_el_pairsum = 4, g_el_cd = 90000;
static ULONGLONG g_el_cd_until;
// base boss tiering (user 2026-12-05 21:53): EliteBaseMax defaults to 2 now (was 3) - TE2 showed 5 nearby bases each
// adding 1-3 bosses with no tier check landed 8 human bosses on screen at once ("absolute mess"). EliteBaseTier1Pct = how
// often the second base boss is forced to tier 1 when the first is tier 1 (so "2 tier-1 bosses" is the common case).
// EliteBaseCooldownS = after any base queues its bosses, no OTHER base re-rolls for this long, so camps near each other
// (same observed case: camps 198/252/238/255/260 all within the 25-70 m window at once) don't all fire together.
static int g_el_basetier1 = 70, g_el_basecd = 45000; static ULONGLONG g_el_basecd_until;
static int g_el_minhum = 2, g_el_pminhum = 2, g_el_lasthum;   // [Spawns] EliteBaseMinHumans / ElitePocketMinHumans (user 2026-12-07): human bosses only where >= N live humans stand; g_el_lasthum = humans counted by the last ElCampLive
static int g_el_baseadd = 50, g_el_baseaddmax = 6;   // [Spawns] BaseAddsPct / BaseAddsMax: reinforcements = pct % of the live enemies of a base, own types
static int g_bx_on;   // [Spawns] BaseHold: the base's conquest waits for our bosses / reinforcements (hooks the game's group-dead check)
static struct { uint8_t st; ULONGLONG lastLive; } g_elp[EL_NPOCKET];
static int g_el_cur_camp = -1, g_el_cur_hp, g_el_cur_row = -1, g_el_nlog, g_el_cur_add; static uint32_t g_el_cur_chr;
static uint32_t g_el_rng = 0x9E3779B9u;
static volatile LONG g_el_n_would, g_el_n_spawned, g_el_n_refused;
static ULONGLONG g_el_t;
static uint32_t ElRnd(void) { g_el_rng ^= g_el_rng << 13; g_el_rng ^= g_el_rng >> 17; g_el_rng ^= g_el_rng << 5; return g_el_rng; }
static void ElLog(const char* fmt, ...) { if (g_el_nlog >= 800) return; ++g_el_nlog; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("ELITE %s", m); }
static int ElNBases(void) { int n = 0; for (int i = 0; i < EL_NCAMP; ++i) n += kElCamp[i].area >= g_el_basearea; return n; }
static int ElNField(void) { int n = 0; for (int i = 0; i < EL_N; ++i) n += kEl[i].field; return n; }
static void ElLoadIni(const char* ini) {
    g_el_camps = GetPrivateProfileIntA("Spawns", "EliteCamps", 0, ini) != 0;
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
    g_el_baseadd = EcClamp((int)GetPrivateProfileIntA("Spawns", "BaseAddsPct", 50, ini), 0, 300); g_el_baseaddmax = EcClamp((int)GetPrivateProfileIntA("Spawns", "BaseAddsMax", 6, ini), 0, 12);
    g_bx_on = GetPrivateProfileIntA("Spawns", "BaseHold", 0, ini) != 0;
    g_el_minhum = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteBaseMinHumans", 2, ini), 0, 8); g_el_pminhum = EcClamp((int)GetPrivateProfileIntA("Spawns", "ElitePocketMinHumans", 2, ini), 0, 8);
    g_el_pockets = GetPrivateProfileIntA("Spawns", "ElitePockets", 0, ini) != 0;
    g_el_p2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance2", 30, ini), 0, 100); g_el_p3 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance3", 25, ini), 0, 100);
    g_el_p4 = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteChance4", 20, ini), 0, 100); g_el_second = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteSecondPct", 10, ini), 0, 100);
    g_el_pairsum = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteTierSum", 4, ini), 2, 6); g_el_cd = EcClamp((int)GetPrivateProfileIntA("Spawns", "EliteCooldownS", 90, ini), 0, 3600) * 1000;
    Log("ELITE rules: bases (>= %d ENEMYAREA records) %s: %d-%d bosses at %d%% (tier-1 pair bias %d%%, base cooldown %d s) | pockets %s: group of 2 / 3 / 4+ rolls %d / %d / %d%%, second boss %d%% (tier sum <= %d), cooldown %d s | %d bases, %d host pockets", g_el_basearea,
        g_el_bases ? "ON" : "off", g_el_basemin, g_el_basemax, g_el_basepct, g_el_basetier1, g_el_basecd / 1000, g_el_pockets ? "ON" : "off", g_el_p2, g_el_p3, g_el_p4, g_el_second, g_el_pairsum, g_el_cd / 1000, ElNBases(), EL_NPOCKET);
    g_el_rng ^= (uint32_t)GetTickCount() * 2654435761u;
    Log("ELITE ini: EliteCamps %d, DryRun %d, chance %d%%, HP %d%%, set %s, camps >= %d records, window %d-%d m, reset %d s | roster %d (%d field), %d camps%s", g_el_camps, g_el_dry,
        g_el_chance, g_el_hp, g_el_set ? "all" : "field", g_el_minrec, g_el_min / 100, g_el_max / 100, g_el_reset / 1000, EL_N, ElNField(), EL_NCAMP,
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
// training.c SpawnTick: told the CreateDynamic result of a plain spawn (handle 0 = refused), for any spawn that has a pending elite HP scale
static void ElSpawned(uint32_t h, int hpPct, int row) { DaRegBoss(h); if (h && hpPct && hpPct != 100) ElQueueHp(h, hpPct, row); }   // every elite = a boss for the deflect read (deflect_ai.h)
// ---- conquest hold (user 2026-12-05: bases with extra bosses / reinforcements must not be "cleared" while those still live) ----
// The base conquest is the mission script waiting on the game's own group-dead check +2BE394(groupId) (FINDINGS "2026-12-05 base trigger"): it answers 1 when no
// registered placement of that script group is alive. Our spawned bosses / reinforcements are not placements, so they never count. BaseHold wraps the check:
// when the game says "dead" and one of OUR extras tagged with that group id is alive, it answers 0 instead. The group id is learned from the live base members
// (ids in the 5 slots at [actor+0xF8]+0x24 that are local to the base: >= 2 members near the centre and hardly anyone else carries them). Default OFF; logs every step.
#define BX_N 8
#define BX_H 20
static struct { uint32_t gid[3]; int camp, n; uint32_t h[BX_H]; volatile LONG alive; ULONGLONG t; } g_bx[BX_N];
static volatile LONG g_bx_n_held, g_bx_hooked; static ULONGLONG g_bx_t;
static uint8_t (*o_bx_dead)(uint32_t gid);
// 2026-12-07 (TE4 retest 14:22): every registry actor reads group slots [chr+0xF8]+0x24 as EMPTY (campwatch prints 'groups -' for all 218 lines),
// so the id could never be guessed from actors (BxFindGroups finds 0 candidates, always). New approach: LEARN the conquest group from the game's own
// queries. Every gid passed to +2BE394 is tracked (g_bxq): result 0 = placements still alive, a 0 -> 1 flip = that group just died. If a flip
// happens while some base's extras are alive, the answer is forced back to 0 and that gid stays held until the extras are all dead. Logged by BxTick.
#define BXQ_N 96
static struct { uint32_t gid; uint8_t last, held, pend; } g_bxq[BXQ_N]; static volatile LONG g_bxq_n;
static int BxAnyAlive(void) { for (int i = 0; i < BX_N; ++i) if (g_bx[i].alive) return 1; return 0; }
static uint8_t h_bx_dead(uint32_t gid) {
    uint8_t r = o_bx_dead(gid);
    if (!g_bx_on || gid <= 1) return r;
    int k = -1; const int n = (int)g_bxq_n;
    for (int j = 0; j < n; ++j) if (g_bxq[j].gid == gid) { k = j; break; }
    if (k < 0 && n < BXQ_N) { k = n; g_bxq[k].gid = gid; g_bxq[k].last = r; g_bxq[k].held = 0; g_bxq[k].pend = 1; InterlockedExchange(&g_bxq_n, n + 1); }
    if (k < 0) return r;
    if (g_bxq[k].held) { if (BxAnyAlive()) { InterlockedIncrement(&g_bx_n_held); return 0; } g_bxq[k].held = 0; g_bxq[k].pend = 2; return r; }
    if (r && !g_bxq[k].last && BxAnyAlive()) { g_bxq[k].held = 1; g_bxq[k].last = 1; g_bxq[k].pend = 3; InterlockedIncrement(&g_bx_n_held); return 0; }
    g_bxq[k].last = r; return r;
}
static void BxInstall(void) {
    if (g_bx_hooked) return;
    static const uint8_t pro[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x20};
    const uint8_t* f = (const uint8_t*)(B + Grva(0x2BE394));
    if (f == (const uint8_t*)B || memcmp(f, pro, 15)) { InterlockedExchange(&g_bx_hooked, -1); Log("ELITE BaseHold: 2BE394 not found / prologue mismatch, conquest stays stock"); return; }
    HOOK_SET(o_bx_dead, (uintptr_t)f - B, 15, h_bx_dead); InterlockedExchange(&g_bx_hooked, 1);
    Log("ELITE BaseHold: group-dead hook installed (2BE394)");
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
    for (int i = 0; i < BX_N; ++i) if (g_bx[i].camp == camp + 1) { if (g_bx[i].n < BX_H) g_bx[i].h[g_bx[i].n++] = h; g_bx[i].alive = 1; return; }
}
static void BxTick(void) {   // every 500 ms: is any extra of a tracked base still alive?
    if (!g_bx_on || GetTickCount64() - g_bx_t < 500) return; g_bx_t = GetTickCount64();
    for (int j = 0; j < (int)g_bxq_n && j < BXQ_N; ++j) if (g_bxq[j].pend) {
        const uint8_t pd = g_bxq[j].pend; g_bxq[j].pend = 0;
        ElLog("BaseHold: group %u %s", g_bxq[j].gid, pd == 1 ? (g_bxq[j].last ? "first queried: already dead" : "first queried: alive") : pd == 2 ? "released (all extras dead)" : "just died while our extras live -> HELD (conquest waits)");
    }
    const uint64_t pl = PlayerChar(); if (!pl) return;
    for (int i = 0; i < BX_N; ++i) {
        if (!g_bx[i].n) continue; int any = 0;
        for (int k = 0; k < g_bx[i].n && !any; ++k) { const uint64_t a = ActorByHandle(g_bx[i].h[k]); if (a && RxAliveEnemy(a, pl)) any = 1; }
        const int was = (int)g_bx[i].alive, now = any;
        if (was != now) ElLog("BaseHold: camp %d extras %s (%d tracked), held answers so far %ld", g_bx[i].camp - 1, now ? "alive: conquest waits" : "all dead: conquest released", g_bx[i].n, (long)g_bx_n_held);
        InterlockedExchange(&g_bx[i].alive, now);
    }
}
static void ElDone(uint32_t h, uint32_t owner) {   // camp elite: result of our absolute spawn
    InterlockedIncrement(h ? &g_el_n_spawned : &g_el_n_refused);
    ElLog("camp %d %s (chr %u) -> 0x%X owner %u%s", g_el_cur_camp, g_el_cur_add ? "reinforcement" : g_el_cur_row >= 0 ? kEl[g_el_cur_row].name : "?", g_el_cur_chr, h, owner, h ? "" : " (refused / gave up)");
    if (h && !g_el_cur_add) ElSpawned(h, g_el_cur_hp, g_el_cur_row);   // a reinforcement is a plain enemy: no boss registration, stock HP
    if (h) BxAdd(g_el_cur_camp, h);
    g_el_cur_camp = -1; g_sp_done = AdDone;
}
// live enemies within radius cm of (cx, cz): count, mean y, mean x / z
static __attribute__((noinline)) int ElCampLive(int cx, int cz, int radius, float* my, float* mx, float* mz) {
    int n = 0, nh = 0; float sy = 0, sx = 0, sz = 0; const uint64_t pl = PlayerChar(); g_el_lasthum = 0; if (!pl) return 0;
    uint64_t list[RX_LIST_GUARD]; const int cnt = RxList(list, RX_LIST_GUARD); const DWORD now32 = (DWORD)GetTickCount64();
    for (int i = 0; i < cnt; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue;
        float xyz[4];
        __try { memcpy(xyz, (void*)(c + 0x110), 16); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        const float dx = xyz[0] - (float)cx, dz = xyz[2] - (float)cz;
        if (dx * dx + dz * dz > (float)radius * (float)radius) continue;
        ++n; sy += xyz[1]; sx += xyz[0]; sz += xyz[2];
        { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, now32) : -1; if (f >= 0 && f < RX_NFILES && (kSqFlags[f] & SQF_HUMAN)) ++nh; }
    }
    g_el_lasthum = nh;
    if (n) { *my = sy / (float)n; *mx = sx / (float)n; *mz = sz / (float)n; }
    return n;
}
static void ElSetLive(int on, int dry, int chance, int hp) {
    g_el_camps = on != 0; g_el_dry = dry != 0; if (chance >= 0) g_el_chance = EcClamp(chance, 0, 100); if (hp > 0) g_el_hp = EcClamp(hp, 1, 1000);
    memset(g_elc, 0, sizeof g_elc); memset(g_elp, 0, sizeof g_elp); g_elq_n = 0; g_el_cd_until = 0; g_el_basecd_until = 0; g_el_cur_camp = -1;
    Log("CMD ec: EliteCamps %d, DryRun %d, chance %d%%, HP %d%% (camp state cleared)", g_el_camps, g_el_dry, g_el_chance, g_el_hp);
}
// ep <pockets 0|1> [bases 0|1] [baseMin] [baseMax] [p2] [p3] [p4] [second%]: live elite rules (not saved)
static void ElSetRules(int pockets, int bases, int bmin, int bmax, int p2, int p3, int p4, int second) {
    g_el_pockets = pockets != 0; if (bases >= 0) g_el_bases = bases != 0; if (bmin > 0) g_el_basemin = EcClamp(bmin, 1, 3); if (bmax > 0) g_el_basemax = EcClamp(bmax, g_el_basemin, 3);
    if (p2 >= 0) g_el_p2 = EcClamp(p2, 0, 100); if (p3 >= 0) g_el_p3 = EcClamp(p3, 0, 100); if (p4 >= 0) g_el_p4 = EcClamp(p4, 0, 100); if (second >= 0) g_el_second = EcClamp(second, 0, 100);
    memset(g_elp, 0, sizeof g_elp); g_el_cd_until = 0; g_el_basecd_until = 0;
    Log("CMD ep: pockets %d, bases %d (%d-%d bosses), group rolls %d / %d / %d%%, second boss %d%%", g_el_pockets, g_el_bases, g_el_basemin, g_el_basemax, g_el_p2, g_el_p3, g_el_p4, g_el_second);
}
// eb <pct> [max] [hold]: base reinforcements (pct % of live enemies, 0 = none; max 0..12) and the conquest hold (0 / 1), live, not saved
static void ElSetBase(int pct, int mx, int hold) {
    if (pct >= 0) g_el_baseadd = EcClamp(pct, 0, 300); if (mx >= 0) g_el_baseaddmax = EcClamp(mx, 0, 12); if (hold >= 0) { g_bx_on = hold != 0; if (g_bx_on) BxInstall(); }
    Log("CMD eb: base reinforcements %d%% of live enemies (max %d), BaseHold %d (hook %ld, held answers %ld)", g_el_baseadd, g_el_baseaddmax, g_bx_on, (long)g_bx_hooked, (long)g_bx_n_held);
}
static void ElTick(void) {
    ElHpTick(); BxTick();
    if (!g_el_camps) return;
    // spawn pump: one elite at a time, after the test queue, the adds queue and Training's own spawn / watch are idle
    if (g_elq_n && g_el_cur_camp < 0 && !g_sp.active && !g_watch && !g_spq_n && !g_adq_n && g_ad_cur_pk < 0) {
        g_el_cur_camp = g_elqa[0].camp; g_el_cur_hp = g_elqa[0].hp; g_el_cur_add = g_elqa[0].add; g_el_cur_chr = g_elqa[0].chr; g_el_cur_row = g_elqa[0].add ? -1 : ElFindChr(g_elqa[0].chr);
        memcpy(g_sp_at, g_elqa[0].p, 12); g_sp_at[3] = 1.0f; g_sp_abs_yaw = g_elqa[0].yaw; g_sp_abs = 1; g_sp_done = ElDone;
        const uint32_t chr = g_elqa[0].chr;
        memmove(&g_elqa[0], &g_elqa[1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1)); --g_elq_n;
        SpStartPlain(chr, 0.0f, 0.0f, 0, -1);
    }
    const ULONGLONG now = GetTickCount64(); if (now - g_el_t < 500) return; g_el_t = now;
    if (g_tr.active) return;   // never inside a Training / Boss Match session
    float pp[4] = {0, 0, 0, 0}; const uint64_t me = PlayerChar(); if (!me || !PlayerPos(pp)) return;
    {   // heartbeat every 10 s: where the player is and which camp is nearest (answers "why did nothing happen")
        static ULONGLONG hb = 0; if (now - hb >= 10000) {
            hb = now; int bc = -1, bd = 1 << 30;
            for (int c = 0; c < EL_NCAMP; ++c) { if (kElCamp[c].records < g_el_minrec) continue;
                const float ex = (float)kElCamp[c].cx - pp[0], ez = (float)kElCamp[c].cz - pp[2]; const int dd = (int)sqrtf(ex * ex + ez * ez); if (dd < bd) { bd = dd; bc = c; } }
            if (bc >= 0) { float a = 0, b = 0, d2 = 0; const int lv = ElCampLive(kElCamp[bc].cx, kElCamp[bc].cz, 3000, &a, &b, &d2);
                ElLog("heartbeat: player %.0f %.0f %.0f, nearest camp %d (%s) %.1f m away, %d live enemies within 30 m of it, window %d-%d m", pp[0], pp[1], pp[2], bc, kElCamp[bc].stem, bd / 100.0f, lv, g_el_min / 100, g_el_max / 100); } }
    }
    for (int c = 0; c < EL_NCAMP; ++c) {
        if (kElCamp[c].records < g_el_minrec) continue;
        const float dx = (float)kElCamp[c].cx - pp[0], dz = (float)kElCamp[c].cz - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
        if (d > g_el_max + 4000 && g_elc[c].st == AD_ST_IDLE) continue;   // far away and nothing to track
        float my = 0, mx = 0, mz = 0; const int live = d <= g_el_max + 4000 ? ElCampLive(kElCamp[c].cx, kElCamp[c].cz, 3000, &my, &mx, &mz) : 0;
        const int hum = g_el_lasthum;   // live humans in this camp right now (human bosses need >= EliteBaseMinHumans / ElitePocketMinHumans)
        const int isLive = live >= 2;
        const int isBase = g_el_bases && kElCamp[c].area >= g_el_basearea;
        if (isLive) g_elc[c].lastLive = now;
        // user 2026-12-07 (TE2 recall, 14:20:36): recalling a base reloads the area (our extras are pruned, 'load started') and the natives come
        // back, but the camp's one-shot visit state stayed 'done' so the revived base never got new bosses / reinforcements. Re-arm a camp whose live
        // count jumps by >= 3 (to >= 4) between two ticks with no spawn of ours in the last 20 s: recall / manual respawn / any native repopulation.
        if (d <= g_el_max + 4000) {
            if (g_elc[c].hasPrev && g_elc[c].st != AD_ST_IDLE && live >= g_elc[c].prev + 3 && live >= 4 && now - g_elc[c].lastAdd > 20000 && g_el_cur_camp < 0 && !g_elq_n) {
                ElLog("camp %d (%s): live count %d -> %d with no spawn of ours: natives came back (recall / respawn), re-armed for a fresh roll", c, kElCamp[c].stem, g_elc[c].prev, live);
                g_elc[c].st = AD_ST_IDLE; g_elc[c].bxReg = 0;
            }
            g_elc[c].prev = live; g_elc[c].hasPrev = 1;
        } else g_elc[c].hasPrev = 0;
        // 2026-12-07 (BaseHold group-id fix): TE4 showed the old one-shot sample at spawn time finding 0 candidates
        // because the player had already thinned the camp from 7 to 2 natives by the time our boss/reinforcement roll
        // fired (elites only roll once a camp is already isLive, i.e. already engaged). Register as soon as the camp
        // FIRST goes live instead - while the garrison is likely still close to full strength - rather than waiting
        // for our own spawn to happen. bxReg is cleared below on camp reset so a later re-engagement resamples fresh.
        if (isBase && isLive && g_bx_on && !g_elc[c].bxReg) { BxRegister(c, mx, mz); g_elc[c].bxReg = 1; }
        int go = 0; const int st = AdDecide(g_elc[c].st, isLive, d, g_el_min, g_el_max, 0, now, g_elc[c].lastLive, g_el_reset, &go);
        if (st == AD_ST_CLOSE && g_elc[c].st != AD_ST_CLOSE) ElLog("camp %d (%s): first seen %.1f m away, closer than %d m: skipped this visit (no pop-in)", c, kElCamp[c].stem, d / 100.0f, g_el_min / 100);
        if (st == AD_ST_IDLE && g_elc[c].st != AD_ST_IDLE) { ElLog("camp %d (%s) reset", c, kElCamp[c].stem); g_elc[c].bxReg = 0; }
        g_elc[c].st = (uint8_t)st;
        if (!go) continue;
        const int pct = isBase ? g_el_basepct : g_el_chance; const int roll = (int)(ElRnd() % 100u);
        if (roll >= pct) { ElLog("camp %d (%s%s): %d live, %.1f m away -> no elite this visit (roll %d >= %d%%)", c, kElCamp[c].stem, isBase ? ", BASE" : "", live, d / 100.0f, roll, pct); continue; }
        // user 2026-12-07 (TE4): a pocket of 4 gaki got Hattori Takeo as an elite. Human bosses only join a camp that already has
        // >= 2 live humans; a yokai-only pocket gets nothing, a yokai-only BASE gets no boss but still its own-type reinforcements.
        if (!isBase && hum < g_el_pminhum) { ElLog("camp %d (%s): %d live but only %d human(s) (< %d) -> no human boss for a yokai pocket", c, kElCamp[c].stem, live, hum, g_el_pminhum); continue; }
        const int cdSkip = isBase && now < g_el_basecd_until;
        int rows[4]; int nr = 0;
        if (cdSkip) {
            ElLog("camp %d (%s, BASE): %d live, %.1f m away -> no boss this visit (base cooldown %d s, another base added bosses recently)", c, kElCamp[c].stem, live, d / 100.0f, g_el_basecd / 1000);
        } else if (isBase && hum < g_el_minhum) {
            ElLog("camp %d (%s, BASE): %d live, only %d human(s) (< %d) -> no human boss (yokai base: own-type reinforcements only)", c, kElCamp[c].stem, live, hum, g_el_minhum);
        } else {
            rows[0] = ElPickDistinct(&g_el_rng, g_el_set, rows, 0); nr = 1;
            if (isBase) { rows[1] = ElBaseSecondRow(&g_el_rng, g_el_set, rows[0], g_el_basetier1); nr = 2; }   // flat cap of 2 (user 2026-12-05: was 2-3 with no tier check)
        }
        if (nr) InterlockedIncrement(&g_el_n_would);
        for (int k = 0; k < nr; ++k)
            ElLog("camp %d (%s, %d records, %d base records%s): %d live enemies at %.0f %.0f %.0f, %.1f m away -> %s %d/%d %s (chr %u) at HP %d%%", c, kElCamp[c].stem, kElCamp[c].records, kElCamp[c].area, isBase ? ", BASE" : "",
                  live, mx, my, mz, d / 100.0f, g_el_dry ? "DRY RUN, would add" : "adding", k + 1, nr, kEl[rows[k]].name, kEl[rows[k]].chr, g_el_hp);
        // user 2026-12-07 (TE2 "crowded" finding): reinforcements used to ignore the base cooldown entirely, so a
        // NEIGHBORING base could still dump its own reinforcement batch even in the same visit its boss add was
        // skipped for being on cooldown (two adjacent bases' adds landing seconds apart, stacking on each other's
        // native defenders). Tie nadd to the same eligibility as the boss add (nr>0) so only one base's worth of
        // density lands in a shared area within EliteBaseCooldownS, instead of every nearby base piling on independently.
        const int nadd = (isBase && !cdSkip) ? ElBaseAddCount(live, g_el_baseadd, g_el_baseaddmax) : 0;
        if (cdSkip) ElLog("camp %d (%s, BASE): %d live -> 0 reinforcement(s) (base cooldown: skipping adds too, not just the boss)", c, kElCamp[c].stem, live);
        if (nadd) ElLog("camp %d (%s, BASE): %d live -> %d reinforcement(s) of the base's own types (%u %u %u ...)%s", c, kElCamp[c].stem, live, nadd, kElBaseTy[c][0], kElBaseTy[c][1], kElBaseTy[c][2], g_el_dry ? " (DRY RUN)" : "");
        if (g_el_dry || g_elq_n) continue;
        g_elc[c].lastAdd = now;
        // fallback only: the early-engagement registration above (bxReg) normally already did this while the garrison
        // was fuller. Re-register here too only if that somehow never fired (e.g. BaseHold switched on mid-engagement).
        if (isBase && g_bx_on && !g_elc[c].bxReg) { BxRegister(c, mx, mz); g_elc[c].bxReg = 1; }
        if (isBase && (nr || nadd)) g_el_basecd_until = now + (ULONGLONG)g_el_basecd;   // this base just added bosses: nearby bases hold off for EliteBaseCooldownS
        for (int k = 0; k < nr; ++k) {
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, nr == 1 ? 0.0f : -40.0f + 80.0f * (float)k / (float)(nr - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = kEl[rows[k]].chr; g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[1] = my; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = c; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
        for (int k = 0; k < nadd && g_elq_n < 16; ++k) {   // reinforcements: fanned +-70 deg on the far side, a little further out than the bosses, stock HP
            // user 2026-12-07: a base with < EliteBaseMinHumans live humans (yokai-only or exactly one human) draws NO human reinforcement types.
           
            uint32_t ty = 0; { uint32_t keep[EL_BASETY]; int nk = 0, nh = 0;
                for (int t = 0; t < EL_BASETY && kElBaseTy[c][t]; ++t) { int isH = 0; for (int q = 0; q < EL_NHUMKEY; ++q) if (kElHumKeys[q] == kElBaseTy[c][t]) { isH = 1; break; } if (hum < g_el_minhum && isH) { ++nh; continue; } keep[nk++] = kElBaseTy[c][t]; }
                if (k == 0) ElLog("camp %d (BASE): reinforcement types %d kept, %d human type(s) dropped (%d humans live, need %d)", c, nk, nh, hum, g_el_minhum);
                ty = nk ? keep[k % nk] : 0; }
            if (!ty) break;
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 850.0f, nadd == 1 ? 0.0f : -70.0f + 140.0f * (float)k / (float)(nadd - 1), &ox, &oz);
            g_elqa[g_elq_n].chr = ty; g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[1] = my; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = c; g_elqa[g_elq_n].hp = 0; g_elqa[g_elq_n].add = 1;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
    }
    // host pockets (group-size roll). Same window / visit logic as camps; one roll per visit, a global cooldown after a pocket boss.
    if (g_el_pockets) for (int q = 0; q < EL_NPOCKET; ++q) {
        const float dx = (float)kElPocket[q].cx - pp[0], dz = (float)kElPocket[q].cz - pp[2]; const int d = (int)sqrtf(dx * dx + dz * dz);
        if (d > g_el_max + 4000 && g_elp[q].st == AD_ST_IDLE) continue;
        float my = 0, mx = 0, mz = 0; const int live = d <= g_el_max + 4000 ? ElCampLive(kElPocket[q].cx, kElPocket[q].cz, 2500, &my, &mx, &mz) : 0;
        const int phum = g_el_lasthum;
        const int isLive = live >= 2; if (isLive) g_elp[q].lastLive = now;
        int go = 0; const int st = AdDecide(g_elp[q].st, isLive, d, g_el_min, g_el_max, 0, now, g_elp[q].lastLive, g_el_reset, &go);
        g_elp[q].st = (uint8_t)st;
        if (!go) continue;
        if (phum < g_el_pminhum) { ElLog("pocket %d (size %d, %d live): only %d human(s) (< %d) -> no human boss for a yokai pocket", q, kElPocket[q].size, live, phum, g_el_pminhum); continue; }
        if (now < g_el_cd_until) { ElLog("pocket %d (size %d): cooldown, no roll", q, kElPocket[q].size); continue; }
        const int size = live > kElPocket[q].size ? live : kElPocket[q].size; const int pct = ElSizePct(size, g_el_p2, g_el_p3, g_el_p4); const int roll = (int)(ElRnd() % 100u);
        if (roll >= pct) { ElLog("pocket %d (size %d, %d live): roll %d >= %d%% -> no elite", q, size, live, roll, pct); continue; }
        int rows[2]; int nr = 1; rows[0] = ElPickDistinct(&g_el_rng, g_el_set, rows, 0);
        if ((int)(ElRnd() % 100u) < g_el_second) { for (int t = 0; t < 12; ++t) { const int r2 = ElPickDistinct(&g_el_rng, g_el_set, rows, 1); if (ElPairOk(rows[0], r2, g_el_pairsum) && r2 != rows[0]) { rows[nr++] = r2; break; } } }
        InterlockedIncrement(&g_el_n_would);
        for (int k = 0; k < nr; ++k)
            ElLog("pocket %d (size %d, %d live): %.1f m away -> %s %d/%d %s (chr %u, tier %d) at HP %d%%", q, size, live, d / 100.0f, g_el_dry ? "DRY RUN, would add" : "adding", k + 1, nr, kEl[rows[k]].name, kEl[rows[k]].chr, ElTier(rows[k]), g_el_hp);
        if (g_el_dry || g_elq_n) continue;
        g_el_cd_until = now + (ULONGLONG)g_el_cd;
        for (int k = 0; k < nr; ++k) {
            float ox, oz; ElSpotAng(mx, mz, pp[0], pp[2], 600.0f, nr == 1 ? 0.0f : -40.0f + 80.0f * (float)k, &ox, &oz);
            g_elqa[g_elq_n].chr = kEl[rows[k]].chr; g_elqa[g_elq_n].p[0] = ox; g_elqa[g_elq_n].p[1] = my; g_elqa[g_elq_n].p[2] = oz; g_elqa[g_elq_n].camp = EL_NCAMP + q; g_elqa[g_elq_n].hp = g_el_hp; g_elqa[g_elq_n].add = 0;
            g_elqa[g_elq_n].yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; ++g_elq_n;
        }
    }
}
#endif  // RX_PURE_ONLY
#endif  // ELITE_H
