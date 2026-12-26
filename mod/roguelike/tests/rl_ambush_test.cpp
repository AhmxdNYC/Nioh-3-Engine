// rl_ambush_test.cpp - Roguelike: the table of the wave fights and when the next group comes (rl_ambush_calc.h).
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include "../rl_ambush_calc.h"
#include "../../common/dlc_own.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;

int main() {
    std::set<uint32_t> chrs, used;
    std::set<std::string> names;
    for (int i = 0; i < kAmbushKinds; ++i) {
        const Foe& f = AmbushKindAt(i).foe;
        CHECK(chrs.insert(f.chr).second && f.name[0] && f.role >= 0 && f.role < kRoles && f.threat >= 1 && f.threat <= 5 && f.hp > 0);
        for (int k = 0; k < kFoes; ++k) if (FoeAt(k).chr == f.chr) CHECK(!std::strcmp(FoeAt(k).name, f.name) && FoeAt(k).role == f.role && FoeAt(k).threat == f.threat && FoeAt(k).hp == f.hp);
    }
    // who belongs to a DLC is marked, or the Bosses tool would refuse a group nobody expected to be missing
    for (int i = 0; i < kAmbushKinds; ++i) CHECK(!N3ChrDlcMask(AmbushKindAt(i).foe.chr) || AmbushKindAt(i).dlc);
    for (int i = 0; i < kFoes; ++i) CHECK(!N3ChrDlcMask(FoeAt(i).chr));
    for (int i = 0; i < kAmbushes; ++i) {
        const Ambush& a = AmbushAt(i);
        const int groups = AmbushGroups(a);
        CHECK(names.insert(a.name).second && a.text[0] && groups >= 2 && groups <= kGroupsMax && AmbushCount(a, -1) <= kAmbushMen);
        for (int g = 0; g < kAmbushTrigs; ++g) CHECK((a.trig[g].trig != kTrigNone) == (g < groups - 1) && (a.trig[g].trig != kTrigTime || a.trig[g].seconds > 0));
        for (const AmbushPart& p : a.part) {
            if (!p.n) continue;
            CHECK(p.group >= 0 && p.group < groups && AmbushKindOf(p.chr) >= 0 && (p.dist >= 500 || (p.dist == 0 && p.group && a.trig[p.group - 1].trig == kTrigAllDead)));
            used.insert(p.chr);
        }
        uint32_t load[kAmbushParts];
        const int n = AmbushLoad(a, load);
        CHECK(n >= 1 && std::set<uint32_t>(load, load + n).size() == (size_t)n && AmbushThreat(a) > 0);
        // played through three ways: they die one by one, nobody is touched for a long time, everybody dies at once
        for (int way = 0; way < 3; ++way) {
            int called = AmbushCount(a, 0), alive = called, next = 1;
            int64_t ms = 0;
            for (int step = 0; step < 2000 && (next < groups || alive > 0); ++step, ms += 500) {
                if (next < groups && AmbushDue(a, next, called, alive, alive == called ? 100 : 0, ms)) {
                    AmbushSpot s[kAliveMax];
                    const int m = AmbushSpots(a, next, s);
                    CHECK(m == AmbushCount(a, next) && m >= 1);
                    called += m; alive += m; ++next; ms = 0;
                    CHECK(alive <= kAliveMax);
                } else if (alive > 0 && (way == 0 ? step % 4 == 3 : way == 1 ? step > 200 && step % 4 == 3 : step % 20 == 19)) alive = way == 2 ? 0 : alive - 1;
            }
            CHECK(next == groups && alive == 0 && called == AmbushCount(a, -1));
        }
    }
    CHECK(used == chrs && AmbushKindOf(1) == -1);
    const Ambush& grudge = AmbushAt(0);  // all dead, never by time
    CHECK(!AmbushDue(grudge, 1, 1, 1, 5, 999999) && AmbushDue(grudge, 1, 1, 0, 0, 0) && !AmbushDue(grudge, 2, 2, 0, 0, 0) && !AmbushDue(grudge, 0, 1, 0, 0, 0) && !AmbushDue(grudge, 1, 0, 0, 0, 0));
    const Ambush& bell = AmbushAt(1);  // half of four, or 15 s
    CHECK(!AmbushDue(bell, 1, 4, 3, 100, 14999) && AmbushDue(bell, 1, 4, 2, 100, 0) && AmbushDue(bell, 1, 4, 4, 100, 15000));
    const Ambush& kings = AmbushAt(2);  // the first one at 35 %
    CHECK(!AmbushDue(kings, 1, 1, 1, 36, 0) && AmbushDue(kings, 1, 1, 1, 35, 0));
    AmbushSpot s[kAliveMax];
    CHECK(AmbushSpots(bell, 0, s) == 4 && s[0].angle == -75 && s[1].angle == -25 && s[3].angle == 75 && s[0].dist == 600);
    std::printf(fails ? "rl_ambush_test: %d of %d FAILED\n" : "rl_ambush_test: OK (%d checks)\n", fails ? fails : checks, checks);
    return fails != 0;
}
