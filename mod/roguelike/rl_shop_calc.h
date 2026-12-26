// rl_shop_calc.h - Roguelike: what the player can buy with the Amrita of the run, between two rooms, and what it costs. Pure; tests: tests/rl_shop_test.cpp (with a
// simulation of many acts). What is offered follows from the run code and the choices, like the doors. How much Amrita an enemy gives is the game's own business and depends
// on his level, so a price is measured: 100 = what a room of the last act gave on average in this very run. That fits any level, also "My build".
#pragma once
#include "rl_driver_calc.h"

namespace rl {

enum ShopThing : int { kShStat = 0, kShDoors, kShElixir, kShThings };
// ---- the numbers ----
constexpr int kShopPct[kShThings] = {140, 115, 125};  // of a room's Amrita, for the first thing of an act
constexpr int kShopMore = 55;    // + % for each thing already bought in this act
constexpr int kShopStep = 3;     // + % for each room of the act that is behind him
constexpr int kShopWindow = 6;   // so many rooms are looked at: about an act, so that one boss is always in it
constexpr int64_t kShopLeast = 10;

struct Shop {
    int act = -1, bought = 0;           // things bought in this act
    int64_t at[kShopWindow + 1] = {};   // what the run had earned when room n was at hand, by n % (kShopWindow + 1)
    int room = 0; int64_t unit = 0, before = 0;  // unit: a room's Amrita now; before: as it was for the last room. It never falls
    int64_t spent = 0;
};
// Every pass while the doors are up: earned = everything the run got so far, also what was spent. Room 0 has earned nothing yet
inline void ShopSee(Shop& s, int room, int64_t earned) {
    const int act = PlaceOf(room).loop, n = room < kShopWindow ? room : kShopWindow;
    if (act != s.act) { s.act = act; s.bought = 0; }
    if (room != s.room) { s.room = room; s.before = s.unit; }
    if (earned < 0) earned = 0;
    s.at[room % (kShopWindow + 1)] = earned;
    const int64_t now = n ? (earned - s.at[(room - n) % (kShopWindow + 1)]) / n : 0;
    s.unit = now > s.before ? now : s.before;
}
inline int64_t ShopPrice(const Shop& s, int thing) {
    if (thing < 0 || thing >= kShThings || s.unit <= 0) return 0;  // nothing earned yet: no price, nothing can be bought
    const int64_t unit = s.unit > 1000000000 ? 1000000000 : s.unit;
    int64_t p = unit * kShopPct[thing] / 100 * (100 + kShopMore * s.bought) / 100 * (100 + kShopStep * PlaceOf(s.room).step) / 100, by = 1;
    while (p / by >= 1000) by *= 10;  // 12345 -> 12400
    p = (p + by - 1) / by * by;
    return p < kShopLeast ? kShopLeast : p;
}
inline void ShopBought(Shop& s, int64_t price) { ++s.bought; s.spent += price; }

// ---- what there is. My build: never a stat step, that would be the player's own character ----
struct ShopList { int n = 0, thing[kShThings] = {}; };
inline ShopList ShopThings(const Run& r) {
    ShopList l;
    if (EarlyOn(r) || (!r.Mine() && LowStat(r) >= 0)) l.thing[l.n++] = kShStat;
    l.thing[l.n++] = kShDoors; l.thing[l.n++] = kShElixir;
    return l;
}
inline Offer ShopOffer(const Run& r, int thing) {
    Offer o;
    if (thing == kShStat && EarlyOn(r)) return MakeOffer(r, kOffBig + kBigKiShop);  // in the first rooms something he feels
    if (thing == kShStat && LowStat(r) >= 0) return MakeOffer(r, kOffStat + LowStat(r));
    if (thing == kShElixir) { o = MakeOffer(r, kOffSupply); o.item.amount = 1; SetText(o.item.name, sizeof o.item.name, "One Elixir"); }
    return o;
}
inline void ShopTake(Run& r, int thing, Orders& out) {  // it is paid
    out.n = 0;
    if (r.phase != kPhDoors) return;
    if (thing == kShDoors) { if (r.freeRerolls > 0) --r.freeRerolls; ++r.redo; RunDoors(r); return; }
    Take(r, ShopOffer(r, thing), out);
    if (thing != kShStat) return;
    for (Door& d : r.door) for (int k = 0; k < d.nRewards; ++k) if (d.reward[k].id == kOffBig + kBigKi) d.reward[k] = MakeOffer(r, d.reward[k].id);  // from the new number
    for (Door& d : r.door) for (int k = 0; k < d.nRewards; ++k) if (d.reward[k].id >= kOffStat && d.reward[k].id < kOffReforge) {  // the same step, from the new number
        const bool full = r.stat[d.reward[k].id - kOffStat] >= kStatMax;
        d.reward[k] = MakeOffer(r, full ? kOffSupply : d.reward[k].id);
    }
}

// ---- the words ----
inline void AmritaText(int64_t v, char* out, int cap) {  // 1234567 -> 1,234,567
    char d[24]; const int n = snprintf(d, sizeof d, "%lld", (long long)(v < 0 ? 0 : v)); int k = 0;
    for (int i = 0; i < n && k < cap - 2; ++i) { if (i && (n - i) % 3 == 0) out[k++] = ','; out[k++] = d[i]; }
    out[k] = 0;
}
inline n3run::PickFace ShopRow(const Run& r, int64_t have) {  // under the doors
    n3run::PickFace f; char t[32]; AmritaText(have, t, sizeof t);
    f.kind = n3run::kPkPlain; f.icon = n3run::kIcCoins;
    snprintf(f.name, sizeof f.name, "Spend Amrita"); snprintf(f.tag, sizeof f.tag, "Shop"); snprintf(f.right, sizeof f.right, "You have %s", t);
    snprintf(f.text, sizeof f.text, "%s", EarlyOn(r) ? "More Ki, new rewards behind the doors, or an elixir." : r.Mine() ? "New rewards behind the doors, or an elixir." : "A stat step, new rewards behind the doors, or an elixir.");
    return f;
}
enum ShopNo : int { kShOk = 0, kShPoor, kShFull };
inline int ShopMay(const Shop& s, int thing, int64_t have, bool elixirRoom) { const int64_t p = ShopPrice(s, thing); return thing == kShElixir && !elixirRoom ? kShFull : !p || have < p ? kShPoor : kShOk; }
inline n3run::PickFace ShopFace(const Run& r, const Shop& s, int i, int64_t have, bool elixirRoom) {  // the place after the last thing = back
    n3run::PickFace f; const ShopList l = ShopThings(r); char t[32];
    if (i < 0 || i >= l.n) { f.kind = n3run::kPkPlain; f.icon = n3run::kIcLeave; snprintf(f.name, sizeof f.name, "Back to the Doors"); return f; }
    const int thing = l.thing[i]; const bool freeRoll = thing == kShDoors && r.freeRerolls > 0;
    const int may = freeRoll ? (int)kShOk : ShopMay(s, thing, have, elixirRoom); const Offer o = ShopOffer(r, thing); const int64_t price = freeRoll ? 0 : ShopPrice(s, thing);
    f.kind = may ? n3run::kPkPlain : n3run::kPkBuff; f.icon = thing == kShDoors ? n3run::kIcDice : thing == kShElixir ? n3run::kIcCup : IconOf(o.item);
    if (freeRoll) snprintf(f.right, sizeof f.right, "Free (%d left)", r.freeRerolls);
    else { AmritaText(price, t, sizeof t); if (price) snprintf(f.right, sizeof f.right, "%s Amrita", t); }
    if (thing == kShDoors) { snprintf(f.name, sizeof f.name, "New Rewards"); snprintf(f.text, sizeof f.text, "Other rewards behind the three doors. The rooms stay."); }
    else {
        RewardName(o, f.name, sizeof f.name);
        if (BigIs(o.id)) snprintf(f.text, sizeof f.text, "%.95s", o.item.text);
        else if (thing == kShStat) snprintf(f.text, sizeof f.text, "From %d to %d.", r.stat[o.item.stat], r.stat[o.item.stat] + (int)o.item.amount); else snprintf(f.text, sizeof f.text, "One more for this run.");
    }
    if (may == kShFull) snprintf(f.foot, sizeof f.foot, "You carry as many as you can");
    else if (may) { AmritaText(price - have, t, sizeof t); if (price) snprintf(f.foot, sizeof f.foot, "You need %s more", t); else snprintf(f.foot, sizeof f.foot, "You have no Amrita yet"); }
    return f;
}

}  // namespace rl
