// modstate_calc.h - is a mod of the Mods page running now, and does its switch apply at once (pure, tests/view_calc_test.cpp).
// The facts come from the mod's manifest (n3manifest.h LiveToggle=), Core's live flag and the loader's module table. No mod is named
// here, and an exported Nioh3Mod_SetEnabled proves nothing: some mods only write a log line there.
#pragma once

namespace modstate {

struct Facts {
    bool loaded = false;      // its DLL is in the game
    bool liveToggle = false;  // LiveToggle=1: loaded while off, idle until its flag turns on
    bool offAtStart = false;  // [Mods] said off when the game started
    int flag = -1;            // Core's live flag: 1 on, 0 off, -1 no flags (old Core)
};
enum State { kMissing, kIdle, kNextStart, kRunning };

constexpr bool Live(const Facts& f) { return f.loaded && f.liveToggle && f.flag >= 0; }  // its switch works during the game, both ways
constexpr State Of(const Facts& f) {
    if (!f.loaded) return kMissing;
    if (Live(f)) return f.flag ? kRunning : kIdle;
    return f.offAtStart ? kNextStart : kRunning;  // loaded although off: only to put back what it changed on disk (LoadWhenOff=1)
}
// The game already runs the way the switch in this position says: no restart is needed.
constexpr bool Applies(const Facts& f, bool on) { return Live(f) || (Of(f) == kRunning) == on; }

}  // namespace modstate
