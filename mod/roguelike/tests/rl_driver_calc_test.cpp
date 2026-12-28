// rl_driver_calc_test.cpp - Roguelike: what the run loop decides (rl_driver_calc.h) and the rules of the build (rl_fx_calc.h), without the game.
#include <cstdio>
#include <string>
#include <cstring>
#include "../rl_driver_calc.h"
#include "../rl_mind_calc.h"
#include "../rl_drops_calc.h"
#include "rl_art_rows.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { if (++fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace rl;

static void Places() {
    const Spot me{100, 5, -200};
    for (int h = -180; h <= 180; h += 15) { const Spot s = SpotAt(me, (float)h, 300); CHECK(std::fabs(Flat(me, s) - 300) < .1f && s.y == 5); const float d = HeadingTo(me, s) - (float)h; CHECK(std::fabs(std::remainder(d, 360.f)) < .1f); }
    Spot o[14]; int n = 0;
    for (; n < 9; ++n) { const float h = FreeHeading(me, 10, 300, o, n); const Spot s = SpotAt(me, h, 300); for (int i = 0; i < n; ++i) CHECK(Flat(s, o[i]) >= kRoomToStand); o[n] = s; }
    CHECK(FreeHeading(me, 10, 300, o, 0) == 10);
    for (; n < 14; ++n) o[n] = SpotAt(me, (float)n * 25, 300);
    (void)FreeHeading(me, 10, 60, o, n);  // no room anywhere: it still answers
}
static Report Rep(int state, uint32_t h = 7) { Report r; r.known = true; r.state = state; r.handle = h; return r; }
// the wave fights' own ways: by time, at a health, only when all are dead, where they fell, and a kind this game does not have
static Room Wave(int fight, int type) { Room r; r.type = type; r.fight = fight; r.nGroups = AmbushGroups(AmbushAt(fight)); for (int g = 0; g < r.nGroups; ++g) { AmbushSpot s[kAliveMax]; const int n = AmbushSpots(AmbushAt(fight), g, s); r.group[g] = Group{}; r.group[g].when = g ? kWhenTrig : kAtStart; if (g) r.group[g].trig = AmbushAt(fight).trig[g - 1];
    for (int i = 0; i < n; ++i) r.group[g].s[r.group[g].n++] = Spawn{kFoes + AmbushKindOf(s[i].chr), s[i].chr, (float)s[i].dist, (float)s[i].angle, true}; } return r; }
static void Come(FightNow& f) { for (int i = 0; i < f.n; ++i) if (f.foe[i].state == kFsAsk) { f.foe[i].state = kFsComing; FoeSee(f, i, Rep(N3_BS_ALIVE), 5); f.foe[i].placed = true; f.foe[i].at = {(float)i * 200 + 50, 0, 0}; } }
static void Waves() {
    {   // the first two rooms: the next group when the last one is dead, and three seconds later
        FightNow w; const Room one = MakeRoom(5, 0, 0, kLevelCap); FightStart(w, one, 1); Come(w); CHECK(one.nGroups > 1); w.waveMs = 9999999; const int n = w.n;
        for (int i = 0; i < n; ++i) { FightClock(w, 9000); CHECK(GroupDue(w, 9) < 0); FoeSee(w, i, Rep(N3_BS_DEAD), 9); }
        FightClock(w, 2999); CHECK(GroupDue(w, 9) < 0 && FightOver(w, 99999) == kNotYet); FightClock(w, 1); CHECK(GroupDue(w, 9) == 1); AddGroup(w, 1, 9); FightClock(w, 5000); CHECK(!w.restMs && GroupDue(w, 9) < 0);
    }
    FightNow f; FightStart(f, Wave(1, kNormal), 1); FightClock(f, 9000); CHECK(!f.waveMs && f.n == 4); Come(f);  // Dinner Bell: half of four, or 15 s. Those on their way do not count
    CHECK(GroupDue(f, 9) < 0); FightClock(f, 14999); CHECK(GroupDue(f, 9) < 0); FightClock(f, 0); CHECK(GroupDue(f, 9) < 0); FightClock(f, 1); CHECK(GroupDue(f, 9) == 1);
    f.waveMs = 0; FoeSee(f, 0, Rep(N3_BS_DEAD), 9); CHECK(GroupDue(f, 9) < 0); FoeSee(f, 1, Rep(N3_BS_DEAD), 9); CHECK(GroupDue(f, 9) == 1 && GroupDue(f, 9) == 1);
    AddGroup(f, 1, 9); CHECK(f.n == 5 && !f.waveMs && GroupDue(f, 9) < 0);
    FightStart(f, Wave(2, kElite), 1); Come(f); CHECK(f.foe[0].lead); f.foe[0].hpPct = 36; CHECK(GroupDue(f, 9) < 0); f.foe[0].hpPct = 35; CHECK(GroupDue(f, 9) == 1);  // Two Kings
    FightStart(f, Wave(0, kElite), 1); Come(f); f.foe[0].hpPct = 1; f.waveMs = 9999999; CHECK(GroupDue(f, 9) < 0); FoeSee(f, 0, Rep(N3_BS_DEAD), 9); CHECK(GroupDue(f, 9) == 1);  // The Grudge
    AddGroup(f, 1, 9); CHECK(f.foe[1].here && f.foe[1].spot.x == 50 && f.foe[1].rules == N3ER_PARTNER && f.foe[1].mate == 0 && !f.foe[1].lead);
    FightStart(f, Wave(11, kNormal), 1); Come(f); for (int i = 0; i < 3; ++i) FoeSee(f, i, Rep(N3_BS_DEAD), 9); AddGroup(f, 1, 9); CHECK(f.n == 6); for (int i = 0; i < 3; ++i) CHECK(f.foe[3 + i].here && f.foe[3 + i].spot.x == (float)i * 200 + 50);  // The Dead Rise
    Report none = Rep(N3_BS_FAILED); none.missing = true;  // no such character here: left out at once, and the elite's place is taken by one that is
    FightStart(f, Wave(2, kElite), 1); f.foe[0].state = kFsComing; FoeSee(f, 0, none, 9); CHECK(f.foe[0].state == kFsAsk && f.foe[0].lead && f.foe[0].chr == FoeAt(6).chr);
    f.foe[0].state = kFsComing; FoeSee(f, 0, none, 9); CHECK(f.foe[0].state == kFsLost && GroupDue(f, 9) == 1);
    FightStart(f, Wave(1, kNormal), 1); for (int i = 0; i < 4; ++i) { f.foe[i].state = kFsComing; FoeSee(f, i, none, 9); CHECK(f.foe[i].state == kFsLost); } CHECK(GroupDue(f, 9) == 1);
}
static void Fights() {
    int partners = 0, helps = 0, bosses = 0, fights = 0, risers = 0;
    for (int code = 1; code < 60; ++code) for (int room = 0; room < 40; ++room) for (int door = 0; door < 3; ++door) {
        const Room r = MakeRoom(code, room, door, kLevelCap); FightNow f; uint64_t t = 1000; uint32_t h = 100; int came = 0, most = 0;
        FightStart(f, r, t);
        CHECK(f.n > 0 && (r.type != kBoss || (f.foe[0].boss && f.foe[0].lead && f.foe[0].chr == r.bossChr)));
        for (int pass = 0; pass < 600 && FightOver(f, t) == kNotYet; ++pass, t += 400) {
            FightClock(f, 400);
            const int g = GroupDue(f, t); if (g >= 0) { AddGroup(f, g, t); f.nextAt = t + 1500; }
            for (int i = 0; i < f.n; ++i) {
                FoeNow& e = f.foe[i];
                if (e.state == kFsAsk && t >= e.askAt) { e.state = kFsComing; e.id = (int)++h; e.askedAt = t; ++came; }
                else if (e.state == kFsComing) CHECK(FoeSee(f, i, Rep(N3_BS_ALIVE, (uint32_t)e.id), t) == kSawCame);
                else if (e.state == kFsHere) { e.placed = true; e.at = {(float)e.id, 0, 0}; e.hpPct -= 25; if (e.hpPct <= 0) CHECK(FoeSee(f, i, Rep(N3_BS_DEAD, (uint32_t)e.id), t) == kSawFell); break; }
            }
            N3RunRoom l; ListOf(f, code % 4, &l); most = HereNow(f) > most ? HereNow(f) : most;
            CHECK(l.n <= N3RN_FOES && l.level == r.hard.level && l.dmgPct >= 10 && l.dmgPct <= 1000);
            if (r.fight >= 0) CHECK(LeftNow(f) <= r.most);
            for (int i = 0; i < l.n; ++i) if (l.foe[i].rules & N3ER_PARTNER) CHECK(l.foe[i].mate != l.foe[i].handle);
        }
        CHECK(FightOver(f, t) == kWon && came == RoomFoes(r) && f.dead == came && most <= kAliveMax + 3);
        for (int i = 0; i < f.n; ++i) if (r.group[f.foe[i].group].n && !f.foe[i].dist) CHECK(false);  // a place where one fell, or one near the player
        fights += r.fight >= 0; risers += r.rule == kRisesAgain && f.foe[0].rules == N3ER_RISES;
        int linked = 0; for (int i = 0; i < f.n; ++i) if (r.fight < 0 && f.foe[i].mate >= 0) { ++linked; CHECK(f.foe[f.foe[i].mate].mate == i); }
        CHECK(linked == (r.rule == kPartner ? 2 : 0));
        partners += r.rule == kPartner; helps += r.rule == kCallsHelp; bosses += r.type == kBoss;
    }
    CHECK(partners > 20 && helps > 20 && bosses > 20 && fights > 500 && risers > 20);
    Waves();
    // help that was never called for is not waited for
    FightNow f; Room r{}; r.type = kElite; r.nGroups = 2; r.group[0].n = 1; r.group[0].s[0].chr = 5; r.group[1].n = 2; r.group[1].when = kLeaderHalf; r.group[1].left = 6;
    FightStart(f, r, 1); f.foe[0].state = kFsComing; FoeSee(f, 0, Rep(N3_BS_ALIVE), 2); f.foe[0].hpPct = 60; CHECK(GroupDue(f, 3) < 0); f.foe[0].hpPct = 50; CHECK(GroupDue(f, 3) == 1);
    FoeSee(f, 0, Rep(N3_BS_DEAD), 4); CHECK(GroupDue(f, 5) < 0 && FightOver(f, 5) == kNotYet && FightOver(f, 1100) == kWon);
    CHECK(FoeSee(f, 0, Rep(N3_BS_ALIVE), 6) == kSawBack && f.dead == 0 && LeftNow(f) == 1);
    // the same room when its first group never came: the next group comes all the same
    r.type = kNormal; r.group[1].when = kWhenFew; r.group[1].left = 0; FightStart(f, r, 1);
    for (int i = 0; i < kTries; ++i) { CHECK(GroupDue(f, 100000) < 0); f.foe[0].state = kFsComing; CHECK(FoeSee(f, 0, Rep(N3_BS_FAILED), 5) == kSawFailed); }
    CHECK(f.foe[0].state == kFsLost && GroupDue(f, 100000) == 1);
}
static void Lost() {
    const Room boss = MakeRoom(1, 4, 0, kLevelCap); FightNow f; FightStart(f, boss, 1); FoeNow& e = f.foe[0]; uint32_t seen[8]; int n = 0;
    for (int i = 0; i < 6; ++i) { CHECK(e.boss && e.lead && e.state == kFsAsk); seen[n++] = e.chr; e.state = kFsComing; e.askedAt = 100; CHECK(FoeSee(f, 0, Rep(N3_BS_LOADING), 100 + kComeMs - 1) == kSawSame); CHECK(FoeSee(f, 0, Rep(N3_BS_LOADING), 100 + kComeMs) == kSawLate); }
    CHECK(seen[0] == seen[1] && seen[2] == seen[3] && seen[1] != seen[2] && seen[3] != seen[4] && seen[0] != seen[4]);
    CHECK(!e.boss && e.lead && e.kind == N3RK_ELITE && e.state == kFsAsk && e.chr == FoeAt(6).chr);
    // stuck: far and still 12 s, off the floor 10 s, or nothing at all happens for long; a pause counts nothing
    const Spot me{};
    const auto one = [&](float d, float y, int dt, int idle, int most, bool crowd = false) { FightNow g; FightStart(g, MakeRoom(1, 0, 0, 120), 1); if (!crowd) { g.room.fight = -1; for (int i = 1; i < g.n; ++i) g.foe[i].state = kFsDead; } FoeNow& q = g.foe[0]; q.state = kFsHere; q.placed = true; q.at = q.anchor = {d, y, 0}; g.idleMs = idle;
        for (int t = 0; t < most; t += 100) if (FoeStuck(g, 0, me, dt)) return t; return -1; };
    CHECK(one(800, 0, 100, 0, 60000) > 11000 && one(300, 0, 100, 0, 60000) < 0 && one(300, 600, 100, 0, 60000) > 9000 && one(800, 0, 0, 0, 60000) < 0 && one(300, 0, 100, 181000, 100) == 0 && one(500, 0, 100, 91000, 100) == 0);
    CHECK(one(800, 0, 100, 0, 60000, true) < 0 && one(1300, 0, 100, 0, 60000, true) > 11000);  // in a crowd one may stand back
    FightNow g; FightStart(g, MakeRoom(1, 0, 0, 120), 1); FoeNow& q = g.foe[0]; q.hpPct = 30;
    for (int i = 0; i < kBacks; ++i) { q.state = kFsHere; BringBack(q, g.room, 5); CHECK(q.state == kFsAsk && q.restore == 300); }
    q.state = kFsHere; BringBack(q, g.room, 5); CHECK(q.state == kFsLost);
    CHECK(FightRefill(g, 9) && g.n == 2 && !FightRefill(g, 9));
    {   // out of reach: only when all that are left are; a hit on either side starts it anew; a boss is never counted as fallen
        FightNow w; FightStart(w, MakeRoom(1, 0, 0, 120), 1); w.n = 2; for (int i = 0; i < 2; ++i) w.foe[i].state = kFsHere;
        float x = 0; const auto walk = [&](int ms, bool hurt = false) { for (int t = 0; t < ms; t += 100) FightQuiet(w, {x += 60, 0, 0}, hurt, 100); };
        walk(kQuietMs - 500); CHECK(!OnlyQuiet(w)); walk(1000); CHECK(OnlyQuiet(w)); w.foe[0].hpPct = 90; walk(100); CHECK(!OnlyQuiet(w) && !w.foe[0].quietMs && w.foe[1].quietMs);
        walk(kQuietMs); CHECK(OnlyQuiet(w)); w.foe[0].hpPct = 89; walk(100); CHECK(OnlyQuiet(w)); walk(100, true); CHECK(!w.foe[0].quietMs && !w.foe[1].quietMs);
        for (int t = 0; t < 600000; t += 100) FightQuiet(w, {x, 0, 0}, false, 100);
        CHECK(!OnlyQuiet(w) && w.foe[0].quietMs <= kLooksMs + 100);  // he stands and waits
        FoeNow& u = w.foe[0]; walk(kQuietMs); CHECK(OnlyQuiet(w)); w.foe[1].state = kFsComing; CHECK(!OnlyQuiet(w)); w.foe[1].state = kFsLost; CHECK(OnlyQuiet(w));
        u.id = 7; for (int i = 0; i < kQuietTries; ++i) { CHECK(FoeFetch(w, 0, 5) == kFetched && u.state == kFsAsk && !u.quietMs && u.restore == 890 && u.dist <= 300); u.state = kFsHere; u.hpPct = 88; walk(kQuietMs + 100); CHECK(u.quiets == i + 1 && OnlyQuiet(w)); u.hpPct = 89; }
        const int dead = w.dead; CHECK(FoeFetch(w, 0, 5) == kCounted && u.state == kFsDead && !u.id && !u.placed && w.dead == dead + 1 && !LeftNow(w));
        for (int i = 0; w.room.type != kBoss; ++i) w.room = MakeRoom(1, i, 0, 120);
        FoeNow& b = w.foe[1]; b = FoeNow{}; b.boss = true; b.state = kFsHere; b.lead = true; b.chr = BossAt(w.room.leader).chr; b.quiets = kQuietTries; const uint32_t chr = b.chr; CHECK(FoeFetch(w, 1, 5) == kOther && b.state == kFsAsk && b.chr != chr && w.dead == dead + 1);
    }
}
static void TwoSteps() {  // two steps of the same stat, one of them fails: he keeps the other one
    for (int bad = 0; bad < 3; ++bad) {
        Run r; Orders o, more; bool again = false, done[kOrdersMax] = {}; CHECK(RunStart(r, 5, 0, 0, 1, o, kLevelCap)); const Run was = r; o.n = 0;
        for (int i = 0; i < 2; ++i) { r.stat[6] += kStatStep; o.Add(kOpRaise, MakeStat(6, kStatStep)); done[i] = bad < 2 && i != bad; }
        CHECK(AfterKit(r, was, o, done, false, false, &again, more) && !more.n && r.stat[6] == was.stat[6] + (bad < 2 ? kStatStep : 0));
    }
}
static void Kit() {
    TwoSteps();
    int seconds = 0, firsts = 0;
    for (int code = 1; code < 200; ++code) {
        Run r, was; Orders o, more; CHECK(RunStart(r, code, code % 3, 0, 1, o, kLevelCap)); FitOrders(o); CHECK(o.n < kOrdersMax);
        bool done[kOrdersMax]; bool again = false;
        for (bool& d : done) d = true;
        CHECK(AfterKit(r, r, o, done, true, true, &again, more) && !more.n && !again);
        for (int i = 0; i < o.n; ++i) { done[i] = false; Run c = r; again = false; const int k = o.o[i].item.kind; CHECK(AfterKit(c, r, o, done, true, true, &again, more) == (k != kItWeapon && k != kItStat)); if (k == kItArt || k == kItTalisman || k == kItTool) CHECK(more.n == 1 && more.o[0].item.kind == kItStat && !c.rank[o.o[i].item.def]); done[i] = true; }
        for (int room = 0; room < 30; ++room) {
            CHECK(RunEnter(r, (code + room) % 3) && RunClear(r, o)); FitOrders(o); for (int i = 0; i < o.n; ++i) CHECK(o.o[i].item.kind != kItCard);
            const Item drop = r.drop; was = r; const bool two = room % 2 != 0; CHECK(RunGear(r, true, o, two)); FitOrders(o); FitGear(r);
            for (int i = 0; i < o.n; ++i) CHECK(o.o[i].op != kOpTake && (o.o[i].item.kind > kItArmour || (o.o[i].item.level >= 1 && o.o[i].item.level <= kGearTop)));
            Run c = r; again = false; done[0] = false; CHECK(AfterKit(c, was, o, done, false, true, &again, more)); done[0] = true;  // the find could not be given: he has what he had
            if (drop.kind == kItWeapon) { const int s = StyleOf(drop.weapon) + 2 * (drop.place < 0 ? two : drop.place); seconds += s > 1; if (!Arm(was, s).kind) { ++firsts; CHECK(more.o[0].item.kind == kItStat || more.o[0].item.kind == kItSupply); } else CHECK(more.o[0].op == kOpRaise && ArmOf(more.o[0].item) == s && more.o[0].item.mateId == Arm(was, s ^ 2).gameId); for (int k = 0; k < 4; ++k) CHECK(again && Arm(c, k).gameId == Arm(was, k).gameId && Arm(c, k).level == Arm(was, k).level && more.n >= 1); }
            else CHECK(c.armour[drop.slot].gameId == was.armour[drop.slot].gameId);
        }
    }
}
static void Words() {
    int three = 0, top = 0;
    char t[384];
    for (int code = 1; code < 300; ++code) {
        Run r; Orders o; RunStart(r, code, code % 3, code / 3 % 8, code / 24 % 8, o, kLevelCap); Combos cb = TestCombos(1 + code % 3); if (code % 4 == 0) cb = Combos{};
        for (int room = 0; room < 25; ++room) {
            for (int d = 0; d < 3; ++d) { const n3run::PickFace f = DoorFace(r, d, cb); CHECK(f.name[0] && f.text[0] && f.tag[0] && f.icon && f.right[0] && std::strlen(f.foot) < sizeof f.foot - 1); DoorLine(r, d, cb, t, sizeof t); CHECK(std::strlen(t) > 10 && std::strlen(t) < 380 && !std::strstr(t, "  ")); if (std::strlen(t) >= 380 || std::strlen(t) <= 10 || std::strstr(t, "  ")) std::printf("  room %d: [%s]\n", room, t); }
            BossLine(r, t, sizeof t); CHECK(std::strstr(t, "act ") && std::strlen(t) < 90);
            RunEnter(r, (room + code) % 3); RunClear(r, o);
            const int rows = GearRows(r); char l[256]; GearLine(r, cb, "You got: a thing", l, sizeof l); CHECK(l[0] && std::strlen(l) < 220 && !std::strstr(l, "  "));
            for (int p = 0; p < rows; ++p) {
                const n3run::PickFace f = GearFace(r, p, cb); CHECK(f.name[0] && f.text[0] && f.tag[0] && f.icon && std::strlen(f.text) < sizeof f.text - 1 && std::strlen(f.foot) < sizeof f.foot - 1);
                if (rows == 3) { ++three; CHECK(p == 2 ? !std::strcmp(f.name, "Leave it") : std::strstr(f.name, WeaponName(Arm(r, StyleOf(r.drop.weapon) + 2 * p).weapon)) && !std::strcmp(f.tag, "Swap") && std::strstr(f.text, Arm(r, StyleOf(r.drop.weapon) + 2 * p).name)); }
                else if (GearAsks(r)) { ++top; CHECK(p ? !std::strcmp(f.name, "Leave it") : !std::strcmp(f.right, "Second weapon") && std::strstr(f.text, "You keep the")); }
                else CHECK(f.right[0] && std::strstr(f.name, (p ? WornFor(r) : r.drop).name));
            }
            CHECK(!std::strcmp(GearHead(r), rows == 3 ? "You already carry two" : "Take or keep") && (GearAsks(r) == !std::strstr(l, "You got")));
            RunGear(r, room % 2 == 0, o, room % 4 == 0);
        }
    }
    CHECK(three > 300 && top > 100);
    {   // both places full: each row shows the art that rests then, the line the one that comes
        Run r; Orders o; RunStart(r, 5, 0, 0, 0, o, kLevelCap); const Combos cb = TestCombos(1); WearWeapon(r, MakeWeapon(kOdachi, 0, 28), o, 1); r.drop = MakeWeapon(kFists, 0, 30); r.drop.place = -1; GearLine(r, cb, "", t, sizeof t);
        CHECK(!std::strcmp(GearFace(r, 1, cb).name, "Swap out the Odachi") && !std::strcmp(GearFace(r, 1, cb).right, "Second weapon") && !std::strcmp(GearFace(r, 1, cb).keys, cb.t[kOdachi * kArtsEach]) && std::strstr(GearFace(r, 0, cb).foot, ArtAt(kAxe, 0).name));
        CHECK(!std::strncmp(t, "New: Fists, ", 12) && std::strstr(t, "level 30.") && std::strstr(t, ArtAt(kFists, 0).name) && std::strstr(t, cb.t[kFists * kArtsEach]));
    }
    {   // an art shows the buttons it will be on, and whose button it takes; without a known button nothing
        Run r; Orders o; RunStart(r, 5, 0, 0, 0, o, kLevelCap); Combos cb = TestCombos(1); Item& i = r.door[0].reward[0].item; const Def a = DefAt(kAxe * kArtsEach + 1);
        i = Item{}; i.kind = kItArt; i.weapon = kAxe; i.skillId = a.skillId; SetText(i.name, sizeof i.name, a.name); r.door[0].nRewards = 1; cb.over[kAxe * kArtsEach + 1] = ArtAt(kAxe, 0).skill;
        DoorLine(r, 0, cb, t, sizeof t); CHECK(!std::strcmp(DoorFace(r, 0, cb).keys, "Square, then Triangle (High or Mid Stance)") && std::strstr(t, "Southpaw takes the button of Rampage."));
        DoorLine(r, 0, Combos{}, t, sizeof t); CHECK(!DoorFace(r, 0, Combos{}).keys[0] && !std::strstr(t, "takes the button")); CHECK(!DoorFace(r, 1, cb).keys[0] || r.door[1].reward[0].item.kind == kItArt);
    }
    {   // the second reward of a door says its buttons in the line; a find names the art that will be on it
        Run r; Orders o; RunStart(r, 5, 0, 0, 0, o, kLevelCap); const Combos cb = TestCombos(1); const Def a = DefAt(kAxe * kArtsEach + 1); Door& d = r.door[0]; d.nRewards = 2;
        d.reward[0] = MakeOffer(r, kOffStat); d.reward[1] = MakeOffer(r, kAxe * kArtsEach + 1); DoorLine(r, 0, cb, t, sizeof t); CHECK(std::strstr(t, "Square, then Triangle (High or Mid Stance).") && !DoorFace(r, 0, cb).keys[0] && a.skillId);
        const int w = StyleOf(r.weapon[0].weapon) * 8 + (r.weapon[0].weapon % 8 + 1) % 8, f = w * kArtsEach; r.drop = MakeWeapon(w, 0, 9);
        CHECK(ArtWith(r, w) == f && std::strstr(GearFace(r, 0, cb).foot, ArtAt(w, 0).name) && !std::strcmp(GearFace(r, 0, cb).keys, cb.t[f]));
        r.blocked[f] = true; CHECK(ArtWith(r, w) == f + 1); r.rank[f + 2] = 1; CHECK(ArtWith(r, w) == f + 2 && !std::strcmp(GearFace(r, 0, cb).keys, cb.t[f + 2]) && std::strstr(GearFace(r, 0, cb).foot, "Your Martial Art for it"));
        Run x = r; x.phase = kPhGear; RunGear(x, true, o); CHECK(Active(x, f + 2) && !x.rank[f]);
        r.drop = MakeWeapon(r.weapon[0].weapon, 0, 9); CHECK(!GearFace(r, 0, cb).keys[0]);
    }
    const Combos cb = TestCombos(2); ArtLines(kAxe, cb, t, sizeof t); for (int i = 0; i < kArtsEach; ++i) CHECK(std::strstr(t, ArtAt(kAxe, i).name) && std::strstr(t, cb.t[kAxe * kArtsEach + i]) && cb.t[kAxe * kArtsEach + i][0]);
    for (int c = 0; c < kClasses; ++c) for (int a = 0; a < 8; ++a) for (int b = 0; b < 8; ++b) {  // the list of the start says every single thing the kit is told to give, and nothing is cut off
        MetaBonus all; all.elixirs = 1; all.startSpiritPct = 30; all.bonusStat = 3; all.pouch = 1 + (a & 1); static StartText s; static Run r; static Orders o; StartOf(c, a, b, a % kSpirits, 77, all, s, r, o); CHECK(RunStart(r, 77, c, a, b, o, 0, a % kSpirits, all));
        std::string x; for (int i = 0; i < s.n; ++i) { x += s.line[i]; x += "\n"; CHECK(std::strlen(s.line[i]) + 1 < kStartWide); } CHECK(s.n <= 15);
        for (int i = 0; i < o.n; ++i) { const Item& q = o.o[i].item; if (q.kind != kItStat && q.kind != kItSupply && q.kind != kItArmour && q.kind != kItArt) CHECK(x.find(q.name) != std::string::npos); }
        CHECK(x.find("Elixirs: 6\n") != std::string::npos && x.find("level 15\n") != std::string::npos && x.find(" 27, ") != std::string::npos && x.find("30% filled") != std::string::npos && x.find("shots") != std::string::npos);
    }
    { static StartText s; static Run r; static Orders o; MetaBonus m; m.pouch = kPouchCore; for (int c = 0; c < kClasses; ++c) { StartOf(c, -1, -1, 0, 0, m, s, r, o); std::string x; for (int i = 0; i < s.n; ++i) { x += s.line[i]; x += "\n"; } CHECK(x.find(WeaponName(ClassAt(c).pick[0][2])) != std::string::npos && x.find("Soul Core: one, from the run code") != std::string::npos); for (int i = 0; i < s.n; ++i) { const char* const v = std::strstr(s.line[i], ": "); CHECK(v && std::strlen(v + 2) <= kStartRow); } std::printf("%s\n%s\n", ClassAt(c).name, x.c_str()); } }
    for (int c = 0; c < kClasses; ++c) for (int s = 0; s < 2; ++s) for (int p = 0; p < kPicks; ++p) CHECK(WeaponFace(c, s, p, cb).name[0] && std::strlen(WeaponFace(c, s, p, cb).text) < 95);
    // every card of the run content is a card of the shared rules and goes no higher there
    for (int d = kArtDefs; d < kDefs; ++d) if (DefAt(d).kind == kItCard) { const int k = n3run::PickIndex(DefAt(d).key); CHECK(k >= 0 && DefAt(d).max <= n3run::PickAt(k).max); if (k >= 0 && DefAt(d).max > n3run::PickAt(k).max) std::printf("  %s: %d here, %d there\n", DefAt(d).key, DefAt(d).max, n3run::PickAt(k).max); CHECK(CardCan(d, ~0u)); if (k < 0) std::printf("  no card %s\n", DefAt(d).key); }
}
static void Boss() {
    const n3run::PickFx none{};
    for (int room = 0; room < 200; ++room) for (int tier = 0; tier < 4; ++tier) { const Room r = MakeRoom(3, room, 0, kLevelCap); if (r.type != kBoss) continue; for (bool on : {false, true}) {
        const N3RushCfg c = BossCfg(r, tier, on, 3, none), calm = BossCfg(r, tier, on, 3, none, true); N3RushCfg t = c; CHECK(N3RushSanitize(&t) && !std::memcmp(&t, &c, sizeof t)); CHECK(c.hpPct == 100 && c.kiPct == 100 && c.dmgPct == Within(DamageOf(r.hard, tier), 10, 300));
        CHECK((c.chancePct > 0) == rhythm::Has(on, tier) && !calm.chancePct && calm.basePct == kBossCalmSpeed); if (!on) CHECK(c.basePct == SpeedOf(r.hard, tier) && c.basePct <= kSpeedMost + kSpeedTier[3] && c.recoveryPct == 100);
    } }
}
static void Rules() {
    Run r; Orders o; RunStart(r, 1, kWarrior, 0, 0, o, kLevelCap); FxMind m; FxHitNow h; h.style = 0; h.victim = 1;
    FxHurt(m, 200); h.strong = false; CHECK(FxAfter(FxOf(r), m, h, false).heal == 0); h.strong = true; CHECK(FxAfter(FxOf(r), m, h, false).heal == 100 && FxAfter(FxOf(r), m, h, false).heal == 0);
    const int art = kAxe * kArtsEach; r.rank[art] = 5; h.skill = ArtAt(kAxe, 0).skill; CHECK(FxDealt(FxOf(r), m, h) == 145); h.skill = ArtAt(kAxe, 1).skill; CHECK(FxDealt(FxOf(r), m, h) == 90); h.skill = ArtAt(kAxe, 0).skill; { const FxGain g = FxAfter(FxOf(r), m, h, true); CHECK(g.ki == 80 && g.any == 1); }
    h.style = 1; h.skill = ArtAt(kTonfa, 0).skill; CHECK(FxDealt(FxOf(r), m, h) == 90); h.style = 0; h.skill = 0; CHECK(FxDealt(FxOf(r), m, h) == 100);
    r.weapon[0].weapon = kSword; h.skill = ArtAt(kAxe, 0).skill; CHECK(FxDealt(FxOf(r), m, h) == 100);  // an art of a weapon that lies in the bag rests
    const auto trait = [&](int fx, int v) { Run q; q.cls = kMage; q.weapon[0].kind = kItWeapon; q.weapon[0].fx = (int16_t)fx; q.weapon[0].fxValue = (int16_t)v; return FxOf(q); };
    h = FxHitNow{}; h.style = 0; h.foes = 4; h.victim = 9; FxMind n;
    CHECK(FxDealt(trait(kFxCrowd, 8), n, h) == 124); h.foes = 1; CHECK(FxDealt(trait(kFxCrowd, 8), n, h) == 100); h.hpPct = 49; CHECK(FxDealt(trait(kFxLowHealth, 30), n, h) == 130);
    const FxSet first = trait(kFxFirstBlood, 60); CHECK(FxDealt(first, n, h) == 160); FxAfter(first, n, h, false); CHECK(FxDealt(first, n, h) == 100); FxRoom(n); CHECK(FxDealt(first, n, h) == 160);
    const FxSet swap = trait(kFxSwapHit, 70); FxMind s; FxHand(s, 1); CHECK(FxDealt(swap, s, h) == 100); FxHand(s, 0); CHECK(FxDealt(swap, s, h) == 170); FxAfter(swap, s, h, false); CHECK(FxDealt(swap, s, h) == 100);
    CHECK(FxAfter(trait(kFxKillKi, 40), s, h, true).ki == 400 && FxAfter(trait(kFxKillHeal, 5), s, h, true).heal == 50 && FxAfter(trait(kFxKillKi, 40), s, h, false).ki == 0);
    Run mage; mage.cls = kMage; FxMind c; int uses = 0; h.thrown = false; for (int i = 0; i < 36; ++i) uses += FxAfter(FxOf(mage), c, h, false).talismans; h.thrown = true; for (int i = 0; i < 36; ++i) uses += FxAfter(FxOf(mage), c, h, false).talismans; CHECK(uses == 3);
    Run nin; nin.cls = kShinobi; CHECK(FxEvade(FxOf(nin)) == 1 && FxEvade(FxOf(mage)) == 0);
    // another attack than the last one costs less, the same one does not, and Ki an enemy takes is no price
    {   // two weapons of one style: the trait and the swap go by the one in hand
        FxMind w; FxHand(w, 0, 0); FxHand(w, 0, 0, kAxe); CHECK(!w.swapped); FxHand(w, 0, 1); CHECK(w.swapped && FxDealt(swap, w, h) == 170); FxAfter(swap, w, h, false); FxHand(w, 0, 1, kOdachi); CHECK(!w.swapped);
        Run q; q.cls = kMage; q.weapon[0] = MakeWeapon(kAxe, 0, 5); q.second[0] = MakeWeapon(kOdachi, 0, 5); q.second[0].place = 1; q.second[0].fx = kFxLowHealth; q.second[0].fxValue = 30; const FxSet x = FxOf(q); FxHitNow y; y.style = 0; y.hpPct = 20; FxMind z;
        CHECK(FxDealt(x, z, y) == 100); y.place = 1; CHECK(FxDealt(x, z, y) == 130); y.weapon = kAxe; CHECK(FxDealt(x, z, y) == 100); y.place = 0; y.weapon = kOdachi; CHECK(FxDealt(x, z, y) == 130); y.style = 1; CHECK(FxDealt(x, z, y) == 100);
        q.weapon[0].fx = kFxLowHealth; q.weapon[0].fxValue = 10; y.style = 0; CHECK(FxDealt(FxOf(q), z, y) == 130); y.weapon = kAxe; CHECK(FxDealt(FxOf(q), z, y) == 110);
    }
    {   // Crucible ground outside a fight: what is held back does not grow and the health comes back. Nothing else takes health there either. What a fight took stays taken
        FxHeld h2; uint64_t hp = 1680, lost = 0; const auto At = [&](bool calm, uint64_t a, uint64_t b, uint64_t max = 1680, uint64_t me = 7) { hp = a; lost = b; return FxHeldStep(h2, calm, me, hp, lost, max); };
        CHECK(!At(true, 1680, 0)); CHECK(At(true, 1628, 52) && hp == 1680 && !lost); CHECK(At(true, 1558, 122) && hp == 1680 && !lost); CHECK(At(true, 1600, 0) && hp == 1680 && At(true, 1669, 0) && hp == 1680);  // poison, burning ground
        At(false, 1600, 0); CHECK(!At(true, 1600, 0) && At(true, 1540, 40) && hp == 1600 && !lost); hp = 1500; lost = 0; CHECK(!FxHeldStep(h2, true, 7, hp, lost, 1680, true) && hp == 1500);  // a card's price is paid
        At(false, 20, 0); CHECK(!At(true, 20, 0) && At(true, 9, 0) && hp == 23 && At(true, 12, 0) && hp == 23);  // the next tick must not kill before this looks
        At(false, 1580, 0); CHECK(!At(true, 1580, 0) && At(true, 1580, 9) && hp == 1580 && !lost);
        CHECK(!At(false, 1400, 100) && lost == 100); CHECK(!At(true, 1400, 100) && lost == 100); CHECK(At(true, 1380, 120) && hp == 1400 && lost == 100); CHECK(!At(true, 1450, 50) && lost == 50); CHECK(At(true, 1450, 60) && lost == 50);
        CHECK(!At(true, 1680, 0)); CHECK(At(true, 1762, 52, 1814) && hp == 1814 && !lost); At(false, 900, 0, 1814); CHECK(!At(true, 900, 0, 1814)); CHECK(At(true, 850, 52, 1900) && hp == 850 && !lost);  // another most: full stays full
        CHECK(!At(true, 800, 90, 1900, 8) && lost == 90); CHECK(!At(true, 0, 95, 1900, 8) && lost == 95); CHECK(!At(true, 800, 99, 1900, 8)); CHECK(!At(true, 800, 2000, 1900, 8) && lost == 2000);
    }
    const FxSet ki = trait(kFxRepeatKi, 25); FxMind k; FxHand(k, 0);
    CHECK(FxKi(ki, k, 1, 0, true, 100, 100, false) == 0); CHECK(FxKi(ki, k, 1, 0, true, 80, 100, false) == 5); FxKi(ki, k, 0, 1, false, 85, 100, false);
    FxKi(ki, k, 1, 2, true, 85, 100, false); CHECK(FxKi(ki, k, 1, 2, true, 65, 100, false) == 0); FxKi(ki, k, 2, 3, true, 65, 100, false); CHECK(FxKi(ki, k, 2, 3, true, 45, 100, true) == 0); CHECK(FxKi(ki, k, 2, 3, true, 25, 100, false) == 5);
}
static void Mind() {
    N3RunMind m = MindOf(0, 0, 0); CHECK(m.on == 1 && m.attackers == 2 && m.attackersBig == 3 && m.ratePct == 100); m = MindOf(3, 1, 110); CHECK(m.attackers == 3 && m.ratePct == 100);  // the warm-up
    CHECK(MindOf(0, 2, 100).attackers == 3 && MindOf(1, 6, 104).attackers == 4 && MindOf(1, 6, 104).ratePct == 100); m = MindOf(2, 3, 106); CHECK(m.attackers == 4 && m.attackersBig == 5 && m.ratePct == 119);
    m = MindOf(0, 12, 106); CHECK(m.attackers == 5 && m.ratePct == 119); m = MindOf(3, 60, 131); CHECK(m.attackers == 5 && m.attackersBig == 5 && m.ratePct == 100);
    for (int t = 0; t < 4; ++t) for (int l = 0; l < 40; ++l) { const Hard h = HardOf(l * 7, 0); const int sp = h.speedPct + 2 * t; m = MindOf(t, l * 7, sp);
        CHECK(m.attackers >= 2 && m.attackersBig <= 5 && m.attackersBig >= m.attackers && m.ratePct >= 100 && (m.ratePct == 100 || m.ratePct + sp <= 225)); }
    CHECK(!MindWhyNot(N3RM_READY) && !MindWhyNot(N3RM_RUNS) && strstr(MindWhyNot(N3RM_NONE), "Enemy AI") && MindWhyNot(N3RM_CANNOT));
}
static void Drops() {
    DropRoom d; CHECK(!DropOf(d, 7)); DropBegin(d, 4711, 3, 34); CHECK(!DropOf(d, 0) && !DropOf(d, 7) && !DropSee(d, 0, true) && !d.n);
    CHECK(DropSee(d, 7, false) && !DropSee(d, 7, false) && DropSee(d, 8, true) && d.n == 2 && !DropOf(d, 7)->elite && DropOf(d, 8)->elite && !DropOf(d, 9));
    for (uint32_t i = 100; i < 300; ++i) DropSee(d, i, false);
    CHECK(d.n == kDropFoes && DropOf(d, 299) && !DropOf(d, 7)); DropBegin(d, 4711, 4, 900); CHECK(d.level == kGearTop && !d.n && !DropOf(d, 7));
    const auto rules = [](float chance, int rank, int level) { DropRules r{}; r.money = 1.f; r.chance = chance; r.rank = rank; r.level = level; return r; };
    DropRules r = rules(1.f, 1, 1); CHECK(DropFit(r, 34, false) && r.rank == 34 && r.level == 34 && r.chance == 1.f && r.money == 1.f);
    r = rules(1.f, 1, 1); CHECK(DropFit(r, 34, true) && r.chance == 2.f && r.level == 34); r = rules(1.f, 180, 180); CHECK(DropFit(r, 12, false) && r.level == 12);
    r = rules(1.f, 1, 1); CHECK(DropFit(r, 999, false) && r.level == kGearTop);
    r = rules(-1.f, 1, 1); CHECK(!DropFit(r, 34, false) && r.level == 1); r = rules(1.f, 70000, 1); CHECK(!DropFit(r, 34, false)); r = rules(1.f, 1, -5); CHECK(!DropFit(r, 34, true) && r.chance == 1.f);
}

static void Worn() {  // what an enemy wore has the level it had on him
    uint8_t rec[kDropRec] = {}; const auto Put = [&rec](int at, int v) { rec[at] = (uint8_t)v; rec[at + 1] = (uint8_t)(v >> 8); };
    CHECK(!TooHigh(rec, 13)); Put(0, 0x1234); Put(6, 150); Put(8, 150); CHECK(TooHigh(rec, 13) == 150 && !TooHigh(rec, 150) && !TooHigh(rec, 145) && !TooHigh(rec, 0)); Put(6, 12); CHECK(TooHigh(rec, 13) == 150);
    Put(8, 19); CHECK(!TooHigh(rec, 13) && TooHigh(rec, 12) == 19); Put(8, 60000); CHECK(!TooHigh(rec, 13)); Put(8, 150); rec[0x1A] = 0x20; CHECK(!TooHigh(rec, 13));  // that has no level
    CHECK(!DropCount({0, 0, 0}) && DropCount({0, 8, 8}) < 0 && DropCount({0x1000, 0x1000 + 3 * kDropRec, 0x9000}) == 3 && DropCount({0x1000, 0x1010, 0x9000}) < 0 && DropCount({0x1000, 0x1000 + 65 * kDropRec, 0x90000}) < 0 && DropCount({0x2000, 0x1000, 0x3000}) < 0);
}
static void Away() {  // far off and not coming nearer: a Kappa walked about 33 m away for a minute, and nobody looked after it, because it did not stand still
    FightNow f; FightStart(f, MakeRoom(1, 0, 0, 120), 1); f.room.fight = -1; for (int i = 1; i < f.n; ++i) f.foe[i].state = kFsDead;
    FoeNow& e = f.foe[0]; const Spot me{}; const int n = f.n; const auto Here = [&e](float d) { e.state = kFsHere; e.placed = true; e.at = e.anchor = Spot{d, 0, 0}; };
    const auto Go = [&](int most, float from, float step, float round) { Here(from); e.awayMs = 0; for (int t = 0; t < most; t += 100) { e.at.x = from + step * (float)(t / 100); e.at.z = round * (float)((t / 1000) % 2); if (FoeAway(f, 0, me, 100)) return t; if (step == 0 && round > 0) CHECK(!FoeStuck(f, 0, me, 100)); } return -1; };
    int t = Go(60000, 3353, 0, 900); CHECK(t >= kAwayMs - 200 && t < kAwayMs + 1000);
    CHECK(Go(60000, 900, 0, 0) < 0 && Go(9000, 3000, -20, 0) < 0 && Go(30000, 3353, 30, 0) >= 0);  // near enough; it comes; it runs away
    Here(3353); e.awayMs = 0; for (int i = 0; i < 200; ++i) CHECK(!FoeAway(f, 0, me, 0));  // a pause
    e.hpPct = 40; for (int i = 0; i < kFarTries; ++i) { Here(3353); CHECK(Go(60000, 3353, 0, 900) >= 0); BringBack(e, f.room, 5, true); CHECK(e.state == kFsAsk && e.restore == 400 && !e.backs && f.n == n && LeftNow(f) == 1); }
    CHECK(Go(60000, 3353, 0, 900) < 0);
    e.fars = 0; e.boss = true; CHECK(Go(60000, 3353, 0, 900) < 0); e.boss = false;
}

int main() {
    Mind(); Drops(); Worn(); Away();
    Places(); Fights(); Lost(); Kit(); Words(); Boss(); Rules();
    if (fails) std::printf("%d of %d FAILED\n", fails, checks); else std::printf("rl_driver_calc: ALL PASSED (%d checks)\n", checks);
    return fails != 0;
}
