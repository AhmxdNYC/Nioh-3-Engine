// depths_calc.h - 'Depths: all floor bosses', the pure part (Nioh3Carnage.dll; no Windows, no game calls). Test: tests/depths_calc_test.cpp.
// Original feature: Zack7214 (public v2.0.28, there in Boss Rematch); the research, the pool and the name list below are his.
//
// The game: a Depths floor (21-100, floor row +0x2A == 2) copies ONE floor 1-20 as its template, picked from the run's seed, and its
// Floor Boss is that template's boss key (floor row +0x24) -> spawn table row (DataDb+0xB10, 0x1C per row). So a Depths Floor Boss is
// always one of the 14 bosses of floors 1-20. BossInfo fills it into 12 bytes: {u32 char = row+4, u32 row+8, u8 arena stage,
// u8 row+0x13 & 1}, for the run and again for the gate / the name.
// Here: on a Depths floor a boss of the WIDE pool goes in instead, every spawn row the game's own Depths Commander pick accepts (class
// 6 or 7 at +0x16, bit 4 of +0x12), Deathblade Demon included (the game leaves him out only because he is a Floor Boss): 55 rows = 50
// bosses on 3.00.02. Every boss is equally likely, then one of its rows. The pick depends on the seed alone, so every place that asks
// gets the same boss. The arena stage stays the game's: no pool row is barred from an arena a floor boss may use (+0x18).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace carn {

constexpr uint32_t kSpawnRow = 0x1C;
constexpr int kMaxPool = 160;

inline bool PoolRow(const uint8_t* r) { return (r[0x16] == 6 || r[0x16] == 7) && (r[0x12] & 4); }
inline uint32_t RowChar(const uint8_t* r) { uint32_t v; memcpy(&v, r + 4, 4); return v; }
inline uint16_t RowKey(const uint8_t* r) { uint16_t v; memcpy(&v, r + 0x10, 2); return v; }

// spawn key -> name (3.00.02's own tables, English text). For grouping (one boss = one name), the toast and the log; a key that is not
// here (a later game update) counts as a boss of its own.
struct BossName { uint16_t key; const char* name; };
inline const BossName kBossNames[] = {
    {0xD6F4, "Takeda Shingen"}, {0x5F31, "Yamagata Masakage"}, {0x15EE, "Kajiwara Kagetoki"}, {0x3A8C, "Takasugi Shinsaku"},
    {0xF7B1, "Okita Soji"}, {0xC541, "Tokugawa Kunimatsu"}, {0xDE80, "Hiruko"}, {0x61BD, "Yagyu Jubei"},
    {0xE312, "Honda Tadakatsu"}, {0x6D0C, "Jakotsu-baba"}, {0x0FD3, "Baba Nobuharu"}, {0xD84C, "Yamagata Masakage"},
    {0xDB81, "Takeda Shingen"}, {0x567D, "Great Tengu"}, {0xB7E0, "Minamoto no Yoritomo"}, {0x7BAA, "Otoroshi"},
    {0xB3DA, "Ibaraki Doji"}, {0x8AE9, "Nuribotoke"}, {0x2F6B, "Tokugawa Yoshinobu"}, {0xFA92, "Hiruko"},
    {0x4E58, "Hiruko"}, {0xA7FC, "Demon of Pride"}, {0xDB18, "Demon of Envy"}, {0xCB19, "Demon of Obsession"},
    {0xD90D, "Kusanagi"}, {0xAD69, "Yui Shosetsu"}, {0x89DB, "Kanai Hanbei"}, {0x2C96, "Mezuki"},
    {0x2BD7, "Gozuki"}, {0xA8BB, "Kamaitachi"}, {0x398F, "Hino-enma"}, {0x1FAC, "Enenra"},
    {0xE6FA, "Ryomen Sukuna"}, {0xB2FF, "Joro-gumo"}, {0xDB8B, "Kasha"}, {0xD239, "Onmoraki"},
    {0x2A44, "Onryoki"}, {0x4AE8, "Giant Toad"}, {0x57A5, "Fabricated Warrior"}, {0x3F08, "Bloodedge Demon"},
    {0xB0FF, "Deathblade Demon"}, {0xA725, "Minamoto no Yoshitsune"}, {0x7F59, "Yatsu-no-Kami"}, {0xB2B8, "Tsuchigumo"},
    {0xD90E, "Boarhead Demon"}, {0xC4F4, "Feathered Demon"}, {0xD88C, "Shuten Doji"}, {0x535E, "Onryoki"},
    {0x8841, "Nue"}, {0x16EC, "Tatarimokke"}, {0x5642, "Rodrigo"}, {0x7EE1, "Yamahime"},
    {0xB5BF, "Amakusa Shiro"}, {0x2691, "Joseph"}, {0xE31A, "Tachibana Muneshige"},
};
inline const char* BossOf(uint16_t key) {
    for (const BossName& n : kBossNames) if (n.key == key) return n.name;
    return nullptr;
}

// Our own mix of the seed (not the game's generator): the same seed always gives the same boss.
inline uint32_t PoolMix(uint32_t x) {
    x ^= 0x5D3B0C17u;
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    return x ^ (x >> 16);
}
struct PoolPick { int row = -1, rows = 0, bosses = 0; };  // row: index in the spawn table, -1 = no pool (the game's boss stays)
inline PoolPick PickBoss(const uint8_t* table, uint32_t n, uint32_t seed) {
    PoolPick p;
    if (!table || n > 4096) return p;
    int idx[kMaxPool], boss[kMaxPool], first[kMaxPool];  // pool row -> table row, its boss; boss -> its first table row
    const auto same = [&](const uint8_t* a, const uint8_t* b) {
        const char *x = BossOf(RowKey(a)), *y = BossOf(RowKey(b));
        return x && y ? !strcmp(x, y) : !x && !y && RowChar(a) == RowChar(b);
    };
    for (uint32_t i = 0; i < n && p.rows < kMaxPool; ++i) {
        const uint8_t* r = table + (size_t)i * kSpawnRow;
        if (!PoolRow(r) || !RowChar(r)) continue;
        int b = 0;
        while (b < p.bosses && !same(table + (size_t)first[b] * kSpawnRow, r)) ++b;
        if (b == p.bosses) first[p.bosses++] = (int)i;
        idx[p.rows] = (int)i;
        boss[p.rows++] = b;
    }
    if (!p.bosses) return p;
    const int want = (int)(PoolMix(seed) % (uint32_t)p.bosses);
    int own = 0;
    for (int k = 0; k < p.rows; ++k) own += boss[k] == want;
    int nth = (int)(PoolMix(seed ^ 0xA5A5A5A5u) % (uint32_t)own);
    for (int k = 0; k < p.rows; ++k) if (boss[k] == want && nth-- == 0) { p.row = idx[k]; break; }
    return p;
}
// The game's Floor Boss struct from a spawn row, as BossInfo fills it; the arena stage (+8) stays.
inline void FillBoss(uint8_t* out, const uint8_t* row) {
    memcpy(out, row + 4, 8);
    out[9] = row[0x13] & 1;
}
// Every call (E8) in code[0..n) (mapped at `at`) that goes to fn. Returns how many; the first cap addresses in out.
inline int CallersOf(const uint8_t* code, size_t n, uintptr_t at, uintptr_t fn, uintptr_t* out, int cap, int have = 0) {
    for (size_t i = 0; i + 5 <= n; ++i) {
        if (code[i] != 0xE8) continue;
        int32_t rel;
        memcpy(&rel, code + i + 1, 4);
        if (at + i + 5 + (intptr_t)rel != fn) continue;
        if (have < cap) out[have] = at + i;
        ++have;
    }
    return have;
}
// May the boss be swapped: a Depths floor (kind 2), the row on, the mod on, both DLCs confirmed, and surely not online / co-op (the other
// player's game would build the game's own boss).
inline bool SwapOk(uint32_t kind, bool on, bool modOn, bool bothDlc, bool solo) { return kind == 2 && on && modOn && bothDlc && solo; }

}  // namespace carn
