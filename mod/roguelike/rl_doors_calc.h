// rl_doors_calc.h - what the three doors of a room offer: which rewards may come, how likely each is, and the draw from the run code.
// A part of rl_run_calc.h (include that one). Pure: no game, no Windows.

#pragma once
#include "rl_run_calc.h"

namespace rl {

// ---- the three doors ----
enum Seat : int { kSeatPartner = 0, kSeatNew, kSeatGrow, kSeats };
struct Choice { int id[kDefs + 32]; int w[kDefs + 32]; int n = 0; void Add(int i, int v) { if (v > 0 && n < kDefs + 32) { id[n] = i; w[n] = v; ++n; } } };
inline bool Recent(const Run& r, int id, int newest = kRecent) { for (int i = 0; i < r.nRecent && i < newest; ++i) if (r.recent[i] == id) return true; return false; }
inline void Fill(const Run& r, int seat, int pass, const int* got, int nGot, Choice& c) {  // pass 0: as wanted; 1: anything that was not there lately; 2: not in the very last choice; 3: anything
    const ClassRow& cls = ClassAt(r.cls);
    int owned = 0, kinds = 0; const int last = r.room > 0 && TypeOf(r.code, r.room - 1) != kNormal ? 2 * kDoors : r.room > 0 && MidRoom(r.code, r.room - 1) ? kDoors + 1 : kDoors;
    for (int i = 0; i < kDefs; ++i) if (Active(r, i)) owned |= DefAt(i).gives;
    for (int i = 0; i < nGot; ++i) if (got[i] < kDefs) kinds |= 1 << DefAt(got[i]).kind;
    const auto free = [&](int id) { for (int i = 0; i < nGot; ++i) if (got[i] == id) return false; return pass == 3 || !Recent(r, id, pass == 2 ? last : kRecent); };
    if (seat != kSeatGrow || pass)
        for (int i = 0; i < kDefs; ++i) {
            if (!free(i) || !MayNew(r, i)) continue;
            const Def d = DefAt(i);
            int w = 4 + ((d.gives | d.likes) & cls.ways ? 4 : 0) + (d.weapon >= 0 && d.kind == kItCard ? 4 : 0) + (kinds >> d.kind & 1 ? -3 : 0);
            if (seat == kSeatPartner && !pass) {
                const int p = PartnerOf(r, d.gives, d.likes, i);
                if (p < 0) continue;
                if (p == kClassPartner) w = 1 + w / 4;  // what the player chose himself counts for more than the class
                if (Makes(r, i) >= 0) w += 30;
            }
            if (seat == kSeatNew && !pass && d.gives && !(d.gives & ~owned)) w = 1;  // a way the player does not walk yet comes first
            c.Add(i, w);
        }
    if (seat == kSeatGrow || pass) {
        for (int i = 0; i < kDefs; ++i) if (free(i) && MayRaise(r, i)) c.Add(i, 6);
        for (int s = 0; s < 4 && !r.Mine(); ++s) if (Arm(r, s).kind && free(kOffReforge + s)) c.Add(kOffReforge + s, Arm(r, s).level + 6 < HardFor(r).level ? 14 : 5);
        for (int s = 0; s < kSlots && !r.Mine(); ++s) if (r.armour[s].kind && free(kOffArmReforge + s)) c.Add(kOffArmReforge + s, r.armour[s].level + 6 < HardFor(r).level ? 10 : (!r.armour[s].fx ? 6 : 3));
        const bool heartWay = (owned & (kWayPulse | kWayArts | kWaySpirit)) != 0;
        for (int s = 0; s < kStats; ++s) if (free(kOffStat + s) && r.stat[s] < kStatMax) c.Add(kOffStat + s, MainStat(r, 0) == s || MainStat(r, 1) == s ? 7 : (s == kHeart && heartWay ? 5 : 2));
        if ((owned & kWaySpirit) && !r.noGauge && free(kOffSupply + 3)) c.Add(kOffSupply + 3, 4);
    }
    if (pass && c.n < 7) for (int s = 0; s < (r.noGauge ? 3 : 4); ++s) if (free(kOffSupply + s)) c.Add(kOffSupply + s, 2);  // very deep, when little is left to improve: supplies rather than the same doors again
}
inline bool RunDoors(Run& r) {
    if (r.phase != kPhDoors) return false;
    const int type = TypeOf(r.code, r.room), each = type == kNormal ? 1 : 2;
    int got[kDoors * kRewardsMax + 1], n = 0;
    Dice d(r.code, r.room, kRollOffer + kRollRedo * r.redo);
    for (int k = 0; k < each; ++k)
        for (int s = 0; s < kSeats; ++s)
            for (int pass = 0; pass < 4; ++pass) {
                Choice c; if (EarlyOn(r) && pass < 3) EarlyFill(r, s, pass, got, n, c); else Fill(r, s, pass, got, n, c);
                int sum = 0; for (int i = 0; i < c.n; ++i) sum += c.w[i];
                if (!sum) continue;
                int x = d.Roll(sum), i = 0;
                while (x >= c.w[i]) x -= c.w[i++];
                got[n++] = c.id[i];
                break;
            }
    int place[kDoors] = {0, 1, 2}; Can can = r.can; can.gear = !r.Mine();
    Dice m(r.code, r.room, kRollShuffle + kRollRedo * r.redo);
    for (int i = kDoors - 1; i > 0; --i) { const int j = m.Roll(i + 1), t = place[i]; place[i] = place[j]; place[j] = t; }
    for (int i = 0; i < kDoors; ++i) {
        Door& o = r.door[place[i]];
        o = Door{};
        o.room = MakeRoom(r.code, r.room, place[i], r.levelCap, r.first, can, r.seen);
        if (!r.Mine()) {
            Dice dp(r.code, r.room, kRollDrop + 100 + place[i]);
            o.dropKind = i == 0 ? kItWeapon : i == 1 ? kItArmour : (dp.Pct(45) ? kItArmour : kItWeapon);
            if (o.dropKind == kItArmour) { const int set = dp.Roll(kArmourSets); o.dropHeavy = ArmourAt(set).heavy ? 1 : 0; o.dropSlot = dp.Roll(kSlots); }
        }
        for (int k = 0; k < each; ++k) if (k * kSeats + (i + k) % kSeats < n) o.reward[o.nRewards++] = MakeOffer(r, got[k * kSeats + (i + k) % kSeats]);  // the second one from another seat than the first
    }
    for (int i = 0; i < kDoors && each == 1; ++i) if (r.door[i].room.mid || r.door[i].room.deal == kDealTwo) {  // the smaller boss and the door with more enemies are worth two: the second one goes with what he has, if there is such a thing
        Dice x(r.code, r.room, kRollMidReward + (r.door[i].room.mid ? 0 : 60) + kRollRedo * r.redo);
        for (int pass = 0; pass < 4 && r.door[i].nRewards < 2; ++pass) {
            Choice c; if (EarlyOn(r) && pass < 3) EarlyFill(r, kEarlyFits, pass, got, n, c); else Fill(r, kSeatPartner, pass, got, n, c);
            int sum = 0, k = 0; for (int j = 0; j < c.n; ++j) sum += c.w[j];
            if (!sum) continue;
            int at = x.Roll(sum); while (at >= c.w[k]) at -= c.w[k++];
            got[n++] = c.id[k]; r.door[i].reward[r.door[i].nRewards++] = MakeOffer(r, c.id[k]);
        }
    }
    DoorMoves(r);
    int keep[kRecent], k = 0;  // the newest first
    for (int i = 0; i < n && k < kRecent; ++i) keep[k++] = got[i];
    for (int i = 0; i < r.nRecent && k < (n > 3 ? kRecent : 6); ++i) keep[k++] = r.recent[i];
    for (int i = 0; i < k; ++i) r.recent[i] = keep[i];
    r.nRecent = k;
    return true;
}

}  // namespace rl
