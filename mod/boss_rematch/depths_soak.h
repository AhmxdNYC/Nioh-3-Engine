// depths_soak.h - human 2026-12-21 'Depths soak test' (debug row, Player Training Tools).
// Pure logic, no game calls (tests: mod/Nioh3BossRematch/tests/depths_soak_test.cpp). The game side is DsTick in rematch.cpp:
// for every boss of the 'Depths: all floor bosses' pool it starts that Depths Floor Boss fight (seed chosen so the pick is that boss),
// watches it for a few seconds without killing it, leaves with the game's own Return and logs PASS / FAIL.
#pragma once
#include <cstdint>

namespace dsoak {

// Depths floor for run i (0-based): spread over 21..100.
inline int Floor(int i) { return 21 + (int)(((unsigned)i * 37u) % 80u); }

// What the watch saw on one run.
struct Obs {
    int found = 0;          // a live boss slot appeared
    uint32_t got = 0;       // its character
    uint64_t hp = 0;        // its HP (0 = unknown / dead)
    float y0 = 0.f, yMin = 0.f, yMax = 0.f;  // boss height at first sight and over the watch (cm)
    float dist = 0.f;       // largest boss - player distance over the watch (cm)
    int acts = 0;           // distinct action ids seen (AI running = 2+)
    int samples = 0;
    int playerOk = 1;       // player present every sample
    int swapped = 0;        // the pool hook logged this seed (DpApply)
};
constexpr float kFallCm = 1500.f;   // dropped more than 15 m below where it appeared = fell out of the arena
constexpr float kFarCm = 8000.f;    // farther than 80 m from the player = not in the arena with you
constexpr int kMinActs = 2;

// nullptr = PASS, else the first failure reason.
inline const char* Verdict(uint32_t expect, const Obs& o) {
    if (!o.swapped) return "the pool hook did not swap this floor's boss";
    if (!o.found) return "no boss appeared";
    if (o.got != expect) return "a different boss appeared";
    if (!o.samples) return "boss not watched";
    if (!o.hp) return "boss HP unreadable or 0";
    if (o.yMin < o.y0 - kFallCm) return "boss fell through the floor";
    if (o.dist > kFarCm) return "boss too far from the player (outside the arena?)";
    if (o.acts < kMinActs) return "boss AI did not act";
    if (!o.playerOk) return "player lost during the watch";
    return nullptr;
}
inline void Add(Obs& o, uint64_t hp, float y, float dist, uint32_t act, uint32_t* seen, int seenCap, int playerOk) {
    if (!o.samples) { o.y0 = o.yMin = o.yMax = y; }
    if (y < o.yMin) o.yMin = y;
    if (y > o.yMax) o.yMax = y;
    if (dist > o.dist) o.dist = dist;
    if (hp) o.hp = hp;
    if (!playerOk) o.playerOk = 0;
    if (act != 0xFFFFFFFFu) {
        int k = 0;
        while (k < o.acts && k < seenCap && seen[k] != act) ++k;
        if (k == o.acts && o.acts < seenCap) seen[o.acts++] = act;
    }
    ++o.samples;
}

}  // namespace dsoak
