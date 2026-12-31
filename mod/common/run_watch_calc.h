// run_watch_calc.h - what every run of fights watches (Boss Rush, Roguelike): its time in words, the player's death, and how long a fight that is due waits for
// the game. Pure: bossrush/tests/boss_rush_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace n3run {

// ---- time text: "m:ss.t" under an hour, else "h:mm:ss" ----
inline const char* TimeText(uint64_t ms, char* buf, size_t n) {
    const uint64_t t = ms / 100, s = ms / 1000;
    if (s >= 3600) snprintf(buf, n, "%llu:%02llu:%02llu", (unsigned long long)(s / 3600), (unsigned long long)(s / 60 % 60), (unsigned long long)(s % 60));
    else snprintf(buf, n, "%llu:%02llu.%llu", (unsigned long long)(s / 60), (unsigned long long)(s % 60), (unsigned long long)(t % 10));
    return buf;
}

// ---- observers ----
// alive -> dead edge of a passive status read; unknown samples never count
struct DeathEdge {
    int last = -1;
    void Reset() { last = -1; }
    bool Step(bool known, bool notDead) {
        if (!known) return false;
        const int v = notDead ? 1 : 0;
        const bool edge = last == 1 && v == 0;
        last = v;
        return edge;
    }
};

// The next fight waits on Boss Matches' own gates (the style meter result screen pauses the game, a Fight now attempt still open, a
// load, ...). Each new reason is logged once; the same reason held for kGateWaitMaxMs ends the run (the fight could not be requested).
// A paused game (result screen, pause menu) is the player's own time: it never times out.
constexpr uint64_t kGateWaitMaxMs = 90000;
struct GateWait {
    std::string why;
    uint64_t since = 0;
    void Reset() { why.clear(); since = 0; }
    // gate: the current reason (nullptr / "" = clear). changed: a new reason began (log it). true = held too long.
    bool Step(const char* gate, uint64_t now, bool* changed, bool paused = false) {
        *changed = false;
        if (!gate || !*gate) { Reset(); return false; }
        if (why != gate) { why = gate; since = now; *changed = true; return false; }
        if (paused) { since = now; return false; }
        return now - since >= kGateWaitMaxMs;
    }
};

}  // namespace n3run
