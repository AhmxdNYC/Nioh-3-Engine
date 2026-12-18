// bossrush_difficulty_calc.h - Boss Rush difficulty (Rush modifiers) and arena: the preset table, the Custom slider values, the per-boss
// Nioh3Training config (momentum by run index) and where each boss is fought. Pure: Nioh3BossRematch/tests/boss_rush_test.cpp.
// The Training side (speed event timer, hooks): training/rush_speed.h / rush_speed_game.h; the ABI: shared/rush_abi.h.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include "../../shared/rush_abi.h"

namespace brush {

// ---- difficulty (Rush modifiers: speed events, health, damage, momentum, move cancelling) ----
enum Difficulty : int { kDiffDefault = 0, kDiffVeteran = 1, kDiffDemon = 2, kDiffNightmare = 3, kDiffCustom = 4, kDiffCount = 5 };
inline const char* DiffName(int d) {
    static const char* const n[kDiffCount] = {"Default", "Veteran", "Demon", "Nightmare", "Custom"};
    return d >= 0 && d < kDiffCount ? n[d] : "?";
}
inline const char* DiffKey(int d) {
    static const char* const n[kDiffCount] = {"default", "veteran", "demon", "nightmare", "custom"};
    return d >= 0 && d < kDiffCount ? n[d] : "default";
}
// The slider values (Custom shows every one; a preset fills them in). Speeds in %, weights relative, chance in % per check.
enum ModField : int {
    kMChance = 0, kMEnrage, kMFastW, kMFastPct, kMSlowW, kMSlowPct, kMOdW, kMOdPct, kMOdSec, kMTempoW,
    kMHpPct, kMDmgPct, kMMomDmg, kMMomSpd, kMRecovery, kModCount
};
struct ModSpec { const char* key; const char* label; int lo, hi, step, def; const char* unit; };
inline const ModSpec& ModInfo(int f) {
    static const ModSpec k[kModCount] = {
        {"chance", "Event chance per check", 0, 100, 5, 0, "%"},
        {"enrage", "Enrage under 40% HP: extra chance", 0, 50, 5, 0, "%"},
        {"fast_w", "Faster: weight", 0, 100, 5, 0, ""},
        {"fast_pct", "Faster: speed", 100, 150, 5, 100, "%"},
        {"slow_w", "Slower: weight", 0, 100, 5, 0, ""},
        {"slow_pct", "Slower: speed", 50, 100, 5, 100, "%"},
        {"od_w", "Overdrive: weight", 0, 100, 5, 0, ""},
        {"od_pct", "Overdrive: speed", 100, 150, 5, 100, "%"},
        {"od_sec", "Overdrive: up to (s)", 2, 15, 1, 6, " s"},
        {"tempo_w", "Tempo shift: weight (slow dip, then fast)", 0, 100, 5, 0, ""},
        {"hp_pct", "Boss health", 100, 150, 5, 100, "%"},
        {"dmg_pct", "Boss damage", 50, 250, 10, 100, "%"},
        {"mom_dmg", "Momentum: boss damage per later boss", 0, 10, 1, 0, "%"},
        {"mom_spd", "Momentum: boss speed per later boss", 0, 5, 1, 0, "%"},
        {"recovery", "Move cancelling (decide frame; lower = sooner)", 30, 100, 5, 100, "%"},
    };
    return k[f >= 0 && f < kModCount ? f : 0];
}
struct Mods { int v[kModCount]; };
inline int ClampMod(int f, int x) { const ModSpec& m = ModInfo(f); return x < m.lo ? m.lo : x > m.hi ? m.hi : x; }
inline Mods ClampMods(Mods m) { for (int f = 0; f < kModCount; ++f) m.v[f] = ClampMod(f, m.v[f]); return m; }
inline Mods DiffMods(int d) {
    //                       chance enrage fastW fast% slowW slow% odW od% odS tempoW  hp%  dmg% momD momS recov
    static const int t[4][kModCount] = {
        /* Default   */ {     0,     0,    0, 100,    0, 100,   0, 100,  6,     0,  100, 100,   0,   0, 100},
        /* Veteran   */ {    15,     0,   50, 120,   35,  85,   0, 100,  6,    15,  105, 120,   0,   0,  85},
        /* Demon     */ {    30,    15,   45, 130,   25,  75,  12, 125,  6,    18,  110, 140,   2,   0,  70},
        /* Nightmare */ {    45,    15,   40, 135,   25,  70,  15, 135,  8,    20,  120, 160,   3,   1,  50},
    };
    Mods m{};
    const int i = d >= 0 && d < 4 ? d : 0;
    for (int f = 0; f < kModCount; ++f) m.v[f] = t[i][f];
    return ClampMods(m);
}
inline bool ModsStock(const Mods& m) {
    const Mods d = DiffMods(kDiffDefault);
    return m.v[kMChance] == 0 && (m.v[kMEnrage] == 0) && m.v[kMHpPct] == 100 && m.v[kMDmgPct] == 100 && m.v[kMMomDmg] == 0 && m.v[kMMomSpd] == 0 &&
           m.v[kMRecovery] == d.v[kMRecovery];
}
inline std::string ModsText(const Mods& m) {
    std::string t;
    for (int f = 0; f < kModCount; ++f) { if (f) t += ','; t += std::to_string(m.v[f]); }
    return t;
}
// "a,b,c..." -> mods (missing / bad numbers keep the given defaults, every value clamped)
inline Mods ModsParse(const std::string& text, Mods def) {
    size_t at = 0;
    for (int f = 0; f < kModCount && at <= text.size(); ++f) {
        const size_t end = text.find(',', at);
        const std::string tok = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        char* stop = nullptr;
        const long v = tok.empty() ? 0 : std::strtol(tok.c_str(), &stop, 10);
        if (!tok.empty() && stop && *stop == 0) def.v[f] = (int)v;
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return ClampMods(def);
}
// The Training config for the k-th boss of the run (0-based): momentum adds k steps of damage and speed. on = 0 when it changes nothing.
inline N3RushCfg BuildRushCfg(const Mods& in, int k, uint32_t seed) {
    const Mods m = ClampMods(in);
    if (k < 0) k = 0;
    N3RushCfg c;
    std::memset(&c, 0, sizeof c);
    c.size = (int)sizeof c; c.version = N3RUSH_VERSION;
    c.basePct = N3RushClampSpeed(100 + k * m.v[kMMomSpd]);
    c.chancePct = m.v[kMChance];
    c.enrageHpPct = m.v[kMEnrage] ? 40 : 0; c.enrageAddPct = m.v[kMEnrage];
    c.fastW = m.v[kMFastW]; c.fastPct = m.v[kMFastPct]; c.fastMinMs = 1500; c.fastMaxMs = 3000;
    c.slowW = m.v[kMSlowW]; c.slowPct = m.v[kMSlowPct]; c.slowMinMs = 1500; c.slowMaxMs = 3000;
    c.odW = m.v[kMOdW]; c.odPct = m.v[kMOdPct]; c.odMaxMs = m.v[kMOdSec] * 1000; c.odMinMs = c.odMaxMs * 2 / 3; c.odCoolMs = 10000;
    c.tempoW = m.v[kMTempoW]; c.tempoSlowPct = 70; c.tempoSlowMs = 400; c.tempoFastPct = 140; c.tempoFastMs = 800;
    c.hpPct = m.v[kMHpPct];
    c.dmgPct = m.v[kMDmgPct] + k * m.v[kMMomDmg];
    c.recoveryPct = m.v[kMRecovery];
    c.seed = seed;
    c.on = 1;
    N3RushSanitize(&c);
    c.on = !(ModsStock(m) && c.basePct == 100) ? 1 : 0;
    return c;
}

// ---- arena: where each boss is fought ----
// Own = the Boss Matches Fight now (the boss's own arena). Here = Training's summon-here session where the player stands (the path
// 'Training here' uses, as a Boss Match). First = the first boss in its own arena, every later one summoned where the player then stands.
enum ArenaMode : int { kArenaOwn = 0, kArenaHere = 1, kArenaFirst = 2, kArenaCount = 3 };
inline const char* ArenaName(int a) {
    static const char* const n[kArenaCount] = {"Boss's own arena", "Where I'm standing", "First boss's arena"};
    return a >= 0 && a < kArenaCount ? n[a] : "?";
}
inline const char* ArenaKey(int a) {
    static const char* const n[kArenaCount] = {"own", "here", "first"};
    return a >= 0 && a < kArenaCount ? n[a] : "own";
}
// true = summon the index-th boss of the run where the player stands (unless that is refused: then its own arena)
inline bool UseHere(int mode, int index) { return mode == kArenaHere || (mode == kArenaFirst && index > 0); }

}  // namespace brush
