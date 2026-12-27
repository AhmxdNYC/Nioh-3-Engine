// rl_shop_test.cpp - Roguelike: the Amrita shop (rl_shop_calc.h): the same code and choices give the same offers, My build gets no stat step, prices rise, and in many
// simulated acts a player can afford two to three things in a normal act, whatever the enemies' Amrita is. The rooms' Amrita here is a model, not measured in the game.
#include <cstdio>
#include <cstring>
#include "../rl_shop_calc.h"
using namespace rl;
static int fails = 0; static long long checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; if (fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static bool SameDoors(const Run& a, const Run& b) {
    for (int i = 0; i < kDoors; ++i) { if (a.door[i].nRewards != b.door[i].nRewards) return false; for (int k = 0; k < a.door[i].nRewards; ++k) if (a.door[i].reward[k].id != b.door[i].reward[k].id) return false; }
    return true;
}
static bool SameRooms(const Run& a, const Run& b) { for (int i = 0; i < kDoors; ++i) {  // field by field: the bytes between them are nobody's
    const Room &x = a.door[i].room, &y = b.door[i].room;
    if (x.room != y.room || x.type != y.type || x.flavour != y.flavour || x.rule != y.rule || x.leader != y.leader || x.bossChr != y.bossChr || x.mateChr != y.mateChr || x.mid != y.mid || x.fight != y.fight || x.nGroups != y.nGroups || x.hard.level != y.hard.level) return false;
    for (int g = 0; g < x.nGroups; ++g) { if (x.group[g].n != y.group[g].n) return false; for (int k = 0; k < x.group[g].n; ++k) if (x.group[g].s[k].chr != y.group[g].s[k].chr) return false; }
} return true; }
static void Next(Run& r, Orders& o) { RunEnter(r, r.room % kDoors); RunClear(r, o); RunGear(r, false, o); }
static Run Mine(int code) { n3run::PickOwn own; own.known = 1; own.weapons = 1u << 1 | 1u << 9; const int stat[kStats] = {20, 24, 28, 32, 36, 40, 44}; Run r; CHECK(RunStartOwn(r, code, own, 140, stat, 120)); return r; }
static void Offers() {
    for (int code = 1; code <= 60; ++code) for (int cls = 0; cls <= kClasses; ++cls) {
        Orders o; Run a, b, plain;
        if (cls == kClasses) a = Mine(code); else CHECK(RunStart(a, code, cls, 0, 0, o, 120));
        b = plain = a;
        for (int room = 0; room < 24; ++room) {
            const ShopList l = ShopThings(a); const bool ki = EarlyOn(a); CHECK(l.n == (ki ? 3 : a.Mine() ? 2 : LowStat(a) >= 0 ? 3 : 2)); for (int i = 0; i < l.n; ++i) CHECK(ki || !a.Mine() || l.thing[i] != kShStat);
            if (ki) { Run e = a; Orders x; const int was = KiNow(e); ShopTake(e, kShStat, x); CHECK(!x.n && KiNow(e) == was + kKiShop && !std::memcmp(e.stat, a.stat, sizeof e.stat)); }  // the first rooms: more Ki, no stat
            if (room % 3 == 1) {
                const Run was = a; Orders x, y; ShopTake(a, kShDoors, x); ShopTake(b, kShDoors, y);
                CHECK(!x.n && a.redo == 1 && SameRooms(a, was) && !SameDoors(a, was));
                for (int s = 0; s < kStats; ++s) CHECK(a.stat[s] == was.stat[s]);
                ShopTake(a, kShDoors, x); ShopTake(b, kShDoors, y); CHECK(a.redo == 2 && SameRooms(a, was));
            }
            if (room % 3 == 2 && !ki && !a.Mine() && LowStat(a) >= 0) {
                Orders x, y; const int s = LowStat(a), had = a.stat[s]; ShopTake(a, kShStat, x); ShopTake(b, kShStat, y);
                CHECK(x.n == 1 && x.o[0].item.kind == kItStat && x.o[0].item.stat == s && a.stat[s] > had && a.stat[s] <= kStatMax && a.stat[s] - had == x.o[0].item.amount);
                for (const Door& d : a.door) for (int k = 0; k < d.nRewards; ++k) if (d.reward[k].item.kind == kItStat) CHECK(d.reward[k].item.amount > 0 && a.stat[d.reward[k].item.stat] + d.reward[k].item.amount <= kStatMax);
            }
            { Run e = a; Orders x; ShopTake(e, kShElixir, x); CHECK(x.n == 1 && x.o[0].op == kOpGive && x.o[0].item.supply == kSupElixir && x.o[0].item.amount == 1 && !std::memcmp(e.stat, a.stat, sizeof e.stat) && SameDoors(e, a)); }
            CHECK(SameDoors(a, b) && SameRooms(a, b) && SameRooms(a, plain));  // the same code and the same purchases: the same run
            Next(a, o); Next(b, o); Next(plain, o); CHECK(!a.redo);
        }
    }
    Run done = Mine(5); done.phase = kPhFight; Orders x; ShopTake(done, kShDoors, x); CHECK(!done.redo && !x.n);
}
static void Prices() {
    Shop s; ShopSee(s, 0, 0); for (int i = 0; i < kShThings; ++i) CHECK(!ShopPrice(s, i) && ShopMay(s, i, 1000000, true) == kShPoor);
    ShopSee(s, 1, 1000); const int64_t one = ShopPrice(s, kShStat); CHECK(one == 1450 && ShopPrice(s, kShDoors) < ShopPrice(s, kShElixir) && ShopPrice(s, kShElixir) < one);
    CHECK(ShopMay(s, kShStat, one, true) == kShOk && ShopMay(s, kShStat, one - 1, true) == kShPoor && ShopMay(s, kShElixir, one, false) == kShFull);
    ShopBought(s, one); CHECK(ShopPrice(s, kShStat) > one && s.spent == one); const int64_t two = ShopPrice(s, kShStat);
    ShopSee(s, 2, 2000); CHECK(ShopPrice(s, kShStat) > two && s.bought == 1); const int64_t three = ShopPrice(s, kShStat);
    ShopSee(s, 3, 2000); CHECK(ShopPrice(s, kShStat) >= three);  // a room that gave nothing: the price does not fall
    ShopSee(s, 5, 9000); CHECK(!s.bought && s.act == 1);
    s = Shop{}; ShopSee(s, 40, (int64_t)9e18); for (int i = 0; i < 99; ++i) ShopBought(s, 1); CHECK(ShopPrice(s, kShStat) > 0);  // no overflow
    char t[32]; AmritaText(1234567, t, sizeof t); CHECK(!std::strcmp(t, "1,234,567")); AmritaText(999, t, sizeof t); CHECK(!std::strcmp(t, "999")); AmritaText(-5, t, sizeof t); CHECK(!std::strcmp(t, "0"));
    AmritaText(9999999999999, t, sizeof t); CHECK(!std::strcmp(t, "9,999,999,999,999"));
    // every line fits its place
    Run r = Mine(3); Shop big; ShopSee(big, 1, 999999999); for (int c = 0; c < 2; ++c) {
        if (c) { Orders o; RunStart(r, 3, 0, 0, 0, o, 120); }
        const n3run::PickFace row = ShopRow(r, 9999999999999); CHECK(std::strlen(row.right) < sizeof row.right - 1 && std::strlen(row.text) < sizeof row.text - 1);
        for (int i = 0; i <= ShopThings(r).n; ++i) { const n3run::PickFace f = ShopFace(r, big, i, i ? 5 : 9999999999999, true); CHECK(f.name[0] && std::strlen(f.right) < sizeof f.right - 1 && std::strlen(f.text) < sizeof f.text - 1 && std::strlen(f.foot) < 60); }
        CHECK(!std::strcmp(ShopFace(r, big, ShopThings(r).n, 0, true).name, "Back to the Doors"));
    }
}
// What a room gives, in models that are far apart: how much more a boss gives, how fast it grows with the level, how much it varies from room to room.
struct Model { const char* name; double first, perRoom, boss, elite; int vary; };
static void Sim() {
    static const Model m[] = {{"like the levels", 100, .30, 4, 1.8, 25}, {"steep", 40, .80, 5, 2, 30}, {"flat (My build)", 9000, .02, 4, 1.5, 25}, {"small bosses", 300, .20, 1.5, 1.3, 20}, {"big bosses", 300, .20, 8, 2, 35}};
    static const char* const way[] = {"stats only", "the three in turn", "elixirs only", "new doors only"};
    std::printf("things bought in an act (acts 1 2 3 4 8 20), all prices paid with what the run earned\n");
    for (const Model& x : m) for (int w = 0; w < 4; ++w) {
        double sum[20] = {}; const int runs = 1000;
        for (int c = 1; c <= runs; ++c) {
            Shop s; int64_t earned = 0; int turn = c;
            for (int room = 0; PlaceOf(room).loop < 20; ++room) {
                ShopSee(s, room, earned);
                for (;; ++turn) {
                    const int thing = w == 0 ? kShStat : w == 2 ? kShElixir : w == 3 ? kShDoors : turn % kShThings;
                    if (ShopMay(s, thing, earned - s.spent, true)) break;
                    const int64_t p = ShopPrice(s, thing); ShopBought(s, p); CHECK(s.spent <= earned); sum[s.act] += 1;
                }
                Dice d(c, room, 777); const int t = TypeOf(c, room);
                earned += (int64_t)(x.first * (1 + x.perRoom * room) * (t == kBoss ? x.boss : t == kElite ? x.elite : 1) * (100 - x.vary + d.Roll(2 * x.vary + 1)) / 100);
            }
        }
        std::printf("  %-18s %-18s", x.name, way[w]); for (int a : {0, 1, 2, 3, 7, 19}) std::printf(" %5.2f", sum[a] / runs); std::printf("\n");
        double all = 0; for (int a = 1; a < 20; ++a) { all += sum[a] / runs / 19; CHECK(sum[a] / runs >= 1.6 && sum[a] / runs <= 4); }
        CHECK(all >= 2 && all <= 3.2);  // over the acts; one of them may be a little more or less
        CHECK(sum[0] / runs >= .8 && sum[0] / runs <= 3.0);  // act 1: before its boss the player has little
    }
}
int main() {
    Offers(); Prices(); Sim();
    std::printf(fails ? "%d of %lld FAILED\n" : "rl_shop: ALL PASSED (%d failed of %lld checks)\n", fails, checks);
    return fails != 0;
}
