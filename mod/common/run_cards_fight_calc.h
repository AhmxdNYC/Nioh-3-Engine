// run_cards_fight_calc.h - the run's cards (Boss Rush "Run picks", Roguelike): what the cards add up to (PickFx), and the cards that change while a fight goes on. PickMood is what one
// fight remembers (its time, hits, pulses, the boss's half); the events change it, PickDealtNow / PickTakenNow say what a hit is worth right now.
// Nothing here is written anywhere: no fight or no card = 100 %. Pure, no game access: common/tests/rush_picks_weird_test.cpp. Cards: run_cards_calc.h.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "run_cards_build_calc.h"

namespace n3run {

// everything the taken cards add up to
struct PickFx {
    int dealt = 100, taken = 100;      // % HP damage: the player's hits / a boss's hits on the player
    int kiDealt = 100, kiTaken = 100;  // % Ki damage: the same two ways
    int burst = 100;                   // % on top for the player's Burst Counter (HP and Ki)
    int kiRegen = 100;                 // % plain Ki recovery
    int pulseHeal = 0, hitHeal = 0;    // 1/1000 of max health: per perfect Ki Pulse / per hit (at most 4 a second)
    int hpCap = 100;                   // health never above this % of max
    int drain = 0;                     // 1/10000 of max health lost per second in a fight, never below 10 %
    int noHeal = 0;                    // in a fight health never goes up
    int bossSpeed = 0, bossKi = 0;     // points on the boss's speed %; how much more Ki he has, in %
    int bossTaken = 100;               // % the boss's recovery takes before it may act again
    int arts = 0;                      // every fight starts with Arts Proficiency full
    int score = 0;                     // points on the score %
    int twice = 0;                     // the next fight counts double, dying loses the run's score
    int mySpeed = 0;                   // points on the player's own speed % in a fight
    // how many of each odd card are held; what they do then: PickSum (run_cards_calc.h) and below
    int mask = 0, lone = 0, eater = 0, scroll = 0, ghost = 0, snow = 0;
    int clean = 0, faces = 0, monk = 0, doom = 0, tides = 0, dice = 0, medicine = 0;
    int lives = 0, livesUsed = 0;      // Death's Bargain: still held / used up so far in this run
    uint32_t seed = 0;                 // the fight's dice, from the run code
    PickBuildFx b;                     // the cards that look at how the player fights (run_cards_build_calc.h)
};

struct PickMood {
    uint32_t run = 0;     // whose: another run starts from nothing
    int fight = -1;
    uint64_t ms = 0;      // fight time, pauses do not count
    int streak = 0;       // perfect Ki Pulses in a row since the last boss hit
    bool torn = false;    // Perfectionist: a boss has hit the player
    bool half = false;    // Two Faces: the boss was at half health
    bool charged = false; // Drunken Monk: the next hit is a big one
    bool melted = false;  // Snowball: gone in this fight
    int mine = 0, theirs = 0;  // Loaded Dice: hits so far
    int drunkMs = 0, sip = 0;  // Bad Medicine: how long the strength still lasts, 1/1000 of health drunk since the last one
    int graceMs = 0;      // Death's Bargain: right after it no hit kills
    int livesUsed = 0;    // in this run
    PickPlay play;        // weapon, style, moves
};
constexpr int kDoomStepMs = 10000, kDrunkMs = 20000, kGraceMs = 1500, kStreak = 5;

inline void PickMoodFight(PickMood& m, uint32_t run, int fight) {
    if (m.run == run && m.fight == fight) return;
    const int used = m.run == run ? m.livesUsed : 0;
    PickPlay play = m.play;
    if (m.run != run) play.habit = PickHabit{};
    PickPlayFight(play);
    m = PickMood{};
    m.run = run; m.fight = fight; m.livesUsed = used; m.play = play;
}

// ---- what counts right now ----
inline int PickDoomFrom(int n) { return n <= 1 ? 120000 : n == 2 ? 60000 : 30000; }
inline int PickTideMs(int n) { return n <= 1 ? 15000 : 12000; }  // a wave and the opening after it take up to 12 s: every tide has an opening in it
inline int PickTidePct(int n) { return n <= 1 ? 150 : 180; }
inline bool PickTideMine(const PickFx& f, const PickMood& m) { return m.ms / (uint64_t)PickTideMs(f.tides) % 2 == 0; }
inline int PickDie(uint32_t seed, int who, int k) {  // 1 .. 6
    uint32_t h = (seed ^ (uint32_t)(k * 2 + who)) * 0x9E3779B1u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return 1 + (int)(h % 6u);
}
inline int PickDiePct(int n, int eyes) { return eyes == 6 ? (n >= 3 ? 800 : 400) : 75; }
// % for the player's hit
inline int PickDealtNow(const PickFx& f, const PickMood& m, bool fight) {
    int64_t p = f.dealt;
    if (!fight) return (int)p;
    if (f.clean) p = p * (m.torn ? 60 : 100 + 40 * PickLvl(f.clean, 4)) / 100;
    if (f.faces) p = m.half ? p * (1 + PickLvl(f.faces, 3)) : p / (1 + PickLvl(f.faces, 3));
    if (f.monk && m.charged) p *= 1 + PickLvl(f.monk, 4);
    if (f.tides && PickTideMine(f, m)) p = p * PickTidePct(f.tides) / 100;
    if (f.dice) p = p * PickDiePct(f.dice, PickDie(f.seed, 0, m.mine)) / 100;
    if (f.medicine && m.drunkMs > 0) p = p * (100 + 60 * PickLvl(f.medicine, 3)) / 100;
    p = p * PickBuildDealt(f.b, m.play, f.seed, m.ms) / 100;
    return (int)(p < 10 ? 10 : p > 5000 ? 5000 : p);
}
// % for a boss's hit on the player. More than 100 % from the plain cards is not in here: that part goes through the boss's config (PickOnBoss). In a run of
// rooms it is in here, because normal enemies have no config.
inline int PickTakenNow(const PickFx& f, const PickMood& m, bool fight) {
    int64_t p = f.taken < 100 || f.b.rooms ? f.taken : 100;
    if (!fight) return (int)p;
    if (f.faces) p = m.half ? p * (1 + PickLvl(f.faces, 3)) : p / (1 + PickLvl(f.faces, 3));
    if (f.doom && m.ms >= (uint64_t)PickDoomFrom(f.doom)) {
        const uint64_t steps = (m.ms - (uint64_t)PickDoomFrom(f.doom)) / kDoomStepMs + 1;
        p = p * (100 + 10 * (int64_t)(steps > 20 ? 20 : steps)) / 100;
    }
    if (f.tides && !PickTideMine(f, m)) p = p * PickTidePct(f.tides) / 100;
    if (f.dice >= 2) p = p * PickDiePct(f.dice, PickDie(f.seed, 1, m.theirs)) / 100;
    p = p * PickBuildTaken(f.b, m.play, f.seed, m.ms) / 100;
    return (int)(p < 10 ? 10 : p > 2000 ? 2000 : p);
}

// ---- what happens in a fight ----
inline void PickOnTime(PickMood& m, int dtMs) {
    if (dtMs <= 0) return;
    m.ms += (uint64_t)dtMs;
    m.drunkMs = m.drunkMs > dtMs ? m.drunkMs - dtMs : 0;
    m.graceMs = m.graceMs > dtMs ? m.graceMs - dtMs : 0;
    PickPlayTime(m.play, dtMs);
}
inline void PickOnHitBoss(PickMood& m, const PickFx& f, uint64_t left, uint64_t max) {  // left = its health after the hit; max 0 = not known
    m.charged = false;
    ++m.mine;
    if (max && left <= max / 2) m.half = true;
    PickAfterHit(m.play, f.b, m.half);
}
inline void PickOnHitMe(PickMood& m, const PickFx& f, uint64_t left, uint64_t max) {
    m.torn = true;
    m.streak = 0;
    ++m.theirs;
    PickOnHurt(m.play);
    if (f.snow && max && left < max / (f.snow >= 2 ? 2 : 4)) m.melted = true;
}
// a Ki Pulse: grade 1 = not perfect, 2 = perfect. Returns 1/1000 of max health it costs.
inline int PickOnPulse(PickMood& m, const PickFx& f, int grade) {
    if (grade == 1) { m.streak = 0; if (f.monk) m.charged = true; }
    if (grade != 2) return 0;
    if (++m.streak >= kStreak && f.clean >= 2) m.torn = false;
    return 40 * PickLvl(f.monk, 4);
}
inline void PickOnDrunk(PickMood& m, int permille) {  // health that Bad Medicine turned round: every 5 % makes strong
    if (permille > 0 && (m.sip += permille) >= 50) { m.sip %= 50; m.drunkMs = kDrunkMs; }
}
inline int PickLivesLeft(const PickFx& f, const PickMood& m) { const int n = f.lives - (m.livesUsed - f.livesUsed); return n > 0 ? n : 0; }
// the last word on a boss's hit: with Death's Bargain it leaves 1 health. Asked twice for one hit (before and after the boss's own %), counts once.
inline int PickSave(PickMood& m, const PickFx& f, int dmg, uint64_t cur) {
    if (!cur || dmg <= 0 || (uint64_t)dmg < cur) return dmg;
    if (m.graceMs <= 0) {
        if (!PickLivesLeft(f, m)) return dmg;
        ++m.livesUsed;
        m.graceMs = kGraceMs;
    }
    return (int)(cur - 1);
}

// what a card is doing now, for its line on screen; "" = nothing to say
inline std::string PickNote(const char* key, const PickFx& f, const PickMood& m) {
    auto is = [key](const char* k) { return !std::strcmp(key, k); };
    char b[48] = "";
    if (is("perfectionist")) {
        if (!m.torn) return "strong";
        if (f.clean < 2) return "broken";
        snprintf(b, sizeof b, "broken, pulses %d/%d", m.streak < kStreak ? m.streak : kStreak, kStreak);
    } else if (is("twofaces")) return m.half ? "wild" : "calm";
    else if (is("drunkenmonk")) return m.charged ? "next hit!" : "";
    else if (is("tides")) snprintf(b, sizeof b, "%s, %d s", PickTideMine(f, m) ? "yours" : f.b.rooms ? "theirs" : "the boss's", (int)((PickTideMs(f.tides) - (int)(m.ms % (uint64_t)PickTideMs(f.tides)) + 999) / 1000));
    else if (is("doomclock")) {
        const int64_t left = (int64_t)PickDoomFrom(f.doom) - (int64_t)m.ms;
        if (left > 0) snprintf(b, sizeof b, "%d s left", (int)((left + 999) / 1000));
        else { const int64_t s = -left / kDoomStepMs + 1; snprintf(b, sizeof b, "boss +%d%%", (int)(10 * (s > 20 ? 20 : s))); }
    } else if (is("badmedicine") && m.drunkMs > 0) snprintf(b, sizeof b, "strong, %d s", (m.drunkMs + 999) / 1000);
    else return PickBuildNote(key, f.b, m.play, f.seed, m.ms);
    return b;
}

}  // namespace n3run
