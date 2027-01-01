// new_boss.h - nobody of ours round a boss the mod itself puts into the world (user 2026-12-31 18:46: "new bosses added by Zach get adds. They shouldn't get adds, fix this and ensure any future bosses he adds don't get adds").
// The boss was never a member of a group (elite.h ElNewBoss), but the game's own group 8 to 35 m from him got its two or three, and they all came to his fight. Now a group within NW_R of such a boss gets nobody, and nobody of a
// group farther off has his place within NW_KEEP of him. The group itself, the ambushes and everything else stay as they are. The places come from the tables he is made from (field_boss_gen.h: kFb, kMb, kFbSwap, kMbSwap), so whoever is
// added there is covered without a line here; and whoever fights with a boss bar where the game has no boss is found by looking (ElNewBoss). It counts while his row is on, beaten or not: the same enemies at every visit.
// His own companions of the table (FbWho.n: Nue with two Enki) are his and stay; [Spawns] NewBossCompany 0 leaves them at home (field_boss.h). Part of elite.h, after boss_limit.h. Test: tests/ai/new_boss_test.c.
// One is left out (NwLeft in field_boss_gen.h): Kasha in Crucible Manifested stands where the user put her (2027-01-01: "put Kasha exactly where I'm standing right now, don't change any other enemies"), 8 m from one of the game's own; the groups round her keep everybody.
#pragma once
#define NW_R 3500.0f
#define NW_KEEP 3000.0f
// the k-th place of a new boss on this map and in this mission (0 = the open field), 0 = there are no more. field, missions, swaps: the rows that are on
static int NwPlace(int k, int map, uint32_t mission, int field, int missions, int swaps, float at[3]) {
    for (int i = 0; i < FB_ALL; ++i) if (!NwLeft(FbR(i)) && FbHere(FbR(i), map, 1, mission, field, missions) && !k--) { memcpy(at, FbR(i)->at[0], 12); return 1; }
    for (int i = 0; swaps && !mission && i < FB_NSWAP; ++i) if (kFbSwap[i].map == map && !k--) { memcpy(at, kFbSwap[i].at, 12); return 1; }
    for (int i = 0; swaps && mission && i < MB_NSWAP; ++i) if (kMbSwap[i].mission == mission && !k--) { memcpy(at, kMbSwap[i].at, 12); return 1; }
    return 0; }
// how many of them are within r of (x, z), the first two in o as x, z
static int NwFind(int map, uint32_t mission, int field, int missions, int swaps, float x, float z, float r, float o[2][2]) {
    int n = 0; float a[3]; for (int k = 0; NwPlace(k, map, mission, field, missions, swaps, a); ++k) { const float dx = a[0] - x, dz = a[2] - z; if (dx * dx + dz * dz > r * r) continue; if (o && n < 2) { o[n][0] = a[0]; o[n][1] = a[2]; } ++n; }
    return n; }
#ifndef RX_PURE_ONLY
static int NwAt(float x, float z, float r, float o[2][2]) { return g_ps_known ? NwFind(CurWorld(), (uint32_t)g_ps_place, g_fb_on, g_mb_on, g_bs_on, x, z, r, o) : 0; }
static int NwHers(uint64_t a);   // field_boss.h: is this the one who is left out?
static int NwNear(int owner, float x, float z) {   // does this group stand beside one? By its place in the tables, then by looking
    float gx = x, gz = z; if (owner >= 0 && owner < GV_CAMP) PsPos(owner, &gx, &gz); if (NwAt(gx, gz, NW_R, 0)) return 1;
    uint64_t l[RX_LIST_GUARD]; const uint64_t me = PlayerChar(); const int n = me ? RxList(l, RX_LIST_GUARD) : 0;
    for (int i = 0; i < n; ++i) { float p[3]; if (RxRdF(l[i] + 0x110, &p[0]) && RxRdF(l[i] + 0x118, &p[2]) && (p[0] - gx) * (p[0] - gx) + (p[2] - gz) * (p[2] - gz) < NW_R * NW_R && ElNewBoss(l[i]) && !NwHers(l[i])) return 1; }
    return 0; }
static int NwSay(int owner, float x, float z) { const int hell = HlOwner(owner, x, z); if (!hell && !NwNear(owner, x, z)) return 0; static int said[16], sn; for (int q = 0; q < 16; ++q) if (said[q] == owner + 1) return 1; said[sn++ & 15] = owner + 1; if (hell) { ElLog("group %d is a lesser crucible: nobody of ours before its waves", owner); return 1; } ElLog("group %d: a new boss stands within %.0f m -> nobody of ours comes", owner, NW_R / 100.0f); return 1; }
#endif
