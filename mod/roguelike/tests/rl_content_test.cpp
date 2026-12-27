// rl_content_test.cpp - Roguelike: the tables (classes, weapons, Martial Arts, cards, enemies) and the rules for rooms, doors and taking things.
// argv: the mod's folder (for rl_enemies.tsv). Long runs: rl_sim_test.cpp.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "../rl_run_calc.h"
#include "../../common/boss_rosters.h"
#include "../../common/run_cards_rooms_calc.h"
constexpr int kLevelCap = 120;  // rl_driver_calc.h
#include "../../common/move_names/an_names_gen.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;
static const char* SkillName(int id) { for (const AoSkillName& s : k_ao_skills) if (s.id == id) return s.name; return ""; }

static bool KnownBefore(int foe) { for (int i = 0; i < kFoes; ++i) if (foe >= kFoes && FoeAt(i).chr == FoeAt(foe).chr) return true; return false; }
static void Tables(const std::string& dir) {
    std::set<int> ids;
    CHECK(AO_WEAPONS_N == kWeapons);
    for (int w = 0; w < kWeapons; ++w) {
        for (int i = 0; i < kLooks; ++i) CHECK(WeaponAt(w, i).id && ids.insert(WeaponAt(w, i).id).second);
        for (int i = 0; i < kArtsEach; ++i) { const ArtRow& a = ArtAt(w, i); CHECK(!std::strcmp(SkillName(a.skill), a.name)); CHECK(ids.insert(0x10000 + a.skill).second); }
    }
    for (int s = 0; s < kArmourSets; ++s) for (int i = 0; i < kSlots; ++i) CHECK(ArmourAt(s).id[i] && ids.insert(ArmourAt(s).id[i]).second);
    std::set<std::string> keys, names;
    for (int i = kArtDefs; i < kDefs; ++i) {
        const Def d = DefAt(i);
        CHECK(names.insert(d.name).second && d.text[0] && std::strlen(d.text) <= 66 && std::strlen(d.key) < sizeof(Item::key));
        if (d.kind == kItCard) CHECK(d.key[0] && keys.insert(d.key).second && d.max >= 1 && !d.gameId);
        else if (d.kind == kItTrait) CHECK(d.key[0] && keys.insert(d.key).second && !d.gameId && (d.flags & kFlMine) && (!d.amount || TraitOfFx(d.amount)) && (d.amount || !std::strcmp(d.key, "t_arts")));
        else if (d.kind == kItSkill) CHECK(d.skillId && !d.gameId && ids.insert(0x10000 + d.skillId).second && d.max == 1 && !d.key[0]);
        else CHECK(d.gameId && ids.insert(d.gameId).second && d.amount > 0 && !d.key[0]);
        if (d.kind == kItTool) CHECK(!std::strcmp(SkillName(d.skillId), d.name));
        // every card that likes something can find it, and every weapon has a card of its own
        if (d.likes) { bool ok = false; for (int k = 0; k < kDefs; ++k) ok |= k != i && (DefAt(k).gives & d.likes); CHECK(ok); }
    }
    for (int w = 0; w < kWeapons; ++w) { int n = 0; for (int i = kArtDefs; i < kDefs; ++i) n += DefAt(i).weapon == w; CHECK(n == 1); }
    for (int i = 0; i < kPairs; ++i) CHECK(DefByKey(PairAt(i).a) >= 0 && DefByKey(PairAt(i).b) >= 0 && (DefAt(DefByKey(PairAt(i).to)).flags & kFlMerged));
    for (int c = 0; c < kClasses; ++c) {
        int sum = 0; for (int s = 0; s < kStats; ++s) sum += StartStat(c, s);
        CHECK(sum == 2 * kStatMain + (kStats - 2) * kStatOther);
        for (int k = 0; k < 2; ++k) for (int i = 0; i < kPicks; ++i) CHECK(StyleOf(ClassAt(c).pick[k][i]) == k);
        for (const char* t : ClassAt(c).tools) CHECK(!t[0] || DefByName(t) >= 0);
        CHECK(DefAt(DefByName(ClassAt(c).ranged)).kind == kItRanged && DefAt(DefByName(ClassAt(c).accessory)).kind == kItAccessory);
        for (int k = 0; k < 2; ++k) { uint32_t seen = 0; for (int i = 0; i < kStartPicks; ++i) { const int w = StartWeapon(c, k, i); CHECK(StyleOf(w) == k && (i >= kPicks || w == ClassAt(c).pick[k][i])); seen |= 1u << w; } CHECK(seen == 0xFFu << 8 * k); }
    }
    // the enemy file and the table are the same
    std::ifstream f(dir + "/rl_enemies.tsv"); CHECK(f.good());
    std::string line; int foe = 0, boss = 0; std::set<int> known; static const char* const role[] = {"rusher", "fighter", "ranged", "heavy"};
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#' || !line.compare(0, 4, "kind")) continue;
        std::vector<std::string> v; std::stringstream s(line); std::string x; while (std::getline(s, x, '\t')) v.push_back(x);
        CHECK(v.size() == 9); if (v.size() != 9) continue;
        CHECK(!v[8].empty());
        const int proof = v[7].compare(0, 4, "live") ? kFromTable : kSeenLive;
        if (v[0] == "boss" || v[0] == "out") CHECK(known.insert(std::atoi(v[1].c_str())).second);  // in or out, once
        if (v[0] == "out") continue;
        if (v[0] == "boss") { const BossRow& b = BossAt(boss++); static const char* const how[] = {"small", "easy", "middle", "hard"};
            CHECK(boss <= kBosses && (int)b.chr == std::atoi(v[1].c_str()) && v[3] == b.name && std::atoi(v[6].c_str()) == b.hp && proof == b.proof && v[4] == std::string(how[b.strength]) + (b.big ? " big" : "") && std::atoi(v[5].c_str()) == b.dlc); }
        else { while (foe >= kFoes && foe < kFoes + kAmbushKinds && KnownBefore(foe)) ++foe;  // a wave fight's kind that is one of the eight has no second row
            const Foe& e = FoeAt(foe++); CHECK(foe <= kFoes + kAmbushKinds && (int)e.chr == std::atoi(v[1].c_str()) && v[3] == e.name && v[4] == role[e.role] && std::atoi(v[5].c_str()) == e.threat && std::atoi(v[6].c_str()) == e.hp && proof == e.proof); }
    }
    while (foe < kFoes + kAmbushKinds && KnownBefore(foe)) ++foe;
    CHECK(foe == kFoes + kAmbushKinds && boss == kBosses);
    // every boss character of the arena table the summoning uses is in or left out with a reason, and no other
    std::ifstream t(dir + "/../Nioh3Training/Nioh3Training_arenas.tsv"); CHECK(t.good()); std::set<int> all;
    while (std::getline(t, line)) if (!line.empty() && line[0] != '#') { std::stringstream s(line); std::string x; for (int i = 0; i < 4; ++i) std::getline(s, x, '\t'); all.insert(std::atoi(x.c_str())); }
    CHECK(all.size() > 150 && all == known);
    int alone = 0; std::set<std::pair<int, int>> pairs;
    for (int i = 0; i < kBossPairs; ++i) {
        const BossPair& p = BossPairAt(i); CHECK(p.a < p.b && p.b < kBosses && pairs.insert({p.a, p.b}).second && !(BossAt(p.a).big && BossAt(p.b).big)); bool together = false;
        for (const FallbackRoster& r : g_fallback_rosters) { int n = 0; for (unsigned k = 0; k < r.count; ++k) n += r.chr[k] == BossAt(p.a).chr || r.chr[k] == BossAt(p.b).chr; together = together || n == 2; }
        CHECK(together);
    }
    for (int i = 0; i < kBosses; ++i) { alone += MateOf(1, 0, i, 3) >= 0; for (int act : {0, 3, 9}) for (int w = 0; w < 4; ++w) { const int k = BossTake(i, act, w & 1, w > 1); CHECK(k >= kBossTakeMin && k <= kBossTakeMax); } }
    CHECK(!alone);
}
// Every class with every weapon, 3 x 8 x 8: the weapon and its three Martial Arts are handed out, a better one of them and its own card come up as rewards and as nothing for a
// weapon that is not carried, and the same code with the same choice is the same run.
static void EveryWeapon() {
    for (int d = kArtDefs; d < kDefs; ++d) if (DefAt(d).kind == kItCard) { const int k = n3run::PickIndex(DefAt(d).key); CHECK(k >= 0 && !std::strcmp(DefAt(d).name, n3run::PickAt(k).name)); }  // one name for a card in both ways to play
    for (int c = 0; c < kClasses; ++c) for (int a = 0; a < kStartPicks; ++a) for (int b = 0; b < kStartPicks; ++b) {
        const int w[2] = {StartWeapon(c, 0, a), StartWeapon(c, 1, b)}; bool art[2] = {}, card[2] = {};
        for (int code = 1; code < 60 && !(art[0] && art[1] && card[0] && card[1]); ++code) {
            Run r, q; Orders o, p; CHECK(RunStart(r, code, c, a, b, o) && RunStart(q, code, c, a, b, p) && o.n == p.n);
            for (int s = 0; s < 2; ++s) {
                int gave = 0, first = 0;
                for (int i = 0; i < o.n; ++i) { gave += o.o[i].op == kOpGive && o.o[i].item.kind == kItWeapon && o.o[i].item.gameId == WeaponAt(w[s], 0).id; first += o.o[i].op == kOpGive && o.o[i].item.kind == kItArt && o.o[i].item.skillId == ArtAt(w[s], 0).skill; }
                CHECK(gave == 1 && first == 1 && r.weapon[s].weapon == w[s] && r.rank[w[s] * kArtsEach] == 1 && Active(r, w[s] * kArtsEach));
            }
            for (int room = 0; room < 12; ++room) {
                for (int d = 0; d < kDoors; ++d) for (int k = 0; k < r.door[d].nRewards; ++k) {
                    const Offer &f = r.door[d].reward[k], &g = q.door[d].reward[k]; CHECK(f.id == g.id && f.op == g.op);
                    const int x = f.item.weapon; CHECK(x < 0 || Carries(r, x) || (BigIs(f.id) && f.item.kind == kItWeapon));
                    for (int s = 0; s < 2; ++s) { art[s] |= x == w[s] && f.item.kind == kItArt && f.op == kOpRaise; CHECK(x < 0 || f.item.kind != kItArt || f.op == kOpRaise); card[s] |= x == w[s] && f.item.kind == kItCard; }
                }
                RunEnter(r, room % 3); RunEnter(q, room % 3); RunClear(r, o); RunClear(q, p); RunGear(r, false, o); RunGear(q, false, p);
            }
        }
        CHECK(art[0] && art[1] && card[0] && card[1]);
        if (!(art[0] && art[1] && card[0] && card[1])) std::printf("  %s, %s, %s: %d %d %d %d\n", ClassAt(c).name, WeaponName(w[0]), WeaponName(w[1]), art[0], art[1], card[0], card[1]);
    }
}
// a wave fight: the table's groups at their places, never too many, whole sentences on the door
static void CheckFight(const Room& r) {
    const Ambush& a = AmbushAt(r.fight); int foes = 0; char t[256]; RoomText(r, t, sizeof t);
    CHECK(r.nGroups >= AmbushGroups(a) && r.nGroups <= kGroupsMax && IsDuel(a) == (r.type == kElite) && r.most == r.hard.alive && r.most <= kAliveWide && t[0] >= '0' && t[0] <= 'Z' && t[std::strlen(t) - 1] == '.' && std::strlen(t) < 200);
    if (r.type == kElite) CHECK(r.group[0].n == 1 && r.leader == r.group[0].s[0].foe && FoeAt(r.leader).threat >= 3 && (r.rule == kNoRule || (r.rule == kRisesAgain && std::strstr(t, "rises"))));
    for (int g = 0; g < r.nGroups; ++g) {
        const Group& q = r.group[g]; foes += q.n; const bool his = g < AmbushGroups(a);
        CHECK(q.n >= (his ? AmbushCount(a, g) : 1) && q.n <= r.most && q.when == (g ? kWhenTrig : kAtStart) && (!g || (his ? q.trig.trig == a.trig[g - 1].trig : q.trig.trig == kTrigHalf && q.n <= kWaveMost)));
        for (int i = 0; i < q.n; ++i) {
            const Spawn& s = q.s[i]; CHECK(s.chr == FoeAt(s.foe).chr && (s.dist == 0 || (s.dist >= (his ? 500 : 200) && s.dist <= kFightFar)) && std::fabs(s.angle) <= 180);
            for (int k = 0; k < i && s.dist; ++k) { const float u = s.angle * 0.0174533f, v = q.s[k].angle * 0.0174533f, x = s.dist * std::sin(u) - q.s[k].dist * std::sin(v), z = s.dist * std::cos(u) - q.s[k].dist * std::cos(v); CHECK(x * x + z * z > 130 * 130); }
        }
    }
    CHECK(foes == AmbushCount(a, -1) + r.extra && foes == RoomFoes(r) && foes <= kFoesMost && (r.type == kElite || foes >= r.hard.foes));
    uint32_t c[20]; const int n = RoomKinds(r, 0, c, 0, 20); CHECK(n >= 1 && n <= kRoomKindsMost && c[0] == r.group[0].s[0].chr);
}
static bool SameRoom(const Room& a, const Room& b) {
    if (a.type != b.type || a.fight != b.fight || a.rule != b.rule || a.leader != b.leader || a.flavour != b.flavour || a.extra != b.extra || a.nGroups != b.nGroups) return false;
    for (int g = 0; g < a.nGroups; ++g) { if (a.group[g].n != b.group[g].n || a.group[g].when != b.group[g].when) return false;
        for (int i = 0; i < a.group[g].n; ++i) if (a.group[g].s[i].chr != b.group[g].s[i].chr || a.group[g].s[i].dist != b.group[g].s[i].dist || a.group[g].s[i].angle != b.group[g].s[i].angle) return false; }
    return true;
}
static void Fights() {
    std::set<int> used, leaders; int rooms[3] = {}, fights[3] = {}, rises = 0, elites = 0, risers = 0;
    for (int code = 1; code <= 400; ++code) for (int room = 0; room < 60; ++room) {
        const Place p = PlaceOf(room); if (TypeOf(code, room) == kBoss) continue;
        const int band = p.loop > 1 ? 2 : p.loop; std::set<int> here;
        for (int door = 0; door < 3; ++door) {
            const Room r = MakeRoom(code, room, door, 0); if (r.mid) continue; CHECK(SameRoom(r, MakeRoom(code, room, door, 0)));  // the same code is the same room
            ++rooms[band]; fights[band] += r.fight >= 0;
            if (r.fight >= 0) { CHECK(here.insert(r.fight).second); used.insert(r.fight); if (!p.loop) CHECK(AmbushThreat(AmbushAt(r.fight)) <= kFightThreat1 + kFightThreatStep * p.step); if (r.type == kNormal) CHECK(FightSuits(AmbushAt(r.fight), r.flavour)); }
            if (r.type == kElite) { ++elites; leaders.insert(r.leader); risers += r.rule == kRisesAgain; }
            const Room old = MakeRoom(code, room, door, 0, kFirstLevel, Can{false, false});  // a game without the expansion, an older Combat tool
            CHECK(old.rule != kRisesAgain); for (int g = 0; g < old.nGroups; ++g) for (int i = 0; i < old.group[g].n; ++i) { const int k = old.group[g].s[i].foe; CHECK(k < kFoes || !AmbushKindAt(k - kFoes).dlc); }
        }
        rises += here.empty() ? 0 : 1;
    }
    for (int code = 1; code <= 300; ++code) for (int loop = 1; loop < 6; ++loop) { std::set<int> seen; for (int room = LoopStart(loop); room < LoopStart(loop + 1); ++room) { std::set<int> now; for (int door = 0; door < 3; ++door) { const Room r = MakeRoom(code, room, door, 0); if (r.fight >= 0) now.insert(r.fight); } for (int f : now) CHECK(seen.insert(f).second); } }
    CHECK(used.size() == (size_t)kAmbushes && leaders.size() > 15 && risers > 100);
    std::printf("  wave fights behind %d %% / %d %% / %d %% of the doors (loop 1 / 2 / later), %d of 48 seen; %d kinds lead elite rooms, %d %% of those rise again\n", 100 * fights[0] / rooms[0], 100 * fights[1] / rooms[1], 100 * fights[2] / rooms[2], (int)used.size(), (int)leaders.size(), 100 * risers / elites);
    CHECK(fights[0] * 100 > rooms[0] * 15 && fights[1] * 100 > rooms[1] * 45 && fights[2] * 100 > rooms[2] * 45);
}
static void CheckRoom(const Room& r) {
    if (r.fight >= 0) { CheckFight(r); return; }
    CHECK(r.nGroups <= kGroupsMax && (r.type == kBoss || r.nGroups >= 1));
    for (int g = 0; g < r.nGroups; ++g) {
        const Group& q = r.group[g];
        CHECK(q.n >= 1 && q.n <= kAliveMax && (r.type == kBoss || (g == 0) == (q.when == kAtStart)));
        if (r.type == kNormal) CHECK(q.n >= 2 && q.n <= (g ? kWaveMost : kWaveFirst) && q.n <= r.hard.alive && (!g || (q.when == kWhenTrig && q.trig.trig == kTrigHalf)));
        if (q.when == kLeaderHalf) CHECK(q.n + (r.type == kBoss ? 1 : r.group[0].n) <= kAliveMax);
        int ranged = 0;
        for (int i = 0; i < q.n; ++i) {
            const Spawn& a = q.s[i];
            ranged += FoeAt(a.foe).role == kRanged;
            CHECK(a.chr == FoeAt(a.foe).chr && a.chr != 2427u && a.wake && a.dist >= 200 && a.dist <= 400 && std::fabs(a.angle) <= 180);
            for (int k = 0; k < i; ++k) {
                const float u = a.angle * 0.0174533f, v = q.s[k].angle * 0.0174533f, x = a.dist * std::sin(u) - q.s[k].dist * std::sin(v), z = a.dist * std::cos(u) - q.s[k].dist * std::cos(v);
                CHECK(x * x + z * z > 130 * 130);  // nobody inside another
            }
        }
        CHECK(ranged <= (r.flavour == kShooters ? 3 : 2) || r.type != kNormal);
    }
    if (r.type == kNormal) CHECK(RoomFoes(r) == r.hard.foes);
    if (r.type == kElite) CHECK(RoomFoes(r) >= FoesIn(PlaceOf(r.room).loop, PlaceOf(r.room).step, true));
    if (r.type == kBoss && !r.mid && r.mate < 0) CHECK(RoomFoes(r) > kBossHelp && r.group[r.nGroups - 1].when == kLeaderHalf);
    char t[64]; RoomCount(r, t, sizeof t); CHECK(std::atoi(t) == RoomFoes(r) && std::strlen(t) < 40);
}
// Enough kinds in a room, another theme and other kinds than before, and near, far and yokai or strong ones together. Along whole runs, for the rooms follow from what was there
static void Variety() {
    long long kinds[6] = {}, rooms[6] = {}, again[2] = {}, all = 0; int least[6] = {99, 99, 99, 99, 99, 99}, open = 0, openAll = 0; std::set<int> used, usedAct1; long long n8[4] = {}; int most8[4] = {}, least8[4] = {99, 99, 99, 99};
    Looks lastOpen;
    for (int code = 1; code <= 3000; ++code) for (int way = 0; way < (code <= 300 ? 3 : 1); ++way) {
        Seen seen;
        for (int room = 0; room < 21; ++room) {
            Room d[3]; for (int k = 0; k < 3; ++k) d[k] = MakeRoom(code, room, k, 0, kFirstLevel, Can{}, seen);
            for (int k = 0; k < 3; ++k) {
                const Room& r = d[k]; if (r.type == kBoss) continue;
                const Looks l = LooksOf(r); const int want = KindsWanted(room); int melee = 0, ranged = 0, human = 0, yokai = 0, strong = 0; uint32_t c[40];
                for (int g = 0; g < r.nGroups; ++g) for (int i = 0; i < r.group[g].n; ++i) { const int f = r.group[g].s[i].foe; const Foe& x = FoeAt(f); (x.role == kRanged ? ranged : melee) += 1; (IsHuman(f) ? human : yokai) += 1; strong += x.threat >= 3; used.insert(LookOf(f)); if (room < 5) usedAct1.insert(LookOf(f)); if (room < kWarmRooms) CHECK(x.hp <= 1900 && x.threat <= 2); }
                CHECK(l.n >= (want < 4 ? want : 4) && RoomKinds(r, 0, c, 0, 40) <= kRoomKindsMost && ranged && melee && r.flavour != seen.theme);
                if (l.n < want) { static int say = 0; if (say++ < 8) { char t[200]; KindNames(r, -1, t, 200); std::printf("  room %d type %d fight %d theme %d foes %d: %s\n", room, r.type, r.fight, r.flavour, RoomFoes(r), t); } }
                CHECK((r.type == kElite) || ((r.flavour != kHumans || !yokai) && (r.flavour != kYokai || !human)));
                if (r.type == kNormal && r.flavour == kBrutes) CHECK(strong);
                if (room < 5) { ++rooms[room]; kinds[room] += l.n; least[room] = std::min(least[room], l.n); } else { ++rooms[5]; kinds[5] += l.n; least[5] = std::min(least[5], l.n); }
                for (int a = 0; a < 2; ++a) for (int i = 0; i < l.n; ++i) again[a] += seen.room[a].Has(l.at[i]);
                all += room > 1 ? l.n : 0;
                if (room < 4 && r.type == kNormal) { n8[room] += RoomFoes(r) * 1000; ++most8[room]; least8[room] = std::min(least8[room], RoomFoes(r)); }
            }
            if (!room && !way) { const Looks l = LooksOf(d[0]); for (int i = 0; i < l.n; ++i) open += lastOpen.Has(l.at[i]); openAll += l.n; lastOpen = l; }
            SeeRoom(seen, d[way]);
        }
    }
    std::printf("  kinds in a room (middle, least): room 1 %.1f, %d; room 2 %.1f, %d; room 3 %.1f, %d; room 4 %.1f, %d; later %.1f, %d\n", 1.0 * kinds[0] / rooms[0], least[0], 1.0 * kinds[1] / rooms[1], least[1], 1.0 * kinds[2] / rooms[2], least[2], 1.0 * kinds[3] / rooms[3], least[3], 1.0 * kinds[5] / rooms[5], least[5]);
    std::printf("  enemies in rooms 1 to 4 (middle, least):"); for (int i = 0; i < 4; ++i) std::printf(" %.1f, %d;", n8[i] / 1000.0 / most8[i], least8[i]); std::printf("\n");
    std::printf("  a kind that was there in the last room: %.1f %%, in the one before: %.1f %%; %d kinds seen, %d of them in act 1; the next run opens with one of the last run's kinds: %.1f %%\n", 100.0 * again[0] / all, 100.0 * again[1] / all, (int)used.size(), (int)usedAct1.size(), 100.0 * open / openAll);
    CHECK(again[0] * 100 < all * 12 && again[1] * 100 < all * 25 && usedAct1.size() >= 35 && used.size() >= 55);
}
// The first four rooms: every offer is felt in the next fight, two of three fit him, the third opens another way; no small step, nothing that pays off late or needs what he has not
static void Early() {
    long long sets = 0, fit = 0; std::set<int> ids; std::set<std::string> first; int again = 0;
    for (int code = 1; code <= 900; ++code) for (int cls = 0; cls < kClasses; ++cls) {
        Run r; Orders o; const int power = PowerOf(code, code % 3); CHECK(RunStart(r, code, cls, code % 3, code / 3 % 3, o, 0, 0, MetaBonus{}, power) && r.power == power && r.powerRank == 1 && r.kiPct == kKiStart);
        while (r.room < kEarlyRooms) {
            const int before = KiNow(r); int fits = 0, n = 0;
            for (const Door& d : r.door) for (int k = 0; k < d.nRewards; ++k) {
                const Offer& f = d.reward[k]; ++n; ids.insert(f.id); CHECK(f.item.text[0] && std::strlen(f.item.text) < 96);
                CHECK(BigIs(f.id) || (f.id >= kArtDefs && f.id < kDefs && !r.rank[f.id] && (DefAt(f.id).kind == kItCore || EarlyText(f.id)[0])));
                if (f.id == kOffBig + kBigKi) { char t[60]; std::snprintf(t, sizeof t, "%d -> %d.", before, before + kKiStep); CHECK(std::strstr(f.item.text, t)); }
                if (f.id < kDefs) for (const char* late : {"snowball", "married", "bloodfeast", "twofaces"}) CHECK(std::strcmp(DefAt(f.id).key, late));
                fits += BigIs(f.id) ? f.id - kOffBig < kBigElixir || f.id - kOffBig == kBigPower : EarlyFits(r, f.id);
            }
            CHECK(fits * 3 >= n * 2 - 1 && fits >= 2); ++sets; fit += fits * 100 / n;
            const int go = (code + r.room) % 3; const Offer took = r.door[go].reward[0]; const Item arm = took.id >= kOffBig && took.id < kOffBig + kBigArmour ? Arm(r, took.id - kOffBig) : Item{}; const int kit = r.kiPct, lift = r.armour[4].level;
            if (!r.room && code < 300) again += !first.insert(std::to_string(cls) + " " + std::to_string(r.door[0].reward[0].id) + " " + std::to_string(r.door[1].reward[0].id) + " " + std::to_string(r.door[2].reward[0].id)).second;
            CHECK(RunEnter(r, go) && RunClear(r, o));
            if (arm.kind) CHECK(Arm(r, took.id - kOffBig).level >= arm.level + kBigLevels);
            if (took.id == kOffBig + kBigArmour) CHECK(r.armour[4].level >= lift + kBigArmourLevels);
            if (took.id == kOffBig + kBigKi) CHECK(r.kiPct == kit + kKiStep);
            if (took.id == kOffBig + kBigPower) CHECK(r.powerRank == 2);
            if (took.id >= kOffBig + kBigSecond) CHECK(r.second[StyleOf(took.id - kOffBig - kBigSecond)].weapon == took.id - kOffBig - kBigSecond);
            if (took.id < kDefs && DefAt(took.id).kind == kItCore) { bool full = false; for (int i = 0; i < o.n; ++i) full = full || (o.o[i].item.kind == kItSupply && o.o[i].item.supply == kSupGauge && o.o[i].item.amount == 100); CHECK(full); }
            const Item worn = r.drop.kind == kItWeapon ? r.drop.place >= 0 && Arm(r, ArmOf(r.drop)).kind ? Arm(r, ArmOf(r.drop)) : r.weapon[StyleOf(r.drop.weapon)] : r.armour[r.drop.slot];
            CHECK(r.drop.fx && (r.drop.kind == kItWeapon || r.drop.level > worn.level));  // no find that is worth less than what he wears
            CHECK(RunGear(r, true, o));
        }
    }
    std::printf("  first four rooms: %lld choices, %lld %% of the offers fit him, %d different ones; the first choice of 900 runs came again %d times\n", sets, fit / sets, (int)ids.size(), again);
    CHECK(ids.size() > 60 && again < 60);
}
static void Powers() {
    std::set<int> three; char t[128];
    for (int code = 1; code <= 2000; ++code) { const int a = PowerOf(code, 0), b = PowerOf(code, 1), c = PowerOf(code, 2); CHECK(a != b && b != c && a != c); three.insert(1 << a | 1 << b | 1 << c); if (code % 40 == 0) { const int n = FreshCode((uint32_t)code * 977u, code); CHECK(n != code && n >= 1 && n <= kCodeMax && OpeningAlike(n, code) <= 9); } }
    CHECK(three.size() > 120);
    for (int p = 0; p < kPowers; ++p) for (int rank = 1; rank < 3; ++rank) {
        PowerText(p, rank, kKiStart, t, sizeof t); CHECK(t[0] && std::strlen(t) < 96 && !std::strchr(t, '(')); if (rank == 1) std::printf("  %s: %s\n", PowerAt(p).name, t);
        bool up = p == kPwKillHeal || PowerKi(p, rank) > 0 || PowerTaken(p, rank) < 100, down = p == kPwKillHeal || PowerKi(p, rank) < 0 || PowerTaken(p, rank) > 100;
        for (int m = 0; m < 128; ++m) { PowerHit h; h.art = m & 1; h.strong = m & 2; h.quick = m & 4; h.thrown = m & 8; h.first = m & 16; h.swapped = m & 32; h.foes = m & 64 ? 4 : 1; for (int hp : {30, 90}) { h.hpPct = hp; up = up || PowerDealt(p, rank, h) > 100; down = down || PowerDealt(p, rank, h) < 100; } }
        CHECK(up && down);  // a real gain and a real price
    }
    KiMost w; CHECK(KiMostStep(w, 1, 1000, 100) == 0 && KiMostStep(w, 1, 1000, 140) == 1400 && KiMostStep(w, 1, 1400, 140) == 0 && KiMostStep(w, 1, 1100, 140) == 1540 && KiMostStep(w, 1, 1540, 180) == 1980 && KiMostStep(w, 1, 1980, 100) == 1100 && KiMostStep(w, 1, 1100, 100) == 0);
    CHECK(KiMostStep(w, 2, 0, 140) == 0 && KiMostStep(w, 2, 500, 140) == 700 && KiMostStep(w, 3, 700, 140) == 0 && KiMostStep(w, 3, 700, 100) == 500);
}
static void Rooms() {
    int first[kBosses] = {}, at[3] = {}, twos = 0, midAt[5] = {}; std::set<int> used, small;
    for (int code = 1; code <= 3000; ++code) {
        int last = -1;
        ++first[BossOf(code, 0).boss];
        for (int loop = 0; loop < 14; ++loop) {
            const BossPlan b = BossOf(code, loop); CHECK(b.boss != last); last = b.boss; CHECK((b.rule == kNoRule) == (loop < 2 || b.mate >= 0)); used.insert(b.boss); twos += b.mate >= 0; CHECK(b.mate < 0 || (loop >= kTwoFrom && b.mate != b.boss));
            CHECK(BossAt(b.boss).strength == (loop < 2 ? kEasy : loop < 4 ? kMiddle : loop < 7 ? kHardest : BossAt(b.boss).strength) && BossAt(b.boss).strength > kSmall);
            const int s = LoopStart(loop), e = LoopStart(loop + 1);
            int elites = 0;
            for (int r = s; r < e; ++r) {
                CHECK(PlaceOf(r).loop == loop && PlaceOf(r).step == r - s && (TypeOf(code, r) == kBoss) == (r == e - 1));
                if (TypeOf(code, r) == kElite) { ++elites; CHECK(r > s && TypeOf(code, r - 1) == kNormal); if (!loop) ++at[r - s - 2]; }
                CHECK(BossSoon(r) == (r < e - 1 && r + 2 >= e - 1));
                if (code > 400) continue;
                Room d[3]; int mids = 0; for (int k = 0; k < 3; ++k) { d[k] = MakeRoom(code, r, k, 0); CheckRoom(d[k]); mids += d[k].mid; }
                CHECK(mids == (r - s == MidStep(code, loop)));
                if (mids) { const Room& m = d[MidDoor(code, r)]; CHECK(m.mid && m.type == kBoss && BossAt(m.leader).strength == kSmall && m.mate < 0 && !m.nGroups && r > 1 && !m.rule); small.insert(m.leader); ++midAt[r - s]; }
                if (d[0].type == kBoss && !mids) CHECK(d[0].leader == b.boss && d[2].leader == b.boss && d[1].rule == b.rule && d[2].mate == b.mate && d[0].bossDist >= 800 && d[0].bossDist <= 1200 && d[0].spare[0] != d[0].bossChr && d[0].spare[1] != d[0].spare[0]);
                if (d[0].type == kNormal && !mids) for (int k = 0; k < 3; ++k) { const Room &x = d[k], &y = d[(k + 1) % 3]; CHECK(x.flavour != y.flavour && x.deal != y.deal && (x.fight < 0 || x.fight != y.fight)); }
                if (d[0].type == kElite) for (int k = 0; k < 3; ++k) { const Room &x = d[k], &y = d[(k + 1) % 3]; CHECK(x.fight != y.fight || (x.fight < 0 && x.rule != y.rule)); }
                if (r < kWarmRooms) for (const Room& x : d) CHECK(x.type == kNormal && !x.rule && RoomFoes(x) == x.hard.foes && x.hard.pauseMs && x.hard.attackers == 2);
                if (r < kNoBigRooms) for (const Room& x : d) for (int g = 0; g < x.nGroups; ++g) for (int i = 0; i < x.group[g].n; ++i) CHECK(x.type == kElite || FoeAt(x.group[g].s[i].foe).role != kHeavy);
            }
            CHECK(elites == (loop ? 2 : 1) && (loop || TypeOf(code, 0) + TypeOf(code, 1) == 0));
        }
    }
    for (int i = 0; i < kBosses; ++i) CHECK(BossAt(i).strength == kEasy ? first[i] > 150 && first[i] < 330 : !first[i]);
    int strong = 0, little = 0; for (int i = 0; i < kBosses; ++i) { strong += BossAt(i).strength > kEasy; little += BossAt(i).strength == kSmall; }
    CHECK((int)used.size() == kBosses - little && (int)small.size() == little && midAt[2] > 500 && midAt[3] > 500 && midAt[4] > 500);
    for (int code = 1; code <= 200; ++code) for (uint32_t own = 0; own < 4; ++own) {  // nobody twice before all have been there, and nobody of a DLC he does not own
        std::set<int> acts, mids; int s = 0, l = 0; for (int i = 0; i < kBosses; ++i) if (BossOwned(i, own)) { s += BossAt(i).strength > kEasy; l += BossAt(i).strength == kSmall; }
        for (int act = 0; act < s + 2; ++act) CHECK(acts.insert(ActBoss(code, act, own)).second && BossOwned(ActBoss(code, act, own), own));
        for (int act = 0; act < l; ++act) CHECK(mids.insert(MidBoss(code, act, own)).second && BossOwned(MidBoss(code, act, own), own));
        for (int act = 1; act < 150; ++act) { CHECK(MidBoss(code, act, own) != MidBoss(code, act - 1, own) && ActBoss(code, act, own) != ActBoss(code, act - 1, own)); const int m = MateOf(code, act, ActBoss(code, act, own), own); CHECK(m < 0 || BossOwned(m, own)); }
        for (int i = 0; i < kBosses; ++i) if (BossOwned(i, own)) { const int a = SpareOf(i, 0, own), b = SpareOf(i, 1, own); CHECK(a != i && b != i && a != b && BossOwned(a, own) && BossOwned(b, own) && BossAt(a).strength == BossAt(i).strength); }
        if (!own) little = l, strong = s;
    }
    std::printf("  %d bosses at the end of an act and %d smaller ones (without a DLC %d and %d); two at once in %d %% of the acts from the third on\n", (int)used.size(), (int)small.size(), strong + 11, little, twos * 100 / (3000 * 12));
    CHECK(at[0] > 1350 && at[1] > 1350 && at[0] + at[1] == 3000);
    Hard was = HardOf(0, 0);
    for (int r = 1; r < 4000; ++r) {  // it never gets easier over a loop, with and without a level cap
        const Hard h = HardOf(r, 0), c = HardOf(r, 150);
        CHECK(h.level > was.level && c.level <= 150 && h.speedPct <= kSpeedMost && h.alive >= was.alive && h.alive <= kAliveWide && h.foes <= kFoesMost && h.budget >= h.foes && h.attackers >= was.attackers && h.attackers <= kAttackersMost && (h.dmgPct >= was.dmgPct || !PlaceOf(r).step) && (r < kWarmRooms) == (h.pauseMs > 0));
        const Hard n = HardOf(LoopStart(PlaceOf(r).loop + 1) + PlaceOf(r).step, 0); CHECK(n.dmgPct > h.dmgPct && n.hpPct > h.hpPct);
        for (int t = 1; t < kTierN; ++t) CHECK(AttackersOf(h, t) >= AttackersOf(h, t - 1) && kDmgTier[t] > kDmgTier[t - 1] && kDmgTierAct[t] > kDmgTierAct[t - 1]);
        was = h;
    }
    const Hard far = HardOf(2000000000, 150); CHECK(far.level == 150 && far.hpPct == 100000 && far.dmgPct == 100000);
}
static void MyBuild() {  // the player's own character: what he may be offered, and that nothing of his is ever ordered away
    char t[8]; CHECK(!std::strcmp(CodeText(kWarrior, 42, t), "00042") && !std::strcmp(CodeText(kMine, 12345, t), "M12345") && !std::strcmp(CodeText(kMine, 99999999, t), "M99999"));
    n3run::PickOwn o; o.known = 1; o.weapons = 1u << kAxe | 1u << kTonfa; o.arts = 5; o.ninjutsu = 0; o.talismans = 2; o.cores = 3;
    int stat[kStats]; for (int s = 0; s < kStats; ++s) stat[s] = 20 + s; Run r; Orders q;
    CHECK(!RunStart(r, 7, kMine, 0, 0, q) && !RunStartOwn(r, 0, o, 90, stat) && !RunStartOwn(r, 7, o, 0, stat) && RunStartOwn(r, 7, o, 90, stat, kLevelCap));
    CHECK(r.Mine() && r.door[0].room.hard.level == 90 + kOwnLevelPlus && r.phase == kPhDoors && !r.weapon[0].kind && !Pouch(r));
    for (int d = 0; d < kDefs; ++d) { const Def x = DefAt(d); if (x.kind != kItCard && x.kind != kItTrait) CHECK(!MayNew(r, d) && !MayRaise(r, d)); }
    CHECK(!MayNew(r, DefByKey("endlesspouch")) && MayNew(r, DefByKey("hungrycore")) && MayNew(r, DefByKey("t_arts")) && MayNew(r, DefByKey("bloodarts")));
    o.ninjutsu = 3; o.cores = 0; o.arts = 0; CHECK(RunStartOwn(r, 7, o, 900, stat, kLevelCap) && r.first == 900 && r.door[0].room.hard.level == 900 && HardOf(9, r.levelCap, r.first).level == 900 && HardOf(9, r.levelCap, r.first).hpPct > r.door[0].room.hard.hpPct);
    CHECK(MayNew(r, DefByKey("endlesspouch")) && !MayNew(r, DefByKey("hungrycore")) && !MayNew(r, DefByKey("t_arts")) && !MayNew(r, DefByKey("bloodarts")));
    Run c; CHECK(RunStart(c, 7, kWarrior, 0, 0, q) && !MayNew(c, DefByKey("hungrycore")) && !MayNew(c, DefByKey("t_ki")) && c.door[0].room.hard.level == kFirstLevel);  // a new character finds neither
    CHECK(MainStat(r, 0) == kStats - 1 && MainStat(r, 1) == kStats - 2 && LowStat(r) == kStats - 2);
    for (int d = kArtDefs; d < kDefs; ++d) if (DefAt(d).kind == kItTrait) for (int k = 1; k < 9; ++k) { char x[100]; TrainText(DefAt(d), k, x, sizeof x); CHECK(x[0] && std::strlen(x) < 70); if (DefAt(d).amount) CHECK(TrainValue(DefAt(d).amount, k + 1) > TrainValue(DefAt(d).amount, k)); }
}
static void FullArtsOfAll() {  // the list the kit teaches: every weapon, no art twice, the three a run can improve first, every level below an art of the same weapon
    for (int w = 0; w < kWeapons; ++w) {
        CHECK(kFullAt[w + 1] - kFullAt[w] >= 27);
        for (int i = 0; i < kArtsEach; ++i) { bool in = false; for (int k = 0; k < kArtsEach; ++k) in = in || kFull[kFullAt[w] + k].id == ArtAt(w, i).skill; CHECK(in); }
        uint8_t have[64] = {};
        for (int i = kFullAt[w]; i < kFullAt[w + 1]; ++i) {
            const FullArt& a = kFull[i]; const FullArt* const r = a.root ? FullArtOf(a.root) : nullptr;
            CHECK(!a.root || (r && !r->root && r - kFull >= kFullAt[w] && r - kFull < kFullAt[w + 1]));
            CHECK(a.dlc < 4 && a.next <= 7 && (!a.next || a.command));
            CHECK(!a.command || (w >= kNinjaSword ? a.pages == 8 : a.pages && a.pages < 8)); if (a.command && !(a.dlc & ~kFull[kFullAt[w]].dlc) && !a.root) have[a.command] |= a.pages;
        }
        for (int s = 0; s < (w >= kNinjaSword ? 1 : 3); ++s) { int n = 0; for (uint8_t h : have) n += h >> (w >= kNinjaSword ? 3 : s) & 1; CHECK(n >= 7); }  // so many inputs with an art in each stance
    }
    for (int i = 0; i < kFullArts; ++i) for (int k = 0; k < i; ++k) CHECK(kFull[i].id != kFull[k].id);
    for (uint16_t id : kFullRefused) CHECK(!FullArtOf(id));
    CHECK(ArtRoot(0xEF5C) == 0xAC88 && ArtRoot(0x60C7) == 0x60C7 && ArtRoot(1) == 1);
}
static Offer Off(const Run& r, int id) { return MakeOffer(r, id); }
static void Taking() {
    Run r; Orders o;
    CHECK(!RunStart(r, 0, 0, 0, 0, o) && !RunStart(r, 1, 3, 0, 0, o) && !RunStart(r, 1, 0, kStartPicks, 0, o) && !RunStart(r, 1, 0, 0, kStartPicks, o) && !RunEnter(r, 0));
    CHECK(RunStart(r, 7, kMage, 0, 0, o) && r.weapon[0].weapon == kSwitchglaive && r.weapon[1].weapon == kSplitstaff && o.n <= kOrdersMax && Pouch(r) == 3);
    int arts = 0; for (int i = 0; i < o.n; ++i) arts += o.o[i].item.kind == kItArt; CHECK(arts == 6);
    CHECK(!RunClear(r, o) && !RunGear(r, true, o) && !RunEnter(r, 3) && RunEnter(r, 1) && !RunEnter(r, 1) && !RunDoors(r) && RunClear(r, o) && !RunClear(r, o) && RunGear(r, false, o) && r.room == 1);
    // a new kind of weapon brings its three arts; the old ones rest, and wake up with the old weapon at the rank they had
    RunStart(r, 7, kWarrior, 0, 0, o); const int axe = kAxe * kArtsEach; o.n = 0; Take(r, Off(r, axe), o); CHECK(r.rank[axe] == 2 && o.n == 1 && o.o[0].op == kOpRaise && o.o[0].item.rank == 2);
    o.n = 0; WearWeapon(r, MakeWeapon(kSpear, 0, 20), o); CHECK(!Active(r, axe) && !MayRaise(r, axe) && !MayNew(r, axe + 1) && r.rank[kSpear * kArtsEach + 2] == 1 && o.o[0].op == kOpTake && o.o[1].op == kOpGive && o.n == 5);
    o.n = 0; WearWeapon(r, MakeWeapon(kAxe, 1, 20), o); CHECK(Active(r, axe) && o.n == 5 && o.o[2].op == kOpRaise && o.o[2].item.rank == 2);
    // the second place: both weapons count, each with its arts, its card and its trait; an upgrade stays where the weapon is
    {
        Run t; Orders q; RunStart(t, 7, kWarrior, 0, 0, q); const int ax = kAxe * kArtsEach, od = kOdachi * kArtsEach, sp = kSpear * kArtsEach;
        CHECK(GearRows(t) == 2 && !t.second[0].kind && !Carries(t, kOdachi)); q.n = 0; WearWeapon(t, MakeWeapon(kOdachi, 0, 20), q, 1);
        CHECK(q.n == 4 && q.o[0].op == kOpGive && q.o[0].item.place == 1 && q.o[0].item.mateId == t.weapon[0].gameId && Active(t, ax) && Active(t, od) && MayRaise(t, od + 1) && MayRaise(t, ax + 1) && !MayNew(t, sp));
        CHECK(Off(t, kOffReforge + 2).item.weapon == kOdachi && Off(t, kOffReforge + 2).item.place == 1); q.n = 0; Take(t, Off(t, kOffReforge + 2), q); CHECK(q.o[0].item.mateId == t.weapon[0].gameId && t.second[0].fx && t.second[0].rank == 2);
        CHECK(!std::strcmp(PartnerName(t, kTraitPartner + 2), "Odachi"));
        for (int go = 0; go < 3; ++go) {  // both full: the first goes, the second goes, or neither
            Run x = t; x.phase = kPhGear; x.bosses = 1; x.drop = MakeWeapon(kSpear, 0, 30); x.drop.place = -1; CHECK(GearRows(x) == 3 && RunGear(x, go < 2, q, go == 1));
            CHECK(Carries(x, kSpear) == (go < 2) && Carries(x, kAxe) == (go != 0) && Carries(x, kOdachi) == (go != 1) && Active(x, od) == (go != 1) && (go == 2 ? !q.n : q.o[1].item.place == go && q.o[1].item.mateId == Arm(t, go ? 0 : 2).gameId));
        }
        for (int code = 1; code < 400; ++code) for (int bosses = 0; bosses < 2; ++bosses) {  // nothing before the first boss, then sometimes; the rest of the find is the same
            Run x; RunStart(x, code, kWarrior, 0, 0, q); x.room = 6; const Item first = MakeDrop(x); x.bosses = bosses; const Item d = MakeDrop(x); static int there = 0, all = 0;
            CHECK(d.gameId == first.gameId && d.level == first.level && d.fx == first.fx && first.place == 0 && (bosses || !d.place));
            if (bosses && d.kind == kItWeapon && !Carries(x, d.weapon)) { ++all; there += d.place == 1; } if (code == 399 && bosses) CHECK(there * 100 > all * 35 && there * 100 < all * 65);
        }
    }
    // two cards become one
    const int a = DefByKey("twinsouls"), b = DefByKey("nevertwice"), w = DefByKey("whirlwind");
    o.n = 0; CHECK(Take(r, Off(r, a), o) == -1 && Off(r, b).makes == w && Take(r, Off(r, b), o) == w && !r.rank[a] && !r.rank[b] && r.rank[w] == 1 && !MayNew(r, a) && !MayNew(r, b));
    // one card holds the style; the pouch; what needs something
    Take(r, Off(r, DefByKey("restless")), o); CHECK(!MayNew(r, DefByKey("roninsvow")) && !MayNew(r, DefByKey("shadowsvow")));
    CHECK(!MayNew(r, DefByKey("endlesspouch"))); Take(r, Off(r, DefByName("Kunai")), o); CHECK(MayNew(r, DefByKey("endlesspouch")) && Off(r, DefByKey("endlesspouch")).partner == DefByName("Kunai"));
    for (const char* n : {"Shuriken", "Caltrops", "Fire Talisman", "Wind Talisman", "Water Talisman"}) { CHECK(MayNew(r, DefByName(n))); Take(r, Off(r, DefByName(n)), o); }
    CHECK(Pouch(r) == kPouch && !MayNew(r, DefByName("Groundfire")) && !MayRaise(r, DefByName("Kunai")) && MayRaise(r, DefByName("Fire Talisman")));
    // boss cards only with the boss close
    r.room = 0; CHECK(!MayNew(r, DefByKey("twofaces"))); r.room = 2; CHECK(MayNew(r, DefByKey("twofaces"))); r.room = 0;
    // improvements: rank 2 and 3 a rule, then growing
    CHECK(RankFxOf(kItArt, 1, 0).fx == kFxNone && RankFxOf(kItArt, 2, 0).fx == kFxArtFocus && RankFxOf(kItArt, 2, 0).value == 30 && RankFxOf(kItArt, 3, 1).fx == kFxArtGivesKi && RankFxOf(kItArt, 4, 2).fx == kFxArtKillGivesUse && RankFxOf(kItArt, 6, 0).value == 60 && RankFxOf(kItTalisman, 2, 1).value == 25);
    CHECK(ArtsTraining(1, 0).fx == kFxArtGivesKi && ArtsTraining(2, 1).fx == kFxArtKillGivesUse && ArtsTraining(4, 2).value == 30 && !ArtsTraining(1, 1).fx);
    for (int k : {(int)kItArt, (int)kItTalisman, (int)kItCore}) for (int n = 2; n < 12; ++n) { char t[100]; RankText(k, n, t, sizeof t); CHECK(t[0]); int same = 0; for (int q = 0; q < 3; ++q) same += RankFxOf(k, n, q).fx == RankFxOf(k, n - 1, q).fx && RankFxOf(k, n, q).value == RankFxOf(k, n - 1, q).value; CHECK(same < 3); }  // every step does something
    // gear, a stat at its end, a failed order, Death's Bargain
    const Offer f = Off(r, kOffReforge); CHECK(f.item.level > r.weapon[0].level && f.item.fx != kFxNone);
    r.stat[kHeart] = 94; CHECK(Off(r, kOffStat + kHeart).item.amount == 5); Take(r, Off(r, kOffStat + kHeart), o); CHECK(r.stat[kHeart] == 99);
    const int str = r.stat[kStrength] + r.stat[kConstitution]; RunFailed(r, DefItem(DefByName("Kunai"), 1), o); CHECK(!r.rank[DefByName("Kunai")] && !MayNew(r, DefByName("Kunai")) && r.stat[kStrength] + r.stat[kConstitution] == str + 10 && o.n == 1);
    Take(r, Off(r, DefByKey("deathsbargain")), o); RunLoseCards(r); CHECK(!Cards(r) && r.rank[DefByName("Shuriken")]);
    RunBlockCard(r, "tides"); CHECK(!MayNew(r, DefByKey("tides"))); RunBlockCard(r, "no such card");
}
// two soul cores and two accessories, taken in any order and improved later: each keeps its own place
static void Seats() {
    for (int kind : {(int)kItCore, (int)kItAccessory}) for (int a = kArtDefs; a < kDefs; ++a) for (int b = kArtDefs; b < kDefs; ++b) {
        if (a == b || DefAt(a).kind != kind || DefAt(b).kind != kind) continue;
        Run r; Orders o; CHECK(RunStart(r, 77, 0, 0, 0, o)); int at[4] = {}, n = 0;
        for (int id : {a, b, a, b}) { o.n = 0; const Offer f = MakeOffer(r, id); Take(r, f, o); CHECK(o.n == (kind == kItCore && f.op == kOpGive ? 2 : 1) && o.o[0].item.slot == f.item.slot); at[n++] = f.item.slot; }
        CHECK(at[0] == at[2] && at[1] == at[3] && at[0] != at[1] && at[0] >= 0 && at[0] < 2 && at[1] >= 0 && at[1] < 2);
        RunFailed(r, DefItem(a, 1), o); CHECK(!r.rank[a]); for (int c = kArtDefs; c < kDefs; ++c) if (c != a && c != b && DefAt(c).kind == kind) CHECK(MakeOffer(r, c).item.slot == at[0]);
    }
}
static void Words() {  // the numbers in the words are those of the code, and a card says the same in both tables
    for (int i = 0; i < kOtherDefs; ++i) {
        const Def& d = OtherAt(i); CHECK(d.text[0] && std::strlen(d.text) <= 70);
        if (std::strstr(d.text, "for a while")) CHECK(!std::strcmp(d.name, "Sloth Talisman"));  // the only one without a proven time
        if (d.kind == kItCard) { const int k = n3run::PickIndex(d.key); CHECK(k >= 0 && std::strlen(d.text) <= 66 && (!std::strcmp(d.text, n3run::PickRoomText(k, 0)) || !std::strncmp(d.key, "sig_", 4))); if (k >= 0 && std::strcmp(d.text, n3run::PickRoomText(k, 0))) std::printf("  %s: %s | %s\n", d.key, d.text, n3run::PickRoomText(k, 0)); }
        if (d.kind == kItRanged) { uint16_t id; int n; AmmoOfRanged(d.gameId, &id, &n); char t[60]; snprintf(t, sizeof t, " %d ", n); CHECK(std::strstr(d.text, t)); snprintf(t, sizeof t, ", %d more after every room.", AmmoAfter(n)); CHECK(std::strstr(d.text, t)); }
    }
    const auto fx = [](const char* k) { n3run::PickFx f; n3run::PickAt(n3run::PickIndex(k)).add(f); return f; };
    CHECK(fx("lifethief").hitHeal == 4 && fx("bloodbargain").drain == 30 && fx("bloodbargain").dealt == fx("nohealing").dealt + 30);
}
int main(int argc, char** argv) {
    Words();
    Seats();
    Tables(argc > 1 ? argv[1] : "."); Rooms(); Variety(); Early(); Powers(); Fights(); FullArtsOfAll(); Taking(); MyBuild(); EveryWeapon();
    std::printf(fails ? "%d of %d FAILED\n" : "rl_content: ALL PASSED (%d %d checks)\n", fails, checks);
    return fails != 0;
}
