// bossrush_end_calc.h - what comes after a run's end, and what ends a run from outside. Pure: tests/rush_end_test.cpp; bossrush_driver.h.
//   EndScene  : the end card and "Fight again" (it restarts the run) are valid only until something new begins. Over once = over for good.
//   LeftWatch : the player was loaded out of the run's arena by something that is not the run.
//   Restart   : the last run again, from its first boss.
#pragma once
#include <cstdint>
#include <vector>
#include "../../shared/abi/trips_abi.h"
#include "bossrush_run_calc.h"

namespace brush {

constexpr uint64_t kBlipMs = 500;   // a load flag shorter than this is no load
constexpr uint64_t kLeftMs = 3000;  // the player stands outside the arena this long after a load

struct EndNow {
    uint32_t posted = 0;      // fights posted to the tools (FightsStarted)
    long fights = 0;          // boss fights the game began (FightSignals.fights)
    bool bossActive = false;  // a boss fight is on
    int trips = 0;            // N3TRIPS_ST_*
    bool loading = false, player = true;
};
struct EndScene {
    bool open = false, bossGone = false;
    uint32_t posted = 0;
    long fights = 0;
    uint64_t loadAt = 0;
};
inline void EndSceneOpen(EndScene& s, const EndNow& n) { s = EndScene{}; s.open = true; s.posted = n.posted; s.fights = n.fights; }
// nullptr = still the end of that run; else why it is over (once)
inline const char* EndSceneStep(EndScene& s, const EndNow& n, uint64_t now) {
    if (!s.open) return nullptr;
    if (!n.bossActive) s.bossGone = true;
    if (n.player && !n.loading) s.loadAt = 0;
    else if (!s.loadAt) s.loadAt = now ? now : 1;
    const char* why = n.trips > 0 && (n.trips & N3TRIPS_ST_RETURNING) ? "a return began"
                    : n.trips > 0 && (n.trips & N3TRIPS_ST_PENDING) ? "a trip began"
                    : n.posted != s.posted || n.fights != s.fights || (s.bossGone && n.bossActive) ? "a new fight began"
                    : s.loadAt && now - s.loadAt >= kBlipMs ? (n.player ? "a load began" : "no player") : nullptr;
    if (why) s.open = false;
    return why;
}

struct LeftWatch {
    bool loaded = false;
    uint64_t since = 0;
    // watch = a boss of the run is fought (or the next one is due) and no trip of the run is under way
    bool Step(bool watch, bool loading, bool player, bool inArena, uint64_t now) {
        if (!watch) { *this = LeftWatch{}; return false; }
        if (loading) { loaded = true; since = 0; return false; }
        if (!loaded || !player) return false;
        if (inArena) { *this = LeftWatch{}; return false; }
        if (!since) since = now ? now : 1;
        return now - since >= kLeftMs;
    }
};

// A boss that was posted is on: the game or Training counted its fight, or the tool's own count grew and its trip is over. The tool counts a
// fight when it is posted, so that count alone says nothing while the trip's loading screen is still up.
inline bool FightBegan(bool gameFight, bool session, bool posted, bool tripBusy) { return gameFight || session || (posted && !tripBusy); }

inline std::vector<Entry> Restart(const Run& r) {
    std::vector<Entry> e = r.Active() ? std::vector<Entry>{} : r.e;
    for (Entry& x : e) { x.splitMs = 0; x.deaths = 0; x.cleared = false; }
    return e;
}
// "Start": the game is paused because this menu is open. The queued run waits for the game to go on (GateWait), so that is no reason to refuse.
inline bool StartBlocked(const char* gate, bool menuOpen) { return gate && *gate && !(menuOpen && !std::strcmp(gate, "paused")); }

}  // namespace brush
