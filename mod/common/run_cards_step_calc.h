// run_cards_step_calc.h - the run's cards (Boss Rush "Run picks", Roguelike): what one game frame does to the player's health, Ki and Arts Proficiency gauge with the cards that are held,
// and the buttons of the pick. Pure, no game access: common/tests/rush_picks_test.cpp, common/tests/rush_picks_weird_test.cpp. The cards: run_cards_calc.h.
#pragma once
#include <cstdint>
#include "run_cards_fight_calc.h"

namespace n3run {

constexpr int kPickOffer = 3;  // places on the picture
// ---- the player's health, once per game frame ----
struct PickHp { uint64_t who = 0, last = 0, baseMax = 0, appliedMax = 0; int cap = 100; double owe = 0, drunk = 0; };  // drunk = 1/1000 of max that Bad Medicine turned round, for the caller to take
// The health bar of the cards that make it longer: the new most to write (0 = leave it), *newCur = the health that goes with it, 0 = leave it. The health keeps its part of the bar
// both ways, so a bar that goes back and forth heals nobody. The game works its most out again when he puts gear on: then that is the new base. hpMult 100 = the game's own again.
inline uint64_t PickHpMaxStep(PickHp& w, uint64_t who, uint64_t cur, uint64_t max, int hpMult, uint64_t* newCur) {
    if (newCur) *newCur = 0;
    if (who != w.who) { w = PickHp{}; w.who = who; }
    if (!cur || !max || cur > max || max > 100000000u) return 0;
    if (!w.appliedMax || max != w.appliedMax) { w.baseMax = max; w.appliedMax = 0; }
    const int mult = hpMult < 100 ? 100 : hpMult > 300 ? 300 : hpMult;
    const uint64_t target = mult > 100 ? w.baseMax * (uint64_t)mult / 100 : w.baseMax;
    if (target == max) { if (mult == 100) w.appliedMax = 0; return 0; }
    w.appliedMax = mult > 100 ? target : 0;
    const auto part = [&](uint64_t hp) { const uint64_t v = (hp * target + max / 2) / max; return v > target ? target : v < 1 ? (uint64_t)1 : v; };
    if (w.last) w.last = part(w.last);  // the longer bar is no healing
    if (newCur) *newCur = part(cur);
    return target;
}
// The new value, or 0 = leave it. A dead player (0) is never touched. heal = 1/1000 of max to give now (less than 0: to take, never
// below 10 %); fight = drain, No Healing and Bad Medicine count.
// When the health cap ends, what it held back is given back.
inline uint64_t PickHpStep(PickHp& w, uint64_t who, uint64_t cur, uint64_t max, const PickFx& f, bool fight, int heal, int dtMs) {
    if (who != w.who) { w = PickHp{}; w.who = who; }
    if (!cur || !max || cur > max || max > 100000000u) { w.last = 0; return 0; }
    uint64_t v = cur;
    const bool no = fight && f.noHeal;
    if (no && w.last && v > w.last) v = w.last;
    const bool bad = fight && f.medicine && !no;
    const uint64_t low = max / 10;
    auto lose = [&](uint64_t n) { if (v > low) v = v - low > n ? v - n : low; };
    if (bad) {
        uint64_t up = w.last && v > w.last ? v - w.last : 0;
        v -= up;
        if (heal > 0) { up += max * (uint64_t)heal / 1000; heal = 0; }
        lose(up);
        w.drunk += (double)up * 1000.0 / (double)max;
    }
    if (heal < 0 && fight) lose(max * (uint64_t)-heal / 1000);
    if (heal > 0 && !no) {
        const int eff = f.healBonus > 0 ? heal * (100 + f.healBonus) / 100 : heal;
        v += max * (uint64_t)eff / 1000;
        if (v > max) v = max;
    }
    if (fight && f.drain > 0 && dtMs > 0) {
        w.owe += (double)max * f.drain / 10000.0 * (dtMs > 100 ? 100 : dtMs) / 1000.0;
        const uint64_t n = (uint64_t)w.owe;
        w.owe -= (double)n;
        lose(n);
    }
    if (f.hpCap < 100) {
        const uint64_t lim = max * (uint64_t)f.hpCap / 100;
        w.cap = f.hpCap;
        if (v > lim) v = lim ? lim : 1;
    } else if (w.cap < 100) {
        v += max - max * (uint64_t)w.cap / 100;
        if (v > max) v = max;
        w.cap = 100;
    }
    w.last = no || bad ? v : 0;
    return v != cur ? v : 0;
}
// ---- the player's Ki, once per game frame ----
struct PickKi { uint64_t who = 0; bool have = false; float last = 0; };
// The new value, or -1 = leave it. Only plain recovery (no Ki Pulse window open, a small rise since the last frame) is made faster or slower.
inline float PickKiStep(PickKi& w, uint64_t who, float cur, float max, int regenPct, bool window) {
    if (who != w.who) { w = PickKi{}; w.who = who; }
    if (!(cur > 0.f) || !(max > 0.f) || cur > max || max > 100000.f) { w.have = false; return -1.f; }
    float v = cur;
    const float rise = cur - w.last;
    if (w.have && regenPct != 100 && !window && rise > 0.f && rise < max * .05f) {
        v = w.last + rise * (float)regenPct / 100.f;
        if (v > max) v = max;
    }
    w.have = true;
    w.last = v;
    return v != cur ? v : -1.f;
}
// the player's Arts Proficiency gauge, once at the start of each fight. fight = the run index of the fight that is on, -1 = none.
struct PickArts { int done = -1; };
inline bool PickArtsNow(PickArts& w, const PickFx& f, int fight, float cur, float max) {  // true = write max
    if (!f.arts || fight < 0 || w.done == fight || !(max > 0.f) || !(max < 1e6f) || !(cur >= 0.f)) return false;  // a gauge that is not there yet: next frame
    w.done = fight;
    return cur < max;
}
inline int PickScale(int dmg, int pct) {  // a real hit never becomes 0
    if (dmg <= 0 || pct == 100) return dmg;
    const int64_t r = ((int64_t)dmg * pct + 50) / 100;
    return r < 1 ? 1 : r > 0x7FFFFFFF ? 0x7FFFFFFF : (int)r;
}

// ---- the buttons of the pick: up / down moves (with two columns left / right too), a press takes. A button that is still down from before does nothing. ----
struct PickPad { int sel = 1, n = kPickOffer; bool seen = false; uint32_t was = 0; uint64_t t0 = 0; };
enum : uint32_t { kPbLeft = 1, kPbRight = 2, kPbTake = 4, kPbUp = 8, kPbDown = 16 };
constexpr uint64_t kPickArmMs = 700;
inline void PickPadOpen(PickPad& p, uint64_t now, int places = kPickOffer) { p = PickPad{}; p.t0 = now; p.n = places >= 2 && places <= 8 ? places : kPickOffer; p.sel = p.n > 4 ? 0 : 1; }  // starts in the middle; of two, on the second; more than four stand in two columns: on the first
inline bool PickPadStep(PickPad& p, uint32_t down, uint64_t now) {  // true = take p.sel
    if (!p.seen) { p.seen = !down; p.was = down; return false; }
    const uint32_t hit = down & ~p.was;
    p.was = down;
    const int tall = p.n > 4 ? (p.n + 1) / 2 : p.n, col = p.sel / tall, rows = col ? p.n - tall : tall, row = p.sel % tall;
    if (hit & kPbUp) p.sel = col * tall + (row + rows - 1) % rows;
    else if (hit & kPbDown) p.sel = col * tall + (row + 1) % rows;
    else if ((hit & (kPbLeft | kPbRight)) && p.n > 4) p.sel = col ? row : tall + (row < p.n - tall ? row : p.n - tall - 1);
    return (hit & kPbTake) && now - p.t0 >= kPickArmMs;
}

}  // namespace n3run
