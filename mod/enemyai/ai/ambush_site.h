// ambush_site.h - would this place do for an ambush of our own? (user 2026-12-23: the wave fights as random ambushes in the open field, away from the game's groups; "check that the environment
// can accommodate a fight without clipping, major elevation differences etc"). ambush.h asks it before a fight starts. Developer switch ([Spawns] TestEntrance in Nioh3EnemyAI_dev.ini): a place
// every 40 m you walk is tested and logged ("AMBUSH site"), nothing is spawned from that.
// A place is the ground around you: 8 straight walks of 12 m, each tested metre by metre with the game's own stage line test (scatter.h: no step, no hole, nothing in the way), with room for
// a body at 8 m and at 12 m. Enough when 1 of 8 reaches 8 m and 12 m and the ends lie within 3 m of each other in height. (Until 2026-12-23 20:12: 7, 5 and 2.5 m. Of 72 places he walked
// over that evening 5 passed, and not one ambush came all session; then 5 and 3: 24 of the 72 did. His session of 2026-12-24 18:54: not one again, 3 of 11 tries on the way he took failed by one direction (4 and 3, 4 and 2): a road between slopes. Hence 4 and 2. Every enemy's own spot is tested again before he stands on it.)
// Water: the game asks one function for the height of the water at a place (5EDF40; every actor carries the answer at +B314). Ground more than 40 cm under it does not count.
// Far enough (log only) = no enemy the game places on this map within 35 m (the placement tables, whether he lives right now or not), no arena within 40 m, 50 m from where you came in (a shrine).
// Pure part: tests/ai/ambush_site_test.c.
#pragma once
#define AS_DIRS 8
#define AS_FAR 3500.0f
#define AS_WET 40.0f
#define AS_NEAR 1   // 2 until 2027-01-01 (user: "100% adds across spawns, ambush rich regions even in tighter corridors"; a tester in Bakumatsu, four tries on one road in a second: "1 of 8 ways reach 8 m"): one way open where you look is enough, the first wave stands there. 4 and 2 until 2026-12-28 (user: "Corridors need to be applicable"; a tester: "I don't see much .. in tight areas like corridors or rooftops or bridges"): now a way through, open to two sides, will do
#define AS_WIDE 1
#define AS_OPEN 4   // so many and more = open ground, fewer = a corridor or a bridge
typedef struct { int near_, far_, wet; float lo, hi; int open; } AsSite;   // open: bit per direction that reaches 8 m; directions that reach 8 m / 12 m, those that end in water, heights of the ends
static int (*g_as_water)(const float p[3], float* y);   // 1 = there is water at that place, its height. 0 = not known: nothing is under water
static int AsWet(const float p[3]) { float y; return g_as_water && g_as_water(p, &y) && y > p[1] + AS_WET; }
// half a direction: q 0 = the first 8 m, 1 = on to 12 m, from where the first half ended (a). 0 = stop here
static int AsHalf(ScRay ray, const float c[3], int k, int q, float a[3], AsSite* s) {
    const float sn = sinf((float)k * 6.2831853f / AS_DIRS), cs = cosf((float)k * 6.2831853f / AS_DIRS);
    { const float r = q ? 1200.0f : 800.0f; float p[3] = {c[0] + sn * r, a[1], c[2] + cs * r}, y = a[1]; const int n = q ? 4 : 8;
        for (int i = 1; i <= n; ++i) { const float t = (float)i / (float)n; float g; if (!ScGround(ray, a[0] + (p[0] - a[0]) * t, y, a[2] + (p[2] - a[2]) * t, &g)) return 0; y = g; } p[1] = y;   // the height at the end, following the ground
        if (AsWet(p)) { ++s->wet; return 0; } if (!ScWalk(ray, a, p) || !ScRoom(ray, p)) return 0; if (q) ++s->far_; else { ++s->near_; s->open |= 1 << k; } if (p[1] < s->lo) s->lo = p[1]; if (p[1] > s->hi) s->hi = p[1]; memcpy(a, p, 12); } return 1;
}
static void AsDir(ScRay ray, const float c[3], int k, AsSite* s) { float a[3] = {c[0], c[1], c[2]}; if (AsHalf(ray, c, k, 0, a, s)) AsHalf(ray, c, k, 1, a, s); }
static int AsMay(const AsSite* s, int done) { return s->near_ + AS_DIRS - done >= AS_NEAR && s->far_ + AS_DIRS - done >= AS_WIDE; }   // can it still become good?
static int AsTight(const AsSite* s) { return s->near_ < AS_OPEN; }
static int AsGood(const AsSite* s) { return s->near_ >= AS_NEAR && s->far_ >= AS_WIDE && s->hi - s->lo <= 300.0f; }
// the first wave comes in front of you: is it open where the camera looks? Two of the three directions nearest to its middle
static int AsFront(const AsSite* s, float yaw) { const int k = (int)floorf(yaw / 45.0f + 0.5f); int n = 0; for (int d = -1; d <= 1; ++d) n += s->open >> (((k + d) % AS_DIRS + AS_DIRS) % AS_DIRS) & 1; if (AsTight(s)) return n >= 1; return n >= 2 && (s->open >> ((k % AS_DIRS + AS_DIRS) % AS_DIRS) & 1); }   // in a corridor: down its length, or the one beside it
static float AsPlaced(float x, float z, int world) {   // distance to the nearest enemy the game places on this map
    float b = 1e30f; for (int i = 0; i < SD_NPID; ++i) { if (kSdTabMap[kSdPid[i].tab] != world) continue; const float dx = (float)kSdPid[i].x - x, dz = (float)kSdPid[i].z - z, d = dx * dx + dz * dz; if (d < b) b = d; } return sqrtf(b); }
#ifndef RX_PURE_ONLY
static void (*g_as_fn)(uint64_t stage, const float* p, float* y, uint32_t* kind);
static __attribute__((noinline)) int AsGameWater(const float p[3], float* y) {
    __attribute__((aligned(16))) float a[4] = {p[0], p[1], p[2], 1.0f}; __attribute__((aligned(16))) uint32_t kind[8] = {9}; float h = -3.4e38f; const uint64_t st = StageMgr(); if (!g_as_fn || !st) return 0;   // the game's own calls hand over these start values
    __try { g_as_fn(st, a, &h, kind); } __except (EXCEPTION_EXECUTE_HANDLER) { g_as_fn = 0; g_as_water = 0; Log("AMBUSH water check faulted: off"); return 0; }
    *y = h; return h > -1e30f; }
static void AsInstall(void) { AiPat P[1]; P[0].p = "48 8D 91 10 01 00 00 48 8B 0D ?? ?? ?? ?? 4C 8D 44 24 40 F3 0F 11 44 24 40 E8 ?? ?? ?? ?? F3 0F 10 44 24 40 F3 0F 11 83 ?? ?? 00 00"; AiFind(P, 1);
    if (P[0].hits == 1) { g_as_fn = (__typeof__(g_as_fn))AiRel(P[0].at + 25); g_as_water = AsGameWater; } Log("AMBUSH water check %s", g_as_fn ? "found" : "NOT found: ground under water counts as ground"); }
static struct { int dir; float c[3], last[3], in[3]; int hasLast, hasIn; AsSite s; ULONGLONG t; int n, far_, good; } g_as;
static void AsTick(void) {   // one direction every half second, a new place every 40 m you walk
    if (!g_te_on || !g_am_state || !g_el_camps || !g_sc_fn) return; const ULONGLONG now = GetTickCount64(); if (now - g_as.t < 500) return; g_as.t = now;
    if (AiLoading()) { g_as.hasIn = g_as.dir = 0; return; } float p[4]; const int w = CurWorld(); if (AiStop() != 0 || !PlayerPos(p) || (w != 0x96 && w != 0xB1 && w != 0x35 && w != 0xE0 && w != 0xEA) || ElNoOurs()) { g_as.dir = 0; return; }
    if (!g_as.hasIn) { memcpy(g_as.in, p, 12); g_as.hasIn = 1; }
    if (g_as.dir) { AsDir(ScGameRay, g_as.c, g_as.dir - 1, &g_as.s); if (++g_as.dir <= AS_DIRS) return; g_as.dir = 0; const float d = AsPlaced(g_as.c[0], g_as.c[2], w); const int far_ = d >= AS_FAR && GvArena(g_as.c, 4000.0f, w) < 0 && ScD2(g_as.c, g_as.in) >= AS_FAR * AS_FAR, good = AsGood(&g_as.s);
        ++g_as.n; g_as.far_ += far_; g_as.good += far_ && good;
        ElLog("AMBUSH site %.0f %.0f %.0f (map %X): %d of 8 ways reach 8 m, %d reach 12 m, %d end in water, height %.1f m; nearest placed enemy %.0f m%s -> %s (so far %d places, %d far enough, %d of them good)", g_as.c[0], g_as.c[1], g_as.c[2], (unsigned)w, g_as.s.near_, g_as.s.far_, g_as.s.wet, g_as.s.near_ ? (g_as.s.hi - g_as.s.lo) / 100.0f : 0.0f, d / 100.0f,
            far_ ? "" : d >= AS_FAR ? ", but an arena or the shrine is near" : "", far_ && good ? "WOULD DO" : "no", g_as.n, g_as.far_, g_as.good); return; }
    if (g_as.hasLast && ScD2(p, g_as.last) < 4000.0f * 4000.0f) return; float g; if (!ScGround(ScGameRay, p[0], p[1], p[2], &g) || fabsf(g - p[1]) > 40.0f) return;   // in the air
    memcpy(g_as.c, p, 12); g_as.c[1] = g; memcpy(g_as.last, p, 12); g_as.hasLast = 1; memset(&g_as.s, 0, sizeof g_as.s); g_as.s.lo = 1e30f; g_as.s.hi = -1e30f; g_as.dir = 1;
}
#endif
