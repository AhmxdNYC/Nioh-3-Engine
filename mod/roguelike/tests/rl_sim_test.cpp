// rl_sim_test.cpp - Roguelike: plays thousands of runs without the game. Checks every door for dead ends, empty or doubled offers and things that are of no
// use, that a run code gives the same run again, and prints how the difficulty grows, where runs would end and one run to read.
//   rl_sim_test.exe [example]     "example" prints only the readable run
// The fights are a rough model (Fight below) and prove nothing about the game: they show whether the curve bends the right way, not how long a real run is.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "../rl_run_calc.h"
#include "../rl_acts_calc.h"
#include "rl_sim_builds.h"
#include "rl_sim_meta.h"
static int fails = 0; static long long checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;
enum Player : int { kRandom = 0, kBuilder, kImprover, kCollector, kPlayers };  // any door / follows partners / improves what he has / always something new
static const char* const kPlayerName[kPlayers] = {"any door", "partners", "improves", "new things"};

static int Pick(const Run& r, int player, Dice& d) {
    int best = 0, most = -1;
    for (int i = 0; i < kDoors; ++i) {
        int v = d.Roll(10);
        for (int k = 0; k < r.door[i].nRewards; ++k) {
            const Offer& o = r.door[i].reward[k];
            if (player == kBuilder) v += (o.partner >= 0 ? 20 : 0) + (o.makes >= 0 ? 40 : 0);
            if (player == kImprover) v += o.op == kOpRaise ? 20 : 0;
            if (player == kCollector) v += o.op == kOpGive ? 20 : 0;
        }
        if (v > most) { most = v; best = i; }
    }
    return best;
}
static void CheckDoors(const Run& r) {
    int ids[6], n = 0;
    for (int i = 0; i < kDoors; ++i) {
        const Door& o = r.door[i];
        CHECK(o.nRewards == (o.room.type == kNormal && o.room.deal != kDealTwo ? 1 : 2));  // never empty
        for (int k = 0; k < o.nRewards; ++k) {
            const Offer& f = o.reward[k];
            for (int j = 0; j < n; ++j) CHECK(ids[j] != f.id);  // never twice in one choice
            ids[n++] = f.id;
            CHECK(f.id >= 0 && f.item.kind != kItNone && f.item.name[0] && (f.op == kOpGive || f.op == kOpRaise));
            if (f.id < kDefs) {
                const Def d = DefAt(f.id);
                CHECK(!r.blocked[f.id] && !(d.flags & kFlMerged) && (d.weapon < 0 || Carries(r, d.weapon)));
                CHECK((f.op == kOpRaise) == (r.rank[f.id] > 0) && f.item.rank == r.rank[f.id] + 1 && f.item.text[0]);
                if (d.flags & kFlBossOnly) CHECK(BossSoon(r.room));
            } else if (BigIs(f.id)) CHECK(EarlyOn(r) && f.item.text[0] && (f.id - kOffBig >= kBigArmour || (Arm(r, f.id - kOffBig).kind && f.item.level >= Arm(r, f.id - kOffBig).level + kBigLevels)));
            else if (f.id < kOffReforge) CHECK(f.item.amount > 0);
            else if (f.id < kOffArmReforge) CHECK(Arm(r, f.id - kOffReforge).kind && f.item.level > Arm(r, f.id - kOffReforge).level && ArmOf(f.item) == f.id - kOffReforge);
            else if (f.id < kOffSupply) CHECK(r.armour[f.id - kOffArmReforge].kind && f.item.level > r.armour[f.id - kOffArmReforge].level && f.item.slot == f.id - kOffArmReforge);
        }
    }
}
// Times: from the first real run (25 December): four enemies in two groups took 37 and 44 s, one fell 2.5 to 6 s after the first hit; a boss 2-3 minutes as planned.
// How much it hurts, and what more of them at the same time do, is a guess. skill divides it: 1 = takes a hit now and then, 2 = a good player.
// ---- the rough model: per-reward damage, defence, health and Ki from rl_sim_builds.h (rough guess, NOT proof of the game) ----
using Body = rl_sim::SimBody;
static rl_sim::StyleProfile PlayerStyle(int player) {
    rl_sim::StyleProfile sp;
    if (player == kBuilder) { sp.artShare = 0.35; sp.swapRate = 0.35; sp.moveVariety = 0.65; sp.toolUse = 0.45; sp.talismanUse = 0.45; }
    else if (player == kImprover) { sp.artShare = 0.45; sp.swapRate = 0.25; sp.toolUse = 0.35; sp.talismanUse = 0.35; }
    else if (player == kCollector) { sp.artShare = 0.30; sp.swapRate = 0.45; sp.toolUse = 0.50; sp.talismanUse = 0.50; }
    return sp;
}
static double RoomHealth(const Room& r) { double h = r.type == kBoss ? BossAt(r.leader).hp * 100.0 / TakeOf(r, r.bossChr) : 0; if (r.mate >= 0) h += BossAt(r.mate).hp * 100.0 / TakeOf(r, r.mateChr); for (int g = 0; g < r.nGroups; ++g) for (int i = 0; i < r.group[g].n; ++i) h += FoeAt(r.group[g].s[i].foe).hp * (i == 0 && g == 0 && r.type == kElite ? 2.0 : 1.0); return h * r.hard.hpPct / 100; }
static int g_tier = 0; static double g_sec[3][2] = {}; static int g_secN[3][2] = {};  // [act][boss room]
#ifdef RL_SIM_OLD  // to print the same table for the rooms before rl_hard_calc.h
static int HitPct(const Hard& h) { return h.dmgPct + 10 * g_tier; }
static int SpeedPct(const Hard& h) { return h.speedPct + 2 * g_tier; }
static int AtOnce(const Hard&) { return 1; }
static int HitTop() { return 0; }
#else
static int HitPct(const Hard& h) { return h.dmgPct + TierAt(kDmgTier, g_tier) + TierAt(kDmgTierAct, g_tier) * h.act; }
static int SpeedPct(const Hard& h) { return h.speedPct + TierAt(kSpeedTier, g_tier); }
static int AtOnce(const Hard& h) { return AttackersOf(h, g_tier); }
static int HitTop() { return TierAt(kHitMost, g_tier); }
#endif
static double Crowd(const Room& r) {  // how much more often he is hit than by one alone, and how hard the weak ones hit
    int n = 0, threat = 0; for (int g = 0; g < r.nGroups; ++g) for (int i = 0; i < r.group[g].n; ++i) { ++n; threat += FoeAt(r.group[g].s[i].foe).threat; }
    if (r.type == kBoss) return 1 + 0.03 * n;
    const int at = std::min(AtOnce(r.hard), std::min(n, r.hard.alive));
    return (1 + 0.4 * (at - 1)) * (0.6 + 0.2 * threat / std::max(1, n));
}
static bool Fight(Run& r, Body& b, double skill, Dice& d, int player = kBuilder) {  // false = dead
    rl_sim::FightParams fp;
    fp.roomHealth = RoomHealth(r.now);
    fp.crowd = Crowd(r.now);
    fp.hitPct = HitPct(r.now.hard);
    fp.speedPct = SpeedPct(r.now.hard);
    fp.hitTop = HitTop();
    fp.skill = skill;
    const rl_sim::FightOutcome fo = rl_sim::ResolveFight(r, b, PlayerStyle(player), fp, d);
    const int act = PlaceOf(r.now.room).loop, bossRoom = r.now.type == kBoss;
    if (act < 3) { g_sec[act][bossRoom] += fo.seconds; ++g_secN[act][bossRoom]; }
    return fo.alive;
}
static void Supplies(const Orders& o, Body& b) { for (int i = 0; i < o.n; ++i) if (o.o[i].item.kind == kItSupply) { if (o.o[i].item.supply == kSupElixir) b.elixir = std::min(8, b.elixir + o.o[i].item.amount); if (o.o[i].item.supply == kSupHealth) b.hp = b.maxHp; } }

static long long intoSecond = 0, asked = 0, fullRooms = 0, fullAsked = 0; static int secondAt[400] = {};
static void CheckFind(const Run& r) {  // where the find may go
    const bool full = r.second[0].kind && r.second[1].kind; fullRooms += full; fullAsked += full && GearRows(r) == 3;
    const Item& t = r.drop; if (t.kind != kItWeapon) { CHECK(GearRows(r) == 2); return; }
    const Item &a = r.weapon[StyleOf(t.weapon)], &b = r.second[StyleOf(t.weapon)];
    CHECK(a.kind == kItWeapon);
    if (t.weapon == a.weapon) CHECK(t.place == 0); else if (b.kind) CHECK(t.place == (t.weapon == b.weapon ? 1 : -1));  // the same type is only an upgrade of that one
    CHECK(GearRows(r) == (t.place < 0 ? 3 : 2)); asked += t.place < 0;
}
static void CheckArms(const Run& r, const Run& old, bool take, bool second) {
    int moved = 0;
    for (int i = 0; i < 4; ++i) {
        const Item &n = Arm(r, i), &o = Arm(old, i); const bool same = n.gameId == o.gameId && n.level == o.level && n.fx == o.fx; moved += !same;
        CHECK(!o.kind || n.kind); if (n.kind) CHECK(ArmOf(n) == i);
        if (!same) CHECK(take && old.drop.kind == kItWeapon && i == StyleOf(old.drop.weapon) + 2 * (old.drop.place < 0 ? second : old.drop.place) && n.gameId == old.drop.gameId);
        if (!o.kind && n.kind && r.bosses) { ++intoSecond; ++secondAt[std::min(399, old.room)]; }
    }
    CHECK(moved <= 1);
    for (int s = 0; s < 2; ++s) CHECK(r.weapon[s].kind && r.weapon[s].weapon != r.second[s].weapon && true);
}
struct Ended { int rooms; int loop; int way; };
static uint32_t Sign(const Run& r, uint32_t s) { for (const Door& d : r.door) { for (int k = 0; k < d.nRewards; ++k) s = Mix(s, (uint32_t)d.reward[k].id); s = Mix(s, (uint32_t)(d.room.flavour * 100 + d.room.deal * 7 + d.room.fight * 10000 + d.room.rule + d.room.nGroups * 1000)); } return s; }
static long long sets = 0, sameSet = 0, offers = 0, back = 0, grown[60] = {}, all[60] = {};
static int latePartner = 0, runs = 0;
static int s0[kDefs];  // what the kit gave
struct EarlyTook { int power = -1, pick[kEarlyRooms], deal[kEarlyRooms], n = 0; };
static Ended Play(int code, int cls, int a, int b, int player, double skill, int maxRooms, bool fight, uint32_t* sign, EarlyTook* took = nullptr) {
    Run r; Orders o; Body body; Dice d(code, cls * 10 + player, 900);
    const int power = PowerOf(code, d.Roll(kPowerPicks)); CHECK(RunStart(r, code, cls, a, b, o, 0, 0, MetaBonus{}, power)); if (took) took->power = power; std::copy(r.rank, r.rank + kDefs, s0); Supplies(o, body); body.elixir = 3;
    int partnerAt = -1, was[6] = {-1, -1, -1, -1, -1, -1};
    uint32_t s = 1;
    while (r.room < maxRooms) {
        CheckDoors(r); s = Sign(r, s);
        int now[6] = {-1, -1, -1, -1, -1, -1}, n = 0, same = 0;
        const int loop = std::min(59, LoopOf(r));
        for (const Door& x : r.door) for (int k = 0; k < x.nRewards; ++k) {
            const Offer& f = x.reward[k]; now[n++] = f.id;
            if (f.partner >= 0 && partnerAt < 0) partnerAt = r.room;
            ++offers; ++all[loop]; grown[loop] += f.op == kOpRaise; for (int v : was) same += v == f.id;
        }
        ++sets; back += same; sameSet += same == n; std::copy(now, now + 6, was);
        const int go = Pick(r, took && r.room < kEarlyRooms ? (int)kRandom : player, d); if (took && r.room < kEarlyRooms) { took->pick[took->n] = r.door[go].reward[0].id; took->deal[took->n++] = r.door[go].nRewards > 1 && r.door[go].room.deal != kDealTwo ? -1 : r.door[go].room.deal; }
        CHECK(RunEnter(r, go));
        if (fight && !Fight(r, body, skill, d, player)) break;
        CHECK(RunClear(r, o)); Supplies(o, body);
        CHECK(r.drop.kind == kItWeapon || r.drop.kind == kItArmour);
        CheckFind(r);
        const bool arm = r.drop.kind == kItWeapon; const int at = arm ? ArmOf(r.drop) : 0;
        const Item& worn = arm ? Arm(r, at) : r.armour[r.drop.slot];
        CHECK(r.drop.level > worn.level || r.drop.weapon != worn.weapon || (r.drop.fx && r.drop.fx != worn.fx));  // never plainly worse
        const bool take = player == kRandom ? d.Roll(2) : r.drop.level + (r.drop.fx && !worn.fx ? 6 : 0) > worn.level + (r.drop.kind == kItWeapon && r.drop.weapon != worn.weapon ? 8 : 0);
        const bool second = GearRows(r) == 3 && r.second[StyleOf(r.drop.weapon)].level < r.weapon[StyleOf(r.drop.weapon)].level;
        const Run old = r; CHECK(RunGear(r, take, o, second)); CheckArms(r, old, take, second);
    }
    if (r.room >= 4 || !fight) { ++runs; latePartner += partnerAt < 0 || partnerAt > 3; }
    if (sign) *sign = s;
    int way = 0, most = 0;
    for (int w = 1; w < kWayAll; w <<= 1) { int c = 0; for (int i = kArtDefs; i < kDefs; ++i) if (Active(r, i) && (DefAt(i).gives & w)) c += r.rank[i] - s0[i]; if (c > most) { most = c; way = w; } }
    return {r.room, LoopOf(r), way};
}
// "My build": only cards, training, stats and supplies, only what suits him, and never dry. cap: how many rooms
static void PlayOwn(int code, const n3run::PickOwn& own, int level, int stat, int player, int cap, uint32_t* sign) {
    Run r; Orders o; Dice d(code, 77 + player, 900); int st[kStats]; uint32_t s = 1; for (int i = 0; i < kStats; ++i) st[i] = stat;
    CHECK(RunStartOwn(r, code, own, level, st, kLevelCap));
    while (r.room < cap) {
        CheckDoors(r); s = Sign(r, s);
        for (const Door& x : r.door) for (int k = 0; k < x.nRewards; ++k) {
            const Offer& f = x.reward[k];
            CHECK(f.item.kind == kItCard || f.item.kind == kItTrait || f.item.kind == kItStat || f.item.kind == kItSupply);
            if (f.id < kDefs) CHECK(n3run::PickSuits(DefAt(f.id).key, DefAt(f.id).weapon, own));
            ++offers;
        }
        CHECK(RunEnter(r, Pick(r, player, d)) && r.now.hard.level >= level);
        CHECK(RunClear(r, o) && !r.drop.kind);
        for (int i = 0; i < o.n; ++i) { const int k = o.o[i].item.kind; CHECK((k == kItCard || o.o[i].op != kOpTake) && (k == kItCard || k == kItTrait || (k == kItStat && o.o[i].op == kOpRaise) || (k == kItSupply && o.o[i].op == kOpGive && o.o[i].item.supply != kSupItem))); }
        CHECK(RunGear(r, false, o) && !o.n && !r.weapon[0].kind && !r.weapon[1].kind && !r.second[0].kind && !r.second[1].kind && !r.armour[0].kind);
    }
    *sign = s;
}
static void OwnRuns() {
    n3run::PickOwn full, bare, blind, one; full.known = bare.known = one.known = 1; full.weapons = 0x0101; full.arts = 20; full.ninjutsu = 3; full.talismans = 4; full.cores = 6; bare.weapons = 1; blind.arts = blind.ninjutsu = blind.talismans = blind.cores = -1; one.weapons = 0x8000; one.arts = 1; one.cores = -1;
    for (int code = 1; code <= 60; ++code) for (int p = 0; p < kPlayers; ++p) for (const n3run::PickOwn* w : {&full, &bare, &blind, &one}) { uint32_t x = 0, y = 0; PlayOwn(code * 997, *w, 20 + code * 5, code % 2 ? 40 : 99, p, 120, &x); PlayOwn(code * 997, *w, 20 + code * 5, code % 2 ? 40 : 99, p, 120, &y); CHECK(x == y); }
    uint32_t x = 0; for (int p = 0; p < kPlayers; ++p) for (const n3run::PickOwn* w : {&full, &bare}) PlayOwn(4242, *w, 150, 99, p, 1500, &x);
    std::printf("My build: 960 runs of 120 rooms and 8 of 1500, no door without something for him\n");
}
static void Say(const Orders& o) {
    static const char* const op[] = {"", "get", "better", "gone"};
    for (int i = 0; i < o.n; ++i) { const Item& t = o.o[i].item; if (t.kind == kItSupply || t.kind == kItStat) std::printf("      %s: %s +%d\n", op[o.o[i].op], t.name, t.amount); else std::printf("      %s: %s%s%s\n", op[o.o[i].op], t.name, t.text[0] ? " - " : "", t.text); }
}
static void Example(int code, int cls, int maxRooms) {
    Run r; Orders o; Body b; Dice d(code, 0, 900);
    RunStart(r, code, cls, 0, 0, o);
    std::printf("RUN %05d  %s: %s\n  %s: %s\n  %s and %s. It begins in %s.\n", code, ClassAt(cls).name, ClassAt(cls).what, ClassAt(cls).passive, ClassAt(cls).text, r.weapon[0].name, r.weapon[1].name, ArenaAt(ArenaOf(code, 0, kMapsAll)).name);
    while (r.room < maxRooms) {
        const Place p = PlaceOf(r.room);
        if (!p.step) { const BossPlan q = BossOf(code, p.loop); std::printf("\nLOOP %d. At its end: %s. %s\n", p.loop + 1, BossAt(q.boss).name, RuleText(q.rule)); }
        std::printf("  Room %d (level %d, damage %d%%, speed %d%%), health %.0f, elixirs %d\n", r.room + 1, r.door[0].room.hard.level, r.door[0].room.hard.dmgPct, r.door[0].room.hard.speedPct, b.hp, b.elixir);
        const int take = Pick(r, kBuilder, d);
        for (int i = 0; i < kDoors; ++i) {
            char t[64], what[256]; RoomTitle(r.door[i].room, t, sizeof t);
            std::printf("   %c %s, %d %s%s%s\n", i == take ? '>' : ' ', t, RoomFoes(r.door[i].room), RoomFoes(r.door[i].room) == 1 ? "enemy" : "enemies", (RoomText(r.door[i].room, what, sizeof what), ". "), what);
            for (int k = 0; k < r.door[i].nRewards; ++k) { const Offer& f = r.door[i].reward[k]; std::printf("        %s %s: %s", f.op == kOpRaise ? "better" : "new", f.item.name, f.item.text); if (f.item.kind == kItStat) std::printf("+%d", f.item.amount); if (f.partner >= 0) std::printf(" [goes with %s]", PartnerName(r, f.partner)); if (f.makes >= 0) std::printf(" [makes %s]", DefAt(f.makes).name); std::printf("\n"); }
        }
        RunEnter(r, take);
        for (int g = 0; g < r.now.nGroups; ++g) { const Group& q = r.now.group[g]; std::printf("      %s:", q.when == kAtStart ? "first" : q.when == kWhenFew ? "then" : "at half health"); for (int i = 0; i < q.n; ++i) std::printf(" %s (%.1f m)", FoeAt(q.s[i].foe).name, q.s[i].dist / 100); std::printf("\n"); }
        if (!Fight(r, b, 1.0, d)) { std::printf("      YOU DIED in room %d, loop %d, bosses beaten: %d.\n", r.room + 1, p.loop + 1, r.bosses); return; }
        RunClear(r, o); Supplies(o, b); Say(o);
        const Item drop = r.drop, worn = drop.kind == kItWeapon ? Arm(r, ArmOf(drop)) : r.armour[drop.slot];
        const bool yes = drop.level + (drop.fx && !worn.fx ? 6 : 0) > worn.level + (drop.kind == kItWeapon && drop.weapon != worn.weapon ? 8 : 0);
        std::printf("      drop: %s (level %d) %s | %s: %s (level %d) -> %s\n", drop.name, drop.level, drop.text, drop.kind == kItWeapon && !worn.kind ? "into the second place" : GearRows(r) == 3 ? "both places full, first" : "worn", worn.name, worn.level, yes ? "Take" : "Keep");
        RunGear(r, yes, o); if (yes) Say(o);
    }
}
// The table the difficulty is tuned with. Without the checks: also for the rooms before rl_hard_calc.h
static int Median(std::vector<int>& v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }
static void Tiers() {
    static const char* const name[4] = {"Default", "Veteran", "Demon", "Nightmare"};
    std::printf("\ndifficulty  skill  damage room 1 / act 2 / act 3 / act 5  at once  room 1 won: Samurai Ninja Onmyo Mage  clears act 1 / 2 / 3  ends in room (tenth / middle / best tenth), act\n");
    int mid[4][3] = {};
    for (g_tier = 0; g_tier < 4; ++g_tier) for (int s = 0; s < 3; ++s) {
        const double skill = s == 0 ? 1.0 : s == 1 ? 2.0 : 3.0; std::vector<int> v; int won[3] = {}, clears[3] = {};
        if (s == 1) { std::fill(&g_sec[0][0], &g_sec[0][0] + 6, 0.0); std::fill(&g_secN[0][0], &g_secN[0][0] + 6, 0); }
        for (int i = 0; i < 3000; ++i) { const Ended e = Play(1 + (i * 31 + 7) % kCodeMax, i % 3, i / 3 % 3, i / 9 % 3, kBuilder, skill, 1000, true, nullptr); v.push_back(e.rooms); won[i % 3] += e.rooms >= 1; for (int k = 0; k < 3; ++k) clears[k] += e.rooms >= LoopStart(k + 1); }
        const int m = mid[g_tier][s] = Median(v); int dmg[4]; for (int k = 0; k < 4; ++k) dmg[k] = HitPct(HardOf(LoopStart(k == 3 ? 4 : k), kLevelCap));
        std::printf("%-10s  %.1f    %4d %4d %4d %4d %%     %d / %d      %3d %3d %3d %%      %3d %3d %3d %%      %2d / %2d / %2d, act %d\n", name[g_tier], skill, dmg[0], dmg[1], dmg[2], dmg[3], AtOnce(HardOf(0, 0)), AtOnce(HardOf(LoopStart(2), 0)), won[0] / 10, won[1] / 10, won[2] / 10, clears[0] / 30, clears[1] / 30, clears[2] / 30, v[300], m, v[2700], PlaceOf(m).loop + 1);
        if (s == 1) { std::printf("            a room takes %.0f / %.0f / %.0f s, a boss %.0f / %.0f / %.0f s (act 1 / 2 / 3)\n", g_sec[0][0] / std::max(1, g_secN[0][0]), g_sec[1][0] / std::max(1, g_secN[1][0]), g_sec[2][0] / std::max(1, g_secN[2][0]), g_sec[0][1] / std::max(1, g_secN[0][1]), g_sec[1][1] / std::max(1, g_secN[1][1]), g_sec[2][1] / std::max(1, g_secN[2][1])); }
#ifndef RL_SIM_OLD
        if (s) CHECK(won[0] >= 900 && won[1] >= 900 && won[2] >= 900);  // a clean start must stay possible for everybody
        if (g_tier) CHECK(m <= mid[g_tier - 1][s]);
#endif
    }
#ifndef RL_SIM_OLD
    CHECK(PlaceOf(mid[0][1]).loop >= 1 && PlaceOf(mid[0][1]).loop <= 3);  // a good player on Default usually dies in act 2 to 4
#endif
    g_tier = 0;
}
static void Upgrades(int count, double skill) {
    static const char* const name[4] = {"Default", "Veteran", "Demon", "Nightmare"};
    const rl_sim::MetaFight f = {RoomHealth, Crowd, HitPct, SpeedPct, HitTop};
    std::printf("\nupgrades, %d runs each, skill %.0f, rooms middle / best tenth: none -> everything bought (a second accessory or a soul core, whichever goes deeper)\n", count, skill);
    double worst = 0;
    for (g_tier = 0; g_tier < 4; ++g_tier) for (int g = 0; g < rl_sim::kGoals; ++g) {
        double q[3][2];
        for (int k = 0; k < 3; ++k) {
            MetaBonus m; if (k) { Meta full; for (int u = 0; u < kMetaCount; ++u) full.rank[u] = MetaAt(u).steps; m = MetaBonusOf(full, true, k - 1); }
            std::vector<int> v; for (int i = 0; i < count; ++i) v.push_back(rl_sim::MetaPlay(g, i, skill, m, f));
            q[k][0] = rl_sim::MetaPart(v, .5); q[k][1] = rl_sim::MetaPart(v, .9);
        }
        double up[2], top[2]; for (int j = 0; j < 2; ++j) { top[j] = std::max(q[1][j], q[2][j]); up[j] = (top[j] / q[0][j] - 1) * 100; worst = std::max(worst, up[j]); }
        std::printf("  %-10s %-26s %5.1f -> %5.1f (%+4.0f %%)   %5.1f -> %5.1f (%+4.0f %%)\n", name[g_tier], rl_sim::kGoalName[g], q[0][0], top[0], up[0], q[0][1], top[1], up[1]);
    }
    g_tier = 0; std::printf("  the most: %+.1f %%\n", worst);
}
// The start and the first four doors taken at random, the rest with a plan: which of them brings how much (a card of one weapon: beside the runs with that weapon). Nothing may be the only right answer, nothing worthless
static void Early(int count) {
    struct Sum { double rooms = 0; long long n = 0, act = 0; } sum, power[kPowers], deal[kDeals + 1], with[kWeapons]; std::vector<Sum> pick(kOffBig + kBigEnd);
    for (int s = 0; s < 2; ++s) for (int i = 0; i < count; ++i) {
        EarlyTook t; const Ended e = Play(1 + (i * 37 + s * 11) % kCodeMax, i % 3, i / 3 % 3, i / 9 % 3, kBuilder, s ? 2.0 : 1.0, 1000, true, nullptr, &t); const double v = std::min(e.rooms, 40);
        const auto add = [&](Sum& x) { x.rooms += v; ++x.n; x.act += e.rooms >= kShort; }; add(sum); add(power[t.power]); add(with[StartWeapon(i % 3, 0, i / 3 % 3)]); add(with[StartWeapon(i % 3, 1, i / 9 % 3)]); for (int k = 0; k < t.n; ++k) { add(pick[t.pick[k]]); add(deal[t.deal[k] + 1]); }
    }
    const double mid = sum.rooms / sum.n; const auto say = [&](const char* name, const Sum& x, double of) { std::printf("  %-34s %6lld runs, %5.1f rooms (%+4.0f %%), act 1 won %3.0f %%\n", name, x.n, x.rooms / x.n, (x.rooms / x.n / of - 1) * 100, 100.0 * x.act / x.n); };
    std::printf("\nthe start, %lld runs with random choices up to room %d: %.1f rooms, act 1 won %.0f %%\n", sum.n, kEarlyRooms, mid, 100.0 * sum.act / sum.n);
    for (int i = 0; i < kPowers; ++i) { say(PowerAt(i).name, power[i], mid); const double by = power[i].rooms / power[i].n / mid; CHECK(by > .80 && by < 1.25); }
    std::printf(" the doors\n"); static const char* const door[kDeals + 1] = {"elite or small boss", "none", "fewer enemies", "2 elixirs", "gear + 6 levels", "two rewards"}; for (int i = 0; i <= kDeals; ++i) if (deal[i].n) say(door[i], deal[i], mid);
    std::printf(" the first reward behind them\n");
    std::vector<int> order; for (int i = 0; i < (int)pick.size(); ++i) if (pick[(size_t)i].n > 150) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return pick[(size_t)a].rooms / pick[(size_t)a].n > pick[(size_t)b].rooms / pick[(size_t)b].n; });
    for (int i : order) { char n[64]; const int b = i - kOffBig; std::snprintf(n, sizeof n, "%s", i < kDefs ? DefAt(i).name : b < 0 ? "?" : b < 4 ? "worn weapon +10" : b == 4 ? "all armour +8" : b == kBigKi ? "Ki" : b == kBigElixir ? "4 elixirs" : b == kBigPower ? "power stronger" : "second weapon"); const int w = i < kDefs && DefAt(i).kind == kItCard ? DefAt(i).weapon : -1; say(n, pick[(size_t)i], w >= 0 && with[w].n ? with[w].rooms / with[w].n : mid); }  // a card of one weapon: beside the runs with that weapon
}
int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "early") { Early(argc > 2 ? atoi(argv[2]) : 20000); return fails != 0; }
    if (argc > 1 && std::string(argv[1]) == "upgrades") { Upgrades(argc > 2 ? atoi(argv[2]) : 4000, argc > 3 ? atof(argv[3]) : 2.0); return fails != 0; }
    if (argc > 1 && std::string(argv[1]) == "builds") { rl_sim::RunBuildVarietyReport(RoomHealth, Crowd, HitPct, SpeedPct, HitTop, 1000); return 0; }
    if (argc > 1 && std::string(argv[1]) == "tiers") { Tiers(); return fails != 0; }
    if (argc > 1 && std::string(argv[1]) == "example") { Example(4711, kShinobi, 400); return 0; }
    // 1. no fights: every door of long runs, all classes, weapons and players. And the same again from the code
    int n = 0;
    for (int code = 1; code <= 20; ++code) for (int c = 0; c < kClasses; ++c) for (int w = 0; w < 9; ++w) for (int p = 0; p < kPlayers; ++p) {
        uint32_t x = 0, y = 0; Play(code * 1601, c, w / 3, w % 3, p, 1, 120, false, &x); ++n;
        if (w == code % 9) { Play(code * 1601, c, w / 3, w % 3, p, 1, 120, false, &y); CHECK(x == y); }
    }
    for (int p = 0; p < kPlayers; ++p) Play(99999, p % kClasses, 0, 0, p, 1, 1800, false, nullptr);  // about 300 loops: nothing runs dry, nothing overflows
    std::printf("%d runs of 120 rooms and 4 of 1800: %lld choices\n", n, sets);
    std::printf("  offers seen again in the very next choice: %.2f %%, a whole choice repeated: %lld\n", 100.0 * back / offers, sameSet);
    std::printf("  runs without a partner behind a door by room 4: %d of %d\n", latePartner, runs);
    { long long upTo = 0; std::printf("  second weapons taken %lld, finds with both places full %lld; second ones in room:", intoSecond, asked); for (int i = 0; i < 12; ++i) std::printf(" %d", secondAt[i]); for (int i = 0; i < 2; ++i) upTo += secondAt[i];  /* never before a boss fell; the smaller one of the first act may be the third room */ std::printf("\n"); CHECK(intoSecond > 1000 && asked > 1000 && !upTo);
      const double all1 = 100.0 * asked / sets, full1 = 100.0 * fullAsked / fullRooms; std::printf("  \"You already carry two\": %.1f %% of all rooms, %.1f %% of those with four weapons\n", all1, full1); CHECK(all1 > 10 && all1 < 15 && full1 < 15); }
    CHECK(!latePartner); CHECK(back * 200 < offers * 25); CHECK(sameSet == 0);
    std::printf("  improvements among the offers, by loop:"); for (int i : {0, 1, 2, 4, 6, 9, 14, 18}) std::printf("  %d: %.0f%%", i + 1, 100.0 * grown[i] / std::max(1ll, all[i])); std::printf("\n");
    OwnRuns();
    // 2. the difficulty of the rooms themselves
    std::printf("\nloop  level  health%%  damage%%  speed%%  at once  enemies/room  health/room  boss health\n");
    double before = 0;
    for (int loop : {0, 1, 2, 3, 4, 6, 9, 14, 29, 99}) {
        double foes = 0, hp = 0, boss = 0; int k = 0, bk = 0;
        for (int code = 1; code <= 200; ++code) for (int r = LoopStart(loop); r < LoopStart(loop + 1); ++r) { const Room m = MakeRoom(code, r, code % 3, 0); if (m.type == kBoss) { boss += RoomHealth(m); ++bk; } else { foes += RoomFoes(m); hp += RoomHealth(m); ++k; } }
        const Hard h = HardOf(LoopStart(loop), 0);
        std::printf("%4d  %5d  %7d  %7d  %6d  %7d  %12.1f  %11.0f  %11.0f\n", loop + 1, h.level, h.hpPct, h.dmgPct, h.speedPct, h.alive, foes / k, hp / k, boss / bk);
        CHECK(hp / k * h.dmgPct > before); before = hp / k * h.dmgPct;
    }
    // 3. where runs end in the rough model
    std::printf("\nrough model, 3000 runs a line (not a measurement of the game)\n skill  doors       rooms: worst tenth / middle / best tenth  reach the 1st boss  beat it\n");
    int middle[3][kPlayers] = {};
    for (int s = 0; s < 3; ++s) for (int p = 0; p < kPlayers; ++p) {
        std::vector<int> v; int reach = 0, beat = 0;
        for (int i = 0; i < 3000; ++i) { const Ended e = Play(1 + (i * 31 + 7) % kCodeMax, i % 3, i / 3 % 3, i / 9 % 3, p, s == 0 ? 0.6 : s == 1 ? 1.0 : 2.0, 1000, true, nullptr); v.push_back(e.rooms); reach += e.rooms >= 4; beat += e.rooms >= 5; }
        std::sort(v.begin(), v.end()); middle[s][p] = v[1500];
        std::printf("  %.1f   %-10s  %5d / %d / %d  %28.0f %%  %5.0f %%\n", s == 0 ? 0.6 : s == 1 ? 1.0 : 2.0, kPlayerName[p], v[300], v[1500], v[2700], reach / 30.0, beat / 30.0);
        CHECK(v.back() < 1000);  // it ends for everybody
    }
    CHECK(middle[0][kBuilder] < middle[1][kBuilder] && middle[1][kBuilder] < middle[2][kBuilder] && middle[1][kBuilder] >= middle[1][kRandom]);
    Tiers();
    // 4. do builds differ? the strongest way after 15 rooms
    static const char* const way[] = {"arts", "tools", "talismans", "swap", "stay", "pulse", "risk", "heal", "clean", "cores", "spirit"};
    for (int c = 0; c < kClasses; ++c) {
        int cnt[11] = {}, most = 0;
        for (int i = 0; i < 1500; ++i) { const int w = Play(1 + i * 61, c, i % 3, i / 3 % 3, kBuilder, 1, 15, false, nullptr).way; for (int k = 0; k < 11; ++k) cnt[k] += w == 1 << k; }
        std::printf("%s after 15 rooms, strongest way he chose himself, besides Martial Arts:", ClassAt(c).name); for (int k = 0; k < 11; ++k) if (cnt[k]) std::printf(" %s %d%%", way[k], cnt[k] / 15); std::printf("\n");
        for (int k = 0; k < 11; ++k) most = std::max(most, cnt[k]);
        CHECK(most < 1500 * 7 / 10);  // no class has only one way
    }
    std::printf("\n"); Example(4711, kShinobi, 12);
    std::printf(fails ? "\n%d of %lld FAILED\n" : "\nrl_sim: ALL PASSED (%d %lld checks)\n", fails, checks);
    return fails != 0;
}
