// trips_carnage_calc.h - the Battlefield of Carnage's start, pure rules (moved from mod/carnage/carnage_calc.h). Tests: tests/trips_carnage_test.c.
// Original feature: Zack7214 (a62fc58e9 / 285313c8b).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
// Who may start it: N3CarnageDlcWhy (common/dlc_text.h).
static inline int TcaPickOk(int floor, int layout, int target) { return floor >= 1 && floor <= 100 && target >= 0 && target <= 6 && layout >= 0 && layout <= 20; }
// Like the Shrine floor menu's seed: 28 bits, low 16 never 0. state = the caller's running mix, tick = a fresh counter value.
static inline uint32_t TcaSeed(uint64_t* state, uint64_t tick) {
    uint64_t x = *state;
    x ^= tick + 0x9E3779B97F4A7C15ull + (x << 6) + (x >> 2);
    x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull; x ^= x >> 33;
    *state = x;
    const uint32_t hi = (uint32_t)(x >> 16) & 0xFFFF, lo = (uint32_t)(x % 0xFFFEu) + 1;
    return ((hi << 16) | lo) & 0x0FFFFFFFu;
}
// Floors 1-20 are their own layout; Depths floors (21-100) take the 5 Commanders and the Floor Boss of one floor 1-20 picked from the seed by the
// game's CarnageTemplate(seed, floor). A wanted layout = other seeds until the game returns that floor.
typedef struct { uint32_t seed; int tpl, tries, fault, found; } TcaSeedPick;
static inline TcaSeedPick TcaPickSeed(int floor, int layout, uint32_t (*next)(void), int (*tpl)(uint32_t, int), int most) {
    TcaSeedPick r = {next(), 0, 1, 0, 1};
    const int want = floor > 20 && layout >= 1 && layout <= 20;
    r.tpl = floor <= 20 ? floor : tpl(r.seed, floor);
    while (r.tpl >= 0 && want && r.tpl != layout && r.tries < most) { r.seed = next(); r.tpl = tpl(r.seed, floor); ++r.tries; }
    r.fault = r.tpl < 0; r.found = !r.fault && (!want || r.tpl == layout);
    return r;
}
// The game's request block {u32 seed, u8 floor, u8 mode 1 field / 2 Commander / 3 Floor Boss, u8 Commander slot 1-5, u8 0, u8 reached}. reached = the
// highest floor the player can pick (-1 unreadable): the flag is set as the Shrine floor menu sets it.
static inline void TcaBlock(uint8_t blk[16], uint32_t seed, int floor, int target, int reached) {
    memset(blk, 0, 16); memcpy(blk, &seed, 4);
    blk[4] = (uint8_t)floor; blk[5] = target == 0 ? 1 : target == 6 ? 3 : 2; blk[6] = target >= 1 && target <= 5 ? (uint8_t)target : 0;
    blk[8] = reached >= 0 && floor <= reached;
}
