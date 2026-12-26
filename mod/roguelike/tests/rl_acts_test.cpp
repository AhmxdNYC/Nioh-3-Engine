// rl_acts_test.cpp - Roguelike: the maps and arenas of a run (rl_acts_calc.h) for many codes, and with a boss catalogue (argv 1) its table against
// that one. This module's build runs it without; mod/tests/contracts/run_contract_tests.py gives it the shipped one.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "../rl_acts_calc.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;

static void Plans() {
    std::set<int> firsts, seen;
    int bigs = 0, wides = 0, tight = 0;  // tight: the later acts in Edo have too few arenas to keep a wide one for the end
    for (int code = 1; code <= 3000; ++code) for (uint32_t maps : {kMapsAll, kMapsBase}) {
        int last = -1; std::set<int> round; int n = maps == kMapsAll ? 4 : 3;
        for (int act = 0; act < 12; ++act) {
            const int map = MapOf(code, act, maps);
            CHECK(map != last && (maps >> map & 1)); last = map;
            if (act % n == 0) round.clear();
            CHECK(round.insert(map).second);
            std::set<int> here; const int steps = PlaceOf(LoopStart(act)).steps;
            for (int s = 0; s < steps; ++s) {
                const int room = LoopStart(act) + s, a = ArenaOf(code, room, maps);
                CHECK(ArenaAt(a).map == map && here.insert(a).second);  // on the act's map, none twice
                CHECK(ArenaAt(a).fit & (TypeOf(code, room) == kBoss || MidRoom(code, room) ? kFitBoss : kFitGroup)); if (MidRoom(code, room)) CHECK(ArenaAt(a).fit & kFitBoss);
                if (TypeOf(code, room) == kBoss) { const BossPlan b = BossOf(code, act); if (BossAt(b.boss).big || b.mate >= 0) { ++bigs; tight += map == kMapEdo && steps == kLong; wides += (ArenaAt(a).fit & kFitWide) != 0; } }
                CHECK(a == ArenaOf(code, room, maps)); seen.insert(a);
            }
        }
        const int first = ArenaOf(code, 0, maps); CHECK(ScrollOf(first) >= 0 && ScrollOf(first) < 20); firsts.insert(first);
    }
    CHECK(bigs > 10000 && wides >= bigs - tight && tight * 4 < bigs);
    int wide = 0; for (int i = 0; i < kArenas; ++i) if (ArenaAt(i).fit & kFitWide) { ++wide; CHECK(ArenaAt(i).fit & kFitGroup); }
    CHECK(wide == 14);
    CHECK(firsts.size() == 17 && seen.size() == (size_t)kArenas - 2);  // every one of them is used, but
    for (int a : seen) CHECK(std::strcmp(ArenaAt(a).id, "RDC12") && std::strcmp(ArenaAt(a).id, "RD617"));  // these two, whose buildings do not appear
    CHECK(MapOf(1, 0, 0) != kMapEdo && ArenaOf(1, 2000000, kMapsAll) >= 0);
}
static void Table(const char* path) {
    std::ifstream f(path); std::string l; std::vector<std::string> head; std::map<std::string, std::vector<std::string>> rows;
    CHECK(f.good());
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.empty() || l[0] == '#') continue;
        std::vector<std::string> c; std::stringstream s(l); std::string t; while (std::getline(s, t, '\t')) c.push_back(t);
        if (head.empty()) head = c; else rows[c[0]] = c;
    }
    const auto col = [&](const std::vector<std::string>& r, const char* n) { for (size_t i = 0; i < head.size() && i < r.size(); ++i) if (head[i] == n) return r[i]; return std::string(); };
    struct At { float x, z; int map; }; std::vector<At> all; std::set<std::string> ids, names;
    for (int i = 0; i < kArenas; ++i) {
        const ArenaRow& a = ArenaAt(i); CHECK(ids.insert(a.id).second && names.insert(a.name).second && std::strlen(a.name) < 48);
        if (!rows.count(a.id)) { std::printf("%s is not in the catalogue\n", a.id); CHECK(false); continue; }
        const auto& r = rows[a.id]; CHECK(std::strtol(col(r, "region_byte").c_str(), nullptr, 0) == MapAt(a.map).world);
        At p{0, 0, a.map}; float y = 0;
        if (ScrollOf(i) >= 0) { CHECK(std::atoi(col(r, "emaki_index").c_str()) == ScrollOf(i)); p.x = (float)std::atof(col(r, "warp_x").c_str()); p.z = (float)std::atof(col(r, "warp_z").c_str()); }
        else { std::stringstream b(col(r, "boss_pos")); char c = 0, e = 0; b >> p.x >> c >> y >> e >> p.z; CHECK(!b.fail() && c == '_' && e == '_'); }
        CHECK(p.x > 0 && p.z > 0);
        for (const At& o : all) if (o.map == p.map) { const float d = std::hypot(o.x - p.x, o.z - p.z); if (d < 4000.f) std::printf("%s is only %.0f cm from another one\n", a.id, d); CHECK(d >= 4000.f); }  // another arena, not the same one again
        all.push_back(p);
    }
}
int main(int argc, char** argv) {
    Plans(); if (argc > 1) { Table(argv[1]); std::printf("with the catalogue\n"); }
    std::printf("rl_acts: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
