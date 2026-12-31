// realtick_calc.h - RealTick ([VRR] RealTick, Engine Fix): how many of the game's fixed 1/60 s ticks a frame owes.
// Pure logic, no game access: Nioh3EngineFix/tests/realtick_test.cpp replays uneven frame times through it.
//
// Cause (static, 3.00.02; private report #310 "at the 120 fps cap some enemy elemental projectiles launch late", 84 logic
// frames/s at the 120 cap, on a version whose enemy fixes were confirmed working). VRR hands every system that asks for a
// time step the real one. Some systems never ask: they advance one fixed 1/60 s unit per tick, and the game derives the tick
// from the frame number alone. At the 120 cap the frame-mode object flips a parity byte (+1Ch) every frame (13D9390) and the
// getter 4E90C8 lets those systems run on every second frame; at the 60 cap they run on every frame. So the ticks are
// logic fps / 2 per second at the 120 cap (42 at 84 fps: 0.70x) and fps at the 60 cap, while everything else runs in real time:
//   4E9F4C (+4EA4B5, +4EA654)  weapon / projectile objects: motion, launch delay and life, `ebx` passes of one unit
//   9A0094 / ABD848            a character's shot burst: frames until the next shot, frames until the burst ends
//   4E8F28 (+4E8F6F)           the per-character object script
// The getter's other two users keep the stock parity: 4E8F10 (which half of the enemies runs its AI this frame: the enemy
// fixes in Frame Pacing count on it) and 25E3115 (contact effects, one per pair of frames).
//
// Rule: the frame gets the stock tick unless the ticks handed out are a whole tick away from the real time passed.
// At a steady cap the difference stays below one tick, so the pattern is the game's own, frame for frame.
#pragma once
#include <cstdint>

namespace realtick {

constexpr int kMaxPasses = 2;         // the game's own most (30 cap)
constexpr double kDebtMax = 6.0;      // one-a-frame systems catch up at most 0.1 s after a slow stretch
constexpr double kLeak = 1.0 / 256;   // forgets the slow drift of a cap that really runs at 119.9

struct State {
    double err = 0, errGate = 0;      // real ticks minus ticks handed out
    double err0 = 0, errGate0 = 0;    // before the last frame (a paused frame is taken back)
};
struct Out {
    int passes;  // 0..kMaxPasses: projectile passes of 1/60 s this frame
    int gate;    // 0 / 1: the systems that can only do one unit a frame
};

inline double Clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

// seconds = this frame's game time step (what VRR hands out), stock = the ticks the game would give (0 / 1).
inline Out Step(State& s, double seconds, int stock) {
    const double d = seconds * 60.0 - stock;
    s.err0 = s.err;
    s.errGate0 = s.errGate;
    Out o = {stock, stock};
    s.err += d;
    if (!o.passes && s.err >= 1.0) { ++o.passes; s.err -= 1.0; }
    while (o.passes < kMaxPasses && s.err >= 2.0) { ++o.passes; s.err -= 1.0; }  // a double pass only when really behind
    if (o.passes && s.err <= -1.5) { --o.passes; s.err += 1.0; }                 // caps above 120 (MaxFps)
    s.err = Clamp(s.err, -2.0, 2.0) * (1.0 - kLeak);
    s.errGate += d;
    if (!o.gate && s.errGate >= 1.0) { o.gate = 1; s.errGate -= 1.0; }
    if (o.gate && s.errGate <= -1.5) { o.gate = 0; s.errGate += 1.0; }
    s.errGate = Clamp(s.errGate, -2.0, kDebtMax) * (1.0 - kLeak);
    return o;
}
// The last frame was a paused one (the game did not flip its parity): nobody used its tick.
inline void TakeBack(State& s) {
    s.err = s.err0;
    s.errGate = s.errGate0;
}


// One frame. half / parity = the frame-mode object as it is before the game flips it for this frame (P1 runs first).
// stock (out) = the ticks the game alone would give.
struct Track {
    State st;
    int lastParity = -1;
};
inline Out Frame(Track& t, bool half, int parity, double seconds, int* stock) {
    if (half && parity == t.lastParity) TakeBack(t.st);  // paused: the game flips the parity on every other frame
    t.lastParity = half ? parity : -1;
    *stock = half ? parity : 1;  // 1 now = 0 when the systems ask = a tick
    return Step(t.st, seconds, *stock);
}

}  // namespace realtick
