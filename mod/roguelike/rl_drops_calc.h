// rl_drops_calc.h - Roguelike: what the enemies of a full run drop, the part without the game. The game rolls the items itself (its own tables and chances); the run only
// says for which level: the room's, as for everything else it gives. An elite drops twice as often. Money and Amrita stay as they are.
// Tests: tests/rl_driver_calc_test.cpp.
#pragma once
#include <cstdint>
#include <cstddef>
#include "rl_driver_calc.h"

namespace rl {

constexpr int kDropFoes = 96;  // of one room, also those that came again
struct DropFoe { uint32_t handle = 0; bool elite = false; };
struct DropRoom { int code = 0, room = -1, level = 0, n = 0; DropFoe foe[kDropFoes]; };  // level 0 = no room: the game's own drops

inline void DropBegin(DropRoom& d, int code, int room, int level) { d.code = code; d.room = room; d.level = Within(level, 1, kGearTop); d.n = 0; }
inline bool DropSee(DropRoom& d, uint32_t handle, bool elite) {  // kept when he is dead: that is when he drops something. true = new
    if (!handle) return false;
    for (int i = 0; i < d.n; ++i) if (d.foe[i].handle == handle) { const bool turned = d.foe[i].elite != elite; d.foe[i].elite = elite; return turned; }
    if (d.n >= kDropFoes) { for (int i = 1; i < d.n; ++i) d.foe[i - 1] = d.foe[i]; --d.n; }  // full: the oldest goes
    d.foe[d.n].handle = handle; d.foe[d.n++].elite = elite;
    return true;
}
inline const DropFoe* DropOf(const DropRoom& d, uint32_t handle) {
    if (d.level > 0 && handle) for (int i = 0; i < d.n; ++i) if (d.foe[i].handle == handle) return &d.foe[i];
    return nullptr;
}

// What the game's roll of an enemy's items goes by, filled in from the mission just before it.
struct DropRules {
    float money;      // x
    float chance;     // +04 x, for every line of the table
    uint8_t flags[8];
    int32_t rank;     // +10 the mission's level: how good the pieces are
    int32_t level;    // +14 the level of the pieces; the game itself varies it by a few and keeps it under its own limit
};
static_assert(offsetof(DropRules, chance) == 0x04 && offsetof(DropRules, rank) == 0x10 && offsetof(DropRules, level) == 0x14, "as the game has it");
inline bool DropFit(DropRules& r, int level, bool elite) {  // false = that does not look like the rules: left alone
    if (!(r.chance >= 0.f && r.chance < 1000.f) || r.rank < 0 || r.rank > 1000 || r.level < 0 || r.level > 1000 || level < 1) return false;
    r.rank = r.level = Within(level, 1, kGearTop);
    if (elite) r.chance *= 2.f;
    return true;
}

// The gear an enemy of the human kind wears falls with the level it has on him, whatever the rules say: the game only holds it down to the highest level of its difficulty (150 in
// the first one). So what fell is looked at once more. A record of the game's: id +0, level +6 and the one it was made with +8, plus
// +A, flags +18 (that bit = a thing without a level), rarity +30.
constexpr uint32_t kDropRec = 0xE8, kDropsMost = 64, kNoLevel = 0x200000;
struct DropList { uint64_t from, to, end; };  // what the roll adds to
inline int DropCount(const DropList& l) {  // -1 = that is not such a list
    if (!l.from) return l.to || l.end ? -1 : 0;
    if (l.to < l.from || l.end < l.to || (l.to - l.from) % kDropRec || (l.to - l.from) / kDropRec > kDropsMost) return -1;
    return (int)((l.to - l.from) / kDropRec);
}
inline uint16_t Rec16(const uint8_t* r, int at) { return (uint16_t)(r[at] | r[at + 1] << 8); }
inline int TooHigh(const uint8_t* r, int level) {  // its level when that is above the room's, else 0
    uint32_t flags = 0; for (int i = 3; i >= 0; --i) flags = flags << 8 | r[0x18 + i];
    const int a = Rec16(r, 6), b = Rec16(r, 8), top = a > b ? a : b;
    return level > 0 && Rec16(r, 0) && !(flags & kNoLevel) && top <= 1000 && top > level + kLootOver ? top : 0;
}
}  // namespace rl
