// rl_powers_calc.h - Roguelike: the starting power: before the first room the player takes one of three that change how he fights, each with a real price. Which three follows from
// the run code. Rank 2 (an early reward) raises what it gives by half, never the price. And his most Ki, which these and other rewards change. Pure.
// Included by rl_run_calc.h. The hits: rl_fx_calc.h, the game: rl_fx.h. Tests: tests/rl_content_test.cpp (Powers), tests/rl_sim_test.cpp (powers).
#pragma once
#include "rl_rewards_calc.h"
#include "../common/run_cards_icons_calc.h"

namespace rl {
enum PowerKind : int { kPwArts = 0, kPwSwap, kPwAllOut, kPwKillHeal, kPwStrong, kPwFirst, kPwCrowd, kPwIron, kPwEdge, kPwThrown, kPwKi, kPowers };
constexpr int kPowerPicks = 3, kRollPower = 140;
constexpr int kKiStart = 140, kKiOwn = 100, kKiStep = 40, kKiShop = 20, kKiMost = 400, kKiLeast = 60;  // his most Ki, % of the game's own: every class starts with 140, "My build" with its own
struct PowerRow {
    const char *name, *say; int up, down;  // say: the name in plain words, "" = it says it already; %: what it gives at rank 1, what it costs
    const char* text;                // %d: up, down
    int ways, icon;
};
inline const PowerRow& PowerAt(int i) {
    static const PowerRow k[kPowers] = {
        {"Strong Martial Arts", "", 80, 30, "Martial Arts: damage 100 -> %d. All other hits: 100 -> %d.", kWayArts, n3run::kIcScroll},
        {"Swap and Strike", "strong hit after a swap", 150, 15, "First hit after a weapon or style swap: damage 100 -> %d. Other hits: 100 -> %d.", kWaySwap, n3run::kIcSwap},
        {"All Out", "deal more, take more", 60, 20, "Damage you deal: 100 -> %d. Damage you take: 100 -> %d.", kWayRisk | kWayHeal, n3run::kIcCannon},
        {"Heal by Killing", "kills heal, no Elixirs", 8, 0, "Every kill heals %d %% health. Rooms give you no Elixirs.", kWayHeal | kWayRisk, n3run::kIcDrop},
        {"Strong Attacks", "", 60, 25, "Strong attacks: damage 100 -> %d. Quick attacks: 100 -> %d.", kWayStay | kWayArts, n3run::kIcClub},
        {"First Hit", "strong first hit per enemy", 200, 10, "First hit on each enemy: damage 100 -> %d. All later hits: 100 -> %d.", kWaySwap | kWayTools, n3run::kIcEye},
        {"Against Many", "more enemies = more damage", 12, 20, "Each enemy more than one: damage +%d %%, up to 5. Only one left: 100 -> %d.", kWayRisk | kWayStay, n3run::kIcPaw},
        {"Hard to Kill", "take less damage, less Ki", 25, 40, "Damage you take: 100 -> %d. Most Ki: %d -> %d.", kWayClean | kWayHeal, n3run::kIcShield},
        {"On the Edge", "low health = more damage", 80, 10, "Under half health: damage 100 -> %d. Over half health: 100 -> %d.", kWayRisk, n3run::kIcSkull},
        {"Thrower", "stronger ninjutsu and shots", 120, 20, "Ninjutsu, shots and thrown things: damage 100 -> %d. Weapon hits: 100 -> %d.", kWayTools | kWayTalismans, n3run::kIcKunai},
        {"Endless Ki", "much more Ki, take more damage", 100, 10, "Most Ki: %d -> %d. Damage you take: 100 -> %d.", kWayPulse | kWayArts, n3run::kIcPulse},
    };
    return k[i >= 0 && i < kPowers ? i : 0];
}
inline int PowerOf(int code, int i) {  // the i-th of the three
    int bag[kPowers]; for (int k = 0; k < kPowers; ++k) bag[k] = k;
    Dice d(code, 0, kRollPower); for (int k = kPowers - 1; k > 0; --k) { const int j = d.Roll(k + 1), t = bag[k]; bag[k] = bag[j]; bag[j] = t; }
    return bag[i >= 0 && i < kPowerPicks ? i : 0];
}
inline int PowerUp(int power, int rank) { const int u = PowerAt(power).up; if (rank < 2) return u; const int v = u + u / 2; return power == kPwIron && v > 50 ? 50 : v; }
inline int PowerWays(int power) { return power < 0 ? 0 : PowerAt(power).ways; }
inline int PowerKi(int power, int rank) { return power == kPwKi ? PowerUp(power, rank) : power == kPwIron ? -PowerAt(power).down : 0; }  // % points of the most Ki
inline void PowerText(int power, int rank, int ki, char* out, int cap) {  // ki: his most Ki without the power
    const PowerRow& p = PowerAt(power); const int up = PowerUp(power, rank);
    if (power == kPwKillHeal) std::snprintf(out, (size_t)cap, p.text, up);
    else if (power == kPwCrowd) std::snprintf(out, (size_t)cap, p.text, up, 100 - p.down);
    else if (power == kPwAllOut) std::snprintf(out, (size_t)cap, p.text, 100 + up, 100 + p.down);
    else if (power == kPwIron) std::snprintf(out, (size_t)cap, p.text, 100 - up, ki, ki - p.down);
    else if (power == kPwKi) std::snprintf(out, (size_t)cap, p.text, ki, ki + up, 100 + p.down);
    else std::snprintf(out, (size_t)cap, p.text, 100 + up, 100 - p.down);
}
// A new run is not to open like the last one: of twelve codes the one whose first room and powers have the least in common with it. The code still decides everything
inline int OpeningAlike(int a, int b) {
    int n = 0; Looks x, y;
    for (int i = 0; i < 3; ++i) { x = LooksOf(MakeRoom(a, 0, i, 0)); for (int k = 0; k < 3; ++k) { y = LooksOf(MakeRoom(b, 0, k, 0)); for (int j = 0; j < y.n; ++j) n += x.Has(y.at[j]); } }
    for (int i = 0; i < kPowerPicks; ++i) for (int k = 0; k < kPowerPicks; ++k) n += 3 * (PowerOf(a, i) == PowerOf(b, k));
    return n;
}
inline int FreshCode(uint32_t noise, int last) {  // last: the code of the last run, 0 = none
    int best = CodeFrom(noise), least = 9999;
    for (uint32_t i = 0; i < 12 && last > 0; ++i) { const int c = CodeFrom(noise + i * 7919u), n = c == last ? 9998 : OpeningAlike(c, last); if (n < least) { least = n; best = c; } }
    return best;
}
struct PowerHit { bool art = false, strong = false, quick = false, thrown = false, first = false, swapped = false; int foes = 1, hpPct = 100; };
inline int PowerDealt(int power, int rank, const PowerHit& h) {  // % for one hit of the player
    if (power < 0) return 100;
    const int up = 100 + PowerUp(power, rank), down = 100 - PowerAt(power).down;
    switch (power) {
        case kPwArts: return h.thrown ? 100 : h.art ? up : down;
        case kPwSwap: return h.thrown ? 100 : h.swapped ? up : down;
        case kPwAllOut: return up;
        case kPwStrong: return h.strong ? up : h.quick ? down : 100;
        case kPwFirst: return h.first ? up : down;
        case kPwCrowd: return h.foes > 1 ? 100 + PowerUp(power, rank) * (h.foes > 6 ? 5 : h.foes - 1) : down;
        case kPwEdge: return h.hpPct < 50 ? up : down;
        case kPwThrown: return h.thrown ? up : down;
        default: return 100;
    }
}
inline int PowerTaken(int power, int rank) { return power == kPwAllOut || power == kPwKi ? 100 + PowerAt(power).down : power == kPwIron ? 100 - PowerUp(power, rank) : 100; }
// The player's most Ki, once per game frame: what to write into the game's number, 0 = leave it. The game works its own out again when he puts gear on or a stat grows: that is the new
// base. pct 100 = the game's own again, exactly the one it had.
struct KiMost { uint64_t who = 0; float base = 0, mine = 0; };
inline float KiMostStep(KiMost& w, uint64_t who, float max, int pct) {
    if (who != w.who) { if (!(w.mine > 0.f && max == w.mine)) w = KiMost{}; w.who = who; }  // the same body made anew may still have our number
    if (!(max > 0.f) || !(max < 100000.f)) return 0.f;
    if (w.mine <= 0.f || max != w.mine) { w.base = max; w.mine = 0.f; }
    pct = pct < kKiLeast ? kKiLeast : pct > kKiMost ? kKiMost : pct;
    if (pct == 100) { const float back = w.mine > 0.f ? w.base : 0.f; w.mine = 0.f; return back; }
    const float want = w.base * (float)pct / 100.f;
    if (want == max) return 0.f;
    w.mine = want; return want;
}
}  // namespace rl
