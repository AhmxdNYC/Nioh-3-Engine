// bossrush_difficulty_calc.h - Boss Rush difficulty (Rush modifiers): the preset table, the Custom slider values and the per-boss
// Nioh3Training config (momentum by run index). Pure: Nioh3BossRematch/tests/boss_rush_test.cpp.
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
    kMHpPct, kMDmgPct, kMMomDmg, kMMomSpd, kMRecovery, kMBaseSpd, kMCancelChance, kMCancelCd, kModCount  // new fields last: an older saved mods= line keeps its order
};
struct ModSpec { const char* key; const char* label; int lo, hi, step, def; const char* unit; };
inline const ModSpec& ModInfo(int f) {
    static const ModSpec k[kModCount] = {
        {"chance", "Event chance per check", 0, 100, 5, 0, "%"},
        {"enrage", "Enrage under 40% HP: extra chance", 0, 50, 5, 0, "%"},
        {"fast_w", "Faster: weight", 0, 100, 5, 0, ""},
        {"fast_pct", "Faster: speed", 100, 170, 5, 100, "%"},
        {"slow_w", "Slower: weight", 0, 100, 5, 0, ""},
        {"slow_pct", "Slower: speed", 50, 100, 5, 100, "%"},
        {"od_w", "Overdrive: weight", 0, 100, 5, 0, ""},
        {"od_pct", "Overdrive: speed", 100, 170, 5, 100, "%"},
        {"od_sec", "Overdrive: up to (s)", 2, 15, 1, 6, " s"},
        {"tempo_w", "Tempo shift: weight (slow dip, then fast)", 0, 100, 5, 0, ""},
        {"hp_pct", "Boss health (% of stock)", 30, 150, 5, 60, "%"},  // test11: 30 .. 150 (was 100 .. 150)
        {"dmg_pct", "Boss damage", 50, 300, 10, 100, "%"},
        {"mom_dmg", "Momentum: boss damage per later boss", 0, 10, 1, 0, "%"},
        {"mom_spd", "Momentum: boss speed per later boss", 0, 5, 1, 0, "%"},
        {"recovery", "Move cancelling (decide frame; lower = sooner)", 30, 100, 5, 100, "%"},
        {"base_spd", "Base boss speed (between events)", 100, 130, 5, 100, "%"},
        {"cancel_chance", "Move cancelling: chance per attack", 0, 100, 5, 100, "%"},
        {"cancel_cd", "Move cancelling: cooldown after a cancel", 0, 15000, 500, 0, " ms"},
    };
    return k[f >= 0 && f < kModCount ? f : 0];
}
struct Mods { int v[kModCount]; };
inline int ClampMod(int f, int x) { const ModSpec& m = ModInfo(f); return x < m.lo ? m.lo : x > m.hi ? m.hi : x; }
inline Mods ClampMods(Mods m) { for (int f = 0; f < kModCount; ++f) m.v[f] = ClampMod(f, m.v[f]); return m; }
inline Mods DiffMods(int d) {
    // Harder through damage, speed, overdrive, tempo, move cancelling and momentum; health stays modest.
    // 2.0.16-test8 (user 01:00 'health ... scaled way too high, a drag'): boss health 100 / 103 / 106 / 110 % (was 100 / 105 / 110 / 120).
    // test6 log: Yamagata's max HP was stock in the rush (39165, as in a normal Boss Match 22:08:44); Nightmare's 120 % was the player's
    // hits x0.83 ('PRACTICE damage x0.83: player deals' 00:52:38) and its 4:48.9 split (00:58:34.625). Health is the 'hp_pct' column;
    // momentum never adds health (BuildRushCfg: hpPct is the same for every boss of the run). No tier above +25 % (tests).
    // 2.0.16-test8 tempo retune (user 01:11 'tempo is mostly quick, not changing across the fight'; light, each value <= ~20 %): test6
    // Nightmare, Yamagata 276 s: base 115 % 59.6 %, overdrive 15.3 %, faster 11.8 %, slower 7.0 %, tempo 6.3 % of the fight (never 100 %).
    // Now fewer checks fire (chance 65 -> 55 / 50 -> 45 / 35 -> 30), slower weighs more (10 -> 12 / 15 -> 18 / 20 -> 24) and lasts longer
    // (1.5-3 s -> 1.8-3.6 s), fast / overdrive / tempo weigh a little less, overdrive is 1 s shorter on Demon / Nightmare, and the base speed
    // is lower on Demon (110 -> 105) and Nightmare (115 -> 108). Event speeds are relative to the
    // base speed (Nightmare faster = 160 % x 115 % -> the 170 % cap).
    // Move cancelling: an attack cancels early only on its roll (cancel%), then that boss waits cancelCd ms (live 22:08: every attack
    // of a 35 % rush cancelled early, decide frame 118 -> 42 frames on average, ~36 cancels a minute).
    // 2.0.16-test10 (user 01:33 'cancelling lock across the board needs to lock noticeably longer'): test8 Nightmare (40 % / 3500 ms),
    // Yoritomo 01:25:34-01:31:27: 27 real early decide frames in 353 s, gaps min 4.9 s, median 12.9 s; Ibaraki Doji 01:31:44-01:33:14:
    // 14 in 91 s, gaps min 4.2 s, median 7.5 s ('AGGREA: ... decide frame A -> B' lines). Cooldown doubled (6000 / 4500 / 3500 ->
    // 12000 / 9000 / 7000 ms) and the chance trimmed by 5 (20 / 30 / 40 -> 15 / 25 / 35 %).
    // 2.0.16-test11 (user 02:05 'boss health ... sooo high'): nothing was multiplied - test10 Yoritomo, max HP 45692 at spawn (01:55:16.123),
    // every player hit x0.90 ('BOSS RUSH damage ...: player on the boss 242 hits, raw 50792 -> applied 45713 (x0.90 overall)' 02:00:56.765):
    // stock HP takes ~240 hits of this player. Boss health is now a real share of stock: Default 60 / Veteran 65 / Demon 70 / Nightmare
    // 75 %, Custom 30 .. 150 %. Applied as the player's hit multiplier (x 100 / hp%: 60 % = x1.66), not a max-HP write (no RE'd safe field).
    //                       chance enrage fastW fast% slowW slow% odW od% odS tempoW  hp%  dmg% momD momS recov base cancel% cancelCd
    static const int t[4][kModCount] = {
        /* Default   */ {     0,     0,    0, 100,    0, 100,   0, 100,  6,     0,   60, 100,   0,   0, 100, 100,    100,      0},
        /* Veteran   */ {    30,    10,   45, 130,   24,  80,  10, 130,  6,    18,   65, 150,   3,   1,  70, 100,     15,  12000},
        /* Demon     */ {    45,    20,   40, 145,   18,  75,  18, 150,  7,    22,   70, 200,   5,   2,  50, 105,     25,   9000},
        /* Nightmare */ {    55,    25,   35, 160,   12,  70,  22, 170,  9,    27,   75, 260,   6,   2,  35, 108,     35,   7000},
    };
    Mods m{};
    const int i = d >= 0 && d < 4 ? d : 0;
    for (int f = 0; f < kModCount; ++f) m.v[f] = t[i][f];
    return ClampMods(m);
}
inline bool ModsStock(const Mods& m) {
    const Mods d = DiffMods(kDiffDefault);
    return m.v[kMChance] == 0 && (m.v[kMEnrage] == 0) && m.v[kMHpPct] == 100 && m.v[kMDmgPct] == 100 && m.v[kMMomDmg] == 0 && m.v[kMMomSpd] == 0 &&
           m.v[kMRecovery] == d.v[kMRecovery] && m.v[kMBaseSpd] == 100;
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
    c.basePct = N3RushClampSpeed(m.v[kMBaseSpd] + k * m.v[kMMomSpd]);
    c.chancePct = m.v[kMChance];
    c.enrageHpPct = m.v[kMEnrage] ? 40 : 0; c.enrageAddPct = m.v[kMEnrage];
    c.fastW = m.v[kMFastW]; c.fastPct = m.v[kMFastPct]; c.fastMinMs = 3000; c.fastMaxMs = 5000;  // test11: held 3-5 s (was 1.5-3 s)
    c.slowW = m.v[kMSlowW]; c.slowPct = m.v[kMSlowPct]; c.slowMinMs = 3000; c.slowMaxMs = 4500;  // test11: held 3-4.5 s (test8 1.8-3.6, before 1.5-3)
    c.odW = m.v[kMOdW]; c.odPct = m.v[kMOdPct]; c.odMaxMs = m.v[kMOdSec] * 1000; c.odMinMs = c.odMaxMs * 2 / 3; c.odCoolMs = 10000;
    c.tempoW = m.v[kMTempoW]; c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400;  // test11: 3.6 s (was 0.4 + 0.8 = 1.2 s)
    c.hpPct = m.v[kMHpPct];
    c.dmgPct = m.v[kMDmgPct] + k * m.v[kMMomDmg];
    c.recoveryPct = m.v[kMRecovery];
    c.cancelChancePct = m.v[kMCancelChance];
    c.cancelCdMs = m.v[kMCancelCd];
    c.seed = seed;
    c.on = 1;
    N3RushSanitize(&c);
    c.on = !(ModsStock(m) && c.basePct == 100) ? 1 : 0;
    return c;
}

}  // namespace brush
