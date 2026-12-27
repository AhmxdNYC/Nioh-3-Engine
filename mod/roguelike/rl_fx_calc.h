// rl_fx_calc.h - Roguelike: the rules of our own that come with a class, a weapon found or an improved Martial Art (rl_item.h Fx), as numbers for one hit.
// Pure; game side: rl_fx.h; tests: tests/rl_driver_calc_test.cpp. The cards are not here (common/run_cards_*).
#pragma once
#include "rl_run_calc.h"

namespace rl {

struct FxRule { int fx = kFxNone, value = 0, style = -1, skill = 0, weapon = -1, place = 0; };  // style: only with that style's weapon in hand; skill: only for this Martial Art, -1 = for each of them; weapon, place: only with this one of the style's two
struct FxSet { FxRule r[2 + kWeapons * kArtsEach * 3 + 96]; int n = 0, power = -1, powerRank = 0, kiPct = 100;  /* the starting power and his most Ki: rl_powers_calc.h */ void Add(int fx, int value, int style, int skill, int weapon = -1, int place = 0) { if (fx && n < (int)(sizeof r / sizeof *r)) r[n++] = {fx, value, style, skill, weapon, place}; } };
inline FxSet FxOf(const Run& r) {
    FxSet s; const ClassRow& c = ClassAt(r.cls);
    s.Add(c.fx, c.fxValue, -1, 0);
    s.power = r.power; s.powerRank = r.powerRank; s.kiPct = KiNow(r);
    if (r.power == kPwKillHeal) s.Add(kFxKillHeal, PowerUp(r.power, r.powerRank), -1, 0);
    for (int k = 0; k < 4; ++k) { const Item& w = Arm(r, k); s.Add(w.fx, w.fxValue, k & 1, 0, r.second[k & 1].kind ? w.weapon : -1, k >> 1); }  // a style with one weapon needs no look at which one it is
    for (int k = 0; k < kSlots && !r.Mine(); ++k) s.Add(r.armour[k].fx, r.armour[k].fxValue, -1, 0);
    for (int d = kArtDefs; d < kDefs; ++d) {  // trainings, tools/talismans rank 3+, soul cores rank 2+
        const Def t = DefAt(d);
        if (!r.rank[d]) continue;
        if (t.kind == kItTrait) {
            if (t.amount) s.Add(t.amount, TrainValue(t.amount, r.rank[d]), -1, 0);
            else for (int w = 0; w < 3; ++w) { const RankFx f = ArtsTraining(r.rank[d], w); s.Add(f.fx, f.value, -1, -1); }
        } else if (t.kind == kItTool) {
            for (int w = 0; w < 3; ++w) { const RankFx f = RankFxOf(kItTool, r.rank[d], w); s.Add(f.fx, f.value, -1, t.skillId); }
        } else if (t.kind == kItTalisman) {
            for (int w = 0; w < 3; ++w) { const RankFx f = RankFxOf(kItTalisman, r.rank[d], w); s.Add(f.fx, f.value, -1, t.gameId); }
        } else if (t.kind == kItCore) {
            for (int w = 0; w < 3; ++w) { const RankFx f = RankFxOf(kItCore, r.rank[d], w); s.Add(f.fx, f.value, -1, 0); }
        } else if (t.kind == kItAccessory) {
            const int sc = r.rank[d] > 3 ? 3 : r.rank[d];
            if (t.gameId == 0xD4C8) { s.Add(kFxCoreDamage, 10 + 5 * sc, -1, 0); s.Add(kFxArmSpirit, 7 + 3 * sc, -1, 0); }
            else if (t.gameId == 0x4987) { s.Add(kFxArtDamage, 7 + 3 * sc, -1, -1); s.Add(kFxArmKiRegen, 5 + 3 * sc, -1, 0); }
            else if (t.gameId == 0x5C5F) { s.Add(kFxArmGuard, 5 + 3 * sc, -1, 0); s.Add(kFxArmGuardKi, 8 + 4 * sc, -1, 0); }
            else if (t.gameId == 0x2B98) { s.Add(kFxArmHp, 6 + 4 * sc, -1, 0); s.Add(kFxArmKiBreak, 6 + 4 * sc, -1, 0); }
            else if (t.gameId == 0x31BA) { s.Add(kFxTalismanEdge, 10 + 5 * sc, -1, 0); s.Add(kFxArmSpirit, 5 + 3 * sc, -1, 0); }
            else if (t.gameId == 0x3A40) { s.Add(kFxArmHp, 5 + 3 * sc, -1, 0); s.Add(kFxKillHeal, 2 + 2 * sc, -1, 0); }
        }
    }
    for (int d = 0; d < kArtDefs; ++d)
        for (int w = 0; w < 3 && Active(r, d); ++w) { const RankFx f = RankFxOf(kItArt, r.rank[d], w); s.Add(f.fx, f.value, StyleOf(DefAt(d).weapon), DefAt(d).skillId); }
    return s;
}
// what the hit is made with, as far as it is known
struct FxHitNow { int style = -1, place = 0, weapon = -1; int skill = 0; bool strong = false, quick = false, thrown = false, toolHit = false; uint16_t toolSkill = 0; int foes = 1, hpPct = 100; uint64_t victim = 0; };
struct FxGain { int heal = 0, ki = 0, tools = 0, talismans = 0, any = 0, spirit = 0; };  // heal, ki in 1/1000 of full; spirit in %
constexpr int kFxSeen = 32, kFxMarks = 16;
struct FxMark { uint64_t victim = 0; int ms = 0, pct = 0; };
struct FxMind {  // what the rules remember; a new room forgets it, but for the count of hits
    int hurt = 0;                       // 1/1000 of full health the last hit on the player took, 0 = paid back already
    int hits = 0, style = -1, place = 0, weapon = -1; bool swapped = false;
    uint64_t seen[kFxSeen] = {}; int nSeen = 0;
    uint32_t lastAct = 0, act = 0; double t0 = -1; bool attack = false; float ki = -1;  // FxKi
    int talismanEdgeMs = 0, talismanEdgePct = 0;
    FxMark mark[kFxMarks] = {};
};
inline void FxRoom(FxMind& m) { const int hits = m.hits; m = FxMind{}; m.hits = hits; }
inline void FxTime(FxMind& m, int dtMs) {
    if (dtMs <= 0) return;
    m.talismanEdgeMs = m.talismanEdgeMs > dtMs ? m.talismanEdgeMs - dtMs : 0;
    if (!m.talismanEdgeMs) m.talismanEdgePct = 0;
    for (FxMark& k : m.mark) if (k.ms > 0) { k.ms = k.ms > dtMs ? k.ms - dtMs : 0; if (!k.ms) { k.victim = 0; k.pct = 0; } }
}
inline void FxTalismanUsed(const FxSet& s, FxMind& m, uint16_t itemId) {
    int best = 0;
    for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxTalismanEdge && (!itemId || !s.r[i].skill || s.r[i].skill == itemId) && s.r[i].value > best) best = s.r[i].value;
    if (best > 0) { m.talismanEdgeMs = 10000; if (best > m.talismanEdgePct) m.talismanEdgePct = best; }
}
inline int FxMarkOf(const FxMind& m, uint64_t victim) {
    if (!victim) return 0;
    for (const FxMark& k : m.mark) if (k.ms > 0 && k.victim == victim) return k.pct;
    return 0;
}
inline void FxMarkSet(FxMind& m, uint64_t victim, int pct) {
    if (!victim || pct <= 0) return;
    int slot = -1;
    for (int i = 0; i < kFxMarks; ++i) { if (m.mark[i].victim == victim) { slot = i; break; } if (slot < 0 && m.mark[i].ms <= 0) slot = i; }
    if (slot < 0) slot = 0;
    m.mark[slot] = {victim, 6000, pct > m.mark[slot].pct ? pct : m.mark[slot].pct};
}
inline int FxTaken(const FxSet& s) { int cut = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxArmGuard) cut += s.r[i].value; return (cut > 50 ? 50 : 100 - cut) * PowerTaken(s.power, s.powerRank) / 100; }
inline int FxKiTaken(const FxSet& s) { int cut = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxArmGuardKi) cut += s.r[i].value; return cut > 60 ? 40 : 100 - cut; }
inline int FxKiDealt(const FxSet& s) { int add = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxArmKiBreak) add += s.r[i].value; return 100 + add; }
inline int FxKiRegen(const FxSet& s) { int add = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxArmKiRegen) add += s.r[i].value; return add; }
inline int FxMaxHpPct(const FxSet& s) { int add = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxArmHp) add += s.r[i].value; return add; }
inline int FxCoreDealt(const FxSet& s) { int64_t p = 100; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxCoreDamage) p = p * (100 + s.r[i].value) / 100; return (int)(p > 100000 ? 100000 : p); }  // the yokai of a soul core
inline int FxKillSpirit(const FxSet& s) { int add = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxArmSpirit) add += s.r[i].value; return add; }
inline int FxCoreSpirit(const FxSet& s) { int add = 0; for (int i = 0; i < s.n; ++i) if (s.r[i].fx == kFxCoreSpirit) add += s.r[i].value; return add; }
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
        if (r.fx == kFxToolDamage && h.toolHit && (!r.skill || !h.toolSkill || r.skill == h.toolSkill)) { p = p * (100 + r.value) / 100; continue; }
        if (r.fx == kFxArtFocus && h.skill) { p = p * (h.skill == r.skill ? 100 + r.value : 100 - kArtFocusLess) / 100; continue; }
        if (!FxOn(r, h)) continue;
        if (r.fx == kFxArtDamage) p = p * (100 + r.value) / 100;
        if (r.fx == kFxCrowd && h.foes > 1) p = p * (100 + r.value * (h.foes - 1)) / 100;
        if (r.fx == kFxFirstBlood && h.victim && FxFirst(m, h.victim)) p = p * (100 + r.value) / 100;
        if (r.fx == kFxSwapHit && m.swapped) p = p * (100 + r.value) / 100;
        if (r.fx == kFxLowHealth && h.hpPct < 50) p = p * (100 + r.value) / 100;
    }
    if (s.power >= 0) { PowerHit q; q.art = h.skill != 0; q.strong = h.strong; q.quick = h.quick; q.thrown = h.thrown; q.first = h.victim && FxFirst(m, h.victim); q.swapped = m.swapped; q.foes = h.foes; q.hpPct = h.hpPct; p = p * PowerDealt(s.power, s.powerRank, q) / 100; }
    if (!h.thrown && m.talismanEdgeMs > 0 && m.talismanEdgePct > 0) p = p * (100 + m.talismanEdgePct) / 100;
    if (h.skill != 0) { const int mp = FxMarkOf(m, h.victim); if (mp > 0) p = p * (100 + mp) / 100; }
    return (int)(p > 100000 ? 100000 : p);
}
inline void FxHurt(FxMind& m, int permille) { m.hurt = permille > 0 ? permille : 1; }
inline FxGain FxAfter(const FxSet& s, FxMind& m, const FxHitNow& h, bool killed) {  // after the hit was taken
    FxGain g;
    if (!h.thrown) ++m.hits;
    for (int i = 0; i < s.n; ++i) {
        const FxRule& r = s.r[i];
        if (r.fx == kFxToolMarks && h.toolHit && h.victim && (!r.skill || !h.toolSkill || r.skill == h.toolSkill)) { FxMarkSet(m, h.victim, r.value); continue; }
        if (r.fx == kFxArmSpirit && killed) { g.spirit += r.value; continue; }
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

// Once per game frame: outside a fight nothing takes health, whatever it is: burning ground, poison, a hit. The effect itself stays. What the game holds back of his
// health (Crucible ground) does not grow there either; what a fight took stays taken. calm: a run is on and nobody fights. card: a card took it, that is its price.
// Close to death he keeps more than the next two ticks take: the game would kill him before this looks. true = hp and lost are to be written.
struct FxHeld { bool on = false; uint64_t me = 0, lost = 0, hp = 0, max = 0; };
inline bool FxHeldStep(FxHeld& h, bool calm, uint64_t me, uint64_t& hp, uint64_t& lost, uint64_t max, bool card = false) {
    if (!calm || !hp || !max || hp > max || lost > max) { h.on = false; return false; }
    const bool grew = h.on && me == h.me && lost > h.lost;
    if (grew) {
        const uint64_t was = max == h.max ? h.hp : h.hp + h.lost >= h.max && max > h.lost ? max - h.lost : hp;  // another most (new gear, a stat): full stays full
        const uint64_t took = lost - h.lost, gone = was > hp ? was - hp : 0;
        hp += took < gone ? took : gone; lost = h.lost;
    }
    const bool less = h.on && me == h.me && max == h.max && !card && hp < h.hp;
    if (less) {
        const uint64_t gone = h.hp - hp, most = max - lost;
        hp = h.hp > gone * 2 || gone > max / 10 ? h.hp : gone * 2 + 1;
        if (hp > most && h.hp <= most) hp = most;
    }
    h.on = true; h.me = me; h.lost = lost; h.hp = hp; h.max = max;
    return grew || less;
}

}  // namespace rl
