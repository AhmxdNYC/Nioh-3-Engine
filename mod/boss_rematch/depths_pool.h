// depths_pool.h - human 2026-12-20: Player Training Tools row 'Depths: all floor bosses'.
// Pure logic, no game calls (tests: mod/Nioh3BossRematch/tests/depths_pool_test.cpp).
//
// The game (v3.00.01 / v3.0.2, static read 2026-12-19/20): a Depths floor (21-100, floor row +0x2A == 2) copies ONE fixed floor
// 1-20 as its 'template' (F61824: list[r % 20] from the seed), and its Floor Boss = that template's boss key (floor row +0x24)
// -> spawn table row (DataDb+0xB10, 0x1C per row). So a Depths Floor Boss is always one of the 14 bosses of floors 1-20
// (Deathblade 20%, Rodrigo / Yoritomo / Takeda 10%, ten others 5%). The Floor Boss is filled ONCE per run by BossInfo (1EE09C4 on
// 3.00.01, 1EE1C44 on 3.0.2) into a 12-byte struct {u32 char = row+4, u32 row+8, u8 arena stage, u8 row+0x13 & 1}.
//
// With the row ON the mod lets the game fill that struct, then on a Depths floor swaps in a boss from the WIDE pool: every spawn row
// the game's own Depths Commander pick accepts (class 6 or 7 at +0x16, flag bit 4 at +0x12; 1EE0614), Deathblade Demon included
// (the game keeps him out of Commanders only because he is a Floor Boss). 55 rows = 50 bosses on 3.0.2 (Hiruko has 3 rows,
// Takeda / Yamagata / Onryoki 2). Each boss is equally likely (1 in 50), then one of its rows. The pick depends only on the
// seed, so every place the game asks (run build, Floor Boss loader, gate text) gets the same boss.
// Arena: the arena stage stays the game's (Floor Boss arena 0x6A); every pool row's 'no-go' bits (+0x18) are a subset of the
// floor bosses' own (0b110), so no pool boss is barred from an arena a floor boss may use.
#pragma once
#include <cstdint>
#include <cstring>

namespace dpool {

constexpr uint32_t kRowSize = 0x1C;
constexpr int kMaxPool = 160;

// The game's Depths Commander filter (1EE0614): class 6 / 7 at +0x16 and bit 4 of +0x12. Deathblade (excluded there) stays in.
inline bool Eligible(const uint8_t* row) {
    const uint8_t cls = row[0x16];
    return (cls == 6 || cls == 7) && (row[0x12] & 4);
}
inline uint32_t RowChar(const uint8_t* row) { uint32_t v; memcpy(&v, row + 4, 4); return v; }
inline uint16_t RowKey(const uint8_t* row) { uint16_t v; memcpy(&v, row + 0x10, 2); return v; }

struct Name { uint16_t key; const char* name; };
// Spawn key -> name, read from the game's tables on 3.0.2 (spawn /B1/571F750E, chara /C4/E1CBAE08, English text). Only for
// grouping (one boss = one name) and the log; a key not listed (a later patch) counts as its own boss.
inline const Name kNames[] = {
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
inline const char* NameOf(uint16_t key) {
    for (const Name& n : kNames)
        if (n.key == key) return n.name;
    return nullptr;
}

// Our own stream (not the game's LCG): a fixed mix of the seed, so the same seed always gives the same boss.
inline uint32_t Mix(uint32_t x) {
    x ^= 0x5D3B0C17u;
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

struct Pick {
    int row = -1;     // index into the spawn table, -1 = no pool (leave the game's boss)
    int rows = 0;     // pool rows
    int bosses = 0;   // pool bosses (names)
};
// rows = the spawn table rows (n x kRowSize). Every boss name equally likely, then one of its rows.
inline Pick PickFor(const uint8_t* rows, uint32_t n, uint32_t seed) {
    Pick p;
    if (!rows || !n || n > 4096) return p;
    int idx[kMaxPool], fam[kMaxPool];
    uintptr_t famId[kMaxPool];  // name pointer, or 1 | char << 1 for a key without a name
    int nf = 0;
    for (uint32_t i = 0; i < n && p.rows < kMaxPool; ++i) {
        const uint8_t* r = rows + (size_t)i * kRowSize;
        if (!Eligible(r) || !RowChar(r)) continue;
        const char* nm = NameOf(RowKey(r));
        const uintptr_t id = nm ? (uintptr_t)nm : (1u | ((uintptr_t)RowChar(r) << 1));
        int f = 0;
        while (f < nf && famId[f] != id) ++f;
        if (f == nf) famId[nf++] = id;
        idx[p.rows] = (int)i;
        fam[p.rows++] = f;
    }
    p.bosses = nf;
    if (!nf) return p;
    // Names are compared by pointer: equal names in kNames are separate literals, so merge them by text.
    for (int a = 0; a < nf; ++a) {
        if (famId[a] & 1) continue;
        for (int b = 0; b < a; ++b) {
            if (!famId[b] || (famId[b] & 1) || strcmp((const char*)famId[a], (const char*)famId[b])) continue;
            for (int k = 0; k < p.rows; ++k)
                if (fam[k] == a) fam[k] = b;
            famId[a] = 0;  // merged away
            break;
        }
    }
    int live[kMaxPool], nl = 0;
    for (int a = 0; a < nf; ++a)
        if (famId[a]) live[nl++] = a;
    p.bosses = nl;
    const int want = live[Mix(seed) % (uint32_t)nl];
    int inFam = 0;
    for (int k = 0; k < p.rows; ++k) inFam += fam[k] == want;
    int nth = (int)(Mix(seed ^ 0xA5A5A5A5u) % (uint32_t)inFam);
    for (int k = 0; k < p.rows; ++k)
        if (fam[k] == want && nth-- == 0) { p.row = idx[k]; break; }
    return p;
}

// ---- human 2026-12-21 'Depths soak test' (rematch.cpp DsTick) - target every boss of the pool once ----
// One boss of the pool: its name (nullptr = a key the name list does not know) and the char of its first eligible row.
struct Fam { const char* name; uint32_t chr; };
inline bool SameFam(const Fam& a, const char* name, uint32_t chr) {
    if (a.name || name) return a.name && name && !strcmp(a.name, name);
    return a.chr == chr;
}
// The pool's bosses, in table order (same grouping as PickFor). Returns the count (max cap).
inline int Families(const uint8_t* rows, uint32_t n, Fam* out, int cap) {
    int nf = 0;
    if (!rows || !n || n > 4096) return 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t* r = rows + (size_t)i * kRowSize;
        if (!Eligible(r) || !RowChar(r)) continue;
        const char* nm = NameOf(RowKey(r));
        int f = 0;
        while (f < nf && !SameFam(out[f], nm, RowChar(r))) ++f;
        if (f == nf && nf < cap) out[nf++] = Fam{nm, RowChar(r)};
    }
    return nf;
}
// The boss PickFor gives for this seed (false = no pool). chr / key = the picked row's.
inline bool PickFam(const uint8_t* rows, uint32_t n, uint32_t seed, Fam& f, uint32_t& chr, uint16_t& key) {
    const Pick p = PickFor(rows, n, seed);
    if (p.row < 0) return false;
    const uint8_t* r = rows + (size_t)p.row * kRowSize;
    chr = RowChar(r);
    key = RowKey(r);
    f = Fam{NameOf(key), chr};
    return true;
}
// A 28-bit seed (low 16 bits never 0, like the game's) whose pick is boss `want`; tries seeds from `start` on. 0 = none in maxTries.
inline uint32_t SeedFor(const uint8_t* rows, uint32_t n, const Fam& want, uint32_t start, int maxTries, uint32_t* chrOut = nullptr, uint16_t* keyOut = nullptr) {
    for (int i = 0; i < maxTries; ++i) {
        uint32_t s = Mix(start + (uint32_t)i * 0x9E3779B1u) & 0x0FFFFFFFu;
        if (!(s & 0xFFFF)) s |= 1;
        Fam f;
        uint32_t chr = 0;
        uint16_t key = 0;
        if (!PickFam(rows, n, s, f, chr, key)) return 0;
        if (SameFam(want, f.name, f.chr)) {
            if (chrOut) *chrOut = chr;
            if (keyOut) *keyOut = key;
            return s;
        }
    }
    return 0;
}

// Overwrite the game's Floor Boss struct with spawn row `row` the way BossInfo fills it: char, row+8, keep the arena stage
// (+8, the game's), flag +9 = row+0x13 & 1.
inline void Fill(uint8_t* out, const uint8_t* row) {
    memcpy(out, row + 4, 4);
    memcpy(out + 4, row + 8, 4);
    out[9] = row[0x13] & 1;
}

}  // namespace dpool
