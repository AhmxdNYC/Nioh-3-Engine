// bossrush_weather_calc.h - Boss Rush "Random weather": which weather a fight gets, and when it is asked for or given back through the
// Weather mod's service (../shared/abi/weather_abi.h). No game access: tests/rush_weather_test.cpp.
// One step per worker pass, from the run's state alone: whatever ends the run (or the setting, or Boss Rush), the next step gives it back.
#pragma once
#include <cstdint>
#include "bossrush_ident.h"
#include "bossrush_run_calc.h"
#include "../../shared/abi/weather_abi.h"

namespace brush {

constexpr uint64_t kWeatherAskMs = 1000;  // the request is repeated this often (it lapses by itself after N3WEATHER_LEASE_MS)
constexpr uint64_t kWeatherStandMs = 250;  // the player stands in the arena this long first (as often as "in the arena" is read); the screen is still dark

// one of the five weathers, never `last` (0 = none yet)
inline int WeatherPick(uint32_t& rng, int last) {
    if (!rng) rng = 1;
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    const bool avoid = last >= N3WEATHER_CLEAR && last <= N3WEATHER_SNOW;
    const int w = N3WEATHER_CLEAR + (int)((rng >> 8) % (uint32_t)(N3WEATHER_COUNT - (avoid ? 1 : 0)));
    return avoid && w >= last ? w + 1 : w;
}
// the player was loaded to a place that is not the run's (a load the run did not ask for, outside its arena), until the run has them again
inline bool WeatherAway(bool was, bool loading, bool inArena, bool runsOwnTrip) { return !inArena && !runsOwnTrip && (was || loading); }

// nullptr = the Weather mod can show it, else why not
inline const char* WeatherWhy(const N3WeatherSvc* s) {
    if (!s || !s->state) return "needs the Weather mod";
    const int st = s->state();
    return st == N3WEATHER_READY ? nullptr : st == N3WEATHER_OFF ? "needs the Weather mod, it is off" : "not on this game version";
}

// The Weather mod is not there: said once per start, after the player has had the combo on for so long (the mod may load a little later).
constexpr uint64_t kWeatherMissMs = 8000;
struct WeatherMissing { bool asking = false, told = false; uint64_t since = 0; };
inline bool WeatherTellMissing(WeatherMissing& m, bool on, bool found, uint64_t now) {
    if (!on || found) { m.asking = false; return false; }
    if (!m.asking) { m.asking = true; m.since = now; }
    if (m.told || now - m.since < kWeatherMissMs) return false;
    return m.told = true;
}

struct WeatherRun {
    uint32_t rng = 0;
    int last = 0;       // the last pick, kept from run to run
    int forCur = -1;    // the fight (run index) it was picked for; -1 = none in this run
    bool asked = false; // we asked for it and did not give it back
    bool shown = false; // the Weather mod took the last request
    uint64_t askedAt = 0;
    bool away = false;  // WeatherAway
    bool loading = false;    // a loading screen of the game
    bool standing = false;   // WeatherArena
    uint64_t standAt = 0;    // since when
};
enum WeatherEvent : int { kWeatherNone = 0, kWeatherSet = 1, kWeatherRefused = 2, kWeatherBack = 3, kWeatherLoad = 4 };
// The place, once per pass before WeatherStep. standing = the fight's boss is placed, the trip there (or the swap in place) has released the
// player and nothing loads. The phase alone is too early: a boss carried by a trip counts as started before its arena is loaded.
inline void WeatherArena(WeatherRun& w, const Run& r, bool tripBusy, bool loading, bool player, bool inArena, uint64_t now) {
    w.loading = loading;
    const bool there = r.phase == kFighting && !tripBusy && !loading && player && inArena;
    if (there && !w.standing) w.standAt = now;
    w.standing = there;
}
// on = Boss Rush and its setting are on
inline WeatherEvent WeatherStep(WeatherRun& w, const N3WeatherSvc* s, bool on, const Run& r, uint64_t now) {
    if (!s || !s->request || !s->release) return kWeatherNone;
    if (!r.Active()) w.forCur = -1;
    if (!on || !r.Active() || w.away || w.loading) {  // no weather goes through a load: it is set again in the arena, the same one for the same fight
        if (!w.asked) return kWeatherNone;
        s->release(BR_ID);
        w.asked = w.shown = false;
        return on && r.Active() && !w.away ? kWeatherLoad : kWeatherBack;
    }
    const bool stands = w.standing && now - w.standAt >= kWeatherStandMs;
    bool fresh = false;
    if (r.cur != w.forCur && stands) {  // never before the way there: that showed in the old place and was over in the arena
        w.last = WeatherPick(w.rng, w.last);
        w.forCur = r.cur;
        fresh = true;
    }
    if (w.forCur < 0 || (!w.asked && !stands) || (!fresh && w.asked && now - w.askedAt < kWeatherAskMs)) return kWeatherNone;
    const bool was = w.shown, first = !w.asked;
    w.asked = true;
    w.askedAt = now;
    w.shown = s->request(BR_ID, w.last) != 0;
    if (w.shown) return fresh || !was ? kWeatherSet : kWeatherNone;
    return was || first ? kWeatherRefused : kWeatherNone;
}

}  // namespace brush
