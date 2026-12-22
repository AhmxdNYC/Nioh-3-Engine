// fresh_mission_calc.h - Fight again directly: where the running mission keeps its own flags in this game version, read from the game's
// own reset function (site fn:MissionFlagsFresh). The game does this reset only when a mission is left; a reload of the same mission keeps
// 'boss beaten', so the fight would not start again. Test: Nioh3BossRematch/tests/fresh_mission_test.cpp, and on the game dumps
// tests/test_older_build_sites.py.
//   game 2.02    only three counters and the flag row                                             (+48h +68h +88h, row +130h)
//   game 3.00.x  the same first, then the fields of the Shura battlefield mode, which are left alone here (+204h +224h +244h, row +2F0h)
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

constexpr uint32_t kFreshRowSize = 0x400;  // one byte per flag, FFh = never set
constexpr size_t kFreshCodeSize = 68;      // code bytes FreshLayoutOf reads

struct FreshLayout {
    uint32_t counter[3] = {};  // dwords, set to 0
    uint32_t row = 0;          // kFreshRowSize bytes, set to FFh; 0 = not known, nothing may be written
};

inline bool FreshLayoutOf(const uint8_t* code, FreshLayout& out) {
    const auto is = [&](size_t at, std::initializer_list<uint8_t> b) { return !memcmp(code + at, b.begin(), b.size()); };
    const auto u32 = [&](size_t at) { uint32_t v; memcpy(&v, code + at, 4); return v; };
    FreshLayout l;
    size_t end = 0;
    if (is(24, {0x41, 0xB8, 0, 4, 0, 0, 0x89, 0xB8}) && is(40, {0x89, 0xB8}) && is(50, {0x89, 0xB8}) && is(60, {0x48, 0x81, 0xC1})) {
        l.counter[0] = u32(32), l.counter[1] = u32(42), l.counter[2] = u32(52), l.row = u32(63), end = 67;
    } else if (is(6, {0x41, 0xB8, 0, 4, 0, 0, 0x89, 0x50}) && is(19, {0x89, 0x50}) && is(26, {0x89, 0x90}) && is(41, {0x48, 0x81, 0xC1})) {
        l.counter[0] = code[14], l.counter[1] = code[21], l.counter[2] = u32(28), l.row = u32(44), end = 48;
    } else {
        return false;
    }
    if (code[end] != 0xE8 && code[end] != 0xE9) return false;  // the fill of the row
    // the three counters are 20h apart in every version, below the row and above the mission id (+28h)
    if (l.counter[0] < 0x2C || l.counter[1] != l.counter[0] + 0x20 || l.counter[2] != l.counter[1] + 0x20) return false;
    if (l.row < l.counter[2] + 4 || l.row > 0x1000) return false;
    out = l;
    return true;
}

// put(offset in the mission state, bytes, n) -> written; stops at the first failure
template <class Put>
bool FreshReset(const FreshLayout& l, Put put) {
    if (!l.row) return false;
    const uint32_t zero = 0;
    for (const uint32_t c : l.counter)
        if (!put(c, &zero, sizeof zero)) return false;
    uint8_t row[kFreshRowSize];
    memset(row, 0xFF, sizeof row);
    return put(l.row, row, sizeof row);
}
