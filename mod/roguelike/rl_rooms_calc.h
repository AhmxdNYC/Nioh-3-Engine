// rl_rooms_calc.h - Roguelike: the endless run as loops of rooms: what kind a room is, how hard, which boss, who stands where. Pure, no game access.
// Tests: tests/rl_content_test.cpp, tests/rl_sim_test.cpp. Rooms are counted from 0 and never end. Everything follows from the run code, the room and the door.
#pragma once
#include <cmath>
#include <cstdio>
#include "rl_bosses_calc.h"

namespace rl {

// ---- the loops: 5 rooms with one elite, then 5 with two, from the third loop on 6 rooms with two. The last one is the boss ----
enum RoomType : int { kNormal = 0, kElite, kBoss };
constexpr int kShort = 5, kShortLoops = 2, kLong = 6;
struct Place { int loop, step, steps; };  // step 0 .. steps - 1; the last is the boss
inline Place PlaceOf(int room) {
    if (room < 0) room = 0;
    if (room < kShort * kShortLoops) return {room / kShort, room % kShort, kShort};
    const int r = room - kShort * kShortLoops;
    return {kShortLoops + r / kLong, r % kLong, kLong};
}
inline int LoopStart(int loop) { return loop < kShortLoops ? loop * kShort : kShort * kShortLoops + (loop - kShortLoops) * kLong; }
inline int TypeOf(int code, int room) {  // never an elite first, never two in a row
    const Place p = PlaceOf(room);
    if (p.step == p.steps - 1) return kBoss;
    Dice d(code, LoopStart(p.loop), kRollLoop);
    if (p.steps == kLong) { static const int two[3][2] = {{1, 3}, {1, 4}, {2, 4}}; const int* t = two[d.Roll(3)]; return p.step == t[0] || p.step == t[1] ? kElite : kNormal; }
    return (p.loop ? p.step == 1 || p.step == 3 : p.step == kWarmRooms + d.Roll(kShort - 1 - kWarmRooms)) ? kElite : kNormal;  // one in act 1, two in act 2
}
inline bool BossSoon(int room) { const Place p = PlaceOf(room); return p.step + 2 >= p.steps - 1 && p.step < p.steps - 1; }  // one of the two rooms after this one is the boss

// ---- rules that make an elite or a later boss different; all visible before the door is taken ----
enum Rule : int { kNoRule = 0, kPartner, kRushesTwice, kWakesAgain, kCallsHelp, kRisesAgain, kRules };
constexpr int kPlainRules = kRisesAgain;  // the ones before it: every Combat tool has them
inline const char* RuleText(int r) {
    static const char* const k[kRules] = {"", "One more enemy is at its side.", "Attacks twice in a row.", "At half health: full Ki, very fast for 8 s.", "Calls for help at half health.",
                                              "Under a third health: kill it in 5 s, or it rises again."};
    return k[r >= 0 && r < kRules ? r : 0];
}
// What this game can do. The rooms follow from the code and this: a fight that needs what is not there is left out.
struct Can { bool dlc = true, rises = true; uint32_t own = 3; };  // dlc: the kinds of the expansion load; rises: the Combat tool knows N3ER_RISES; own: his DLCs, for the bosses, bit 0 Keian, bit 1 Shimabara
struct BossPlan { int boss; int rule; int mate; };  // mate: the second boss, -1 = none
inline BossPlan BossOf(int code, int loop, const Can& can = {}) {  // known from the start of the loop
    BossPlan p = {ActBoss(code, loop, can.own), kNoRule, -1};
    p.mate = MateOf(code, loop, p.boss, can.own);
    if (loop >= 2 && p.mate < 0) p.rule = Dice(code, loop, kRollLoop + 2).Roll(2) ? kPartner : kCallsHelp;  // the other two change how an enemy attacks; a boss has the Boss Rush rhythm instead (tools/combat/combat_level.h)
    return p;
}
// A smaller boss behind one door of every act, never before its third room and never in place of an elite: worth two rewards, a better find and full health
inline int MidStep(int code, int loop) {
    const int s = LoopStart(loop), n = PlaceOf(s).steps; int v[kLong], k = 0;
    for (int i = 2; i < n - 1; ++i) if (TypeOf(code, s + i) == kNormal) v[k++] = i;
    return v[Dice(code, loop, kRollMidDoor).Roll(k)];
}
inline bool MidRoom(int code, int room) { const Place p = PlaceOf(room); return p.step == MidStep(code, p.loop); }
inline int MidDoor(int code, int room) { return MidRoom(code, room) ? Dice(code, room, kRollMidDoor).Roll(3) : -1; }

// ---- how hard. level: one scale for enemies, bosses and gear; package H turns it into the game's own levels. The % come on top of what the level does ----
struct Hard { int level, hpPct, dmgPct, speedPct, alive, foes, budget, attackers, act, pauseMs; };  // foes: how many the room has in all; budget: what they cost together (Foe::threat). The numbers: rl_hard_calc.h
constexpr int kFirstLevel = 10;  // of the first room, for a new character
inline Hard HardOf(int room, int levelCap, int first = kFirstLevel) {  // levelCap: the highest level the game takes, 0 = not known. What does not fit goes into health and damage, so it never stops growing
    const Place p = PlaceOf(room);
    const auto top = [](int64_t v, int most) { return v > most ? most : (int)v; };
    Hard h;
    const int64_t want = first + 3ll * room;
    h.level = levelCap > 0 && want > levelCap ? levelCap : (int)(want > 1000000 ? 1000000 : want);
    const int64_t over = want - h.level;
    const CurveRow c = CurveAt(p.loop, p.step);  // rl_hard_calc.h
    h.hpPct = top(c.health + 2 * over, 100000);
    h.dmgPct = top(c.damage + 2 * over, 100000);
    h.speedPct = top(100 + (int64_t)kSpeedAct * p.loop, kSpeedMost);
    h.alive = c.alive; h.foes = c.foes; h.budget = c.foes * c.better / 100; h.attackers = c.attackers; h.act = p.loop; h.pauseMs = c.pauseMs;
    return h;
}
inline int AttackersOf(const Hard& h, int tier) { return Upto((h.attackers > 0 ? h.attackers : kCurve[0].attackers) + TierAt(kAttackersTier, tier), kAttackersMost); }

// ---- a room: groups that come one after the other ----
// dist in cm from the player, angle in degrees from where he looks (+ = right). 200 .. 400: from 6 m a lone enemy only idles. In a wave fight up to kFightFar, they are told
// that he is there (N3_EF_KNOWS), or 0 = where the same one of the group before fell.
struct Spawn { int foe; uint32_t chr; float dist, angle; bool wake; };
enum When : int { kAtStart = 0, kWhenFew, kLeaderHalf, kWhenTrig };                 // kWhenFew: at most `left` of this room are still alive; kLeaderHalf: the elite or boss is at half health
struct Group { int n, when, left; Spawn s[kAliveMax]; AmbushTrig trig; };  // kWhenTrig: trig says when
enum Flavour : int { kPack = 0, kLine, kSnipers, kBrutes, kMixed, kFlavours };
inline const char* FlavourName(int f) { static const char* const k[kFlavours] = {"Fast enemies", "Fighters", "Ranged enemies", "Big enemies", "Mixed enemies"}; return k[f >= 0 && f < kFlavours ? f : 0]; }
inline const char* FlavourText(int f) {
    static const char* const k[kFlavours] = {"Weak enemies, plus some fast ones.", "Weak enemies, plus some fighters.", "Weak enemies, plus some that shoot.", "Weak enemies, plus some big ones.", "Weak enemies, plus some of every kind."};
    return k[f >= 0 && f < kFlavours ? f : 0];
}
struct Room {
    int room = 0, type = kNormal, flavour = 0, rule = kNoRule;
    int leader = -1;        // elite: FoeAt index; boss: BossAt index. An elite is s[0] of the first group; the boss is not in the groups (summon "spawn", not "enemy_queue")
    uint32_t bossChr = 0;
    float bossDist = 400.0f;    // where there is room; the run loop comes closer in a narrow arena (BossReach)
    Hard hard = {};
    int fight = -1, extra = 0;  // a wave fight (AmbushAt), and how many weak ones more than the table has
    int most = kAliveWide;      // no wave comes that makes them more than this at once
    int nGroups = 0; Group group[kGroupsMax] = {};
    bool mid = false;           // the smaller boss inside an act: type is kBoss, but only behind this door
    int mate = -1; uint32_t mateChr = 0;  // the second boss
    uint32_t spare[2] = {};               // who comes when the boss cannot be made
};
inline int RoomFoes(const Room& r) { int n = 0; for (int i = 0; i < r.nGroups; ++i) n += r.group[i].n; return n + (r.type == kBoss) + (r.mate >= 0); }
// where the k-th stands. Three near, three behind them in the gaps; who shoots goes to the back. A later group comes a little from one side.
inline void PlaceGroup(Group& g, Dice& d, bool first) {
    static const float at[kAliveMax][2] = {{240, 0}, {240, -48}, {240, 48}, {385, -24}, {385, 24}, {385, 62}, {385, -62}, {385, 100}};
    bool used[kAliveMax] = {};
    const float turn = first ? 0.0f : (float)(d.Roll(3) - 1) * 50.0f, mirror = d.Roll(2) ? 1.0f : -1.0f;
    for (int back = 1; back >= 0; --back)
        for (int i = 0; i < g.n; ++i) {
            if ((FoeAt(g.s[i].foe).role == kRanged) != (back == 1)) continue;
            int k = back ? 3 : 0;
            while (used[k]) k = (k + 1) % kAliveMax;
            used[k] = true;
            g.s[i].dist = at[k][0] + (float)(d.Roll(21) - 10);
            g.s[i].angle = mirror * at[k][1] + turn;
            g.s[i].wake = true;
        }
}
inline void AddFoe(Group& g, int foe) { if (g.n < kAliveMax) { g.s[g.n].foe = foe; g.s[g.n].chr = FoeAt(foe).chr; ++g.n; } }
inline int PickFoe(Dice& d, int flavour, int most, int ranged) {  // one that fits the flavour and costs at most `most`
    static const int w[kFlavours][kRoles] = {{8, 2, 1, 0}, {1, 8, 1, 1}, {3, 1, 7, 0}, {1, 2, 0, 9}, {3, 3, 3, 2}};
    int sum = 0, v[kFoes];
    for (int i = 0; i < kFoes; ++i) { const Foe& f = FoeAt(i); v[i] = f.threat > most || (f.role == kRanged && ranged >= 2) ? 0 : w[flavour][f.role]; sum += v[i]; }
    int r = d.Roll(sum);
    for (int i = 0; i < kFoes; ++i) { if (r < v[i]) return i; r -= v[i]; }
    return 0;
}
// Weak and quick ones that make a room full: two kinds a room, all of them known from the wave fights or seen in our game.
inline int WeakFoe(Dice& d, int room) { const int n = room < kNoBigRooms ? 2 : 5; static const uint32_t k[] = {448668, 629808, 561851, 3842, 112396}; const uint32_t chr = k[d.Roll(n)]; for (int i = 0; i < kFoes + kAmbushKinds; ++i) if (FoeAt(i).chr == chr) return i; return 0; }
inline int WaveSize(int left, int alive) {  // so that the last wave is no single one
    const int most = alive * 2 / 3 < kWaveMost ? alive * 2 / 3 : kWaveMost;
    return left <= most ? left : left < most + 2 ? left - 2 : most;
}
inline Group& NextWave(Room& r, int seconds) { Group& g = r.group[r.nGroups++]; g = Group{}; if (r.nGroups > 1) { g.when = kWhenTrig; g.trig = {kTrigHalf, 0, seconds}; } return g; }
inline void FillGroups(Room& r, Dice& d) {  // a room of weak ones, with as many better ones as its budget has
    int budget = r.hard.budget, left = r.hard.foes; const int weak[2] = {WeakFoe(d, r.room), WeakFoe(d, r.room)};
    while (left > 0 && r.nGroups < kGroupsMax) {
        Group& g = NextWave(r, kWaveSeconds);
        int ranged = 0, heavy = 0;
        for (int n = WaveSize(left, r.hard.alive); n > 0; --n, --left) {
            const int can = budget - (left - 1); int f = weak[d.Roll(2)];
            if (can >= 2 && d.Pct(60)) f = PickFoe(d, r.flavour, heavy >= 2 || r.room < kNoBigRooms ? 2 : can > 4 ? 4 : can, ranged);
            ranged += FoeAt(f).role == kRanged; heavy += FoeAt(f).role == kHeavy; budget -= FoeAt(f).threat;
            AddFoe(g, f);
        }
        PlaceGroup(g, d, r.nGroups == 1);
    }
}
inline void MoreWaves(Room& r, Dice& d, int left, int seconds) {  // after what is there already: weak ones only
    const int weak[2] = {WeakFoe(d, r.room), WeakFoe(d, r.room)};
    while (left > 0 && r.nGroups < kGroupsMax) {
        Group& g = NextWave(r, seconds); const int n = WaveSize(left, r.hard.alive);
        for (int i = 0; i < n; ++i) AddFoe(g, weak[d.Roll(2)]);
        PlaceGroup(g, d, false); left -= n; r.extra += n;
    }
}
inline void Helpers(Room& r, Dice& d, int n) {  // called at half health: weak and quick
    Group& g = r.group[r.nGroups];
    g = Group{};
    for (int i = 0; i < n; ++i) AddFoe(g, d.Roll(2));
    g.when = kLeaderHalf; g.left = kAliveMax;
    PlaceGroup(g, d, false);
    ++r.nGroups;
}

// ---- the wave fights (rl_ambush_calc.h) between the rooms above ----
constexpr float kFightFar = 900.0f;  // the table goes to 20 m, but an arena of the scroll may end before that
inline bool IsDuel(const Ambush& a) { return AmbushCount(a, 0) == 1 && AmbushKindAt(AmbushKindOf(a.part[0].chr)).foe.threat >= 3; }  // begins with one strong enemy: for the elite rooms
inline bool HasHeavy(const Ambush& a) { for (const AmbushPart& p : a.part) if (p.n && AmbushKindAt(AmbushKindOf(p.chr)).foe.role == kHeavy) return true; return false; }
inline bool FightFits(const Ambush& a, const Hard& h, const Place& p, int room, int type, const Can& can) {
    const int t = AmbushThreat(a);
    if (IsDuel(a) != (type == kElite) || (AmbushDlc(a) && !can.dlc)) return false;
    if (type == kElite) return t <= (p.loop == 0 ? 8 : 99);
    if (room < kNoBigRooms && HasHeavy(a)) return false;
    return t <= h.budget && (p.loop || t <= kFightThreat1 + kFightThreatStep * p.step);
}
// Which fight waits behind this door, -1 = none that fits. The fights are shuffled once for each loop and dealt out to its rooms, so none comes twice in a loop.
inline int FightOf(int code, int room, int door, const Hard& h, const Can& can) {
    const Place p = PlaceOf(room); int bag[kAmbushes], n = 0;
    for (int i = 0; i < kAmbushes; ++i) bag[i] = i;
    Dice d(code, LoopStart(p.loop), kRollFight + 8);
    for (int i = kAmbushes - 1; i > 0; --i) { const int j = d.Roll(i + 1), t = bag[i]; bag[i] = bag[j]; bag[j] = t; }
    const int type = TypeOf(code, room), rooms = type == kElite ? p.loop ? 2 : 1 : p.steps;
    const int mine = type != kElite ? p.step : rooms == 2 && p.step > 2 ? 1 : 0;  // the second elite of a long loop is never before its fourth room
    int k = 0;
    for (int i : bag) if (IsDuel(AmbushAt(i)) == (type == kElite)) { if (k++ % rooms == mine && FightFits(AmbushAt(i), h, p, room, type, can) && n++ == door) return i; }
    return -1;
}
inline int StrongFoe(int from, const Can& can) {  // the next one of all kinds that can lead a room
    const int all = kFoes + kAmbushKinds;
    for (int i = 0; i < all; ++i) { const int k = (from + i) % all; if (FoeAt(k).threat == 4 && (k < kFoes || can.dlc || !AmbushKindAt(k - kFoes).dlc)) return k; }
    return 6;
}
inline void AddFoeAt(Group& g, int foe, float dist, float angle) {  // beside those who stand there already
    if (g.n >= kAliveMax) return;
    const auto free = [&](float a) { for (int i = 0; i < g.n; ++i) { const float u = a * 0.01745329f, v = g.s[i].angle * 0.01745329f, x = dist * std::sin(u) - g.s[i].dist * std::sin(v), z = dist * std::cos(u) - g.s[i].dist * std::cos(v); if (x * x + z * z < 150 * 150) return false; } return true; };
    float a = angle;
    for (int k = 1; dist > 0 && k < 24 && !free(a); ++k) a = angle + (k % 2 ? 1.0f : -1.0f) * (float)((k + 1) / 2) * 15.0f;
    while (a > 180) a -= 360;
    while (a < -180) a += 360;
    g.s[g.n++] = Spawn{foe, FoeAt(foe).chr, dist, a, true};
}
inline bool MakeFight(Room& r, int code, int door, const Can& can) {
    const Place p = PlaceOf(r.room);
    Dice d(code, r.room, kRollFight + door);
    if (!d.Pct(r.type == kElite ? kFightElite : p.loop ? kFightLater : r.room ? kFightAct1 : kFightRoom1)) return false;  // the other rooms stay in the mix
    const int f = FightOf(code, r.room, door, r.hard, can);
    if (f < 0) return false;
    const Ambush& a = AmbushAt(f);
    r.fight = f; r.nGroups = AmbushGroups(a);
    for (int g = 0; g < r.nGroups; ++g) {
        Group& q = r.group[g]; AmbushSpot s[kAliveMax]; const int n = AmbushSpots(a, g, s);
        q = Group{}; q.when = g ? kWhenTrig : kAtStart; if (g) q.trig = a.trig[g - 1];
        for (int i = 0; i < n; ++i) {
            const int foe = kFoes + AmbushKindOf(s[i].chr);
            AddFoeAt(q, foe, (float)s[i].dist < kFightFar ? (float)s[i].dist : kFightFar, (float)s[i].angle);
        }
    }
    if (r.type == kElite) {
        r.leader = r.group[0].s[0].foe;
        if (can.rises && a.trig[0].trig != kTrigAllDead && d.Pct(CurveAt(p.loop, p.step).rises)) r.rule = kRisesAgain;
        MoreWaves(r, d, FoesIn(p.loop, p.step, true) - RoomFoes(r), kWaveElite);
        return true;
    }
    // the table's fights are small: weak ones fill the first waves of it up, and more waves of them follow
    const int left = r.hard.foes - RoomFoes(r), weak = WeakFoe(d, r.room);
    for (int g = 0; g < r.nGroups && r.extra * 2 < left; ++g) {
        Group& q = r.group[g];
        while (q.n < kWaveMost - 1 && q.s[0].dist > 0 && r.extra * 2 < left) { AddFoeAt(q, weak, q.s[0].dist, q.s[0].angle + 60.0f); ++r.extra; }
    }
    MoreWaves(r, d, r.hard.foes - RoomFoes(r), kWaveSeconds);
    return true;
}
// The kinds of a room, each once, in the order they are needed: to have them loaded. from: of this group and the later ones
inline int RoomKinds(const Room& r, int from, uint32_t* chr, int n, int most) {
    for (int g = from; g < r.nGroups; ++g) for (int i = 0; i < r.group[g].n && n < most; ++i) { bool have = false; for (int k = 0; k < n; ++k) have = have || chr[k] == r.group[g].s[i].chr; if (!have) chr[n++] = r.group[g].s[i].chr; }
    return n;
}
inline void SetBosses(Room& r, const BossPlan& b, const Can& can) {
    r.leader = b.boss; r.bossChr = BossAt(b.boss).chr; r.rule = b.rule; r.mate = b.mate; r.mateChr = b.mate >= 0 ? BossAt(b.mate).chr : 0;
    r.bossDist = 1000.0f;
    for (int i = 0; i < 2; ++i) r.spare[i] = BossAt(SpareOf(b.boss, i, can.own)).chr;
}
inline int TakeOf(const Room& r, uint32_t chr) {  // how much of the player's damage reaches this boss, in %. The boss at the end of an act has the game's own health
    if (!r.mid && r.mate < 0) return 100;
    for (int i = 0; i < kBosses; ++i) if (BossAt(i).chr == chr) return BossTake(i, PlaceOf(r.room).loop, r.mid, r.mate >= 0);
    return 100;
}
// Room `room` behind door 0 .. 2. The three doors never lead to the same flavour, or to the same elite with the same rule.
inline Room MakeRoom(int code, int room, int door, int levelCap, int first = kFirstLevel, const Can& can = {}) {
    Room r;
    const Place p = PlaceOf(room);
    r.room = room; r.type = TypeOf(code, room); r.hard = HardOf(room, levelCap, first); r.most = r.hard.alive;
    Dice d(code, room, kRollRoom + door), same(code, room, kRollRoom + 9);
    if (r.type == kNormal && MidDoor(code, room) == door) { r.type = kBoss; r.mid = true; }
    if (r.type == kBoss) {
        const BossPlan b = r.mid ? BossPlan{MidBoss(code, p.loop, can.own), kNoRule, -1} : BossOf(code, p.loop, can);
        SetBosses(r, b, can);
        if (r.rule == kPartner) { r.group[0] = Group{}; AddFoe(r.group[0], 2 + same.Roll(2)); PlaceGroup(r.group[0], same, true); r.group[0].s[0].angle += 60.0f;  // beside the boss
            r.nGroups = 1; }
        if (!r.mid && r.mate < 0) Helpers(r, same, r.rule == kCallsHelp || kBossHelp + p.loop > kBossHelpMost ? kBossHelpMost : p.loop < 2 ? r.hard.foes : kBossHelp + p.loop);
        return r;  // the act's boss is the same behind every door: only the reward differs
    }
    if (MakeFight(r, code, door, can)) return r;
    if (r.type == kElite) {
        const int who = same.Roll(2), rule = same.Roll(kPlainRules - 1);
        r.leader = 6 + (who + door) % 2; r.rule = 1 + (rule + door) % (kPlainRules - 1);
        if (p.loop >= 1) {  // from the second loop on: other strong ones too, and behind one of the doors one that gets up again
            Dice w(code, room, kRollFight + 9);
            const int at = w.Roll(kFoes + kAmbushKinds), riser = w.Roll(3), rises = w.Pct(60);
            if (Dice(code, room, kRollFight + 3 + door).Pct(60)) r.leader = StrongFoe(at + door * 17, can);
            if (can.rises && rises && riser == door) r.rule = kRisesAgain;
        }
        Group& g = r.group[0];
        g = Group{}; r.nGroups = 1;
        AddFoe(g, r.leader);
        if (r.rule == kPartner) AddFoe(g, 2 + d.Roll(4));
        AddFoe(g, d.Roll(2));                                            // no elite comes alone
        if (p.loop >= 1) AddFoe(g, d.Roll(2));
        PlaceGroup(g, d, true);
        if (r.rule == kCallsHelp) Helpers(r, d, 3);
        MoreWaves(r, d, FoesIn(p.loop, p.step, true) - RoomFoes(r), kWaveElite); r.extra = 0;
        return r;
    }
    const int ways = room < kNoBigRooms ? kFlavours - 1 : kFlavours, start = same.Roll(ways);  // no big ones in the first rooms
    r.flavour = (start + door) % ways;
    if (room < kNoBigRooms && r.flavour == kBrutes) r.flavour = kMixed;
    FillGroups(r, d);
    return r;
}
inline const char* AmbushTop(const Ambush& a) {  // its strongest enemy: a wave fight is named by who comes, not by a title
    int best = -1; const char* name = "";
    for (const AmbushPart& p : a.part) if (p.n) { const Foe& f = AmbushKindAt(AmbushKindOf(p.chr)).foe; if (f.threat > best) { best = f.threat; name = f.name; } }
    return name;
}
inline void RoomTitle(const Room& r, char* out, int cap) {
    const char* a = r.fight >= 0 ? AmbushTop(AmbushAt(r.fight)) : r.type == kBoss ? BossAt(r.leader).name : r.type == kElite ? FoeAt(r.leader).name : FlavourName(r.flavour);
    std::snprintf(out, (size_t)cap, "%s%s%s%s", r.type == kElite ? "Elite: " : r.mid ? "Small boss: " : r.mate >= 0 ? "Bosses: " : r.type == kBoss ? "Boss: " : "", a, r.mate >= 0 ? " & " : "", r.mate >= 0 ? BossAt(r.mate).name : r.fight >= 0 && r.type != kElite ? " and others" : "");
}
inline int WavesOf(const Room& r) { int n = 0; for (int g = 0; g < r.nGroups; ++g) n += r.group[g].when != kLeaderHalf; return n; }
inline void RoomText(const Room& r, char* out, int cap) {  // what waits there, in whole sentences
    if (r.mid || r.mate >= 0) { SetText(out, cap, r.mid ? "Two rewards, better gear, full health after it." : "Both at once, each with less health."); return; }
    if (r.fight < 0) { std::snprintf(out, (size_t)cap, "%s", r.type == kNormal ? FlavourText(r.flavour) : r.type == kBoss && r.rule == kNoRule ? RuleText(kCallsHelp) : RuleText(r.rule)); return; }
    const char* t = AmbushAt(r.fight).text;  // how many weak ones come on top is in RoomCount: here the page has no room for it
    std::snprintf(out, (size_t)cap, "%c%s.%s", t[0] >= 'a' && t[0] <= 'z' ? t[0] - 32 : t[0], t + 1, r.rule ? " The first rises again." : "");
}
inline void RoomCount(const Room& r, char* out, int cap) {  // the right end of the door: "14 enemies, 4 waves"
    const int n = RoomFoes(r), w = r.type == kBoss ? 1 : WavesOf(r);
    if (w > 1) std::snprintf(out, (size_t)cap, "%d enemies, %d waves", n, w); else std::snprintf(out, (size_t)cap, "%d %s", n, n == 1 ? "enemy" : "enemies");
}

}  // namespace rl
