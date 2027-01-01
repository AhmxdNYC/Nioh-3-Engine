// propplaces_calc.h - how many things the resource loader's second list works on at a time. No Windows, no game address
// (tests/propplaces_test.cpp).
//
// The game (3.00.01 to 3.01.01; 9D4E8): a started request waits in the second list until one of 10 places is free (1 while a start flag is
// set), and keeps the place until its files are read and its parts are made. Houses and props share the places with everything else.
// The places are a vector that grows by itself, and for urgent requests the game goes up to 15 over the number on its own.
//   9D551  sbb r15,r15 ... / and r15,-9 / sar rax,4 / add r15,10      r15 = -1 when the start flag is set, else 0; rax = places taken
// The change: the three instructions after `sbb` read the number from our memory. It is the bigger one only after the first load and
// while no load runs: with 16 places all the time, loads took longer ([Patches] LC in Engine Fix: 36.7 to 39.6 s against 34.4 to 36.9).
// When the number goes back, the game once takes up to 10 more before it lets the places run down (its own rule for "more taken than
// allowed"), so up to kMost + 10 are in use for a moment, or kMost + 15 with urgent ones. Nothing is stopped or dropped.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace propplaces {

constexpr int kStock = 10, kLeast = 11, kMost = 32;
constexpr size_t kSiteLen = 12;
constexpr uint8_t kSite[kSiteLen] = {0x49, 0x83, 0xE7, 0xF7, 0x48, 0xC1, 0xF8, 0x04, 0x49, 0x83, 0xC7, 0x0A};

inline int Wanted(int ini) { return ini < kLeast ? 0 : ini > kMost ? kMost : ini; }

// The number the game's code has now: 10, or what Engine Fix's LC wrote into the same instructions. 0 = other code.
inline int InCode(const uint8_t* at) {
    for (const int i : {0, 1, 2, 4, 5, 6, 7, 8, 9, 10})
        if (at[i] != kSite[i]) return 0;
    const int n = at[11];
    return n >= 1 && n <= 64 && (int8_t)at[3] == 1 - n ? n : 0;
}

// Bigger only in play: a load has been seen, and none runs.
struct Turn {
    bool loaded = false;
    int Next(bool known, bool loading, int want) {
        if (!known) return kStock;
        if (loading) loaded = true;
        return loaded && !loading ? want : kStock;
    }
};

// The replacement, for address `at`; its length, 0 when something is out of reach. rcx is free there (the next instruction sets it), and
// so are the flags. The number is read once, so a change in between cannot mix two of them.
inline size_t Emit(uint8_t* out, size_t cap, uint64_t at, uint64_t number, uint64_t back) {
    static constexpr uint8_t kBody[] = {0x48, 0x8B, 0x0D, 0, 0, 0, 0,         // mov rcx,[number]
                                        0x4D, 0x85, 0xFF,                     // test r15,r15
                                        0x41, 0xBF, 1, 0, 0, 0,               // mov r15d,1
                                        0x4C, 0x0F, 0x44, 0xF9,               // cmove r15,rcx
                                        0x48, 0xC1, 0xF8, 0x04,               // sar rax,4
                                        0xE9, 0, 0, 0, 0};                    // jmp back
    if (cap < sizeof kBody) return 0;
    const int64_t d = (int64_t)(number - (at + 7)), j = (int64_t)(back - (at + sizeof kBody));
    if (d < INT32_MIN || d > INT32_MAX || j < INT32_MIN || j > INT32_MAX) return 0;
    memcpy(out, kBody, sizeof kBody);
    const int32_t d32 = (int32_t)d, j32 = (int32_t)j;
    memcpy(out + 3, &d32, 4);
    memcpy(out + sizeof kBody - 4, &j32, 4);
    return sizeof kBody;
}

}  // namespace propplaces
