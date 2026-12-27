// rl_sim_meta.h - Roguelike simulator: how much further the upgrades (rl_meta_calc.h) bring a run: the same runs without them and with everything bought, for each goal
// player on each difficulty. The user wants it hard: at most about 10 % deeper. Included by tests/rl_sim_test.cpp. The fights are a ROUGH GUESS, not proof of the game.
#pragma once
#include "rl_sim_builds.h"
namespace rl_sim {
struct MetaFight { double (*health)(const Room&); double (*crowd)(const Room&); int (*hit)(const Hard&); int (*speed)(const Hard&); int (*top)(); };
inline void MetaSupplies(const Run& r, SimBody& b, const StyleProfile& sp, const Orders& o, double skill, const Room& at) {
    for (int i = 0; i < o.n; ++i) if (o.o[i].item.kind == kItSupply) {
        const Item& t = o.o[i].item;
        if (t.supply == kSupElixir) b.elixir = std::min(8, b.elixir + t.amount);
        if (t.supply == kSupHealth) b.hp = b.maxHp * EvalBuild(r, b, sp, at, skill).hpCapFrac;
        if (t.supply == kSupGauge) b.spiritGauge = std::min(100.0, b.spiritGauge + t.amount);
    }
}
inline int MetaPlay(int goal, int i, double skill, const MetaBonus& m, const MetaFight& f) {  // how many rooms
    const int code = 1 + ((i * 97 + goal * 131 + 17) % kCodeMax), cls = GoalClass(goal, i); int sam = 0, nin = 0; GoalWeapons(goal, cls, i, sam, nin);
    const StyleProfile sp = GoalStyle(goal); Run r; Orders o; SimBody b; Shop shop; Dice d(code, cls * 100 + goal, 900); int64_t earned = 0;
    const int spirit = goal == kGoalSpirit ? 5 : goal == kGoalTank ? 2 : goal == kGoalHealth ? 4 : goal == kGoalKi ? 3 : goal == kGoalNinja ? 1 : i % kSpirits;
    RunStart(r, code, cls, sam, nin, o, 120, spirit, m, PowerOf(code, i % 3)); b.elixir = 0; MetaSupplies(r, b, sp, o, skill, r.door[0].room); b.hp = b.maxHp = EvalBuild(r, b, sp, r.door[0].room, skill).maxHp;
    while (r.room < 400) {
        ShopSee(shop, r.room, earned); bool on = false, real = false, forced = false; int door = PickDoorForGoal(r, goal, d, on, real, forced);
        const auto buy = [&](int what) { const int64_t p = ShopPrice(shop, what); ShopBought(shop, p); ShopTake(r, what, o); };
        if (r.room >= 1) {
            if (b.elixir <= 1 && ShopMay(shop, kShElixir, earned - shop.spent, true) == kShOk) { buy(kShElixir); ++b.elixir; }
            for (int k = 0; k < 2 + m.freeRerolls && !on; ++k) {
                if (r.freeRerolls > 0) ShopTake(r, kShDoors, o); else if (ShopMay(shop, kShDoors, earned - shop.spent, true) == kShOk) buy(kShDoors); else break;
                door = PickDoorForGoal(r, goal, d, on, real, forced);
            }
            if (LowStat(r) >= 0 && ShopMay(shop, kShStat, earned - shop.spent, true) == kShOk && earned - shop.spent >= ShopPrice(shop, kShStat) * 2) { buy(kShStat); door = PickDoorForGoal(r, goal, d, on, real, forced); }
        }
        RunEnter(r, door);
        FightParams p; p.roomHealth = f.health(r.now); p.crowd = f.crowd(r.now); p.hitPct = f.hit(r.now.hard); p.speedPct = f.speed(r.now.hard); p.hitTop = f.top(); p.skill = skill;
        if (!ResolveFight(r, b, sp, p, d).alive) break;
        earned += (int64_t)(100.0 * (1.0 + 0.30 * r.room) * (r.now.type == kBoss ? 4.0 : r.now.type == kElite ? 1.8 : 1.0) * (75 + d.Roll(51)) / 100.0);
        const Room was = r.now; RunClear(r, o); MetaSupplies(r, b, sp, o, skill, was);
        bool second = false; const bool take = TakeGearForGoal(r, goal, sp, second); RunGear(r, take, o, second);
    }
    return r.room;
}
inline double MetaPart(const std::vector<int>& v, double part) {  // the depth a part of the runs stays under; a room is wide, so inside it by share
    std::vector<int> n(402); for (int x : v) ++n[(size_t)x];
    const double want = part * (double)v.size(); double sum = 0;
    for (size_t i = 0; i < n.size(); ++i) { if (sum + n[i] >= want && n[i]) return (double)i + (want - sum) / n[i]; sum += n[i]; }
    return 400;
}
}  // namespace rl_sim
