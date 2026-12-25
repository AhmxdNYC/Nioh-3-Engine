// bossrush_difficulty_calc.h - Boss Rush difficulty (Rush modifiers): the preset table, the Custom slider values and the per-boss
// Nioh3Training config (momentum by run index). Pure: bossrush/tests/boss_rush_test.cpp.
// The Training side (speed event timer, hooks): training/rush_speed.h / rush_speed_game.h; the ABI: shared/rush_abi.h.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include "../shared/rush_abi.h"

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
// the four named difficulties; Custom's own values belong to a run (One boss, Boss Practice)
inline int OneTierClamp(int t) { return t >= kDiffDefault && t <= kDiffNightmare ? t : kDiffDefault; }
inline int OneTierNext(int t, int dir) { return (OneTierClamp(t) + (dir < 0 ? 3 : 1)) % 4; }
// The slider values (Custom shows every one; a preset fills them in). Speeds in %, weights relative, chance in %.
enum ModField : int {
    kMChance = 0, kMEnrage, kMFastW, kMFastPct, kMSlowW, kMSlowPct, kMOdW, kMOdPct, kMOdSec, kMTempoW,
    kMHpPct, kMDmgPct, kMMomDmg, kMMomSpd, kMRecovery, kMBaseSpd, kMCancelChance, kMCancelCd, kMKiPct, kModCount  // new fields last: an older saved mods= line keeps its order
};
struct ModSpec { const char* key; const char* label; int lo, hi, step, def; const char* unit; };
inline const ModSpec& ModInfo(int f) {
    static const ModSpec k[kModCount] = {
        {"chance", "Rhythm: pressure", 0, 100, 5, 0, "%"},
        {"enrage", "Rhythm: more pressure under 40% HP", 0, 50, 5, 0, "%"},
        {"fast_w", "Faster attacks", 0, 100, 5, 0, ""},
        {"fast_pct", "Faster: speed", 100, 200, 5, 100, "%"},
        {"slow_w", "Slower attacks", 0, 100, 5, 0, ""},
        {"slow_pct", "Slower: speed", 40, 100, 5, 100, "%"},
        {"od_w", "Overdrive attacks", 0, 100, 5, 0, ""},
        {"od_pct", "Overdrive: speed", 100, 200, 5, 100, "%"},
        {"od_sec", "Overdrive: up to (s)", 2, 15, 1, 6, " s"},
        {"tempo_w", "Faster: longer still", 0, 100, 5, 0, ""},
        {"hp_pct", "Boss health (% of the base game)", 100, 100, 1, 100, "%"},  // fixed since 2026-12-25: more than the base game never reached a boss who has his own health already (N3RushArenaCompPct never cuts the player). An older saved value is clamped
        {"dmg_pct", "Boss damage", 50, 300, 10, 100, "%"},
        {"mom_dmg", "Momentum: boss damage per later boss", 0, 10, 1, 0, "%"},
        {"mom_spd", "Momentum: boss speed per later boss", 0, 5, 1, 0, "%"},
        {"recovery", "Move cancelling: how early (lower = earlier)", 30, 100, 5, 100, "%"},
        {"base_spd", "Base boss speed", 100, 130, 5, 100, "%"},
        {"cancel_chance", "Cancel lock: chance to leave an attack early", 0, 100, 5, 100, "%"},
        {"cancel_cd", "Cancel lock: wait after leaving one", 0, 15000, 500, 0, " ms"},
        {"ki_pct", "Boss Ki (% of the base game)", 100, 300, 5, 100, "%"},
    };
    return k[f >= 0 && f < kModCount ? f : 0];
}
struct Mods { int v[kModCount]; };
inline int ClampMod(int f, int x) { const ModSpec& m = ModInfo(f); return x < m.lo ? m.lo : x > m.hi ? m.hi : x; }
// What a value really does, for the menu. The speeds are the ones he plays: the Combat tool brings the set ones closer to normal and adds the base speed (tools/combat/rush_event.h N3EvPct,
// the same rule; tests/rush_phases_test.cpp holds the two together). The pressure works from 60 to 85 (N3EV_P0 .. P2), anything lower but 0 plays as 60, anything higher as 85.
constexpr int kPressLo = 60, kPressHi = 85;
// The three weights only count as 0 or more: On / Off on the page. The faster ones are on through either of their two weights.
inline bool ModIsSwitch(int f) { return f == kMFastW || f == kMSlowW || f == kMOdW; }
inline int ModShown(const Mods& m, int f) {
    const int v = m.v[f];
    if (ModIsSwitch(f)) return v > 0 || (f == kMFastW && m.v[kMTempoW] > 0);
    if (f == kMChance) return v <= 0 ? 0 : v < kPressLo ? kPressLo : v > kPressHi ? kPressHi : v;
    if (f != kMSlowPct && f != kMFastPct && f != kMOdPct) return v;
    const int own = f == kMSlowPct ? N3RushClampI(100 - (100 - v) * 2 / 5, 40, 100) : f == kMFastPct ? 100 + (v - 100) * 4 / 5 : N3RushClampI(100 + (v - 100) * 97 / 100, 100, 190);
    const int most = f == kMSlowPct ? 110 : f == kMFastPct ? 155 : 178, top = own > most ? own : most, x = N3RushClampSpeed((own * N3RushClampSpeed(m.v[kMBaseSpd]) + 50) / 100);
    return x < top ? x : top;
}
// One step left / right of a value: the pressure only stops where it changes something (0, then 60 .. 85).
inline int ModStep(const Mods& m, int f, int dir) {
    const int s = ModInfo(f).step, v = ModShown(m, f);
    if (f == kMChance) return dir > 0 ? (v < kPressLo ? kPressLo : v + s > kPressHi ? kPressHi : v + s) : v <= kPressLo ? 0 : v - s;
    return ClampMod(f, m.v[f] + (dir > 0 ? s : -s));
}
// test12 (user 02:47 'I don't see cancel lock adjusting in difficulty tab'): the Difficulty values page order: move cancelling (the
// cancel lock) first, right under Difficulty / Modifiers, then the base speed and the speed phases, health / damage, momentum.
// Not on the page: kMOdSec (nothing reads it) and kMTempoW (goes with the Faster switch). They stay fields: the saved mods= line keeps its order.
constexpr int kModRows = kModCount - 2;
inline int ModPageOrder(int i) {
    static const int o[kModRows] = {kMRecovery, kMCancelChance, kMCancelCd, kMBaseSpd, kMChance, kMEnrage, kMFastW, kMFastPct, kMSlowW, kMSlowPct,
                                     kMOdW, kMOdPct, kMHpPct, kMDmgPct, kMKiPct, kMMomDmg, kMMomSpd};
    return i >= 0 && i < kModRows ? o[i] : 0;
}
inline Mods ClampMods(Mods m) { for (int f = 0; f < kModCount; ++f) m.v[f] = ClampMod(f, m.v[f]); return m; }
// Which name plays the t13 feel ("good spot in terms of me expressing myself just not difficulty", 25 December 1:35 AM). kDiffVeteran: Veteran is it, Demon and Nightmare go up from there.
// kDiffDemon ("we might end up deciding make it demon"): Demon is it, Veteran lies halfway between the plain game and it, Nightmare stays the same. This one line changes it all.
constexpr int kFeelTier = kDiffVeteran;
inline Mods DiffModsAt(int d, int feel) {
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
    // 2.0.16-test11 (user 02:05 / 02:09 'boss hp should only very lightly go up ... from base game'): nothing was multiplied (test10
    // Yoritomo: 242 hits, raw 50792 -> applied 45713, x0.90 only, 02:00:56.765); the high HP is the ARENA's level: Yamagata 13515 in his own
    // mission (19:52:09.848), 39165 in Ibaraki Doji's arena REA75 (22:08:43). Health is now the boss's REAL max HP = its base-game HP (learned
    // in its own mission) x Default 100 / Veteran 102 / Demon 104 / Nightmare 106 % (Custom 100 .. 150); the player's hits are unscaled.
    // 2.0.16-test11 (user 02:20 'the damage bosses do shouldn't be increased by too much in difficulty options like health'): boss damage
    // Default 100 / Veteran 102 / Demon 104 / Nightmare 106 %, the same as health (user 02:24; was 150 / 200 / 260) and no momentum damage (momD 0, was +3 / +5 / +6 %
    // per later boss: Nightmare's 10th boss hit at 314 %). test10 Nightmare log: 'boss on the player 107 hits, x2.59' (02:00:56.765).
    // The tiers now differ mainly by the speed phases and move cancelling. Custom keeps 50 .. 300 % (default 100) and momD 0 .. 10.
    // Nightmare after two runs on it ("better right now ... little more rythm, bit longer events, little bit more challenging"): heavier weights =
    // stretches about half as long again and an attack more, all three patterns in a fight with a peak after each (rush_beat.h N3BT_LONG_*),
    // chance 60 = shorter breaths.
    // 2026-12-24 ("Nightmare can scale boss health n damage more and also alternate speeds more to feel dancy like n scary"): health 115 % (120 was the
    // one called a drag), damage 130 %, and the shorter, more varied figures of rush_beat.h; the speeds and weights stay (mean speed as before).
    // 2026-12-24, after two cleared Nightmare runs ("not difficult / scary, I should be struggling ... scale the health damage artificially more a chunk"):
    // health 145 %, damage 190 %, attacks cancelled more often and sooner again (45 % / 5.5 s); the rhythm and the speeds stay.
    // 2026-12-24, the next run ("I still didn't feel scared much by speeds cancels n rhythms", "scale the bosses ki too"): cancels in chains of two or three
    // (60 % / 2.5 s, ea_gate_calc.h), a slower hold and a faster snap inside the attacks (64 / 185 %, rush_beat.h), boss Ki 150 %.
    // 2026-12-24, after playing that ("snapping is horrible, feels like random bs", "damage too high now too"): no speed change inside an attack any more, each
    // attack has one speed and they come in waves of pressure with an opening after each (rush_beat.h); 70 / 135 / 160 % on a base of 103 %, damage 150 %.
    // 2026-12-24 23:30 ("he spam cancelling what happened to cancel lock"): the lock is back at 35 % / 7 s, without chains, and it covers every way out of an attack
    // (combat_rush.h RushLock): the skipped recovery and the attack dropped before its last blow. Only his own strings are free.
    // Until t13 the tiers below followed Nightmare ("the difficulties under nightmare scale down from it"): one Nightmare row, the plain game as the zero
    // point: Veteran goes a third of the way, Demon two thirds. Change Nightmare and they follow. Cut towards the easy side. The cancel lock is
    // off in Default (100 % / 0 ms); its scale starts at never / 16 s instead.
    //                       chance enrage fastW fast% slowW slow% odW od% odS tempoW  hp%  dmg% momD momS recov base cancel% cancelCd  ki%
    static const int stock[kModCount]     = { 0,  0,  0, 100,  0, 100,  0, 100, 6,  0, 100, 100, 0, 0, 100, 100, 100,     0, 100};
    static const int zero[kModCount]      = { 0,  0,  0, 100,  0, 100,  0, 100, 6,  0, 100, 100, 0, 0, 100, 100,   0, 16000, 100};
    // 2026-12-25: t13's Nightmare is the feel, the two rows after it go up from there: damage, speed, more of the highest speed (chance: tools/combat/rush_event.h N3EvBy),
    // the last 40 % (enrage) and cancels. The pauses are the same in all three ("the gap stuff shouldn't change as difficulty goes up"). The speeds the events play come out
    // as 88 / 128 / 158, 90 / 132 / 163 and 92 / 136 / 168 % (rush_event.h N3EvPct).
    // Nightmare's damage 225 -> 205 the same night ("Lower damage a bit too not much"): his common big hit was 965 of 2658 health, three of them killed; now about 879.
    // Cancel lock 3250 -> 2750 and 2750 -> 2000 ms ("bit more cancelling multi bit on higher difficulties"); two in a row now and then: rush_event.h N3EvTwice.
    // Health 145 / 150 / 155 -> 100 %: all the fights that were liked had the base game's health (Yoritomo 45692, compensation x1.00 at "155 %"); only a boss made too strong by a foreign arena had more of it left.
    static const int up[3][kModCount] = {{60, 25, 60, 135, 55,  70, 80, 160, 9, 40, 100, 150, 0, 2,  35, 100, 100,  3500, 150},   // t13
                                         {70, 35, 60, 140, 50,  75, 90, 165, 9, 40, 100, 185, 0, 2,  35, 100, 100,  2750, 150},
                                         {85, 50, 60, 145, 45,  80, 100, 171, 9, 40, 100, 205, 0, 2,  35, 100, 100,  2000, 150}};
    Mods m{};
    const int i = d >= 0 && d < 4 ? d : 0;
    for (int f = 0; f < kModCount; ++f) m.v[f] = !i ? stock[f] : i < feel ? zero[f] + (up[0][f] - zero[f]) * i / feel : up[i == kDiffNightmare ? 2 : i - feel][f];
    return ClampMods(m);
}
inline Mods DiffMods(int d) { return DiffModsAt(d, kFeelTier); }
// Left / Right (dir -1 / 1) or A (0: only a switch does something). false = nothing changed. A switch turned on gets Nightmare's weight, one that is on keeps its own.
inline bool ModChange(Mods& m, int f, int dir) {
    if (!ModIsSwitch(f)) { if (dir) m.v[f] = ModStep(m, f, dir); return dir != 0; }
    const bool on = dir ? dir > 0 : !ModShown(m, f);
    if (on == (ModShown(m, f) != 0)) return false;
    const Mods n = DiffMods(kDiffNightmare);
    m.v[f] = on ? n.v[f] : 0;
    if (f == kMFastW) m.v[kMTempoW] = on ? n.v[kMTempoW] : 0;
    return true;
}
inline std::string ModText(const Mods& m, int f) {
    if (ModIsSwitch(f)) return ModShown(m, f) ? "On" : "Off";
    return std::to_string(ModShown(m, f)) + ModInfo(f).unit;
}
// "100 / 105 / 110 / 115 %": one value of Default .. Nightmare, for the menu
inline std::string TierText(int f) {
    std::string t;
    for (int d = kDiffDefault; d <= kDiffNightmare; ++d) { if (d) t += " / "; t += std::to_string(DiffMods(d).v[f]); }
    return t + " %";
}
inline bool ModsStock(const Mods& m) {
    const Mods d = DiffMods(kDiffDefault);
    return m.v[kMChance] == 0 && (m.v[kMEnrage] == 0) && m.v[kMHpPct] == 100 && m.v[kMDmgPct] == 100 && m.v[kMMomDmg] == 0 && m.v[kMMomSpd] == 0 &&
           m.v[kMRecovery] == d.v[kMRecovery] && m.v[kMBaseSpd] == 100 && m.v[kMKiPct] == 100;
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
constexpr int kMomSpdMost = 10;
// The Training config for the k-th boss of the run (0-based): momentum adds k steps of damage and speed. on = 0 when it changes nothing.
inline N3RushCfg BuildRushCfg(const Mods& in, int k, uint32_t seed) {
    const Mods m = ClampMods(in);
    if (k < 0) k = 0;
    N3RushCfg c;
    std::memset(&c, 0, sizeof c);
    c.size = (int)sizeof c; c.version = N3RUSH_VERSION;
    // Every later boss is a little faster, in every speed event since 2026-12-25 (before, the events left basePct out). At most kMomSpdMost in all: a long run keeps its difficulty.
    const int mom = k * m.v[kMMomSpd]; c.basePct = N3RushClampSpeed(m.v[kMBaseSpd] + (mom < kMomSpdMost ? mom : kMomSpdMost));
    c.chancePct = m.v[kMChance];
    c.enrageHpPct = m.v[kMEnrage] ? 40 : 0; c.enrageAddPct = m.v[kMEnrage];
    // 2.0.16-test11 phases (user 02:11 'Oh were fast for a bit / Oh were slower for a bit'): held phases, not short events. Faster 6-10 s,
    // slower 6-9 s, normal 6-12 s (rush_speed.h), overdrive a rarer (half weight) 4-6 s peak; the tempo shift's mid-event flip is gone (its
    // weight goes to faster). test10 Nightmare log (01:55-02:03, 491 s): 67 events, faster 1.6-3.0 s, tempo 1.25 s, normal 2.4-5.9 s.
    // Mean boss speed (sim, 200 x 400 s) test10 -> test11: Veteran 106.2 -> 105.5 %, Demon 118.8 -> 117.8 %, Nightmare 127.6 -> 124.5 %.
    c.fastW = m.v[kMFastW] + m.v[kMTempoW]; c.fastPct = m.v[kMFastPct]; c.fastMinMs = 6000; c.fastMaxMs = 10000;
    c.slowW = m.v[kMSlowW]; c.slowPct = m.v[kMSlowPct]; c.slowMinMs = 6000; c.slowMaxMs = 9000;
    c.odW = m.v[kMOdW] / 2; c.odPct = m.v[kMOdPct]; c.odMinMs = 4000; c.odMaxMs = 6000; c.odCoolMs = 32000;  // rhythm2: 20 s never bound (overdrive as often as slower)
    // The Combat tool plays all this on the boss's attacks (tools/combat/rush_beat.h): a weight of 0 takes that speed out, the chance = how short
    // the openings are. The ms ranges below are the timed fallback for a boss whose attacks cannot be read.
    c.tempoW = 0; c.tempoSlowPct = 70; c.tempoSlowMs = 1200; c.tempoFastPct = 140; c.tempoFastMs = 2400;  // no tempo shift phases (kept valid)
    c.hpPct = m.v[kMHpPct];
    c.dmgPct = m.v[kMDmgPct] + k * m.v[kMMomDmg];
    c.recoveryPct = m.v[kMRecovery];
    c.cancelChancePct = m.v[kMCancelChance];
    c.cancelCdMs = m.v[kMCancelCd];
    c.kiPct = m.v[kMKiPct];
    c.seed = seed;
    c.on = 1;
    N3RushSanitize(&c);
    c.on = 1;  // test11: always on in a rush (Default too): every boss gets its base-game max HP (Training's RushHpTick)
    return c;
}
// ---- 2.0.16-test11 Modifiers (user 02:22 'give options to do slow mode only fast mode ... so could look at each one and cancel only') ----
// Which of the tier's modifiers a run uses. The tier (Default .. Nightmare / Custom) still sets every speed, rate, health and damage
// value; the mode only switches parts off. A phase-only mode (Fast / Slow / Overdrive only) keeps the tier's rhythm and base speed with
// only that phase kind and no move cancelling; Cancels only = the tier's move-cancel lockout with no speed phases at stock base speed;
// None = no speed change and no cancelling. Health and damage stay the tier's in every mode.
enum RushMode : int { kModeMixed = 0, kModeFast, kModeSlow, kModeOd, kModeCancels, kModeNone, kModeCount };
inline const char* ModeName(int m) {
    static const char* const n[kModeCount] = {"Mixed", "Fast only", "Slow only", "Overdrive only", "Cancels only", "None"};
    return m >= 0 && m < kModeCount ? n[m] : n[0];
}
inline const char* ModeKey(int m) {
    static const char* const n[kModeCount] = {"mixed", "fast", "slow", "od", "cancels", "none"};
    return m >= 0 && m < kModeCount ? n[m] : n[0];
}
inline int ModeParse(const std::string& v, int def) { for (int m = 0; m < kModeCount; ++m) if (v == ModeKey(m)) return m; return def; }
// the phase-picker filter: the kinds a mode leaves in (weights of the others 0), the cancel lockout off unless the mode keeps it
inline void ApplyMode(N3RushCfg& c, int mode) {
    if (mode <= kModeMixed || mode >= kModeCount) return;
    const bool fast = mode == kModeFast, slow = mode == kModeSlow, od = mode == kModeOd, cancels = mode == kModeCancels;
    if (!fast) c.fastW = 0;
    if (!slow) c.slowW = 0;
    if (!od) c.odW = 0;
    c.tempoW = 0;
    if (!fast && !slow && !od) { c.chancePct = 0; c.enrageHpPct = 0; c.enrageAddPct = 0; c.basePct = 100; }  // no speed phases: stock speed
    if (!cancels) { c.recoveryPct = 100; c.cancelChancePct = 100; c.cancelCdMs = 0; }  // Default's values: no early cancel
}
inline N3RushCfg BuildRushCfgMode(const Mods& in, int k, uint32_t seed, int mode) {
    N3RushCfg c = BuildRushCfg(in, k, seed);
    ApplyMode(c, mode);
    N3RushSanitize(&c);
    c.on = 1;
    return c;
}

}  // namespace brush
