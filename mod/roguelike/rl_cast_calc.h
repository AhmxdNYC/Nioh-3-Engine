// rl_cast_calc.h - Roguelike: who fights in a room: its theme, a cast of different kinds that fits it, and the deal of its door (more or fewer enemies for more or less to win).
// Included by rl_rooms_calc.h. Pure. Tests: tests/rl_content_test.cpp (Variety), tests/rl_sim_test.cpp.
#pragma once
#include <initializer_list>
#include "rl_ambush_calc.h"

namespace rl {
constexpr int kEveryFoe = kFoes + kAmbushKinds, kRoomKindsMost = 8;  // the loader of the Bosses tool holds eight kinds
constexpr int kRollTheme = 110, kRollCast = 112, kRollDeal = 118;    // rolls of their own (rl_classes_calc.h What)

// ---- the themes. The three doors of a room have three different ones, and none of them is the one of the room before ----
enum Flavour : int { kHumans = 0, kYokai, kBothSides, kShooters, kSwarm, kBrutes, kFlavours };
inline const char* FlavourName(int f) { static const char* const k[kFlavours] = {"Humans", "Yokai", "Humans and yokai", "Many shooters", "A swarm", "Big enemies"}; return k[f >= 0 && f < kFlavours ? f : 0]; }
constexpr int kFlavourPct[kFlavours] = {100, 100, 100, 100, 120, 85};  // of the room's number: many weak ones, or fewer big ones

struct FoeFacts {  // looked up once: human or not, and the first kind of the same name: two sorts of ninja look the same to the player
    bool human[kEveryFoe] = {}; int look[kEveryFoe] = {};
    FoeFacts() {
        for (int i = 0; i < kEveryFoe; ++i) {
            for (const char* n : {"Outlaw", "Ninja", "Onmyo Mage", "Takeda Soldier", "Shogunate Soldier", "Yamatai Soldier", "Alchemist Soldier", "Kamakura Warrior", "Shinsengumi Member", "Rebel Member", "Black Knight", "Alchemist", "Rogue"}) human[i] = human[i] || !std::strcmp(FoeAt(i).name, n);
            look[i] = i; for (int k = 0; k < i; ++k) if (!std::strcmp(FoeAt(k).name, FoeAt(i).name)) { look[i] = k; break; }
        }
    }
};
inline const FoeFacts& Facts() { static const FoeFacts f; return f; }
inline bool IsHuman(int foe) { return foe >= 0 && foe < kEveryFoe && Facts().human[foe]; }
inline int LookOf(int foe) { return Facts().look[foe >= 0 && foe < kEveryFoe ? foe : 0]; }
struct Looks { int n = 0, at[kRoomKindsMost] = {}; bool Has(int look) const { for (int i = 0; i < n; ++i) if (at[i] == look) return true; return false; } void Add(int foe) { const int l = LookOf(foe); if (n < kRoomKindsMost && !Has(l)) at[n++] = l; } };
// What he fought in the last two rooms, the newest first: those kinds are unlikely now. Kept by the run (rl_run_calc.h)
struct Seen { int theme = -1; Looks room[2]; };
inline int ThemeOf(int code, int room, int door, int last, int ways) {
    int t[kFlavours], n = 0;
    for (int i = 0; i < ways; ++i) if (i != last) t[n++] = i;
    Dice d(code, room, kRollTheme);
    for (int i = n - 1; i > 0; --i) { const int j = d.Roll(i + 1), x = t[i]; t[i] = t[j]; t[j] = x; }
    return t[door % n];
}
inline int KindsWanted(int room) { return room < kWarmRooms ? 3 : room < 5 ? 4 : 5; }  // at least so many different ones in a room

// ---- the cast ----
struct Cast { int n = 0, strong = 0, foe[kRoomKindsMost] = {}; bool out[kRoomKindsMost] = {}; };  // strong: how many of threat 3 and more the room may still get; out: who had his turn
struct CastWant { int side, roles, least, most; };  // side: 0 human, 1 yokai, -1 any; roles: bits; least, most: threat
inline const CastWant& CastWantAt(int theme, int i) {
    constexpr int R = 1 << kRusher, F = 1 << kFighter, S = 1 << kRanged, H = 1 << kHeavy, M = R | F, A = M | S | H;
    static const CastWant k[kFlavours][6] = {
        {{0, M, 1, 2}, {0, S, 1, 2}, {0, M, 2, 2}, {0, M, 2, 2}, {0, A, 2, 4}, {0, S, 1, 2}},
        {{1, M, 1, 1}, {1, S, 1, 2}, {1, M, 1, 2}, {1, M | H, 2, 4}, {1, A, 1, 4}, {1, M, 1, 2}},
        {{1, M, 1, 1}, {0, S, 1, 2}, {0, M, 2, 2}, {1, M | S, 2, 3}, {-1, M | H, 2, 4}, {-1, A, 1, 2}},
        {{-1, S, 1, 2}, {-1, M, 1, 2}, {-1, S, 1, 2}, {-1, S, 1, 3}, {-1, M, 2, 2}, {-1, S, 1, 2}},
        {{1, M, 1, 1}, {-1, S, 1, 1}, {-1, M, 1, 1}, {1, A, 1, 1}, {-1, M, 1, 2}, {-1, M, 1, 1}},
        {{-1, H, 3, 4}, {-1, M, 1, 2}, {-1, S, 1, 2}, {-1, H, 3, 4}, {-1, M | H, 2, 3}, {-1, M, 1, 1}},
    };
    return k[theme >= 0 && theme < kFlavours ? theme : 0][i % 6];
}
inline bool CastMay(int foe, int room, int act, bool dlc) {  // is he somebody for this room at all: the first ones have only such as fall quickly
    const Foe& f = FoeAt(foe);
    if (foe >= kFoes && AmbushKindAt(foe - kFoes).dlc && !dlc) return false;
    if (room < kWarmRooms) return f.hp <= 1350 && f.threat <= 2 && std::strcmp(f.name, "Red Kappa");
    if (room < kNoBigRooms) return f.hp <= 1900 && f.threat <= 2;
    return f.threat <= (act ? 4 : 3) || (!act && f.role == kHeavy && f.threat <= 4 && f.hp <= 3700);
}
inline void CastAdd(Cast& c, Dice& d, const CastWant& w, int room, int act, bool dlc, const Seen& seen, const Looks& have) {
    if (c.n >= kRoomKindsMost) return;
    Looks here = have; for (int i = 0; i < c.n; ++i) here.Add(c.foe[i]);
    for (int pass = 0; pass < 4; ++pass) {  // 1: any strength, 2: either side, 3: anybody at all
        int v[kEveryFoe], sum = 0, big = 0; for (int i = 0; i < c.n; ++i) big += FoeAt(c.foe[i]).threat >= 3;
        const bool more = c.strong > big; const int most = more ? w.most : w.most < 2 ? w.most : 2;  // no more strong kinds than strong ones may come
        for (int i = 0; i < kEveryFoe; ++i) {
            const Foe& f = FoeAt(i); v[i] = 0;
            if (!CastMay(i, room, act, dlc) || f.threat > (pass ? (more ? 4 : 2) : most) || (!pass && f.threat < w.least && w.least <= most)) continue;
            if (pass < 2 && w.side >= 0 && IsHuman(i) == (w.side == 1)) continue;
            if ((pass < 3 && !(w.roles >> f.role & 1)) || here.Has(LookOf(i))) continue;
            v[i] = seen.room[0].Has(LookOf(i)) ? 1 : seen.room[1].Has(LookOf(i)) ? 3 : 24; sum += v[i];
        }
        if (!sum) continue;
        int r = d.Roll(sum), i = 0; while (r >= v[i]) r -= v[i++];
        c.foe[c.n++] = i; return;
    }
}
// so that the room has `kinds` in all: have: who is there already (a wave fight, an elite)
inline Cast MakeCast(Dice& d, int theme, int kinds, int strong, int room, int act, bool dlc, const Seen& seen, const Looks& have = {}) {
    Cast c; c.strong = theme == kBrutes && strong < 2 ? 2 : strong;
    int more = kinds - have.n; if (more < 2) more = 2; if (more > kRoomKindsMost - have.n) more = kRoomKindsMost - have.n;
    bool ranged = false, melee = false;  // of those who are there already
    for (int i = 0; i < have.n; ++i) (FoeAt(have.at[i]).role == kRanged ? ranged : melee) = true;
    for (int i = 0; i < more; ++i) {
        CastWant w = CastWantAt(theme, i);
        if (have.n && i == 0 && !ranged) { w.roles = 1 << kRanged; w.least = 1; }  // near and far, whatever the table brings
        else if (have.n && i == 0 && !melee) w.roles = 1 << kRusher | 1 << kFighter;
        CastAdd(c, d, w, room, act, dlc, seen, have);
    }
    return c;
}
struct CastWave { int ranged = 0, strong = 0; };  // in the group at hand
inline int CastNext(Cast& c, Dice& d, CastWave& g, int rangedMost) {  // the next one: first everybody once, then the weak ones more often than the others
    int v[kRoomKindsMost], sum = 0; bool fresh = false;
    const auto may = [&](int i) { const Foe& f = FoeAt(c.foe[i]); return !(f.role == kRanged && g.ranged >= rangedMost) && !(f.threat >= 3 && (c.strong <= 0 || g.strong >= 2)); };
    for (int i = 0; i < c.n; ++i) fresh = fresh || (!c.out[i] && may(i));
    for (int i = 0; i < c.n; ++i) { const int t = FoeAt(c.foe[i]).threat; v[i] = !may(i) || (fresh && c.out[i]) ? 0 : t <= 1 ? 5 : t == 2 ? 4 : 3; sum += v[i]; }
    if (!sum) { for (int i = 0; i < c.n; ++i) if (FoeAt(c.foe[i]).role != kRanged && FoeAt(c.foe[i]).threat <= 2) return c.foe[i]; return c.n ? c.foe[0] : 0; }
    int r = d.Roll(sum), i = 0; while (r >= v[i]) r -= v[i++];
    const Foe& f = FoeAt(c.foe[i]); c.out[i] = true; g.ranged += f.role == kRanged; if (f.threat >= 3) { ++g.strong; --c.strong; }
    return c.foe[i];
}

// ---- the deal of a door: what more or fewer enemies are worth. Three different ones for the three normal doors ----
enum Deal : int { kDealNone = 0, kDealFewer, kDealElixir, kDealGear, kDealTwo, kDeals };
constexpr int kDealFoes[kDeals] = {100, 75, 100, 125, 140};  // % of the enemies
constexpr int kDealElixirs = 2, kDealLevels = 6;
inline int DealOf(int code, int room, int door, bool gear = true) {  // the quiet way (the first rooms are quiet enough: elixirs there), then two that differ
    const int calm = room >= kWarmRooms && Dice(code, room, kRollDeal + 1).Roll(2) ? kDealFewer : kDealElixir; int t[3] = {calm, gear ? kDealGear : calm == kDealElixir ? kDealNone : kDealElixir, kDealTwo};
    Dice d(code, room, kRollDeal); for (int i = 2; i > 0; --i) { const int j = d.Roll(i + 1), x = t[i]; t[i] = t[j]; t[j] = x; }
    return t[door % 3];
}
inline const char* DealText(int deal) {
    static const char* const k[kDeals] = {"", "25 % fewer enemies.", "+2 Elixirs for winning.", "25 % more enemies. The gear after the room is 6 levels higher.", "40 % more enemies. You get both rewards."};
    return k[deal >= 0 && deal < kDeals ? deal : 0];
}
inline const char* DealShort(int deal) { static const char* const k[kDeals] = {"", "Fewer enemies", "+2 Elixirs", "Gear +6 levels", "Two rewards"}; return k[deal >= 0 && deal < kDeals ? deal : 0]; }
}  // namespace rl
