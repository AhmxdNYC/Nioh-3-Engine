// bossrush_acts_calc.h - a run of bosses with cards (Roguelike's boss run): another arena for each boss. kActBosses bosses are one act on one map, each of them in
// another arena there, then comes another map. Everything follows from the run code and the arenas that can be reached, so the same code is the same way.
// Pure, no game access. Tests: common/tests/boss_run_acts_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include "bossrush_arena_calc.h"
#include "../run_cards_calc.h"

namespace brush {
constexpr int kActBosses = 4;
constexpr float kArenasApart = 4000.f;     // cm: two bosses of the game often share a place; that is one arena
constexpr float kArenaNarrow = 1000.f;     // cm: a room this narrow is no place for a big boss
inline const float* ArenaPoint(const rcore::Row& r) { return r.bossOk ? r.boss : r.arenaOk ? r.arena : nullptr; }
inline bool ArenaRoomy(const rcore::Row& r) { return !(r.boxOk && !std::strncmp(r.arenaSrc, "boss_area_box", 13) && std::min(r.box[4], r.box[6]) < kArenaNarrow); }
// Two places in Edo where the buildings did not appear in the real game, only the bare rough ground (12-25): no run goes there. Yagyu Jubei's is the toad's place
inline bool ArenaBare(const rcore::Row& r) { for (const char* id : {"RDC12", "RFB96", "RD617"}) if (!std::strcmp(r.id, id)) return true; return false; }
inline bool ArenaShared(const rcore::Row& a, const rcore::Row& b) {
    const float *p = ArenaPoint(a), *q = ArenaPoint(b);
    return a.world == b.world && (!p || !q || (std::hypot(p[0] - q[0], p[2] - q[2]) < kArenasApart && std::fabs(p[1] - q[1]) < kArenaHeightCm));
}
inline void ActMix(std::vector<int>& v, uint32_t seed) { for (size_t i = v.size(); i > 1; --i) { seed = n3run::PickHash(seed, (uint32_t)i); std::swap(v[i - 1], v[seed % i]); } }
// open: the rows whose arena can be reached. bosses: the run's bosses, as rows. Out: the arena row of each boss; empty = there is no such way, the run stays in one arena
inline std::vector<int> ActPlan(const std::vector<rcore::Row>& rows, const std::vector<int>& open, const std::vector<int>& bosses, uint32_t code) {
    std::vector<int> maps, plan;
    const auto on = [&](int world) {  // the arenas of a map, each place once
        std::vector<int> v;
        for (int i : open) {
            const rcore::Row& r = rows[(size_t)i];
            if (r.world != world || !ArenaPoint(r) || !ArenaRoomy(r) || ArenaBare(r)) continue;
            bool again = false; for (int k : v) again = again || ArenaShared(r, rows[(size_t)k]);
            if (!again) v.push_back(i);
        }
        return v;
    };
    for (int i : open) { const int w = rows[(size_t)i].world; if (w > 0 && std::find(maps.begin(), maps.end(), w) == maps.end() && (int)on(w).size() > kActBosses) maps.push_back(w); }  // one to spare: the boss's own is left out
    std::sort(maps.begin(), maps.end());
    std::vector<int> bag;
    int last = -1;
    for (size_t at = 0; !maps.empty() && at < bosses.size(); at += kActBosses) {
        const uint32_t act = (uint32_t)at / kActBosses;
        if (bag.empty()) { bag = maps; ActMix(bag, n3run::PickHash(code, 7000 + act)); if (bag.size() > 1 && bag.back() == last) std::swap(bag.front(), bag.back()); }
        last = bag.back(); bag.pop_back();
        std::vector<int> v = on(last); ActMix(v, n3run::PickHash(code, 8000 + act));
        for (size_t i = at; i < bosses.size() && i < at + kActBosses; ++i) {
            size_t k = 0; while (k + 1 < v.size() && v[k] == bosses[i]) ++k;  // in his own arena he would come with a mission of his own
            plan.push_back(v[k]); v.erase(v.begin() + (long)k);
        }
    }
    return plan;
}
}  // namespace brush
