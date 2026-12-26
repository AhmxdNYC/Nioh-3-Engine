// boss_run_acts_test.cpp - a run of bosses in changing arenas (boss_run/bossrush_acts_calc.h) on a boss catalogue (argv 1; the shipped one:
// mod/tests/contracts/run_contract_tests.py), without one on rows made up here.
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include "../boss_run/bossrush_acts_calc.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
int main(int argc, char** argv) {
    std::vector<rcore::Row> rows;
    if (argc > 1) { std::stringstream t; { std::ifstream f(argv[1], std::ios::binary); t << f.rdbuf(); } CHECK(rcore::ParseCatalogue(t.str(), rows) > 0); std::printf("with the catalogue\n"); }
    static const int kWorlds[5] = {0x96, 0xB1, 0xE0, 0x35, 0xEA};
    if (argc <= 1) for (int i = 0; i < 60; ++i) {  // five maps, twelve bosses each, two of them always at one place; one room is narrow; a small sixth map
        rcore::Row r; const int w = i % 5; snprintf(r.id, sizeof r.id, "R%04X", i + 1); snprintf(r.name, sizeof r.name, "Boss %d", i); snprintf(r.region, sizeof r.region, "Map %d", w);
        r.route = rcore::kR; r.missionId = (uint16_t)(100 + i); r.fightStart = 1; r.world = i > 57 ? 0x59 : kWorlds[w];
        r.bossOk = true; r.boss[0] = 100000.f + 9000.f * (float)(i / 10); r.boss[1] = 5000.f; r.boss[2] = 100000.f + (float)(i % 10) * 10.f;
        if (i == 7) { r.boxOk = true; r.box[4] = 400.f; r.box[5] = 300.f; r.box[6] = 2000.f; snprintf(r.arenaSrc, sizeof r.arenaSrc, "boss_area_box_1"); }
        rows.push_back(r);
    }
    std::vector<int> all, open, bosses;
    for (int i : ArenaPickOrder(rows)) { all.push_back(i); if (rows[(size_t)i].world != 0x35 && rows[(size_t)i].world != 0xEA) open.push_back(i); }
    for (int n = 0; n < 30; ++n) bosses.push_back(all[(size_t)(n * 7) % all.size()]);
    std::set<int> worlds, firsts;
    for (uint32_t code = 1; code <= 1500; ++code) for (const auto* can : {&all, &open}) {
        const std::vector<int> p = ActPlan(rows, *can, bosses, code);
        CHECK(p.size() == bosses.size() && p == ActPlan(rows, *can, bosses, code));
        if (p.size() != bosses.size()) continue;
        firsts.insert(p[0]);
        for (size_t i = 0; i < p.size(); ++i) {
            const rcore::Row& r = rows[(size_t)p[i]]; worlds.insert(r.world);
            CHECK(p[i] != bosses[i] && ArenaPoint(r) && ArenaRoomy(r) && !ArenaBare(r) && std::find(can->begin(), can->end(), p[i]) != can->end());
            const size_t act = i / kActBosses * kActBosses;
            CHECK(r.world == rows[(size_t)p[act]].world);
            for (size_t k = act; k < i; ++k) CHECK(!ArenaShared(r, rows[(size_t)p[k]]));   // another arena each time
            if (i == act && act) CHECK(r.world != rows[(size_t)p[act - 1]].world);           // another map each act
        }
    }
    CHECK(worlds.count(0x96) && worlds.count(0xB1) && worlds.count(0xE0) && worlds.count(0x35) && worlds.count(0xEA) && firsts.size() > 20);
    std::printf("maps:"); for (int w : worlds) std::printf(" %02X", w); std::printf("\n");
    int bare = 0; for (int i : all) bare += ArenaBare(rows[(size_t)i]); CHECK(bare == 3 || argc < 2);
    int narrow = 0; for (int i : all) narrow += !ArenaRoomy(rows[(size_t)i]); CHECK(narrow >= 1 && narrow < 5);
    CHECK(ActPlan(rows, {}, bosses, 1).empty() && ActPlan(rows, {all[0], all[1]}, bosses, 1).empty() && ActPlan(rows, all, {}, 1).empty());
    std::printf("boss_run_acts: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
