// rl_meta_calc.h - Roguelike: what stays between runs. A run without help earns Embers, five milestones pay extra once, and Embers buy six upgrades for the
// next new characters. They give more to choose from and another start, hardly any strength (tests/rl_sim_meta.h): the runs stay hard. They can be switched off and given back. The files: rl_meta.h.
// Pure, no game access, no allocation. Tests: tests/rl_meta_test.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace rl {

enum MetaId : int { kMetaFlask = 0, kMetaRerolls, kMetaSpirit, kMetaStats, kMetaTraits, kMetaPouch, kMetaCount };
enum MetaMile : int { kMileAct1 = 0, kMileAct2, kMileAct3, kMileDemon, kMileNightmare, kMileCount };
constexpr int kMetaMaxRank = 3;

struct MetaDef { const char* key; const char* name; const char* text; int steps; int cost[kMetaMaxRank]; };
inline const MetaDef& MetaAt(int id) {
    static const MetaDef k[kMetaCount] = {
        {"flask", "One more Elixir", "A new character starts with one more Elixir.", 1, {60}},
        {"rerolls", "New Rewards free once", "New Rewards in the shop is free once in a run.", 1, {60}},
        {"spirit", "Spirit and Amrita at the start", "The run starts with 10% / 20% / 30% of the Spirit and Amrita gauge filled.", 3, {20, 35, 55}},
        {"stats", "Higher main stats", "Your class's two main stats start 1 / 2 / 3 points higher.", 3, {30, 50, 80}},
        {"traits", "More gear with a bonus", "In normal rooms the gear you find has a bonus more often: 5% / 10% / 15% on top.", 3, {25, 45, 70}},
        {"pouch", "Second accessory or soul core", "A new character starts with a second accessory. With step 2 you can choose a soul core instead. The run code decides which one it is.", 2, {60, 90}},
    };
    return k[id >= 0 && id < kMetaCount ? id : 0];
}

struct MileDef { const char* key; const char* name; const char* text; int bonus; };
inline const MileDef& MileAt(int id) {
    static const MileDef k[kMileCount] = {
        {"act1", "Act 1 Victor", "Beat one act boss in a run", 50},
        {"act2", "Act 2 Victor", "Beat two act bosses in a run", 120},
        {"act3", "Act 3 Victor", "Beat three act bosses in a run", 250},
        {"demon", "Demon Slayer", "Beat an act boss on Demon or Nightmare", 200},
        {"nightmare", "Nightmare Conqueror", "Beat an act boss on Nightmare", 400},
    };
    return k[id >= 0 && id < kMileCount ? id : 0];
}

struct Meta {
    int64_t embers = 0;   // spendable Embers
    int64_t earned = 0;   // lifetime Embers earned
    int rank[kMetaCount] = {};
    uint32_t miles = 0;   // bitmask of MetaMile
    int runs = 0;         // unassisted runs recorded
};

enum PouchIs : int { kPouchNone = 0, kPouchAccessory, kPouchCore };
struct MetaBonus {
    int elixirs = 0;
    int freeRerolls = 0;
    int startSpiritPct = 0;
    int bonusStat = 0;
    int traitBonusPct = 0;
    int pouch = 0;  // PouchIs
    bool Any() const { return elixirs || freeRerolls || startSpiritPct || bonusStat || traitBonusPct || pouch; }
};

inline int ClampRank(int r) { return r < 0 ? 0 : r > kMetaMaxRank ? kMetaMaxRank : r; }
inline int RankOf(const Meta& m, int id) { const int r = ClampRank(m.rank[id]); return r < MetaAt(id).steps ? r : MetaAt(id).steps; }

inline MetaBonus MetaBonusOf(const Meta& m, bool enabled, int keepsake = 0) {  // keepsake: which of the kinds he has bought, 0 = the first
    MetaBonus b;
    if (!enabled) return b;
    b.elixirs = RankOf(m, kMetaFlask);
    b.freeRerolls = RankOf(m, kMetaRerolls);
    b.startSpiritPct = RankOf(m, kMetaSpirit) * 10;
    b.bonusStat = RankOf(m, kMetaStats);
    b.traitBonusPct = RankOf(m, kMetaTraits) * 5;
    { const int r = RankOf(m, kMetaPouch); b.pouch = !r ? (int)kPouchNone : keepsake < 0 ? 1 : keepsake < r ? keepsake + 1 : r; }
    return b;
}

inline int MetaCost(int id, int curRank) {
    if (id < 0 || id >= kMetaCount || curRank < 0 || curRank >= MetaAt(id).steps) return 0;
    return MetaAt(id).cost[curRank];
}

inline int64_t MetaSpent(const Meta& m) {
    int64_t s = 0;
    for (int i = 0; i < kMetaCount; ++i)
        for (int r = 0; r < RankOf(m, i); ++r) s += MetaAt(i).cost[r];
    return s;
}

inline bool MetaBuy(Meta& m, int id) {
    if (id < 0 || id >= kMetaCount) return false;
    const int rk = RankOf(m, id);
    const int c = MetaCost(id, rk);
    if (!c || m.embers < c) return false;
    m.embers -= c;
    m.rank[id] = rk + 1;
    return true;
}

inline int64_t MetaRefund(Meta& m) {
    const int64_t s = MetaSpent(m);
    m.embers += s;
    for (int i = 0; i < kMetaCount; ++i) m.rank[i] = 0;
    return s;
}

inline int64_t MetaRunAward(int rooms, int bosses, int tier, bool assisted) {
    if (assisted || (rooms <= 0 && bosses <= 0)) return 0;
    static const int kTierMult[4] = {100, 135, 175, 225};
    const int t = tier < 0 ? 0 : tier > 3 ? 3 : tier;
    const int64_t raw = ((int64_t)rooms * 4 + (int64_t)bosses * 25) * kTierMult[t] / 100;
    return raw < 5 ? 5 : raw;
}

inline uint32_t MetaMilestonesHit(int bosses, int tier, bool assisted) {
    if (assisted || bosses <= 0) return 0;
    uint32_t bits = 0;
    if (bosses >= 1) bits |= 1u << kMileAct1;
    if (bosses >= 2) bits |= 1u << kMileAct2;
    if (bosses >= 3) bits |= 1u << kMileAct3;
    if (tier >= 2 && bosses >= 1) bits |= 1u << kMileDemon;
    if (tier >= 3 && bosses >= 1) bits |= 1u << kMileNightmare;
    return bits;
}

inline int64_t MetaApplyRun(Meta& m, int rooms, int bosses, int tier, bool assisted, uint32_t* newMiles = nullptr) {
    if (newMiles) *newMiles = 0;
    if (assisted) return 0;
    int64_t gain = MetaRunAward(rooms, bosses, tier, false);
    const uint32_t hit = MetaMilestonesHit(bosses, tier, false);
    const uint32_t fresh = hit & ~m.miles;
    for (int i = 0; i < kMileCount; ++i) if (fresh & (1u << i)) gain += MileAt(i).bonus;
    m.miles |= fresh;
    m.embers += gain;
    m.earned += gain;
    if (rooms > 0 || bosses > 0) ++m.runs;
    if (newMiles) *newMiles = fresh;
    return gain;
}

// the file: a name and a number in each line, "end" last, so that a file that was cut off can be told
constexpr int kMetaPrices = 2;  // the list of steps and prices a file was written with
struct MetaFile { Meta m; int prices = 1; bool embers = false, end = false; bool Whole() const { return embers && end; } };
inline bool MetaLine(const char* line, MetaFile* f) {
    char k[16] = {}; int n = 0; Meta& m = f->m;
    while (n < 15 && ((line[n] >= 'a' && line[n] <= 'z') || (line[n] >= '0' && line[n] <= '9'))) { k[n] = line[n]; ++n; }
    const char* p = line + n;
    if (!n || (*p != ' ' && *p != '\t')) return false;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p < '0' || *p > '9') return false;
    long long v = 0;
    for (; *p >= '0' && *p <= '9'; ++p) { v = v * 10 + (*p - '0'); if (v > 1000000000000ll) return false; }
    for (; *p; ++p) if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') return false;
    const auto is = [&](const char* n) { return !std::strcmp(k, n); };
    if (is("embers")) { m.embers = v; f->embers = true; return true; }
    if (is("earned")) { m.earned = v; return true; }
    if (is("miles")) { m.miles = (uint32_t)(v & ((1 << kMileCount) - 1)); return true; }
    if (is("runs")) { m.runs = (int)(v > 1000000000 ? 1000000000 : v); return true; }
    if (is("prices")) { f->prices = (int)(v > 1000 ? 1000 : v); return true; }
    if (is("end")) { f->end = true; return true; }
    for (int i = 0; i < kMetaCount; ++i) if (is(MetaAt(i).key)) { m.rank[i] = (int)(v > kMetaMaxRank ? kMetaMaxRank : v); return true; }
    return false;
}
// A file from the first, stronger list: every upgrade is given back for what it cost then, and he buys again. Returns the Embers.
inline int64_t MetaRenew(MetaFile& f) {
    static const int was[kMetaCount][kMetaMaxRank] = {{30, 60, 110}, {40, 80, 140}, {35, 70, 120}, {45, 90, 160}, {40, 80, 140}, {60, 110, 180}};
    if (f.prices >= kMetaPrices) return 0;
    int64_t back = 0; for (int i = 0; i < kMetaCount; ++i) { for (int r = 0; r < ClampRank(f.m.rank[i]); ++r) back += was[i][r]; f.m.rank[i] = 0; }
    f.m.embers += back; f.prices = kMetaPrices; return back;
}
inline int MetaFormat(const Meta& m, char* out, int cap) {
    int n = std::snprintf(out, (size_t)cap, "# Nioh 3 Roguelike: Embers, milestones and upgrades\nprices\t%d\nembers\t%lld\nearned\t%lld\nmiles\t%u\nruns\t%d\n",
                          kMetaPrices, (long long)m.embers, (long long)m.earned, m.miles, m.runs);
    for (int i = 0; i < kMetaCount && n > 0 && n < cap; ++i) n += std::snprintf(out + n, (size_t)(cap - n), "%s\t%d\n", MetaAt(i).key, RankOf(m, i));
    if (n > 0 && n < cap) n += std::snprintf(out + n, (size_t)(cap - n), "end\t1\n");
    return n;
}

}  // namespace rl
