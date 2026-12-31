// retry_refill_calc.h - a match goes on after a death: the game loads the mission again and the player tries again. That is the same fight started again, so
// he gets everything back once, as with Fight again (the Trips tool's refill_now). The game itself brings him back with less: the health some bosses hold
// back (the red part of the bar) stays held back through that load. Pure: when. Test: tests/retry_refill_test.cpp.
#pragma once
#include <cstdint>

namespace retry {
constexpr uint64_t kLoadMs = 20000;  // from the death to the game's load
constexpr uint64_t kTryMs = 5000;    // from the end of that load on
constexpr uint64_t kAgainMs = 250;   // between two tries
enum Step : int { kNone, kDied, kLoad, kTry };
enum Do : int { kNothing, kGive, kFightOn, kLate };  // kGive: ask for the refill now, then Given() with its answer
struct In {
    bool known = false;    // the game's state could be read
    bool match = false;    // he is in the mission of a running match of ours (asked outside a load)
    bool may = false;      // a player who stands there, not online
    bool loading = false;
    bool waves = false;    // a scroll's wave fights
    uint32_t deaths = 0, fights = 0;  // counters: the player died; a boss fight began
};
struct Run { int step = kNone; bool have = false, asked = false; uint32_t deaths = 0, fights = 0; uint64_t at = 0, next = 0; };
inline Do End(Run& r, Do why) { r.step = kNone; return why; }
inline Do Tick(Run& r, const In& i, uint64_t t) {
    const bool died = r.have && i.deaths > r.deaths;
    r.deaths = i.deaths; r.have = true;
    if (died) { r.step = i.known && i.match && !i.loading ? kDied : kNone; r.at = t; return kNothing; }  // a second death before the refill: still one
    if (r.step == kNone || !i.known) return kNothing;
    if (i.loading) {
        if (r.step != kLoad) { r.step = kLoad; r.fights = i.fights; }
        return kNothing;
    }
    if (!i.match) return End(r, kNothing);  // he left, or it is over
    if (r.step == kDied) return t - r.at > kLoadMs ? End(r, kNothing) : kNothing;  // the game did not load: he goes on in the same fight
    if (r.step == kLoad) { r.step = kTry; r.asked = false; r.at = r.next = t; }
    // the first try comes as he stands there, also where the load leads right into the fight. After that never into a fight
    if (r.asked && (i.waves || i.fights != r.fights)) return End(r, kFightOn);
    if (t - r.at > kTryMs) return End(r, kLate);
    if (!i.may || t < r.next) return kNothing;
    r.asked = true; r.next = t + kAgainMs;
    return kGive;
}
inline void Given(Run& r, bool ok) { if (ok) r.step = kNone; }
}  // namespace retry
