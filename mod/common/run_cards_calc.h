// run_cards_calc.h - the run's cards (Boss Rush "Run picks", Roguelike): between two fights the player takes one of three cards. A card stays for the rest of the run (or for the
// next fight only), cards add up, and the harder ones raise the run's score. The cards themselves:
// run_cards_table_calc.h. Here: the run code, what the held cards add up to, the score and the words for it. What is offered: run_cards_offer_calc.h, one game frame: run_cards_step_calc.h.
// Pure, no game access: common/tests/rush_picks_test.cpp, common/tests/rush_picks_weird_test.cpp. Glue: run_cards_game.h, the picture: run_cards_draw.h. Boss Rush's own part: bossrush/bossrush_picks.h.
// A "fight" is a boss of Boss Rush, or a room of a run of rooms (PickRooms): there the cards follow run_cards_rooms_calc.h as well.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "../shared/rush_abi.h"
#include "run_cards_rooms_calc.h"
#include "run_cards_own_calc.h"

namespace n3run {

// ---- the run code: 00001 .. 99999, 0 = a new one for every run ----
constexpr int kPickCodeMax = 99999;
inline uint32_t PickHash(uint32_t a, uint32_t b) {  // two numbers -> one well mixed, never 0
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h ? h : 1;
}
inline int PickCodeFrom(uint32_t noise) { return 1 + (int)(PickHash(noise, 77) % (uint32_t)kPickCodeMax); }
inline int PickCodeDigit(int code, int at, int dir) {  // digit at (0 = the left one of five) one up or down, round the corner; never 00000
    static const int p[5] = {10000, 1000, 100, 10, 1};
    if (at < 0 || at > 4) return code;
    const int d = code / p[at] % 10, n = (d + (dir < 0 ? 9 : 1)) % 10;
    const int c = code + (n - d) * p[at];
    return c > 0 ? c : code + ((n + (dir < 0 ? 9 : 1)) % 10 - d) * p[at];
}

// ---- the picks of one run ----
struct PickRun {
    bool on = false;
    int code = 0;
    int taken[kPickMax] = {};
    int once = -1, onceFight = -1;  // a card for one fight, and which (run index)
    int fight = -1;                 // the fight the three on offer are for; -1 = nothing to pick
    int offer[kPickOffer] = {-1, -1, -1};
    int done = 0;                   // picks were settled up to this run index
    int64_t score = 0;
    bool lost = false;              // All or Nothing was lost
    int snow = 0;                   // Snowball: fights won since it was taken or last melted
    int snowFight = -1;             // the fight it melted in: that one does not count
    int feast = 0;                  // Blood Feast: fights/rooms won since it was taken
    int livesUsed = 0;              // Death's Bargain
    int ate = -1, doubled = -1;     // the last Hungry Ghost
    int shown = -1;                 // the fight whose Sealed Scroll is open
    int stage = 0;                  // what is on offer: PickStage (run_cards_offer_calc.h)
    int cut = -1;                   // the trader: the curse he would take away
    int elite = -1;                 // the fight that is an elite one
    int wed = 0, wedFight = -1;     // Sworn Blade: fights won since it was taken or the last swap; the fight of that swap
    int merged = -1;                // the card two others just became
    // a run of rooms only (PickRooms); Boss Rush leaves these alone
    int rooms = 0;
    int foe = kFoeBoss;             // who the room that is on is against (PickRoom)
    int ahead = kFoeBoss;           // the rooms a card must work in to be offered: PickFoe bits
    int noKi = 0;                   // the player's Ki is infinite: no card about it
    int doom = 0;                   // Doom Clock: rooms cleared since it was taken
    PickOwn own;                    // the player's own build, when he keeps it: only cards it can use are offered
};
inline void PickStart(PickRun& p, bool on, int code) { p = PickRun{}; p.on = on; p.code = code; }
inline void PickRooms(PickRun& p) { p.rooms = 1; p.foe = p.ahead = kFoeGroup; }  // right after PickStart: this run is one of rooms
inline void PickRoom(PickRun& p, int foe) { p.foe = foe == kFoeBoss ? kFoeBoss : kFoeGroup; }  // a room begins
inline bool PickSleeps(const PickRun& p, int card) { return p.rooms && p.foe != kFoeBoss && PickTagOf(card) == kTagBoss; }  // it waits for a boss: no effect, no score
inline const char* PickTextOf(const PickRun& p, int card, int have) { return p.rooms ? PickRoomText(card, have) : PickText(PickAt(card), have); }
// ---- Sealed Scroll: the rules of a fight, from the run code ----
struct PickScroll { const char* name; void (*add)(PickFx& f); };
constexpr int kScrolls = 9;
inline int PickScrollMost(int rooms) { return rooms ? kScrolls - 2 : kScrolls; }
inline const PickScroll& PickScrollAt(int code, int fight, int k, int rooms = 0) {  // k = 0.. : never the same one twice in a fight
    static const PickScroll s[kScrolls] = {
        {"double damage", [](PickFx& f) { f.dealt += 100; }},
        {"half health", [](PickFx& f) { f.hpCap = f.hpCap < 50 ? f.hpCap : 50; }},
        {"no healing", [](PickFx& f) { f.noHeal = 1; }},
        {"pulses heal 6%", [](PickFx& f) { f.pulseHeal += 60; }},
        {"slow boss", [](PickFx& f) { f.bossSpeed -= 15; }},
        {"fast boss", [](PickFx& f) { f.bossSpeed += 15; }},
        {"boss hits 50% harder", [](PickFx& f) { f.taken += 50; }},
        {"Ki comes back twice as fast", [](PickFx& f) { f.kiRegen += 100; }},
        {"Ki comes back at half speed", [](PickFx& f) { f.kiRegen -= 50; }},
    };
    int o[kScrolls];
    for (int i = 0; i < kScrolls; ++i) o[i] = i;
    uint32_t r = PickHash((uint32_t)code, (uint32_t)fight + 4000);
    for (int i = kScrolls - 1; i > 0; --i) { r = PickHash(r, 5); const int j = (int)(r % (uint32_t)(i + 1)), t = o[i]; o[i] = o[j]; o[j] = t; }
    if (rooms) {  // no boss's speed there
        static const PickScroll harder = {"enemies hit 50% harder", [](PickFx& f) { f.taken += 50; }};
        int n = 0;
        for (int i = 0; i < kScrolls; ++i) if (!std::strstr(s[o[i]].name, " boss")) o[n++] = o[i];
        k = k >= 0 && k < n ? k : 0;
        return std::strncmp(s[o[k]].name, "boss", 4) ? s[o[k]] : harder;
    }
    return s[o[k >= 0 && k < kScrolls ? k : 0]];
}
inline std::string PickScrollText(const PickRun& p, int fight, int n) {
    std::string s;
    for (int k = 0; k < n && k < PickScrollMost(p.rooms); ++k) s += (k ? ", " : "") + std::string(PickScrollAt(p.code, fight, k, p.rooms).name);
    return s;
}
// Ki, not health: a boss who has his own health already never got more of it. 20 % more Ki keeps him on his feet about a third longer (it comes back faster too), so a fight has about a tenth
// more time in which he fights back: what 10 % more health was meant to be. 40 % = about a fifth; more than that and he would hardly ever break.
constexpr int kEliteKi = 40, kEliteDmg = 25, kEliteSpeed = 8, kEliteScore = 50;  // an elite fight: points on the boss's % and on the score %
inline int PickDoomPct(const PickRun& p) { const int d = kDoomRoomPct * p.taken[PickIndex("doomclock")] * p.doom; return d > kDoomRoomMost ? kDoomRoomMost : d; }  // a run of rooms
inline PickFx PickSum(const PickRun& p, int fight) {
    PickFx f;
    if (!p.on) return f;
    f.b.rooms = p.rooms;
    for (int i = 0; i < PickCount(); ++i)
        for (int k = 0; k < p.taken[i] && !PickSleeps(p, i); ++k) { PickAt(i).add(f); f.score += PickAt(i).score; }
    if (p.once >= 0 && p.onceFight == fight) { PickAt(p.once).add(f); f.score += PickAt(p.once).score; }
    int held = 0, curses = 0;
    for (int i = 0; i < PickCount(); ++i) { held += p.taken[i]; if (PickAt(i).kind == kPkCurse) curses += p.taken[i]; }
    if (p.once >= 0 && p.onceFight == fight && PickAt(p.once).kind == kPkCurse) ++curses;
    if (f.mask >= 3) { f.dealt += 40; f.taken -= 30; } else f.taken += 20 * f.mask;
    f.dealt += f.lone * (60 - 15 * (held - f.lone));
    f.dealt += 10 * f.eater * curses;
    if (f.eater >= 2) f.pulseHeal += 10 * curses;
    f.dealt += (f.snow >= 2 ? 20 : 10) * (f.snow ? p.snow : 0);
    f.hpMult += (f.feast >= 2 ? 12 : 6) * (f.feast ? p.feast : 0);
    if (f.hpMult > 300) f.hpMult = 300;
    for (int k = 0; k < f.scroll && k < PickScrollMost(p.rooms); ++k) PickScrollAt(p.code, fight, k, p.rooms).add(f);
    if (p.rooms) { f.taken += PickDoomPct(p); f.doom = 0; }
    f.b.wins = p.wed;
    f.b.others = held - 1;
    if (p.elite == fight) { f.bossKi += kEliteKi; f.taken += kEliteDmg; f.bossSpeed += kEliteSpeed; f.score += kEliteScore; }
    f.livesUsed = p.livesUsed;
    f.seed = PickHash((uint32_t)p.code, (uint32_t)fight + 3000);
    if (f.dealt < 20) f.dealt = 20;
    if (f.taken < 40) f.taken = 40;
    if (f.kiTaken < 25) f.kiTaken = 25;
    if (f.kiRegen < 25) f.kiRegen = 25;
    return f;
}
// ---- the boss's side: on top of the difficulty (bossrush_difficulty_calc.h), through the same config the Combat tool already takes ----
inline void PickOnBoss(N3RushCfg& c, const PickFx& f) {
    c.basePct += f.bossSpeed;
    if (f.bossKi) c.kiPct = (c.kiPct > 100 ? c.kiPct : 100) * (100 + f.bossKi) / 100;  // of the difficulty's Ki, 400 % at the most (N3RushSanitize)
    if (f.taken > 100 && !f.b.rooms) c.dmgPct = c.dmgPct * f.taken / 100;  // less than 100 is done before the game decides whether the hit kills (run_cards_game.h)
    if (f.bossTaken < 100) { c.recoveryPct = c.recoveryPct * f.bossTaken / 100; if (c.recoveryPct < 30) c.recoveryPct = 30;
        if (c.chancePct > 0) c.chancePct += (100 - f.bossTaken) * 3 / 5; }  // and the openings are shorter, never under 0.85 s (tools/combat/rush_beat.h N3BeatOpenMs)
    const int on = c.on;
    c.on = 1; N3RushSanitize(&c); c.on = on;
}

// ---- the score: every boss 1000, up to 1000 more for a fast kill (gone after 5 minutes), times the cards' % ----
inline int PickScorePct(const PickFx& f) { const int p = 100 + f.score; return (p < 50 ? 50 : p) * (f.twice ? 2 : 1); }
inline int PickWon(PickRun& p, int fight, uint64_t splitMs) {
    if (!p.on) return 0;
    const int fast = splitMs >= 300000 ? 0 : (int)(1000 - splitMs / 300);
    const int g = (1000 + fast) * PickScorePct(PickSum(p, fight)) / 100;
    p.score += g;
    if (p.taken[PickIndex("snowball")] && p.snowFight != fight) ++p.snow;
    if (p.taken[PickIndex("bloodfeast")]) ++p.feast;
    if (p.taken[PickIndex("married")] && p.wedFight != fight) ++p.wed;
    if (p.rooms) p.doom = p.taken[PickIndex("doomclock")] ? p.doom + 1 : 0;
    return g;
}
// what the fight did to the cards (the game thread's PickMood). Bits: 1 = Snowball melted, 2 = Death's Bargain was called in, 4 = the Sworn Blade was swapped.
inline int PickSettle(PickRun& p, const PickMood& m, int fight) {
    if (!p.on) return 0;
    int what = 0;
    if (m.melted && m.fight == fight && p.snowFight != fight) { p.snowFight = fight; p.snow = 0; what |= 1; }
    if (m.play.swapped && m.fight == fight && p.wedFight != fight && p.taken[PickIndex("married")]) { p.wedFight = fight; if (p.wed) what |= 4; p.wed = 0; }
    if (m.livesUsed > p.livesUsed) {
        const int b = PickIndex("deathsbargain"), left = p.taken[b] - (m.livesUsed - p.livesUsed);
        std::memset(p.taken, 0, sizeof p.taken);
        p.taken[b] = left > 0 ? left : 0;
        p.once = p.onceFight = -1;
        p.snow = p.wed = p.doom = p.feast = 0;
        p.livesUsed = m.livesUsed;
        what |= 2;
    }
    return what;
}
inline void PickDied(PickRun& p, int fight) { if (p.on && PickSum(p, fight).twice) { p.score = 0; p.lost = true; } }
inline std::string PickScoreText(int64_t v) {
    std::string s = std::to_string(v < 0 ? 0 : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, 1, ',');
    return s;
}
constexpr size_t kPickLineMost = 40;  // letters in a line of the HUD
inline std::string PickPctText(int pct) { char b[24]; snprintf(b, sizeof b, "x%d.%02d", pct / 100, pct % 100); return b; }
// the list on screen, one card a line: the score first; "" = picks off. m = the fight that is on (what a card is doing now), nullptr = none. plain: the plain words beside the name, where the line has room for them
inline std::string PickList(const PickRun& p, int fight, const PickMood* m = nullptr, bool plain = false) {
    if (!p.on) return std::string();
    const PickFx f = PickSum(p, fight);
    std::string s = "Score " + PickScoreText(p.score) + "  " + PickPctText(PickScorePct(f));
    if (p.elite == fight) s += "\nElite boss (this fight)";
    if (p.once >= 0 && p.onceFight == fight) s += std::string("\n") + PickAt(p.once).name + (p.rooms ? " (this room)" : " (this fight)");
    for (int i = 0; i < PickCount(); ++i)
        if (p.taken[i]) {
            s += std::string("\n") + PickAt(i).name;
            if (p.taken[i] > 1) s += " x" + std::to_string(p.taken[i]);
            const char* key = PickAt(i).key;
            std::string note = m && m->fight == fight ? PickNote(key, f, *m) : std::string();
            if (!std::strcmp(key, "snowball") && p.snow) note = "+" + std::to_string((f.snow >= 2 ? 20 : 10) * p.snow) + "%";
            if (!std::strcmp(key, "bloodfeast") && p.feast) note = "+" + std::to_string((f.feast >= 2 ? 12 : 6) * p.feast) + "% max HP";
            if (!std::strcmp(key, "brokenmask") && f.mask >= 3) note = "whole";
            if (!std::strcmp(key, "sealedscroll")) note = p.shown == fight ? PickScrollText(p, fight, f.scroll) : "???";
            if (p.rooms && !std::strcmp(key, "doomclock")) note = p.doom ? "enemies +" + std::to_string(PickDoomPct(p)) + "%" : "";
            if (PickSleeps(p, i)) note = "boss only";
            if (const char* say = PickPlain(key); plain && say[0]) {
                const size_t at = s.rfind('\n') + 1;
                if (s.size() - at + 2 + std::strlen(say) + (note.empty() ? 0 : note.size() + 2) <= kPickLineMost) note = std::string(say) + (note.empty() ? "" : ", " + note);
            }
            if (!note.empty()) s += ": " + note;
        }
    return s;
}
// the end card's words, after the Style Meter's line if there is one
inline std::string PickEndLine(const PickRun& p, const char* style) {
    std::string s = style ? style : "";
    if (!p.on) return s;
    if (!s.empty()) s += "   \xC2\xB7   ";
    s += "Run score " + PickScoreText(p.score) + (p.lost ? " (all or nothing)" : "");
    return s;
}

}  // namespace n3run
