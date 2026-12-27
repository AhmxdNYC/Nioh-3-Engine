// run_cards_offer_calc.h - the run's cards (Boss Rush "Run picks", Roguelike): what is offered between two fights. First the way: a normal fight and one of three cards, an elite fight
// and one of three rare cards, or the trader, who takes run score. The cards come in an order the run code gives; which of them fit is asked of the way the run
// was played so far (PickHabit): one that fits, a curse, one that pulls away. Two cards that belong together become one. Pure: common/tests/rush_picks_offer_test.cpp.
// A run of rooms chooses its own ways: it calls PickDraw and PickTake only. Cards that do nothing in the rooms ahead are never drawn there.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include "run_cards_calc.h"
#include "run_cards_icons_calc.h"

namespace n3run {

enum PickStage : int { kStCards = 0, kStWay = 1, kStTrade = 2 };
constexpr int kPriceCard = 2000, kPriceCurse = 1000;

// ---- Hungry Ghost ----
constexpr int kPickHeldMax = 8;
inline bool PickGrows(int i) {  // twice the card is more than once
    PickFx a, b;
    PickAt(i).add(a); PickAt(i).add(b); PickAt(i).add(b);
    return std::memcmp(&a, &b, sizeof a) != 0;
}
inline bool PickGhostCan(const PickRun& p, int* kinds = nullptr, int* grow = nullptr) {  // two other cards, one of them worth doubling
    int k = 0, g = 0;
    const int self = PickIndex("hungryghost");
    for (int i = 0; i < PickCount(); ++i) if (i != self && p.taken[i]) { ++k; g += PickGrows(i); }
    if (kinds) *kinds = k;
    if (grow) *grow = g;
    return k >= 2 && g >= 1;
}
inline void PickGhost(PickRun& p, int fight) {  // which two: from the run code, the fight and the cards held
    int kinds, grow;
    p.ate = p.doubled = -1;
    if (!PickGhostCan(p, &kinds, &grow)) return;
    const int self = PickIndex("hungryghost");
    const uint32_t r = PickHash((uint32_t)p.code, (uint32_t)fight + 2000);
    int a = (int)(r % (uint32_t)grow), b = (int)(PickHash(r, 9) % (uint32_t)(kinds - 1));
    for (int i = 0; i < PickCount(); ++i) if (i != self && p.taken[i] && PickGrows(i) && !a--) { p.doubled = i; break; }
    for (int i = 0; i < PickCount(); ++i) if (i != self && i != p.doubled && p.taken[i] && !b--) { p.ate = i; break; }
    p.taken[p.ate] = 0;
    if (p.ate == PickIndex("snowball")) p.snow = 0;
    if (p.ate == PickIndex("married")) p.wed = 0;
    if (p.ate == PickIndex("doomclock")) p.doom = 0;
    if (p.ate == PickIndex("bloodfeast")) p.feast = 0;
    p.taken[p.doubled] = p.taken[p.doubled] * 2 > kPickHeldMax ? kPickHeldMax : p.taken[p.doubled] * 2;
}
// ---- two cards that become one ----
struct PickPair { const char *a, *b, *to; };
constexpr int kPairs = 3;
inline const PickPair& PickPairAt(int i) {
    static const PickPair k[kPairs] = {{"twinsouls", "nevertwice", "whirlwind"}, {"roninsvow", "lonewolf", "lastsamurai"}, {"tides", "twofaces", "eclipse"}};
    return k[i];
}
inline int PickMakes(const PickRun& p, int card) {  // what taking this card would make now, -1 = nothing
    for (int i = 0; i < kPairs; ++i) {
        const int a = PickIndex(PickPairAt(i).a), b = PickIndex(PickPairAt(i).b);
        if ((card == a && p.taken[b]) || (card == b && p.taken[a])) return PickIndex(PickPairAt(i).to);
    }
    return -1;
}
inline int PickMerge(PickRun& p) {
    p.merged = -1;
    for (int i = 0; i < kPairs; ++i) {
        const int a = PickIndex(PickPairAt(i).a), b = PickIndex(PickPairAt(i).b), to = PickIndex(PickPairAt(i).to);
        if (!p.taken[a] || !p.taken[b]) continue;
        p.taken[a] = p.taken[b] = 0;
        p.taken[to] = 1;
        p.merged = to;
    }
    return p.merged;
}
// ---- how the run is played, and which cards go with it ----
inline int PickThemes(const PickRun& p, const PickHabit& h) {
    const int total = h.ms[0] + h.ms[1];
    int t = h.ms[1] > h.ms[0] ? kThNin : kThSam;
    if (total >= 30000) t |= (int64_t)h.swaps * 60000 > (int64_t)total * 3 ? kThSwap : kThStay;  // more than three swaps a minute
    if (h.arts >= 3 && h.arts * 6 >= h.moves) t |= kThArts;
    if (h.throws >= 2) t |= kThCore;
    for (int i = 0; i < PickCount(); ++i) if (p.taken[i]) t |= PickAt(i).theme;
    return t;
}
inline int PickFits(int card, int themes) { const int t = PickAt(card).theme; return !t ? 0 : t & themes ? 1 : -1; }  // 1 goes with it, -1 pulls away
// may this card be offered at all: can = PickNeed bits of this game version, h = nullptr: nothing is known about the run
inline bool PickMay(const PickRun& p, int i, uint32_t can, const PickHabit* h) {
    const PickCard& c = PickAt(i);
    if ((c.flags & kPfMerged) || ((p.rooms ? PickRoomNeed(i) : c.need) & ~can) || p.taken[i] >= c.max) return false;
    if (p.rooms ? !PickWorksIn(i, p.ahead) : i >= PickBossCount()) return false;
    if (p.noKi && (c.flags & kPfMyKi)) return false;
    if (!PickSuits(c.key, c.weapon, p.own)) return false;
    if (!std::strcmp(c.key, "hungryghost") && !PickGhostCan(p)) return false;
    for (int k = 0; k < kPairs; ++k) if (p.taken[PickIndex(PickPairAt(k).to)] && (!std::strcmp(c.key, PickPairAt(k).a) || !std::strcmp(c.key, PickPairAt(k).b))) return false;  // it is in there already
    if (c.flags & kPfStyle) for (int k = 0; k < PickCount(); ++k) if (p.taken[k] && (PickAt(k).flags & kPfStyle)) return false;  // one hand on the style
    if (!h) return true;
    if (c.weapon >= 0 && !(h->weapons >> c.weapon & 1)) return false;
    if ((!std::strcmp(c.key, "forbiddenart") || !std::strcmp(c.key, "bloodarts")) && !h->arts) return false;
    return true;
}
// how many cards for the whole run could still be offered. The ones for a single fight never run out, so an endless run asks this to know when to give something else.
inline int PickLeft(const PickRun& p, uint32_t can, const PickHabit* h) { int n = 0; for (int i = 0; i < PickCount(); ++i) n += !PickAt(i).once && PickMay(p, i, can, h); return n; }
inline void PickOrder(const PickRun& p, int fight, int salt, int* order) {  // all cards, mixed by the code and the fight alone; three in four of the plain ones last
    const int n = p.rooms ? PickCount() : PickBossCount();
    uint32_t r = PickHash((uint32_t)p.code, (uint32_t)(fight + salt));
    auto roll = [&r](int m) { r = PickHash(r, 5); return (int)(r % (uint32_t)m); };
    int mix[kPickMax], k = 0;
    bool late[kPickMax];
    for (int i = 0; i < n; ++i) mix[i] = i;
    for (int i = n - 1; i > 0; --i) { const int j = roll(i + 1), t = mix[i]; mix[i] = mix[j]; mix[j] = t; }
    for (int i = 0; i < n; ++i) late[i] = roll(4) != 0 && (PickAt(mix[i]).flags & kPfPlain);
    for (int w = 0; w < 2; ++w) for (int i = 0; i < n; ++i) if (late[i] == (w == 1)) order[k++] = mix[i];
    for (int i = n; i < PickCount(); ++i) order[k++] = i;
}
inline bool PickOpen(const PickRun& p) { return p.on && p.fight >= 0; }
inline void PickSkip(PickRun& p, int fight) { p.fight = -1; p.done = fight; p.stage = kStCards; }
constexpr int kPasses = 4;
// Three cards for this fight. rare: an elite fight's. false = not enough of them on this game version, no pick.
inline bool PickDraw(PickRun& p, int fight, uint32_t can, const PickHabit* h = nullptr, bool rare = false) {
    int order[kPickMax], got[kPickOffer] = {-1, -1, -1};
    PickOrder(p, fight, rare ? 6000 : 1000, order);
    const int themes = h ? PickThemes(p, *h) : kThSam;
    auto want = [&](int s, int i, int pass) {
        const PickCard& c = PickAt(i);
        const int fit = PickFits(i, themes);
        const bool r = c.flags & kPfRare;
        if (p.rooms) {  // an endless run: one card for a single room at most, a mere number only when little else is left, and then whatever there is
            bool one = false;
            for (int g : got) one = one || (g >= 0 && PickAt(g).once);
            if ((c.flags & kPfPlain) && pass < kPasses) return false;
            if (c.once && one && pass <= kPasses) return false;
        }
        if (rare) return pass == 0 ? r && fit >= 0 : pass == 1 ? r : pass == 2 ? c.kind != kPkCurse && !(c.flags & kPfPlain) : true;
        if (r) return pass >= 3;
        if (s == 1) return c.kind == kPkCurse || pass >= 2;
        if (s == 0) return pass == 0 ? c.kind != kPkCurse && fit > 0 : pass == 1 ? c.kind != kPkCurse : true;
        return pass > 0 || fit < 0;
    };
    const int passes = p.rooms ? kPasses + 2 : kPasses;
    // the first place: seldom a card without a theme, so that those come up too
    const bool any = !rare && PickHash((uint32_t)p.code, (uint32_t)fight + 7000) % 3 == 0;
    for (int s = 0; s < kPickOffer; ++s)
        for (int pass = any && s != 1 ? 1 : 0; pass < passes && got[s] < 0; ++pass)
            for (int k = 0; k < PickCount() && got[s] < 0; ++k) {
                const int i = order[k];
                if (i != got[0] && i != got[1] && i != got[2] && want(s, i, pass) && PickMay(p, i, can, h)) got[s] = i;
            }
    uint32_t r = PickHash((uint32_t)p.code, (uint32_t)fight + 8000);
    for (int i = kPickOffer - 1; i > 0; --i) { r = PickHash(r, 5); const int j = (int)(r % (uint32_t)(i + 1)), t = got[i]; got[i] = got[j]; got[j] = t; }
    if (got[0] < 0 || got[1] < 0 || got[2] < 0) { PickSkip(p, fight); return false; }
    for (int i = 0; i < kPickOffer; ++i) p.offer[i] = got[i];
    p.fight = fight; p.stage = kStCards;
    return true;
}
inline int PickKeep(PickRun& p, int c) {  // the card goes to the run
    if (PickAt(c).once) { p.once = c; p.onceFight = p.fight; } else ++p.taken[c];
    if (c == PickIndex("hungryghost")) PickGhost(p, p.fight);
    PickMerge(p);
    PickSkip(p, p.fight);
    return c;
}
inline int PickTake(PickRun& p, int i) { return PickOpen(p) && p.stage == kStCards && i >= 0 && i < kPickOffer ? PickKeep(p, p.offer[i]) : -1; }  // the card taken, or -1
// ---- the way ----
inline bool PickWays(PickRun& p, int fight, uint32_t can, const PickHabit* h = nullptr) {  // false = there would be no cards: no pick
    PickRun q = p;
    if (!PickDraw(q, fight, can, h)) { PickSkip(p, fight); return false; }
    p.fight = fight; p.stage = kStWay;
    for (int i = 0; i < kPickOffer; ++i) p.offer[i] = i;
    return true;
}
inline int PickWorst(const PickRun& p) {  // the curse the trader takes: the one worth most score
    int w = -1;
    for (int i = 0; i < PickCount(); ++i) if (p.taken[i] && PickAt(i).kind == kPkCurse && (w < 0 || PickAt(i).score > PickAt(w).score)) w = i;
    return w;
}
inline bool PickTrade(PickRun& p, uint32_t can, const PickHabit* h) {  // a rare card, a curse taken away (or a second card), or go on
    PickRun q = p;
    if (!PickDraw(q, p.fight, can, h, true)) return false;
    p.cut = PickWorst(p);
    p.offer[0] = q.offer[0];
    p.offer[1] = p.cut >= 0 ? -1 : q.offer[1];
    p.offer[2] = -1;
    p.stage = kStTrade;
    return true;
}
enum PickDid : int { kDidNo = 0, kDidWay, kDidCard, kDidCut, kDidLeave, kDidSkip, kDidPoor };  // no = nothing there; way = the next three are up; skip = no cards after all; poor = not enough score
struct PickResult { PickDid did = kDidNo; int card = -1; };
inline PickResult PickPress(PickRun& p, int i, uint32_t can, const PickHabit* h = nullptr) {
    PickResult r;
    if (!PickOpen(p) || i < 0 || i >= kPickOffer) return r;
    if (p.stage == kStCards) { r.card = PickTake(p, i); r.did = kDidCard; return r; }
    const int fight = p.fight;
    if (p.stage == kStWay) {
        if (i == 1 && !(can & kPnBoss)) return r;  // the boss cannot be made harder on this game version
        if (i == 2) {
            if (p.score < kPriceCurse || (p.score < kPriceCard && PickWorst(p) < 0)) { r.did = kDidPoor; return r; }
            r.did = PickTrade(p, can, h) ? kDidWay : kDidNo;
            return r;
        }
        if (!PickDraw(p, fight, can, h, i == 1)) { r.did = kDidSkip; return r; }
        if (i == 1) p.elite = fight;
        r.did = kDidWay;
        return r;
    }
    if (i == 2) { PickSkip(p, fight); r.did = kDidLeave; return r; }
    const bool cut = p.offer[i] < 0;
    const int price = cut ? kPriceCurse : kPriceCard;
    if (p.score < price) { r.did = kDidPoor; return r; }
    p.score -= price;
    if (cut) { r.card = p.cut; --p.taken[p.cut]; PickSkip(p, fight); r.did = kDidCut; return r; }
    r.card = PickKeep(p, p.offer[i]);
    r.did = kDidCard;
    return r;
}
// ---- one of the three places in words, for the picture and the menu ----
// kind = its colour (kPkPlain: gray), icon = PickIcon, text = the line under the name, foot = a small one under that; at the right end tag and, below it, right
constexpr int kPkPlain = 3;
struct PickFace { int kind = 0, icon = 0; char tag[32] = "", right[40] = "", name[48] = "", say[40] = "", text[96] = "", foot[112] = "", keys[96] = ""; };  // say: the name in plain words, under it. keys: a button combo, a line of its own
inline PickFace PickCardFace(const PickRun& p, int c, int price) {
    PickFace f;
    const PickCard& k = PickAt(c);
    const int have = p.taken[c], makes = PickMakes(p, c);
    f.kind = k.kind;
    f.icon = PickIconFor(k.key, k.weapon);
    snprintf(f.tag, sizeof f.tag, "%s", PickKindName(k.kind));
    snprintf(f.right, sizeof f.right, "%s", k.flags & kPfRare ? "Rare" : "Common");
    char more[48] = "", cost[32] = "";
    if (makes >= 0) snprintf(more, sizeof more, "Makes %s. ", PickAt(makes).name);
    else if (have) snprintf(more, sizeof more, "You have %d. ", have);
    else if (k.once) snprintf(more, sizeof more, p.rooms ? "Next room only. " : "Next fight only. ");
    snprintf(f.name, sizeof f.name, "%s", k.name); snprintf(f.say, sizeof f.say, "%s", PickPlain(k.key));
    snprintf(f.text, sizeof f.text, "%s", PickTextOf(p, c, have));
    if (price) snprintf(cost, sizeof cost, "Costs %s score", PickScoreText(price).c_str());
    else if (k.score) snprintf(cost, sizeof cost, "Score %+d%%", k.score);
    else if (k.once) snprintf(cost, sizeof cost, "Score x2");
    snprintf(f.foot, sizeof f.foot, "%s%s", more, cost);
    return f;
}
inline PickFace PickFaceOf(const PickRun& p, int i) {
    PickFace f;
    if (p.stage == kStCards) return p.offer[i] < 0 ? f : PickCardFace(p, p.offer[i], 0);
    if (p.stage == kStTrade && p.offer[i] >= 0) return PickCardFace(p, p.offer[i], kPriceCard);
    if (p.stage == kStTrade) {
        f.kind = i == 1 ? kPkBuff : kPkPlain; f.icon = i == 1 ? kIcUp : kIcGate;
        snprintf(f.tag, sizeof f.tag, "Trader");
        snprintf(f.name, sizeof f.name, "%s", i == 1 ? "Lift a Curse" : "Move on");
        if (i == 1) { snprintf(f.text, sizeof f.text, "Takes one %s away from you.", PickAt(p.cut).name); snprintf(f.foot, sizeof f.foot, "Costs %s score", PickScoreText(kPriceCurse).c_str()); }
        else { snprintf(f.text, sizeof f.text, "Buy nothing. The next boss is a normal one."); snprintf(f.foot, sizeof f.foot, "Costs nothing"); }
        return f;
    }
    static const char* const ways[3] = {"Normal Fight", "Elite Fight", "Trader"};
    f.kind = i == 0 ? kPkBuff : i == 1 ? kPkCurse : kPkDeal; f.icon = i == 0 ? kIcFist : i == 1 ? kIcSkull : kIcCoins;
    snprintf(f.tag, sizeof f.tag, "The way on");
    snprintf(f.name, sizeof f.name, "%s", ways[i]);
    if (i == 0) snprintf(f.text, sizeof f.text, "The next boss as it is. Take one of three cards.");
    else if (i == 1) snprintf(f.text, sizeof f.text, "Boss: +%d%% Ki, +%d%% damage, +%d%% speed. One of three rare cards.", kEliteKi, kEliteDmg, kEliteSpeed);
    else snprintf(f.text, sizeof f.text, "No free card. Buy a rare one or lift a curse with your score.");
    if (i == 1) snprintf(f.foot, sizeof f.foot, "Score +%d%% for this fight", kEliteScore);
    else if (i == 2) snprintf(f.foot, sizeof f.foot, "You have %s", PickScoreText(p.score).c_str());
    return f;
}

}  // namespace n3run
