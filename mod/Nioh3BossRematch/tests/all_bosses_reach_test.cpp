// all_bosses_reach_test.cpp - human 2026-12-21 every boss without a mission route has a way in (Boss tab X rows
// with a 'reach' from tools/re/boss_reach.py). Parses the shipped catalogue with the add-on's own parser and checks the rows, then the
// fail-closed DLC rule of those trips.
#include "../../boss_rematch/rematch_core.h"
#include <cstdio>
#include <fstream>
#include <sstream>

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "Nioh3BossRematch_bosses.tsv";
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    std::vector<rcore::Row> rows;
    CHECK(rcore::ParseCatalogue(ss.str(), rows, 512) > 0);
    int field = 0, summon = 0, depths = 0, grey = 0, routed = 0;
    for (const rcore::Row& r : rows) {
        if (r.route != rcore::kX) { CHECK(!r.OpenWorld()); ++routed; continue; }
        CHECK(r.reason[0]);  // every X row keeps a reason (harness rule)
        CHECK(r.fightStart == 0);
        if (!r.reach) { ++grey; CHECK(!r.OpenWorld()); continue; }
        CHECK(r.summonChr != 0);
        CHECK(r.OpenWorld());
        if (r.reach == 1) { ++field; CHECK(r.storyMission != 0 && r.storyMission <= 0xFFFF); }
        if (r.reach == 2) ++summon;
        if (r.reach == 3) { ++depths; CHECK(rcore::ReachDlcNeed(r, -1) == 3); }
    }
    printf("catalogue: %d routed rows, X rows: %d field, %d summon, %d depths, %d greyed\n", routed, field, summon, depths, grey);
    CHECK(field >= 50 && summon >= 5 && depths >= 4);
    CHECK(grey <= 3);
    // the four Depths-only Floor Bosses
    for (const char* n : {"Deathblade Demon", "Boarhead Demon", "Feathered Demon", "Shuten Doji"}) {
        bool hit = false;
        for (const rcore::Row& r : rows) hit |= r.reach == 3 && !strcmp(r.name, n);
        CHECK(hit);
    }
    // fail-closed DLC rule
    rcore::Row r;
    r.route = rcore::kX; r.reach = 1; r.summonChr = 5; snprintf(r.region, sizeof r.region, "Sengoku"); r.storyMission = 0x14B9;
    CHECK(rcore::ReachDlcRefusal(r, 2, -1, -1) == nullptr);   // base game: no DLC needed even when ownership is unknown
    CHECK(rcore::ReachDlcRefusal(r, -1, 1, 1) != nullptr);    // era unreadable: refused
    CHECK(rcore::ReachDlcRefusal(r, 9, 1, -1) != nullptr);    // DLC2 region mission, ownership unknown: refused
    CHECK(rcore::ReachDlcRefusal(r, 9, 1, 1) == nullptr);
    CHECK(rcore::ReachDlcRefusal(r, 8, 0, 1) != nullptr);
    snprintf(r.region, sizeof r.region, "Shimabara DLC"); r.storyMission = 0x19EA;  // DLC2 boss standing in a DLC1 mission: both
    CHECK(rcore::ReachDlcNeed(r, 8) == 3);
    CHECK(rcore::ReachDlcRefusal(r, 8, 1, 0) != nullptr);
    r.reach = 2; r.storyMission = 0; snprintf(r.region, sizeof r.region, "Keian DLC");
    CHECK(rcore::ReachDlcRefusal(r, -1, -1, 1) != nullptr);  // summon-only DLC1 boss, DLC1 unknown: refused
    CHECK(rcore::ReachDlcRefusal(r, -1, 1, 0) == nullptr);
    printf("%s: %d checks, %d failed\n", g_fail ? "FAIL" : "PASS", g_n, g_fail);
    return g_fail ? 1 : 0;
}
