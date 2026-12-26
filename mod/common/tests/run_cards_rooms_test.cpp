// run_cards_rooms_test.cpp - the run's cards in a run of rooms (common/run_cards_rooms_calc.h): every card has a tag and the tag is true, what is offered
// before which rooms, the other rules (damage at the hit, Doom Clock, Sealed Scroll), the words, and that a Boss Rush run sees none of it.
// Built by bossrush/build.bat.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include "common/run_cards_offer_calc.h"
#include "common/run_watch_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace n3run;
static int Card(const char* key) { const int i = PickIndex(key); CHECK(i >= 0); return i < 0 ? 0 : i; }
static PickRun Rooms(std::initializer_list<const char*> keys, int code = 1) { PickRun p; PickStart(p, true, code); PickRooms(p); for (const char* k : keys) ++p.taken[Card(k)]; return p; }
static PickRun Boss(std::initializer_list<const char*> keys, int code = 1) { PickRun p; PickStart(p, true, code); for (const char* k : keys) ++p.taken[Card(k)]; return p; }
static bool Same(PickFx a, PickFx b) { a.b.others = b.b.others = 0; return !std::memcmp(&a, &b, sizeof a); }

// What a fight against a group can feel of a card. A normal enemy has no settings of its own (PickOnBoss) and never the boss's half-health mark, so a card
// that only shows there does nothing. Everything the game side asks a card about is asked here, in the moods a room can bring.
static std::string Feel(const PickRun& p, bool boss) {
    std::string out;
    const PickFx f = PickSum(p, 3);
    PickMood m; PickMoodFight(m, 1, 3);
    m.play.style = 0; m.play.key = 0; m.play.stance = 0; m.play.myHp = 50;
    char b[200];
    auto say = [&] {
        const PickBuildFx& x = f.b;
        snprintf(b, sizeof b, "%d %d %d %d %d %d %d %d|", PickDealtNow(f, m, true), PickCoreNow(f), PickTakenNow(f, m, true),
                 PickKiDealtNow(f, m, true, true), f.kiTaken,
                 f.kiRegen * PickBuildRegen(x, m.play, f.seed), PickBuildHeal(x, m.play) + f.hitHeal + f.pulseHeal, PickBuildSpeed(x, m.play));
        out += b;
    };
    snprintf(b, sizeof b, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d|", f.hpCap, f.hpMult, f.healBonus, f.drain, f.noHeal, f.arts, f.burst, f.twice,
             PickLivesLeft(f, m), f.windTaker, f.spiritStart, f.spiritPulse, f.spiritKill, f.coreFury);
    out += b;
    for (int w = 0; w < kWeapons; ++w) {
        PickOnHand(m.play, w / 8, w % 2, w, w % 3);
        for (int i = 0; i < 9; ++i) {
            m.foes = i == 2 ? 3 : 1; m.spiritHigh = i == 3; m.targetBroken = i == 4;
            snprintf(b, sizeof b, "%d ", PickOnAct(m.play, f.b, (uint32_t)(100 + i / 2), i, 5, i % 3 == 0, i == 7));
            out += b;
            if (i == 7) { snprintf(b, sizeof b, "%d ", PickOnThrow(m, f)); out += b; }
            PickBeforeHit(m.play, true); say();
            PickOnHitBoss(m, f, 10, boss ? 100u : 0u); say();
            snprintf(b, sizeof b, "%d ", PickOnPulse(m, f, 1 + i % 2)); out += b; say();
            if (i == 5) { PickOnHitMe(m, f, 10, 100); out += m.melted ? "melted" : ""; }
            PickOnDrunk(m, f.medicine ? 60 : 0);
            PickOnTime(m, 4000); say();
        }
    }
    snprintf(b, sizeof b, "%d %d %d %d", f.b.pouch, f.b.ronin + f.b.last, f.b.shadow, f.b.restless);  // written in the game by the tick
    return out + b;
}

int main() {
    {   // one line for every card, no line for nothing, and the words fit the card
        int n;
        const PickRoomCard* k = PickRoomCards(&n);
        std::set<std::string> keys;
        for (int i = 0; i < n; ++i) CHECK(keys.insert(k[i].key).second && PickIndex(k[i].key) >= 0 && k[i].tag >= kTagGroups && k[i].tag <= kTagRule);
        CHECK(n == PickCount());
        for (int c = 0; c < PickCount(); ++c) {
            CHECK(PickTagOf(c) != kTagNone);
            for (int have = 0; have < 3; ++have) {
                const char* t = PickRoomText(c, have);
                CHECK(t && t[0] && std::strlen(t) <= 66);
                if (PickTagOf(c) != kTagBoss && (std::strstr(t, "oss") || std::strstr(t, "Each win") || std::strstr(t, "ext fight"))) { CHECK(!"it talks of a boss or a fight"); std::printf("  %s: %s\n", PickAt(c).key, t); }
            }
        }
    }
    // the tag of every card, against what the card really does
    for (int c = 0; c < PickCount(); ++c) {
        const PickCard& k = PickAt(c);
        PickRun none = Rooms({}), one = Rooms({}), boss = Rooms({}), bossNone = Rooms({});
        for (PickRun* p : {&none, &one, &boss, &bossNone}) { p->snow = p->wed = p->doom = p->feast = 2; p->taken[Card("shortbreath")] = 1; }  // a curse for Curse Eater
        PickRoom(boss, kFoeBoss); PickRoom(bossNone, kFoeBoss);
        if (k.once) { one.once = c; one.onceFight = 3; } else { one.taken[c] += k.max >= 2 && k.max < 9 ? 2 : 1; boss.taken[c] += 1; }
        const bool felt = Feel(one, false) != Feel(none, false);
        if (!std::strcmp(k.key, "hungryghost")) { CHECK(PickTagOf(c) == kTagGroups); continue; }  // it acts on the other cards, once
        if (felt != (PickTagOf(c) != kTagBoss)) std::printf("  %s: %s in a group\n", k.key, felt ? "felt" : "nothing");
        CHECK(felt == (PickTagOf(c) != kTagBoss));
        if (PickTagOf(c) == kTagBoss) {  // asleep: no effect and no score; awake against a boss, there or in its settings
            CHECK(PickSleeps(one, c) && Same(PickSum(one, 3), PickSum(none, 3)) && PickList(one, 3).find(std::string(k.name)) != std::string::npos && PickList(one, 3).find("waits for a boss") != std::string::npos);
            const PickFx f = PickSum(boss, 3);
            CHECK(!PickSleeps(boss, c) && f.score == PickSum(bossNone, 3).score + k.score);
            CHECK(f.bossSpeed || f.bossKi || f.bossTaken != 100 || Feel(boss, true) != Feel(bossNone, true));
            CHECK(!PickWorksIn(c, kFoeGroup) && !PickWorksIn(c, kFoeGroup | kFoeBoss) && PickWorksIn(c, kFoeBoss));
        } else CHECK(!PickSleeps(one, c) && PickWorksIn(c, kFoeGroup) && PickWorksIn(c, kFoeGroup | kFoeBoss) && PickWorksIn(c, kFoeBoss));
        if (PickTagOf(c) == kTagRule) {  // its Boss Rush rule alone would not do, or would be another one
            PickRun old = Boss({}); old.taken[c] = 1; PickRun now = Rooms({}); now.taken[c] = 1; now.doom = 2;
            CHECK(!Same(PickSum(old, 3), PickSum(now, 3)) && !(PickRoomNeed(c) & kPnBoss));
            PickMood m; PickMoodFight(m, 1, 3);
            if (k.need & kPnBoss && std::strcmp(k.key, "sealedscroll")) CHECK(PickTakenNow(PickSum(old, 3), m, true) == 100 && PickTakenNow(PickSum(now, 3), m, true) > 100);
        } else CHECK(PickRoomNeed(c) == k.need);
    }
    for (const char* k : {"twofaces", "numbhands", "sig_talons", "fasterfoe", "heavyair", "relentless", "thickhide", "fastforward"}) CHECK(PickTagOf(Card(k)) == kTagBoss);
    for (const char* k : {"heavyblows", "openstance", "brokenmask", "doomclock", "sealedscroll"}) CHECK(PickTagOf(Card(k)) == kTagRule);
    {   // what is offered: before a group never a boss card, never the player's Ki when that is infinite; a mere number only at the end; the same code, the same cards
        PickHabit h; h.ms[0] = 60000; h.weapons = 0xFFFF; h.arts = 9; h.moves = 20; h.throws = 3; PickHabit nin = h; nin.ms[1] = 90000; nin.swaps = 20;
        std::set<int> up, atBoss;
        for (int code = 1; code < 1500; ++code) for (int rare = 0; rare < 2; ++rare) for (int ahead : {(int)kFoeGroup, kFoeGroup | kFoeBoss, (int)kFoeBoss}) {
            PickRun p = Rooms({}, code); p.ahead = ahead; p.noKi = code % 2; PickRun q = p;
            const PickHabit* how = code / 2 % 2 ? &h : &nin;
            CHECK(PickDraw(p, 4, kPnAll, how, rare != 0) && PickDraw(q, 4, kPnAll, how, rare != 0) && !std::memcmp(p.offer, q.offer, sizeof p.offer));
            int curses = 0;
            for (int o : p.offer) {
                (ahead == kFoeBoss ? atBoss : up).insert(o);
                CHECK(!(ahead & kFoeGroup) || PickTagOf(o) != kTagBoss);
                CHECK(!p.noKi || !(PickAt(o).flags & kPfMyKi));
                CHECK(!(PickAt(o).flags & (kPfPlain | kPfMerged)) && !(PickAt(o).flags & kPfRare) == !rare);
                curses += PickAt(o).kind == kPkCurse;
            }
            CHECK(rare || curses >= 1);
        }
        for (const char* k : {"twofaces", "numbhands", "relentless", "heavyair", "sig_talons", "fastforward"}) { CHECK(!up.count(Card(k))); CHECK((PickAt(Card(k)).flags & kPfPlain) || atBoss.count(Card(k))); }
        for (int c = 0; c < PickCount(); ++c) if (PickTagOf(c) != kTagBoss && !(PickAt(c).flags & (kPfPlain | kPfMerged)) && std::strcmp(PickAt(c).key, "hungryghost")) { CHECK(up.count(c)); if (!up.count(c)) std::printf("  never up: %s\n", PickAt(c).key); }
        // an endless run: always three cards, the plain numbers once little else is left; PickLeft says when only the cards for one room are
        PickRun p = Rooms({}, 77); int dry = 0, plain = 0;
        for (int room = 1; room < 500; ++room) {
            const int left = PickLeft(p, kPnAll, &h);
            CHECK(PickDraw(p, room, kPnAll, &h, room % 4 == 0));
            for (int o : p.offer) { CHECK(PickTagOf(o) != kTagBoss && (p.taken[o] < PickAt(o).max || PickAt(o).once)); plain += (PickAt(o).flags & kPfPlain) != 0; if (!left) CHECK(PickAt(o).once); }
            int once = 0; for (int o : p.offer) once += PickAt(o).once; CHECK(once <= 1 || left < 3);
            if (!left && !dry) dry = room;
            int best = 0; for (int i = 0; i < kPickOffer; ++i) if (!PickAt(p.offer[i]).once) best = i;
            CHECK(PickTake(p, best) >= 0);
        }
        CHECK(dry > 30 && plain > 0);
        std::printf("run_cards_rooms: cards for the whole run last %d rooms\n", dry);
        // a game version without the boss's settings still has the cards with another rule
        CHECK(PickMay(Rooms({}), Card("brokenmask"), kPnAll & ~(uint32_t)kPnBoss, nullptr) && !PickMay(Boss({}), Card("brokenmask"), kPnAll & ~(uint32_t)kPnBoss, nullptr));
    }
    {   // damage above 100 % counts once: at the hit in a run of rooms, in the boss's settings in Boss Rush
        const PickFx r = PickSum(Rooms({"heavyblows", "heavyblows"}), 1), b = PickSum(Boss({"heavyblows", "heavyblows"}), 1);
        PickMood m; PickMoodFight(m, 1, 1);
        CHECK(PickTakenNow(r, m, true) == 130 && PickTakenNow(b, m, true) == 100 && PickTakenNow(r, m, false) == 130);
        N3RushCfg c{}; c.on = 1; c.basePct = c.hpPct = c.dmgPct = c.recoveryPct = 100; N3RushCfg d = c;
        PickOnBoss(c, r); PickOnBoss(d, b); CHECK(c.dmgPct == 100 && d.dmgPct == 130);
        CHECK(PickTakenNow(PickSum(Rooms({"brokenmask", "brokenmask", "brokenmask"}), 1), m, true) == 70);
    }
    {   // Doom Clock counts cleared rooms, not time; it stops growing, starts again with a new card, and time does nothing
        PickRun p = Rooms({"doomclock"}); PickMood m; PickMoodFight(m, 1, 0); PickOnTime(m, 900000);
        CHECK(PickTakenNow(PickSum(p, 0), m, true) == 100 && PickList(p, 0) == "Score 0  x1.20\nDoom Clock");
        for (int i = 0; i < 4; ++i) PickWon(p, i, 60000);
        CHECK(PickSum(p, 4).taken == 120 && PickList(p, 4, nullptr).find("Doom Clock: enemies +20%") != std::string::npos);
        PickMoodFight(m, 1, 4); CHECK(PickList(p, 4, &m).find("Doom Clock: enemies +20%") != std::string::npos);
        ++p.taken[Card("doomclock")]; CHECK(PickSum(p, 4).taken == 140);
        p.doom = 100000; CHECK(PickSum(p, 4).taken == 300);
        p.taken[Card("doomclock")] = 0; PickWon(p, 4, 0); CHECK(!p.doom && PickSum(p, 5).taken == 100);
        PickRun b = Boss({"doomclock"}); PickWon(b, 0, 0); CHECK(!b.doom && PickSum(b, 1).doom == 1 && PickSum(b, 1).taken == 100);
        p = Rooms({"doomclock", "deathsbargain"}); p.doom = 5; m = PickMood{}; PickMoodFight(m, 1, 2); m.livesUsed = 1; PickSettle(p, m, 2); CHECK(!p.doom);
    }
    {   // Sealed Scroll: never a rule about the boss's speed, never the same one twice, the same for the same code
        for (int code = 1; code < 400; ++code) {
            std::set<std::string> s;
            for (int k = 0; k < PickScrollMost(1); ++k) { const PickScroll& a = PickScrollAt(code, 3, k, 1); PickFx f; a.add(f); CHECK(!f.bossSpeed && !std::strstr(a.name, "boss") && s.insert(a.name).second && &a == &PickScrollAt(code, 3, k, 1)); }
            CHECK((int)s.size() == PickScrollMost(1));
        }
        PickRun p = Rooms({}, 9); p.taken[Card("sealedscroll")] = 8; const PickFx f = PickSum(p, 2); CHECK(!f.bossSpeed && f.hpCap == 50 && f.noHeal && f.taken == 150);
        CHECK(PickScrollMost(0) == kScrolls);
    }
    {   // the words on the card and in the list
        PickRun p = Rooms({"perfectionist"}); p.once = Card("nohealing"); p.onceFight = 2;
        CHECK(!std::strcmp(PickCardFace(p, Card("nohealing"), 0).foot, "Next room only. Score +30%") && !std::strcmp(PickCardFace(p, Card("perfectionist"), 0).text, "Now 80% more, and 5 perfect Ki Pulses in a row bring it back."));
        CHECK(PickList(p, 2) == "Score 0  x1.40\nNo Healing (this room)\nPerfectionist");
        PickMood m; PickMoodFight(m, 1, 2); PickOnTime(m, 16000);
        CHECK(PickList(Rooms({"tides"}), 2, &m).find("Tides: theirs, 14 s") != std::string::npos && PickList(Boss({"tides"}), 2, &m).find("Tides: the boss's, 14 s") != std::string::npos);
        CHECK(PickList(Rooms({"eclipse"}), 2, &m).find("Eclipse: theirs") != std::string::npos);
    }
    {   // a Boss Rush run is what it was: no card sleeps, nothing is left out, its own words
        for (int c = 0; c < PickCount(); ++c) {
            PickRun p = Boss({}); p.taken[c] = 1;
            CHECK(!PickSleeps(p, c) && PickTextOf(p, c, 0) == PickAt(c).text && !PickSum(p, 1).b.rooms);
            if (!(PickAt(c).flags & kPfMerged) && std::strcmp(PickAt(c).key, "hungryghost")) CHECK(PickMay(Boss({}), c, kPnAll, nullptr) == (c < PickBossCount()));
        }
    }
    {   // the shared watches: a death is an edge, a gate that never clears ends the wait, a pause never does
        DeathEdge d; CHECK(!d.Step(true, false) && !d.Step(true, true) && !d.Step(false, false) && d.Step(true, false) && !d.Step(true, false));
        GateWait g; bool ch; CHECK(!g.Step("a", 1000, &ch) && ch && !g.Step("a", 1000 + kGateWaitMaxMs - 1, &ch) && !ch && g.Step("a", 1000 + kGateWaitMaxMs, &ch) && !g.Step("a", 900000, &ch, true) && !g.Step("", 900001, &ch));
        char b[32]; CHECK(!std::strcmp(TimeText(3725000, b, sizeof b), "1:02:05") && !std::strcmp(TimeText(65430, b, sizeof b), "1:05.4"));
    }
    std::printf("run_cards_rooms: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
