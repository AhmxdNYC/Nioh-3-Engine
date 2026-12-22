// carnage_calc.h - Carnage Select's pure rules (Nioh3Carnage.dll; no Windows, no game memory). Tests: tests/carnage_calc_test.cpp.
// The DLC refusal, the row steps, the menu pick packed for the game thread, the request block, the free mission-queue slot, the
// seed mix and the Depths layout search. The game side (byte patterns, the calls, the queue read) is carnage_game.h.
// Original feature: Zack7214 (a62fc58e9 / 285313c8b, "Carnage start" rows on Training's Player tab, human 2026-12-18 / 2026-12-19).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace carn {

// 2026-12-19: Carnage floor / Commander start (Battlefield of Carnage + Depths are DLC2 content). FAIL-CLOSED, unlike the DLC locks
// in common/boss_catalog.h: it starts DLC2 content, so it runs only when ownership is CONFIRMED (1). owns9 = HasDLC2, owns8 = HasDLC1
// (floor 5 and up need both, the game's own rule). -1 = the game's DLC check could not be read -> refused too. nullptr = allowed.
inline const char* DlcRefusal(int floor, int owns8, int owns9) {
    if (owns9 == 0) return "Battlefield of Carnage needs the DLC2 Bloody Insurrection";
    if (owns9 != 1) return "can't confirm DLC2 ownership right now (the game's DLC check could not be read); nothing started";
    if (floor >= 5 && owns8 == 0) return "floor 5 and up need both DLCs (the game's own rule)";
    if (floor >= 5 && owns8 != 1) return "can't confirm DLC1 ownership right now (floor 5 and up need both DLCs); nothing started";
    return nullptr;
}
// The Carnage rows are shown only when DLC2 is confirmed owned.
inline bool RowsShown(int owns9) { return owns9 == 1; }

// ---- the three rows (human 2026-12-18): floor 1-100 (Left / Right 1, A +10), Depths layout 0 random / 1-20, target 0-6 ----
inline int FloorStep(int floor, int dir) {
    const int d = dir == 0 ? 10 : dir < 0 ? -1 : 1;
    return ((floor - 1 + d) % 100 + 100) % 100 + 1;
}
inline int LayoutStep(int layout, int dir) { return ((layout + (dir < 0 ? -1 : 1)) % 21 + 21) % 21; }
inline int TargetStep(int target, int dir) { return ((target + (dir < 0 ? -1 : 1)) % 7 + 7) % 7; }
inline int ClampFloor(int v) { return v < 1 || v > 100 ? 1 : v; }
inline int ClampLayout(int v) { return v < 0 || v > 20 ? 0 : v; }
inline int ClampTarget(int v) { return v < 0 || v > 6 ? 6 : v; }

// The menu's pick for the game thread: floor << 8 | layout << 3 | target (target 0 field, 1-5 Commander, 6 Floor Boss; layout 0 =
// random, only for floors 21+). 0 = no pick.
inline int PackPick(int floor, int layout, int target) { return floor << 8 | (floor > 20 ? layout : 0) << 3 | target; }
struct Pick { int floor, layout, target; };
inline Pick UnpackPick(int arg) { return {arg >> 8, (arg >> 3) & 31, arg & 7}; }
inline bool PickOk(const Pick& p) { return p.floor >= 1 && p.floor <= 100 && p.target >= 0 && p.target <= 6 && p.layout >= 0 && p.layout <= 20; }

// Like the Shrine floor menu's seed: 28 bits, low 16 never 0. state = the caller's running mix, tick = a fresh counter value.
inline uint32_t SeedMix(uint64_t& state, uint64_t tick) {
    uint64_t x = state;
    x ^= tick + 0x9E3779B97F4A7C15ull + (x << 6) + (x >> 2);
    x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull; x ^= x >> 33;
    state = x;
    const uint32_t hi = (uint32_t)(x >> 16) & 0xFFFF, lo = (uint32_t)(x % 0xFFFEu) + 1;
    return ((hi << 16) | lo) & 0x0FFFFFFFu;
}

// The seed to start with. Floors 1-20 are their own layout; Depths floors (21-100) take the 5 Commanders and the Floor Boss of one
// 'template' floor 1-20 picked from the seed by the game's CarnageTemplate(seed, floor). A wanted layout = retry seeds until the game
// returns that floor (up to maxTries). nextSeed() -> uint32_t, tpl(seed, floor) -> int (-1 = the game call faulted).
struct SeedPick { uint32_t seed; int tpl; int tries; bool fault, found; };
template <class NextSeed, class Tpl>
SeedPick PickSeed(int floor, int layout, NextSeed nextSeed, Tpl tpl, int maxTries = 4000) {
    SeedPick r{nextSeed(), 0, 1, false, true};
    r.tpl = floor <= 20 ? floor : tpl(r.seed, floor);
    if (r.tpl < 0) { r.fault = true; r.found = false; return r; }
    if (floor > 20 && layout >= 1 && layout <= 20) {
        while (r.tpl != layout && r.tries < maxTries) {
            r.seed = nextSeed();
            r.tpl = tpl(r.seed, floor);
            if (r.tpl < 0) { r.fault = true; r.found = false; return r; }
            ++r.tries;
        }
        r.found = r.tpl == layout;
    }
    return r;
}

// The game's 12-byte request block {u32 seed, u8 floor 1-100, u8 mode 1 field / 2 Commander / 3 Floor Boss, u8 Commander slot 1-5,
// u8 0, u8 reached} (16 bytes written). reached = the highest floor the player can pick (-1 unreadable): the flag is set as the
// Shrine floor menu sets it.
inline void BuildBlock(uint8_t blk[16], uint32_t seed, int floor, int target, int reached) {
    memset(blk, 0, 16);
    memcpy(blk, &seed, 4);
    blk[4] = (uint8_t)floor;
    blk[5] = target == 0 ? 1 : target == 6 ? 3 : 2;
    blk[6] = target >= 1 && target <= 5 ? (uint8_t)target : 0;
    blk[7] = 0;
    blk[8] = reached >= 0 && floor <= reached ? 1 : 0;
}
// The mission queue: 3 slots of slotSize bytes (0x68 DLC2 layout, 0x58 before); a slot is free when its mission id (+4) and +8 are 0.
inline int FreeSlot(const uint8_t* q, size_t slotSize) {
    for (int i = 0; i < 3; ++i) {
        uint32_t m = 0;
        memcpy(&m, q + (size_t)i * slotSize + 4, 4);
        if (m == 0 && q[(size_t)i * slotSize + 8] == 0) return i;
    }
    return -1;
}
inline uint32_t QueuedId(const uint8_t* q, size_t slotSize, int slot) {
    uint32_t id = 0;
    if (slot >= 0 && slot < 3) memcpy(&id, q + (size_t)slot * slotSize + 4, 4);
    return id;
}

}  // namespace carn
