// code_ready.h - is the game's code unpacked yet? The start rule of Streaming, Frame Pacing, Diagnostics, Boss Rush, Carnage Select,
// Soul Cores, Boss Rematch and the menu (tests/_code_ready.py).
// The Steam wrapper unpacks .text after our DLLs load, and after gamerva::Verify() an address that was not found stays lost for the
// session. So a mod looks at several spots spread over the code and starts when it has seen all of them. Header only, no game call.
#pragma once
#include <cstdint>

namespace codeready {

constexpr uint32_t kOneGoneMs = 3000;
constexpr uint32_t kGiveUpMs = 60000;  // not one spot: like EngineFix's [General] DecryptWaitSeconds default
constexpr uint32_t kSettleMs = 200;    // let the unpacker finish whatever it does after the last byte
constexpr uint32_t kPollMs = 250;

// found of total check spots hold their code, for msSinceFirst since the first one did.
// One spot may be gone on another game version: 3 s after the first one the rest of the code is there too.
inline bool CodeReady(int found, int total, uint32_t msSinceFirst) { return found > 0 && (found >= total || msSinceFirst >= kOneGoneMs); }

// The spots of every mod above but Streaming (it has its own, st_gamerva.cpp). The first lies below and the last above every address
// these mods look up, so an unpacker that works through the code in either direction has passed all of them once both ends read
// right; the middle one, just above Group Think's code, is for one that works in parts. No spot is code that a mod changes (a changed
// spot would never match again): the middle of a function no pattern of ours names, without a call that could be redirected.
// 3.00.02 / 3.00.01 / 2.02:
constexpr const char* kSpots[] = {
    "48 8B 84 24 98 00 00 00 4C 8B CF 44 8B C6 48 89 44 24 38 0F B6 84 24 90 00 00 00",        // F548 / F548 / F548
    "F3 0F 11 44 24 30 0F 57 C0 F3 0F 11 4C 24 34 F3 0F 11 54 24 38 48 83 B9 90 00 00 00 00",  // 266C3B4 / 266AE1C / 23EA170
    "48 8B 41 08 48 85 C0 74 7B 4C 8B 50 28 4D 85 D2 74 72 49 8B 41 28 8B 90 80 00 00 00",     // 3A1F9F8 / 3A1E460 / 370C5B8
};
constexpr int kSpotN = (int)(sizeof kSpots / sizeof kSpots[0]);

struct Result {
    int found;  // of kSpotN; 0 = gave up
    bool All() const { return found >= kSpotN; }
    // why an address may be missing now; null = the code is unpacked, so the reason is the address itself
    const char* Why() const { return All() ? nullptr : found ? "another game version, or code not unpacked yet" : "code not unpacked yet"; }
};

// find(pattern): is it in the code exactly once? now(): ms. A spot that was seen once is not looked for again.
// giveUpMs: how long to wait when not one spot shows up.
template <class Find, class Now, class Pause>
Result Wait(Find find, Now now, Pause pause, uint32_t giveUpMs = kGiveUpMs) {
    bool seen[kSpotN] = {};
    int found = 0;
    uint32_t first = 0;
    for (const uint32_t t0 = now();;) {
        const int before = found;
        for (int i = 0; i < kSpotN; ++i)
            if (!seen[i] && find(kSpots[i])) seen[i] = true, ++found;
        const uint32_t t = now();
        if (!before && found) first = t;
        if (CodeReady(found, kSpotN, t - first)) break;
        if (!found && t - t0 > giveUpMs) return {0};
        pause(kPollMs);
    }
    pause(kSettleMs);
    return {found};
}

}  // namespace codeready
