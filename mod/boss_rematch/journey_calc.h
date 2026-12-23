// journey_calc.h - Boss Match difficulty: which Journey a Boss Match runs on. Pure rules, no game access.
// First made by Zack7214 (public v2.0.28). Test: Nioh3BossRematch/tests/journey_test.cpp.
// The game keeps one clear byte per Journey for every mission. Its getter (site fn:MissionClearedGetSlot) takes the Journey from the
// first byte of the clear db's header (6 = the Journey you are on) and the data from header + 8, nothing else, so another Journey's
// clears are read through a 16-byte copy of the header. The game's own header is never written.
#pragma once
#include <cstdint>
#include <cstring>

namespace journey {
constexpr int kCount = 4;             // 1 Heir's, 2 Shogun's, 3 Enlightened One's, 4 Nioh's; 0 = the Journey you are on
constexpr uint8_t kSelCurrent = 6;    // the game's value for 'current' in the header
constexpr uint32_t kModeInMission = 2;

inline const char* Name(int j) {
    static const char* const n[] = {"your current Journey", "Heir's Journey", "Shogun's Journey", "Enlightened One's Journey", "Nioh's Journey"};
    return j >= 0 && j <= kCount ? n[j] : "?";
}
inline bool Valid(int j) { return j >= 1 && j <= kCount; }

// Header copy that asks for one Journey. False = the header does not look like the layout above: do not call.
inline bool Header(uint8_t sel, uint64_t inner, uint8_t want, uint8_t (&out)[16]) {
    if (!Valid(want) || !inner || (sel != kSelCurrent && (sel < 1 || sel > 5))) return false;
    memset(out, 0, sizeof out);
    out[0] = want;
    memcpy(out + 8, &inner, 8);
    return true;
}
// Highest unlocked Journey: the one you are on, or a higher one with any cleared mission. 0 = your Journey is not known.
inline int Highest(int current, const int (&clears)[kCount + 1]) {
    if (!Valid(current)) return 0;
    int m = current;
    for (int j = current + 1; j <= kCount; ++j) if (clears[j]) m = j;
    return m;
}
// Next choice in the menu: 0, 1 .. highest, round; your own Journey is choice 0, so it is skipped.
inline int Step(int pick, int dir, int current, int highest) {
    if (!Valid(highest)) return 0;
    const int n = highest + 1, d = dir < 0 ? n - 1 : 1;
    int v = ((pick < 0 || pick > highest ? 0 : pick) + d) % n;
    if (v && v == current) v = (v + d) % n;
    return v;
}
// Why a Boss Match may not start on Journey `pick` (nullptr = it may). era 8 / 9 = the first / second DLC; owned: 1 = confirmed.
inline const char* Refusal(int pick, int highest, uint32_t mode, int era, int owned8, int owned9) {
    if (!Valid(highest)) return "Boss Match difficulty: your unlocked Journeys could not be read; nothing started";
    if (pick > highest) return "Boss Match difficulty: that Journey is not unlocked on this save; nothing started";
    if (mode == kModeInMission) return "Boss Match difficulty: leave this mission first (the game does not change difficulty inside a mission either)";
    if (era < 0) return "Boss Match difficulty: this mission's DLC could not be read; nothing started";
    if (era == 8 && owned8 != 1) return "Boss Match difficulty: DLC 1 is not confirmed on this account; nothing started";
    if (era == 9 && owned9 != 1) return "Boss Match difficulty: DLC 2 is not confirmed on this account; nothing started";
    return nullptr;
}
}  // namespace journey
