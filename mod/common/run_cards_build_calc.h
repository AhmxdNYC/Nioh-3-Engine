// run_cards_build_calc.h - the run's cards (Boss Rush "Run picks", Roguelike): the cards that look at how the player fights: which weapon is in hand, the style, the stance, the move,
// Martial Arts, thrown soul cores. PickPlay is what one fight remembers of that (PickHabit: the whole run, for the offers); the events change it, the
// PickBuild... questions say what it is worth right now. Nothing here is written anywhere. Pure, no game access: common/tests/rush_picks_build_test.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace n3run {

constexpr int kWeapons = 16;  // as common/move_names/an_names_gen.h k_ao_weapons: 0..7 Samurai, 8..15 Ninja
struct PickBuildFx {          // how many of each are held
    int twin = 0, married = 0, dull = 0, numb = 0, never = 0, cuts = 0, forbid = 0, blood = 0, masks = 0, core = 0, pouch = 0, ronin = 0, shadow = 0, restless = 0;
    int whirl = 0, last = 0, eclipse = 0;  // the merged ones
    int wins = 0;                          // Married to the Blade: fights won with it
    int others = 0;                        // Last Samurai: other cards held
    int sig[kWeapons] = {};
    int rooms = 0;                         // a run of rooms (run_cards_rooms_calc.h), not Boss Rush
};
struct PickHabit {  // how this run is played, for the offers and Forbidden Art
    int ms[2] = {}, swaps = 0, moves = 0, arts = 0, throws = 0;
    uint32_t weapons = 0;  // bit = weapon
    int nArt = 0;
    int art[24] = {}, artN[24] = {};
};
struct PickPlay {
    PickHabit habit;
    int key = -1;         // which of the four weapons is in hand: style * 2 + place
    int weapon = -1, style = -1, stance = -1;
    int away[4] = {};     // ms each has not been in hand
    int charge = 0, drawn = 0;  // of the one in hand: how long it was away, how long it is out
    int wear[4] = {};     // hits since it was sharp
    bool swapped = false;
    uint32_t act = 0; double t0 = -1.0;  // the action that is on
    bool counted = false, art = false, first = false, fresh = false;  // its first hit was counted; Martial Art; no hit yet; not the move before
    int skill = -1, time = 0;  // time: of the fight, ms
    bool own = false;     // the hit now comes from an attack of the player's own body
    uint32_t last[4] = {}; int news = 0; bool again = false;
    uint32_t cut = 0; int cuts = 0;
    int numbKey = -1, numbMs = 0, coreMs = 0;
    int since = 0, chain = 0, hits = 0;  // ms since a boss hit the player; hits on the boss since then; hits with the weapon in hand
    int myHp = 100; bool half = false;
    int banned = -1; char name[24] = "";  // Forbidden Art: the skill, and what the game calls it
};
constexpr int kChargeMs = 20000, kDrawnMs = 8000, kSharpMs = 8000, kNumbMs = 20000, kCoreMs = 20000, kFlipMs = 20000, kEclipseMs = 12000, kSafeMs = 10000, kSettleMs = 3000, kNewsMax = 6, kCutsMax = 8;

inline int PickLvl(int n, int most) { return n < 0 ? 0 : n > most ? most : n; }

// ---- events ----
inline void PickPlayFight(PickPlay& p) {  // a new fight of the same run
    PickPlay n;
    n.habit = p.habit; n.weapon = p.weapon; n.style = p.style; n.stance = p.stance; n.myHp = p.myHp;
    int best = 0;
    for (int i = 0; i < n.habit.nArt; ++i) if (n.habit.artN[i] > best) { best = n.habit.artN[i]; n.banned = n.habit.art[i]; }
    p = n;
}
inline void PickOnHand(PickPlay& p, int style, int place, int weapon, int stance) {  // every frame; style < 0 = not known now
    p.stance = stance;
    if (style < 0 || style > 1) return;
    const int key = style * 2 + (place ? 1 : 0);
    if (key != p.key) {
        if (p.key >= 0 && p.time >= kSettleMs) { p.swapped = true; ++p.habit.swaps; }
        if (p.away[key] >= kSharpMs) p.wear[key] = 0;
        p.charge = p.away[key]; p.drawn = 0; p.away[key] = 0; p.hits = 0;
    }
    p.key = key; p.style = style; p.weapon = weapon;
    if (weapon >= 0 && weapon < kWeapons) p.habit.weapons |= 1u << weapon;
}
inline void PickPlayTime(PickPlay& p, int dt) {
    if (dt <= 0) return;
    auto down = [dt](int& v) { v = v > dt ? v - dt : 0; };
    auto up = [dt](int& v) { v = v < 3600000 ? v + dt : v; };
    for (int k = 0; k < 4; ++k) if (k != p.key) up(p.away[k]);
    up(p.drawn); up(p.since); up(p.time); down(p.numbMs); down(p.coreMs);
    if (p.style >= 0 && p.style <= 1) p.habit.ms[p.style] += dt;
}
// the player's action of this frame. A new one counts once; returns 1/1000 of max health it costs.
inline int PickOnAct(PickPlay& p, const PickBuildFx& f, uint32_t act, double t0, int skill, bool art, bool core) {
    if (act == p.act && t0 == p.t0) return 0;
    p.act = act; p.t0 = t0; p.skill = skill; p.art = art; p.counted = false; p.first = true;
    int cost = 0;
    if (core) { ++p.habit.throws; if (f.core) { p.coreMs = kCoreMs; cost += 80; } }
    if (!art) return cost;
    ++p.habit.arts;
    int i = 0;
    while (i < p.habit.nArt && p.habit.art[i] != skill) ++i;
    if (i < 24) { if (i == p.habit.nArt) p.habit.art[p.habit.nArt++] = skill; ++p.habit.artN[i]; }
    return cost + 50 * PickLvl(f.blood, 4);
}
inline void PickBeforeHit(PickPlay& p, bool own) {  // the player's hit is about to be worked out; a move counts with its first hit
    p.own = own && p.act;
    if (!p.own || p.counted) return;
    p.counted = true;
    ++p.habit.moves;
    const uint32_t id = p.act ^ (uint32_t)(p.key + 1) << 28;  // the same number with another weapon is another move
    p.fresh = p.last[0] != id;
    p.again = false;
    for (uint32_t x : p.last) p.again = p.again || x == id;
    p.news = p.again ? 0 : p.news < kNewsMax ? p.news + 1 : kNewsMax;
    memmove(p.last + 1, p.last, 3 * sizeof p.last[0]);
    p.last[0] = id;
    if (p.cut == id) p.cuts = p.cuts < kCutsMax ? p.cuts + 1 : kCutsMax; else { p.cut = id; p.cuts = 0; }
}
inline void PickAfterHit(PickPlay& p, const PickBuildFx& f, bool half) {
    if (half && !p.half) { p.half = true; if (f.numb && p.key >= 0) { p.numbKey = p.key; p.numbMs = kNumbMs * PickLvl(f.numb, 3); } }
    if (p.key >= 0) ++p.wear[p.key];
    ++p.hits; ++p.chain;
    if (p.own) p.first = false;
}
inline void PickOnHurt(PickPlay& p) { p.since = 0; p.chain = 0; }

// ---- what counts right now, in % (100 = nothing) ----
inline int PickSigOf(const PickBuildFx& f, const PickPlay& p, int weapon) { return p.weapon == weapon ? PickLvl(f.sig[weapon], 3) : 0; }
inline int PickMaskNow(const PickBuildFx& f, const PickPlay& p, uint32_t seed) {  // 0 fury, 1 shield, 2 breath, -1 none
    if (!f.masks || p.stance < 0 || p.stance > 2) return -1;
    static const uint8_t way[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
    return way[(seed >> 7) % 6][p.stance];
}
inline int PickTwinPct(const PickBuildFx& f, const PickPlay& p) {
    if (!(f.twin || f.whirl) || p.drawn >= kDrawnMs) return 0;
    const int c = p.charge > kChargeMs ? kChargeMs : p.charge;
    return c / (kChargeMs / 100) * (f.whirl ? 150 : 100 * PickLvl(f.twin, 3)) / 100;
}
inline int PickDullPct(const PickBuildFx& f, const PickPlay& p) { const int n = PickLvl(f.dull, 3), v = 40 - 4 * (p.key < 0 ? 0 : p.wear[p.key] > 25 ? 25 : p.wear[p.key]); return n * v < -70 ? -70 : n * v; }
inline int PickBuildDealt(const PickBuildFx& f, const PickPlay& p, uint32_t seed, uint64_t ms) {
    int64_t v = 1000;
    auto plus = [&v](int64_t pct) { v = v * (100 + pct) / 100; };
    plus(PickTwinPct(f, p));
    if (f.married && !p.swapped) plus(12 * f.wins * PickLvl(f.married, 3));
    if (f.dull) plus(PickDullPct(f, p));
    if (p.numbMs > 0 && p.key == p.numbKey) plus(-90);
    if (p.own) {
        if (f.never) plus(p.again ? -50 : 15 * p.news * PickLvl(f.never, 3));
        if (f.whirl) plus(20 * p.news);
        if (f.cuts) plus(25 * p.cuts * PickLvl(f.cuts, 3));
        if (f.blood && p.art) plus(100 * PickLvl(f.blood, 4));
        if (f.pouch) plus(-30);
    }
    if (f.forbid) plus(p.own && p.art && p.skill == p.banned ? -90 : 40 * PickLvl(f.forbid, 3));
    if (PickMaskNow(f, p, seed) == 0) plus(50 * PickLvl(f.masks, 3));
    if (p.coreMs > 0) plus(50 * PickLvl(f.core, 3));
    if (f.ronin && p.style == 0) plus(60 * PickLvl(f.ronin, 3));
    if (f.shadow && p.style == 1) plus(60 * PickLvl(f.shadow, 3));
    if (f.restless) plus(35 * PickLvl(f.restless, 3));
    if (f.last && p.style == 0 && f.others < 10) plus(100 - 10 * f.others);
    if (f.eclipse) v = ms / kEclipseMs % 2 == 0 ? v * 5 / 2 : v / 2;
    if (p.own && p.first) plus(50 * PickSigOf(f, p, 0));
    if (PickSigOf(f, p, 1) && p.hits % 5 == 4) plus(100 + 100 * PickSigOf(f, p, 1));
    plus((p.chain > 12 ? 12 : p.chain) * 4 * PickSigOf(f, p, 3));
    plus(40 * PickSigOf(f, p, 5));
    plus((100 - PickLvl(p.myHp, 100)) * 4 / 5 * PickSigOf(f, p, 6));
    if (p.since >= kSafeMs) plus(50 * PickSigOf(f, p, 8));
    if (p.hits % 4 == 3) plus(100 * PickSigOf(f, p, 12));
    if (p.own && p.fresh) plus(40 * PickSigOf(f, p, 13));
    if (p.half) plus(40 * PickSigOf(f, p, 14));
    plus(15 * PickSigOf(f, p, 15));
    return (int)(v / 10);
}
inline int PickBuildTaken(const PickBuildFx& f, const PickPlay& p, uint32_t seed, uint64_t ms) {
    int v = 100;
    if (PickMaskNow(f, p, seed) == 1) v = v / 2;
    if (f.eclipse) v = ms / kEclipseMs % 2 == 0 ? v / 2 : v * 5 / 2;
    if (const int n = PickSigOf(f, p, 7)) v = v * (100 - (n > 1 ? 45 : 30)) / 100;
    if (const int n = PickSigOf(f, p, 15)) v = v * (100 - (n > 1 ? 35 : 20)) / 100;
    return v;
}
inline int PickBuildKi(const PickBuildFx& f, const PickPlay& p) { return 100 + 60 * PickSigOf(f, p, 4) + 5 * (p.chain > 12 ? 12 : p.chain) * PickSigOf(f, p, 11); }
inline int PickBuildSpeed(const PickBuildFx& f, const PickPlay& p) { return 12 * PickSigOf(f, p, 9) - (PickSigOf(f, p, 5) ? 10 : 0); }  // points
inline int PickBuildRegen(const PickBuildFx& f, const PickPlay& p, uint32_t seed) { return PickMaskNow(f, p, seed) == 2 ? 200 : 100; }
inline int PickBuildHeal(const PickBuildFx& f, const PickPlay& p) {  // right after a hit: 1/1000 of max health
    return 4 * PickSigOf(f, p, 2) + (p.hits && p.hits % 8 == 0 ? 30 * PickSigOf(f, p, 10) : 0);
}

// ---- the style: held or flipped in a fight, and always given back ----
struct PickStyle {
    uint64_t who = 0;
    int start = -1;        // the player's own; -1 = nothing to give back
    bool locked = false;   // the game's "no style change" is on because of us
    int to = -1; int64_t part = -1;  // Restless: where it is flipping to, and for which 20 seconds
    int wait = 0, tries = 0, gone = 0;
};
struct PickStyleDo { bool ask = false; int lock = -1; };  // ask for the other style now; lock 0 / 1 = write the switch
inline bool PickStyleBusy(const PickStyle& w) { return w.locked || w.start >= 0; }
constexpr int kStyleGiveUpMs = 60000;
// style / seal: what the game says now (-1 = not known). want: 0 / 1 = this style only, -1 = no such card or no fight; part: Restless, which 20 seconds of
// the fight, -1 = no such card. calm: no trip, scene, menu, pause or load - only then a change is asked for; the lock comes off at any time.
inline PickStyleDo PickStyleStep(PickStyle& w, uint64_t who, int style, int seal, int want, int64_t part, bool calm, int dt) {
    PickStyleDo d;
    if (who != w.who) { w.who = who; w.locked = false; w.wait = w.tries = 0; }  // another character: the game's own switch
    if (!who || style < 0) return d;
    const bool active = want >= 0 || part >= 0;
    w.wait = w.wait > dt ? w.wait - dt : 0;
    if (active) { w.gone = 0; if (w.start < 0) w.start = style; }
    if (part < 0) { w.part = w.to = -1; }
    else if (w.part < 0) w.part = part;
    else if (part != w.part) { w.part = part; w.to = 1 - style; w.tries = 0; }
    if (w.to == style) w.to = -1;
    const int target = want >= 0 ? want : active ? (w.to >= 0 ? w.to : style) : w.start >= 0 ? w.start : style;
    if (want >= 0 && style == want) { if (seal == 0) { d.lock = 1; w.locked = true; } }
    else if (w.locked) { d.lock = 0; w.locked = false; seal = 0; }
    if (target == style) w.tries = 0;
    else if (calm && !w.wait && seal == 0) { d.ask = true; w.wait = ++w.tries > 12 ? 3000 : 400; }  // refused in the middle of a move: again
    if (!active && w.start >= 0) {
        w.gone += dt;
        if (style == w.start || w.gone > kStyleGiveUpMs) { w.start = -1; w.gone = 0; }
    }
    return d;
}

// ---- what a card is doing now, for its line on screen; "" = nothing to say ----
inline std::string PickBuildNote(const char* key, const PickBuildFx& f, const PickPlay& p, uint32_t seed, uint64_t ms) {
    auto is = [key](const char* k) { return !std::strcmp(key, k); };
    auto secs = [](int v) { return (v + 999) / 1000; };
    char b[48] = "";
    if (is("twinsouls") || is("whirlwind")) {
        const int now = PickTwinPct(f, p), back = p.key < 0 ? 0 : p.away[p.key ^ 1];
        if (now) snprintf(b, sizeof b, "+%d%%, %d s", now, secs(kDrawnMs - p.drawn));
        else snprintf(b, sizeof b, "other weapon %d%%", (back > kChargeMs ? kChargeMs : back) / (kChargeMs / 100));
    } else if (is("married")) { if (p.swapped) return "you swapped"; if (f.wins) snprintf(b, sizeof b, "+%d%%", 12 * f.wins * PickLvl(f.married, 3)); }
    else if (is("dulledge")) snprintf(b, sizeof b, "%+d%%", PickDullPct(f, p));
    else if (is("numbhands")) { if (p.numbMs > 0) snprintf(b, sizeof b, "%s, %d s", p.key == p.numbKey ? "numb" : "this one works", secs(p.numbMs)); }
    else if (is("nevertwice")) { if (p.again) return "repeated"; snprintf(b, sizeof b, "+%d%%", 15 * p.news * PickLvl(f.never, 3)); }
    else if (is("thousandcuts")) snprintf(b, sizeof b, "+%d%%", 25 * p.cuts * PickLvl(f.cuts, 3));
    else if (is("forbiddenart")) return p.banned < 0 ? "none yet" : p.name;
    else if (is("threemasks")) { static const char* const n[3] = {"fury", "shield", "breath"}; const int m = PickMaskNow(f, p, seed); return m < 0 ? "" : n[m]; }
    else if (is("hungrycore")) { if (p.coreMs > 0) snprintf(b, sizeof b, "strong, %d s", secs(p.coreMs)); }
    else if (is("roninsvow") || is("lastsamurai")) return p.style == 0 ? "strong" : "";
    else if (is("shadowsvow")) return p.style == 1 ? "strong" : "";
    else if (is("restless")) snprintf(b, sizeof b, "flips in %d s", secs(kFlipMs - (int)(ms % kFlipMs)));
    else if (is("eclipse")) snprintf(b, sizeof b, "%s, %d s", ms / kEclipseMs % 2 == 0 ? "yours" : f.rooms ? "theirs" : "the boss's", secs(kEclipseMs - (int)(ms % kEclipseMs)));
    return b;
}

}  // namespace n3run
