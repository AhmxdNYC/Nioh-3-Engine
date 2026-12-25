// rl_fx_calc.h - Roguelike: the rules of our own that come with a class, a weapon found or an improved Martial Art (rl_item.h Fx), as numbers for one hit.
// Pure; game side: rl_fx.h; tests: tests/rl_driver_calc_test.cpp. The cards are not here (common/run_cards_*).
#pragma once
#include "rl_run_calc.h"

namespace rl {

struct FxRule { int fx = kFxNone, value = 0, style = -1, skill = 0, weapon = -1, place = 0; };  // style: only with that style's weapon in hand; skill: only for this Martial Art, -1 = for each of them; weapon, place: only with this one of the style's two
struct FxSet { FxRule r[2 + kWeapons * kArtsEach * 3 + 16]; int n = 0; void Add(int fx, int value, int style, int skill, int weapon = -1, int place = 0) { if (fx && n < (int)(sizeof r / sizeof *r)) r[n++] = {fx, value, style, skill, weapon, place}; } };
inline FxSet FxOf(const Run& r) {
    FxSet s; const ClassRow& c = ClassAt(r.cls);
    s.Add(c.fx, c.fxValue, -1, 0);
    for (int k = 0; k < 4; ++k) { const Item& w = Arm(r, k); s.Add(w.fx, w.fxValue, k & 1, 0, r.second[k & 1].kind ? w.weapon : -1, k >> 1); }  // a style with one weapon needs no look at which one it is
    for (int d = kArtDefs; d < kDefs; ++d) {  // the trainings of "My build"
        const Def t = DefAt(d);
        if (t.kind != kItTrait || !r.rank[d]) continue;
        if (t.amount) s.Add(t.amount, TrainValue(t.amount, r.rank[d]), -1, 0);
        else for (int w = 0; w < 3; ++w) { const RankFx f = RankFxOf(kItArt, r.rank[d] + 1, w); s.Add(f.fx, f.value, -1, -1); }
    }
    for (int d = 0; d < kArtDefs; ++d)
        for (int w = 0; w < 3 && Active(r, d); ++w) { const RankFx f = RankFxOf(kItArt, r.rank[d], w); s.Add(f.fx, f.value, StyleOf(DefAt(d).weapon), DefAt(d).skillId); }
    return s;
}
// what the hit is made with, as far as it is known
struct FxHitNow { int style = -1, place = 0, weapon = -1; int skill = 0; bool strong = false, thrown = false; int foes = 1, hpPct = 100; uint64_t victim = 0; };
struct FxGain { int heal = 0, ki = 0, tools = 0, talismans = 0, any = 0; };  // heal, ki in 1/1000 of full
constexpr int kFxSeen = 32;
struct FxMind {  // what the rules remember; a new room forgets it, but for the count of hits
    int hurt = 0;                       // 1/1000 of full health the last hit on the player took, 0 = paid back already
    int hits = 0, style = -1, place = 0, weapon = -1; bool swapped = false;
    uint64_t seen[kFxSeen] = {}; int nSeen = 0;
    uint32_t lastAct = 0, act = 0; double t0 = -1; bool attack = false; float ki = -1;  // FxKi
};
inline void FxRoom(FxMind& m) { const int hits = m.hits; m = FxMind{}; m.hits = hits; }
// which of two weapons: by its type, for the player may have changed their order in the game's own menu; by its place in the moment after a swap when the type is not read yet
inline bool FxArm(const FxRule& r, const FxHitNow& h) { return r.weapon < 0 || (h.weapon >= 0 ? h.weapon == r.weapon : h.place == r.place); }
inline bool FxOn(const FxRule& r, const FxHitNow& h) { return (r.style < 0 || r.style == h.style) && FxArm(r, h) && (!r.skill || (r.skill < 0 ? h.skill != 0 : r.skill == h.skill)); }
inline bool FxFirst(const FxMind& m, uint64_t v) { for (int i = 0; i < m.nSeen; ++i) if (m.seen[i] == v) return false; return true; }
inline void FxHand(FxMind& m, int style, int place = 0, int weapon = -1) {  // another weapon in hand: of the other style, or the other one of this style
    if (style < 0) return;
    if (m.style >= 0 && (style != m.style || place != m.place)) m.swapped = true;
    m.style = style; m.place = place; m.weapon = weapon;
}
inline int FxDealt(const FxSet& s, const FxMind& m, const FxHitNow& h) {  // % for the player's hit
    int64_t p = 100;
    for (int i = 0; i < s.n; ++i) {
        const FxRule& r = s.r[i];
        if (!FxOn(r, h)) continue;
        if (r.fx == kFxArtDamage) p = p * (100 + r.value) / 100;
        if (r.fx == kFxCrowd && h.foes > 1) p = p * (100 + r.value * (h.foes - 1)) / 100;
        if (r.fx == kFxFirstBlood && h.victim && FxFirst(m, h.victim)) p = p * (100 + r.value) / 100;
        if (r.fx == kFxSwapHit && m.swapped) p = p * (100 + r.value) / 100;
        if (r.fx == kFxLowHealth && h.hpPct < 50) p = p * (100 + r.value) / 100;
    }
    return (int)(p > 100000 ? 100000 : p);
}
inline void FxHurt(FxMind& m, int permille) { m.hurt = permille > 0 ? permille : 1; }
inline FxGain FxAfter(const FxSet& s, FxMind& m, const FxHitNow& h, bool killed) {  // after the hit was taken
    FxGain g;
    if (!h.thrown) ++m.hits;
    for (int i = 0; i < s.n; ++i) {
        const FxRule& r = s.r[i];
        if (!FxOn(r, h)) continue;
        if (r.fx == kFxStrongHeals && h.strong && m.hurt) { g.heal += (m.hurt * r.value + 50) / 100; m.hurt = 0; }
        if (r.fx == kFxHitsGiveUse && !h.thrown && r.value > 0 && m.hits % r.value == 0) ++g.talismans;
        if (r.fx == kFxArtGivesKi) g.ki += r.value * 10;
        if (r.fx == kFxArtKillGivesUse && killed) g.any += r.value;
        if (r.fx == kFxKillKi && killed) g.ki += r.value * 10;
        if (r.fx == kFxKillHeal && killed) g.heal += r.value * 10;
    }
    m.swapped = false;
    if (h.victim && FxFirst(m, h.victim)) { if (m.nSeen == kFxSeen) m.nSeen = 0; m.seen[m.nSeen++] = h.victim; }
    return g;
}
inline int FxEvade(const FxSet& s) { int n = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxDodgeGivesUse) n += s.r[i].value; return n; }
// Once per game frame: Ki given back because the attack that is on is not the one before it. act + t0 = which move, attack = it is one. hurt: an enemy took Ki
// just now, so a loss is not the attack's price. Returns the Ki to add.
inline float FxKi(const FxSet& s, FxMind& m, uint32_t act, double t0, bool attack, float ki, float max, bool hurt) {
    if (act != m.act || t0 != m.t0) { if (m.attack) m.lastAct = m.act; m.act = act; m.t0 = t0; m.attack = attack; }
    const float lost = m.ki - ki, was = m.ki;
    m.ki = ki;
    if (was < 0 || hurt || !attack || !(max > 0) || lost < max * .005f || lost > max * .8f || act == m.lastAct) return 0;
    int v = 0;
    FxHitNow h; h.style = m.style; h.place = m.place; h.weapon = m.weapon;
    for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxRepeatKi && FxOn(s.r[i], h)) v += s.r[i].value;
    const float back = lost * (float)(v > 90 ? 90 : v) / 100.f;
    m.ki += back;
    return back;
}

}  // namespace rl
