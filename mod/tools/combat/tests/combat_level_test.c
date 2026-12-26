// combat_level_test.c - the endless run's level curve, room plans and elite rules (combat_level_calc.h, combat_elite_calc.h). "table" prints the curve.
#include <stdio.h>
#include "../combat_level_calc.h"
static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
// the game's own table (3.00.x data): level, health x 1000, attack
static const struct { int l, hp, atk; } kT[] = {{1, 901, 65}, {5, 985, 105}, {10, 1090, 145}, {20, 1300, 225}, {30, 1510, 305}, {40, 1720, 385}, {50, 1930, 465}, {60, 2160, 545}, {70, 2430, 625}, {80, 2684, 700}, {91, 2955, 782}, {100, 3159, 854}, {120, 3479, 1014}, {200, 4998, 1567}, {1000, 11087, 4096}};
static int At(int l, int atk) {
    for (int i = 1; i < (int)(sizeof kT / sizeof kT[0]); ++i) if (l <= kT[i].l) { const int a = atk ? kT[i - 1].atk : kT[i - 1].hp, b = atk ? kT[i].atk : kT[i].hp; return a + (b - a) * (l - kT[i - 1].l) / (kT[i].l - kT[i - 1].l); }
    return 0;
}
static N3RunPlan Plan(int loop, int room, int rooms, int kind, int elite, int tier, uint32_t seed) {
    N3RunAsk q = {sizeof q, loop, room, rooms, kind, elite, tier, 0, seed}; N3RunPlan p; memset(&p, 0, sizeof p); p.size = sizeof p;
    CHECK(N3RnPlan(&q, &p) == 1); return p;
}
int main(int argc, char** argv) {
    if (argc > 1) printf("loop | level first..boss | health | attack | damage | speed | groups | alive | elite rules | boss tier\n");
    static const int show[] = {1, 2, 3, 4, 5, 7, 10, 15, 20, 30, 50, 100, 1000};
    for (int i = 0; argc > 1 && i < 13; ++i) {
        const int l = show[i]; const N3RunPlan a = Plan(l, 0, 7, N3RK_NORMAL, 0, 0, 1), b = Plan(l, 6, 7, N3RK_BOSS, 0, 0, 1), e = Plan(l, 3, 7, N3RK_ELITE, 2 * l, 0, 1);
        printf("%4d | %3d..%3d | x%d.%02d | %4d | %3d %% | %3d %% | %d x %d | %d | %d | %d\n", l, a.level, b.level, At(b.level, 0) * 100 / 985 / 100, At(b.level, 0) * 100 / 985 % 100, At(b.level, 1), a.dmgPct, a.speedPct, a.groups, a.groupSize, a.alive, N3ElCount(e.rules), b.bossTier);
    }
    // ---- the level: starts low, never falls, never passes the cap, whatever the loop looks like
    CHECK(N3RnLevel(0, 1, 0, 7) == N3RN_START && N3RnLevel(12, 1, 0, 7) == 12);
    for (int rooms = 1; rooms <= 12; ++rooms) {
        int was = 0, step = 0;
        for (int l = 1; l <= 300; ++l) for (int r = 0; r < rooms; ++r) { const int v = N3RnLevel(0, l, r, rooms); CHECK(v >= was && v < N3RN_CAP); if (l > 1 || r) step = v - was > step ? v - was : step; was = v; }
        CHECK(was >= 110); CHECK(rooms < 5 || step <= 4);
    }
    CHECK(N3RnLevel(0, 2147483647, 6, 7) <= N3RN_CAP && N3RnLevel(0, -5, -5, 0) == N3RN_START && N3RnLevel(5000, 9, 0, 7) == N3RN_CAP - 1);
    CHECK(N3RnLevel(0, 3, 0, 5) == N3RnLevel(0, 3, 0, 7));  // a shorter loop climbs as fast as a long one
    // ---- damage and speed: grow in every doubling, slowly, bounded
    CHECK(N3RnDamage(1, 0) == 100 && N3RnDamage(2, 0) == 112 && N3RnDamage(4, 0) == 124 && N3RnDamage(64, 0) == 172 && N3RnDamage(2147483647, 3) <= 250);
    for (int l = 1; l < 5000; ++l) CHECK(N3RnDamage(l + 1, 0) >= N3RnDamage(l, 0) && N3RnSpeed(l + 1, 3) >= N3RnSpeed(l, 3) && N3RnSpeed(l, 3) <= 121);
    CHECK(N3RnSpeed(1, 0) == 100);
    // ---- every plan of 200 loops is one a room can be made of, and none is easier than the one a loop before
    for (int tier = 0; tier < 4; ++tier) for (uint32_t seed = 1; seed < 6; ++seed) for (int l = 1; l <= 200; ++l) {
        const N3RunPlan n = Plan(l, 2, 7, N3RK_NORMAL, 0, tier, seed), m = Plan(l + 1, 2, 7, N3RK_NORMAL, 0, tier, seed), e = Plan(l, 3, 7, N3RK_ELITE, l, tier, seed), b = Plan(l, 6, 7, N3RK_BOSS, l, tier, seed);
        CHECK(n.groups >= 2 && n.groups <= 3 && n.groupSize >= 2 && n.groupSize <= 4 && n.alive <= 4 && n.nextAt >= 1 && n.nextAt < n.alive && n.heavyPct <= 60 && n.elites == 0);
        CHECK(m.groups * m.groupSize >= n.groups * n.groupSize && m.ruled >= n.ruled && m.level >= n.level && m.bossTier >= n.bossTier);
        CHECK(n.ruled ? N3ElCount(n.rules) == 1 && !(n.rules & N3ER_PARTNER) : !n.rules);
        CHECK(N3ElCount(e.rules) >= 1 && N3ElCount(e.rules) <= 3 && e.elites == (e.rules & N3ER_PARTNER ? 2 : 1) && (e.rules & N3ER_LEADER ? e.groupSize >= 2 : !e.groupSize));
        CHECK((e.rules & (N3ER_PARTNER | N3ER_LEADER)) != (N3ER_PARTNER | N3ER_LEADER) && !(e.rules >> N3ER_COUNT));
        CHECK(!b.rules && b.speedPct == 100 && !b.groups && b.bossTier <= 3);
    }
    { N3RunAsk q = {sizeof q, 1, 0, 7, 9, 0, 0, 0, 1}; N3RunPlan p = {sizeof p}; CHECK(!N3RnPlan(&q, &p)); q.kind = 0; q.loop = 0; CHECK(!N3RnPlan(&q, &p)); q.loop = 1; q.size = 4; CHECK(!N3RnPlan(&q, &p) && !N3RnPlan(0, &p)); }
    { N3RunAsk q = {sizeof q, 9, 0, 7, 0, 0, 0, 0, 1}; struct { N3RunPlan p; } g; memset(&g, 0x55, sizeof g); g.p.size = 12; CHECK(N3RnPlan(&q, &g.p) && g.p.size == 12 && g.p.level > 5 && g.p.dmgPct == 0x55555555); }  // an older, shorter caller
    // ---- which elite rules: the same answer every time, all of them come, the first never twice in a row, the first loop only the ones that need nobody else
    for (uint32_t seed = 0; seed < 400; ++seed) {
        uint32_t all = 0, first = 0;
        for (int k = 0; k < 40; ++k) { const uint32_t r = N3ElPick(seed, k, 3); CHECK(N3ElCount(r) == 1 && r != first && r == N3ElPick(seed, k, 3)); all |= r; first = r; }
        CHECK(all == (1u << N3ER_COUNT) - 1);
        CHECK(!(N3ElPick(seed, 0, 1) & (N3ER_PARTNER | N3ER_LEADER)) && N3ElPick(seed, 0, 1) != N3ElPick(seed, 1, 1));
        CHECK(N3ElCount(N3ElPick(seed, 7, 4)) == 2 && N3ElCount(N3ElPick(seed, 5000, 1000)) == 3);
    }
    for (uint32_t r = 1; r < 1u << N3ER_COUNT; r <<= 1) CHECK(N3ElName(r)[0] && N3ElText(r)[0]);
    CHECK(!N3ElName(0)[0] && !N3ElText(N3ER_RISES << 1)[0]);
    // ---- takes: never under 100 (the player is never cut), a big one no longer than its kind
    CHECK(N3RnTake(N3RK_NORMAL, 0, 1090, 1090) == 100 && N3RnTake(N3RK_NORMAL, 0, 3488, 1090) == 160 && N3RnTake(N3RK_ELITE, 0, 7630, 1090) == 100 && N3RnTake(N3RK_ELITE, N3ER_PARTNER, 7630, 1090) == 166);
    CHECK(N3RnTake(N3RK_BOSS, 0, 16350, 1090) == 100 && N3RnTake(N3RK_BOSS, 0, 1000000, 1090) == 400 && N3RnTake(0, 0, 0, 1) == 100 && N3RnTake(0, 0, 1, 0) == 100);
    // ---- the check after the re-level (seen in the game: 39165 at 77 -> 13515 at 1)
    CHECK(N3RnCheck(1, 1, 39165, 2611, 901, 13515, 13515) == N3RV_OK && N3RnCheck(1, 77, 39165, 2611, 901, 13515, 13515) == N3RV_LEVEL && N3RnCheck(1, 1, 39165, 2611, 901, 39165, 39165) == N3RV_CURVE);
    CHECK(N3RnCheck(1, 1, 39165, 2611, 901, 13515, 39) == N3RV_HEALTH && N3RnCheck(1, 1, 39165, 0, 901, 13515, 13515) == N3RV_CURVE && N3RnCheck(1, 1, 1, 1, 1, 0, 0) == N3RV_HEALTH);
    CHECK(N3RnShare(500, 1000, 3000) == 1500 && N3RnShare(1, 1000000, 10) == 1 && N3RnShare(1000, 1000, 3000) == 3000 && N3RnMul(150, 150) == 225 && N3RnMul(0, 100) == 1);
    // ---- the list
    { N3RunRoom r; memset(&r, 0, sizeof r); r.size = sizeof r; r.level = 5; r.speedPct = r.dmgPct = 100; CHECK(N3RnRoomOk(&r)); r.n = 2; CHECK(!N3RnRoomOk(&r)); r.foe[0].handle = r.foe[1].handle = 7; CHECK(!N3RnRoomOk(&r)); r.foe[1].handle = 8; CHECK(N3RnRoomOk(&r)); r.n = N3RN_FOES + 1; CHECK(!N3RnRoomOk(&r)); r.n = 1; r.level = 0; CHECK(!N3RnRoomOk(&r)); }
    // ---- the rules at work
    { N3ElState s; memset(&s, 0, sizeof s); N3ElIn i = {50, 100, 0, 0, 0, 0, 0, 0}; N3ElOut o = N3ElStep(&s, 31, &i); CHECK(o.speed == 100 && !o.fillKi && o.deal == 150 && o.take == 150);
      i.hpPct = 49; i.down = 1; o = N3ElStep(&s, N3ER_SECOND, &i); CHECK(!o.fillKi && o.speed == 100);  // his Ki is broken: that is played out first
      i.down = 0; o = N3ElStep(&s, N3ER_SECOND, &i); CHECK(o.fillKi && o.speed == N3EL_FAST && o.now == N3ER_SECOND);
      int fills = 0, fast = 0; for (int k = 0; k < 400; ++k) { o = N3ElStep(&s, N3ER_SECOND, &i); fills += o.fillKi; fast += o.speed != 100; } CHECK(!fills && fast >= 158 && fast <= 160); }
    { N3ElState s; memset(&s, 0, sizeof s); N3ElIn i = {50, 100, 0, 1, 0, 0, 0, 0}; N3ElOut o = N3ElStep(&s, N3ER_TWICE, &i); CHECK(!o.attackNow);
      i.attack = 0; o = N3ElStep(&s, N3ER_TWICE, &i); CHECK(o.attackNow); i.attack = 1; o = N3ElStep(&s, N3ER_TWICE, &i); CHECK(!o.attackNow);
      i.attack = 0; o = N3ElStep(&s, N3ER_TWICE, &i); CHECK(!o.attackNow);                                    // after the second it rests
      i.attack = 1; N3ElStep(&s, N3ER_TWICE, &i); i.attack = 0; i.react = 1; o = N3ElStep(&s, N3ER_TWICE, &i); CHECK(!o.attackNow); i.react = 0; o = N3ElStep(&s, N3ER_TWICE, &i); CHECK(!o.attackNow);  // hit out of it
      i.attack = 1; N3ElStep(&s, N3ER_TWICE, &i); i.attack = 0; int n = 0; for (int k = 0; k < 100; ++k) n += N3ElStep(&s, N3ER_TWICE, &i).attackNow; CHECK(n > 0 && n <= 30); }   // it never keeps pushing
    { N3ElState s; memset(&s, 0, sizeof s); N3ElIn i = {50, 35, 0, 0, 0, 0, 0, 0}; N3ElOut o = N3ElStep(&s, N3ER_RISES, &i); CHECK(!s.rise && !o.now);   // rises: below 35 %, 5 seconds of play, once
      i.hpPct = 34; int k = 0; do { o = N3ElStep(&s, N3ER_RISES, &i); if (k == 50) { i.dt = 0; for (int p = 0; p < 500; ++p) CHECK(!N3ElStep(&s, N3ER_RISES, &i).fillHp); i.dt = 50; } } while (!o.fillHp && ++k < 1000);
      CHECK(k == 100 && o.fillKi && o.cursed && o.speed == N3EL_FAST && o.deal == N3EL_RISEN && o.take == 100 && o.now == N3ER_RISES);
      i.hpPct = 5; for (k = 0; k < 400; ++k) { o = N3ElStep(&s, N3ER_RISES, &i); CHECK(!o.fillHp && !o.fillKi && o.cursed); }
      memset(&s, 0, sizeof s); for (k = 0; k < 400; ++k) CHECK(!N3ElStep(&s, 31, &i).fillHp); CHECK(N3ElName(N3ER_RISES)[0] && N3ElText(N3ER_RISES)[0]); }
    { N3ElState s; memset(&s, 0, sizeof s); N3ElIn i = {50, 80, 0, 0, 0, 0, 1, 0}; CHECK(N3ElStep(&s, 0, &i).speed == N3EL_LED && N3ElStep(&s, N3ER_LEADER, &i).speed == 100);
      i.led = 0; i.shaken = 1; CHECK(N3ElStep(&s, 0, &i).speed == N3EL_SHAKEN); i.shaken = 0; int n = 0; for (int k = 0; k < 400; ++k) n += N3ElStep(&s, 0, &i).speed != 100; CHECK(n >= 118 && n <= 120);
      i.mateDead = 1; CHECK(N3ElStep(&s, N3ER_PARTNER, &i).speed == N3EL_FAST && N3ElStep(&s, 0, &i).speed == 100); }
    CHECK(N3ElSpeed(118, 125) == N3EL_SPEED_MAX && N3ElSpeed(100, 85) == 85 && N3ElSpeed(100, 100) == 100);
    printf("combat_level_test: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail != 0;
}
