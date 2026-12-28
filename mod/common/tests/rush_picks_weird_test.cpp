// rush_picks_weird_test.cpp - Boss Rush "Run picks", the odd cards (common/run_cards_fight_calc.h, run_cards_calc.h): what each does in a fight, what
// a second and third copy changes, cards that act on other cards, and that nothing is left when the fight, the card or the run is gone.
#include <cstdio>
#include <cstring>
#include <set>
#include "common/bossrush_difficulty_calc.h"
#include "common/tests/boss_run_ident.h"
#include "common/boss_run/bossrush_picks_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
static int Card(const char* key) { const int i = PickIndex(key); CHECK(i >= 0); return i < 0 ? 0 : i; }
static PickRun With(std::initializer_list<const char*> keys, int code = 1) { PickRun p; PickStart(p, true, code); for (const char* k : keys) ++p.taken[Card(k)]; return p; }
static const PickFx F;  // no card: the hit itself
static PickMood Mood(int fight = 1) { PickMood m; PickMoodFight(m, 1, fight); return m; }
static int Dealt(const PickFx& f, const PickMood& m) { return PickDealtNow(f, m, true); }
static int Taken(const PickFx& f, const PickMood& m) { return PickTakenNow(f, m, true); }

int main() {
    {   // no odd card: a fight, whatever happens in it, changes nothing; outside a fight no odd card does anything
        PickFx none; PickMood m = Mood();
        for (int i = 0; i < 50; ++i) {
            PickOnTime(m, 9000); PickOnHitBoss(m, F, 1, 100); PickOnHitMe(m, none, 1, 100); CHECK(!PickOnPulse(m, none, 1 + i % 2));
            CHECK(Dealt(none, m) == 100 && Taken(none, m) == 100 && PickSave(m, none, 500, 100) == 500);
        }
        CHECK(!m.melted && !m.charged && !m.livesUsed);
        for (int i = 0; i < PickCount(); ++i) {
            PickRun p = With({}); p.taken[i] = 3; const PickFx f = PickSum(p, 1);
            CHECK(PickDealtNow(f, m, false) == f.dealt && PickTakenNow(f, m, false) == (f.taken < 100 ? f.taken : 100));
        }
    }
    {   // a new fight and a new run start from nothing; used lives stay for the run only
        PickMood m = Mood(1); m.torn = m.half = true; m.ms = 5; m.livesUsed = 1;
        PickMoodFight(m, 1, 1); CHECK(m.torn);
        PickMoodFight(m, 1, 2); CHECK(!m.torn && !m.half && !m.ms && m.livesUsed == 1);
        PickMoodFight(m, 2, 2); CHECK(!m.livesUsed && m.run == 2);
    }
    {   // Perfectionist: one hit turns it; only the second copy can bring it back
        const PickFx one = PickSum(With({"perfectionist"}), 1), two = PickSum(With({"perfectionist", "perfectionist"}), 1);
        PickMood m = Mood(); CHECK(Dealt(one, m) == 140 && Dealt(two, m) == 180);
        PickOnHitMe(m, one, 50, 100); CHECK(Dealt(one, m) == 60 && Dealt(two, m) == 60);
        PickMood n = m;
        for (int i = 0; i < 9; ++i) PickOnPulse(m, one, 2);
        CHECK(Dealt(one, m) == 60);
        for (int i = 0; i < 4; ++i) PickOnPulse(n, two, 2);
        CHECK(Dealt(two, n) == 60); PickOnPulse(n, two, 1);
        for (int i = 0; i < 4; ++i) PickOnPulse(n, two, 2);
        CHECK(Dealt(two, n) == 60); PickOnPulse(n, two, 2); CHECK(Dealt(two, n) == 180);
    }
    {   // Two Faces: the boss's half turns it, and only that
        const PickFx f = PickSum(With({"twofaces"}), 1); PickMood m = Mood();
        CHECK(Dealt(f, m) == 50 && Taken(f, m) == 50);
        PickOnHitBoss(m, F, 51, 100); PickOnHitBoss(m, F, 10, 0); CHECK(Dealt(f, m) == 50);
        PickOnHitBoss(m, F, 50, 100); CHECK(Dealt(f, m) == 200 && Taken(f, m) == 200);
        PickOnHitBoss(m, F, 100, 100); CHECK(Dealt(f, m) == 200);  // the next phase's full bar does not turn it back
        const PickFx d = PickSum(With({"twofaces", "twofaces"}), 1); CHECK(Dealt(d, m) == 300 && Dealt(d, Mood()) == 33);
    }
    {   // Drunken Monk: a bad pulse loads one hit, a perfect one costs health
        const PickFx f = PickSum(With({"drunkenmonk"}), 1), g = PickSum(With({"drunkenmonk", "drunkenmonk"}), 1); PickMood m = Mood();
        CHECK(Dealt(f, m) == 100 && !PickOnPulse(m, f, 1) && Dealt(f, m) == 200 && Dealt(g, m) == 300);
        CHECK(!PickOnPulse(m, f, 0)); PickOnHitBoss(m, F, 9, 10); CHECK(Dealt(f, m) == 100);
        CHECK(PickOnPulse(m, f, 2) == 40 && PickOnPulse(m, g, 2) == 80 && Dealt(f, m) == 100);
    }
    {   // Tides and Doom Clock run on fight time
        const PickFx f = PickSum(With({"tides"}), 1), g = PickSum(With({"tides", "tides"}), 1); PickMood m = Mood();
        CHECK(Dealt(f, m) == 150 && Taken(f, m) == 100); PickOnTime(m, 14999); CHECK(Dealt(f, m) == 150);
        PickOnTime(m, 1); CHECK(Dealt(f, m) == 100 && Taken(f, m) == 150 && PickNote("tides", f, m) == "the boss's, 15 s");
        PickOnTime(m, -5); PickOnTime(m, 1000); CHECK(Dealt(g, m) == 100 && Taken(g, m) == 180); PickOnTime(m, 8000); CHECK(Dealt(g, m) == 180 && Taken(g, m) == 100);
        const PickFx d = PickSum(With({"doomclock"}), 1), e = PickSum(With({"doomclock", "doomclock"}), 1);
        m = Mood(); PickOnTime(m, 119999); CHECK(Taken(d, m) == 100 && Taken(e, m) == 160); PickOnTime(m, 1); CHECK(Taken(d, m) == 110);
        PickOnTime(m, 10000); CHECK(Taken(d, m) == 120 && PickNote("doomclock", d, m) == "boss +20%"); PickOnTime(m, 900000); CHECK(Taken(d, m) == 300 && Dealt(d, m) == 100);
    }
    {   // Loaded Dice: the same code rolls the same, one in six; one roll stays for its whole hit; the boss rolls only with two
        PickRun p = With({"loadeddice"}, 42), q = With({"loadeddice", "loadeddice"}, 42), r = With({"loadeddice"}, 43);
        const PickFx f = PickSum(p, 1), g = PickSum(q, 1), h = PickSum(r, 1); PickMood m = Mood();
        int six = 0, other = 0, boss = 0;
        for (int i = 0; i < 6000; ++i) {
            const int d = Dealt(f, m);
            CHECK((d == 400 || d == 75) && d == Dealt(f, m) && Dealt(g, m) == (d == 400 ? 550 : 75) && Taken(f, m) == 100);
            six += d == 400; other += d != Dealt(h, m); boss += Taken(g, m) == 400;
            PickOnHitBoss(m, F, 9, 10); PickOnHitMe(m, f, 9, 10);
        }
        CHECK(six > 850 && six < 1150 && boss > 850 && boss < 1150 && other > 1000);
        CHECK(PickSum(p, 1).seed != PickSum(p, 2).seed);
    }
    {   // Bad Medicine: healing goes the other way, never below 10 %, and makes strong; between fights healing heals
        const PickFx f = PickSum(With({"badmedicine"}), 1); PickHp w; PickMood m = Mood();
        auto sip = [&] { const int d = (int)w.drunk; w.drunk -= d; PickOnDrunk(m, d); };
        CHECK(!PickHpStep(w, 1, 500, 1000, f, true, 0, 16));
        CHECK(PickHpStep(w, 1, 530, 1000, f, true, 0, 16) == 470); sip(); CHECK(Dealt(f, m) == 100);
        CHECK(PickHpStep(w, 1, 490, 1000, f, true, 0, 16) == 450); sip(); CHECK(Dealt(f, m) == 160);
        PickOnTime(m, 19999); CHECK(Dealt(f, m) == 160); PickOnTime(m, 1); CHECK(Dealt(f, m) == 100);
        CHECK(!PickHpStep(w, 1, 300, 1000, f, true, 0, 16));                       // a boss's hit is just that
        CHECK(PickHpStep(w, 1, 300, 1000, f, true, 30, 16) == 270);                // the healing cards turn round too
        CHECK(PickHpStep(w, 1, 900, 1000, f, true, 0, 16) == 100 && PickHpStep(w, 1, 700, 1000, f, true, 0, 16) == 100);
        CHECK(!PickHpStep(w, 1, 50, 1000, f, true, 0, 16) && PickHpStep(w, 1, 80, 1000, f, true, 0, 16) == 50);
        CHECK(!PickHpStep(w, 1, 900, 1000, f, false, 0, 16) && !PickHpStep(w, 1, 1000, 1000, f, false, 0, 16));
        CHECK(!PickHpStep(w, 1, 1000, 1000, PickFx{}, true, 0, 16) && !PickHpStep(w, 1, 0, 1000, f, true, 0, 16));
        PickHp x; CHECK(PickHpStep(x, 1, 500, 1000, PickFx{}, true, -40, 16) == 460 && PickHpStep(x, 1, 110, 1000, PickFx{}, true, -40, 16) == 100 && !PickHpStep(x, 1, 60, 1000, PickFx{}, true, -40, 16));
    }
    {   // Death's Bargain: one hit, one life, however often it is asked; the cards go, a second bargain stays
        PickRun p = With({"deathsbargain", "deathsbargain", "glasscannon", "snowball", "fasterfoe"}); p.snow = 3; p.once = Card("paperdoll"); p.onceFight = 1; p.score = 700;
        PickFx f = PickSum(p, 1); PickMood m = Mood();
        CHECK(PickSave(m, f, 99, 100) == 99 && !m.livesUsed && PickSave(m, f, 900, 0) == 900);
        CHECK(PickSave(m, f, 100, 100) == 99 && PickSave(m, f, 500, 100) == 99 && PickSave(m, f, 7, 1) == 0 && m.livesUsed == 1 && PickLivesLeft(f, m) == 1);
        CHECK(PickSettle(p, m, 1) == 2 && !PickSettle(p, m, 1));
        int held = 0; for (int t : p.taken) held += t;
        CHECK(held == 1 && p.taken[Card("deathsbargain")] == 1 && p.once < 0 && !p.snow && p.score == 700 && PickSum(p, 1).hpCap == 100);
        f = PickSum(p, 1); CHECK(PickLivesLeft(f, m) == 1);
        PickOnTime(m, 1500); PickMoodFight(m, 1, 2); CHECK(PickLivesLeft(f, m) == 1 && PickSave(m, f, 100, 100) == 99 && PickSettle(p, m, 2) == 2);
        f = PickSum(p, 2); PickOnTime(m, 1500); CHECK(!PickLivesLeft(f, m) && PickSave(m, f, 100, 100) == 100 && !p.taken[Card("deathsbargain")]);
        PickStart(p, true, 1); CHECK(!p.livesUsed);
    }
    {   // Snowball: grows per win, melts once a hit leaves the player low; the fight it melted in does not count
        PickRun p = With({"snowball"}); PickWon(p, 0, 300000); PickWon(p, 1, 300000); CHECK(PickSum(p, 2).dealt == 120 && PickList(p, 2) == "Score 1,900  x0.95\nSnowball: +20%");
        PickFx f = PickSum(p, 2); PickMood m = Mood(2);
        PickOnHitMe(m, f, 25, 100); CHECK(!PickSettle(p, m, 2)); PickOnHitMe(m, f, 24, 100);
        CHECK(!PickSettle(p, m, 3) && PickSettle(p, m, 2) == 1 && !PickSettle(p, m, 2) && PickSum(p, 2).dealt == 100);
        PickWon(p, 2, 300000); CHECK(!p.snow); PickWon(p, 3, 300000); CHECK(PickSum(p, 4).dealt == 110);
        ++p.taken[Card("snowball")]; f = PickSum(p, 4); CHECK(f.dealt == 120); m = Mood(4); PickOnHitMe(m, f, 49, 100); CHECK(m.melted);
        PickRun q = With({}); PickWon(q, 0, 0); CHECK(!q.snow);
    }
    {   // cards that look at the other cards
        CHECK(PickSum(With({"brokenmask"}), 1).taken == 120 && PickSum(With({"brokenmask", "brokenmask"}), 1).taken == 140);
        const PickFx w = PickSum(With({"brokenmask", "brokenmask", "brokenmask"}), 1); CHECK(w.taken == 70 && w.dealt == 140 && w.score == 45);
        CHECK(PickSum(With({"lonewolf"}), 1).dealt == 160 && PickSum(With({"lonewolf", "ironskin", "ironskin"}), 1).dealt == 130 && PickSum(With({"lonewolf", "lonewolf", "ironskin"}), 1).dealt == 190);
        PickRun many = With({"lonewolf"}); many.taken[Card("ironskin")] = 20; CHECK(PickSum(many, 1).dealt == 20);
        PickRun e = With({"curseeater", "fasterfoe", "fasterfoe", "thickhide"}); CHECK(PickSum(e, 1).dealt == 130 && !PickSum(e, 1).pulseHeal);
        ++e.taken[Card("curseeater")]; CHECK(PickSum(e, 1).dealt == 160 && PickSum(e, 1).pulseHeal == 30);
        e.once = Card("nohealing"); e.onceFight = 2; CHECK(PickSum(e, 2).dealt == 180 && PickSum(e, 1).dealt == 160);
        const PickFx s = PickSum(With({"fastforward"}), 1); CHECK(s.bossSpeed == 15 && s.mySpeed == 15);
        PickRun d = With({}); d.once = Card("paperdoll"); d.onceFight = 1; PickHp h;
        CHECK(PickSum(d, 1).hpCap == 1 && PickScorePct(PickSum(d, 1)) == 300 && PickHpStep(h, 1, 1000, 1000, PickSum(d, 1), true, 0, 16) == 10 && PickHpStep(h, 1, 10, 1000, PickSum(d, 2), false, 0, 16) == 1000);
    }
    {   // Sealed Scroll: another rule every fight, the same for the same code, more copies = more different rules, closed until the fight starts
        std::set<std::string> all;
        for (int code = 1; code < 60; ++code)
            for (int fight = 1; fight < 6; ++fight) {
                std::set<std::string> t; for (int k = 0; k < kScrolls; ++k) t.insert(PickScrollAt(code, fight, k).name);
                CHECK((int)t.size() == kScrolls && !std::strcmp(PickScrollAt(code, fight, 0).name, PickScrollAt(code, fight, 0).name));
                all.insert(PickScrollAt(code, fight, 0).name);
                PickRun p = With({"sealedscroll"}, code); PickFx a = PickSum(p, fight), b = a; b.scroll = 0; b.score = 0; b.seed = 0;
                const PickFx none; CHECK(std::memcmp(&b, &none, sizeof b) != 0);
            }
        CHECK((int)all.size() == kScrolls);
        PickRun p = With({"sealedscroll", "sealedscroll"}, 7);
        CHECK(PickList(p, 1).find("Sealed Scroll x2: ???") != std::string::npos); p.shown = 1;
        CHECK(PickList(p, 1).find(PickScrollText(p, 1, 2)) != std::string::npos && PickList(p, 2).find("???") != std::string::npos);
    }
    {   // Hungry Ghost: only with two other cards; one goes, another doubles; the same code does the same; never itself
        const int g = Card("hungryghost");
        CHECK(!PickGhostCan(With({"ironskin", "ironskin", "hungryghost"})) && PickGhostCan(With({"ironskin", "readyarts"})) && PickGhostCan(With({"ironskin", "sharpedge"})));
        std::set<int> ate;
        for (int code = 1; code < 200; ++code) {
            PickRun p = With({"ironskin", "ironskin", "readyarts", "snowball", "hungryghost"}, code); p.snow = 2; p.fight = 3; p.offer[0] = g;
            PickRun q = p; CHECK(PickTake(p, 0) == g && PickTake(q, 0) == g && !std::memcmp(p.taken, q.taken, sizeof p.taken));
            CHECK(p.taken[g] == 2 && p.ate >= 0 && p.doubled >= 0 && p.ate != p.doubled && p.ate != g && p.doubled != g && p.doubled != Card("readyarts"));
            CHECK(!p.taken[p.ate] && p.taken[p.doubled] == (p.doubled == Card("ironskin") ? 4 : 2) && p.snow == (p.ate == Card("snowball") ? 0 : 2));
            ate.insert(p.ate);
            PickRun few; PickStart(few, true, code); PickDraw(few, 1, kPnAll); for (int o : few.offer) CHECK(o != g);
        }
        CHECK(ate.size() == 3);
        PickRun c = With({"ironskin", "readyarts"}); c.taken[Card("ironskin")] = 6; PickGhost(c, 1); CHECK(c.taken[Card("ironskin")] == kPickHeldMax);
    }
    {   // every card, held far too often, at any moment of a fight: the numbers stay in bounds
        PickRun p = With({}); for (int i = 0; i < PickCount(); ++i) p.taken[i] = kPickHeldMax;
        const PickFx f = PickSum(p, 1); PickMood m = Mood();
        for (int i = 0; i < 400; ++i) {
            PickOnTime(m, 1700); PickOnPulse(m, f, i % 3); PickOnDrunk(m, 20); if (i % 5 == 0) PickOnHitBoss(m, F, 400 - (uint64_t)i, 400); if (i % 7 == 0) PickOnHitMe(m, f, 5, 10);
            CHECK(Dealt(f, m) >= 10 && Dealt(f, m) <= 5000 && Taken(f, m) >= 10 && Taken(f, m) <= 2000);
        }
        N3RushCfg c{}; c.size = (int)sizeof c; c.version = N3RUSH_VERSION; c.on = 1; c.basePct = 100; c.hpPct = 100; c.dmgPct = 100; c.recoveryPct = 100;
        PickOnBoss(c, f); CHECK(c.basePct <= N3RUSH_SPEED_MAX && c.hpPct <= 200 && c.dmgPct <= 300 && c.recoveryPct >= 10);
        CHECK(PickList(With({"perfectionist"}), 1, nullptr) == "Score 0  x1.10\nPerfectionist" && PickList(With({"perfectionist"}), 1, &m) == "Score 0  x1.10\nPerfectionist: broken");
        CHECK(!std::strcmp(PickText(PickAt(Card("brokenmask")), 2), PickAt(Card("brokenmask")).three) && PickText(PickAt(Card("sharpedge")), 2) == PickAt(Card("sharpedge")).text);
    }
    {   // on top of Nightmare: the cards add to the boss's speed and damage, Thick Hide and an elite fight to its Ki, nothing to its health, event speeds or chains (Relentless: shorter turns for the player); without the run it is the plain tier again
        const N3RushCfg n = BuildRushCfg(DiffMods(kDiffNightmare), 0, 1);
        N3RushCfg c = n; PickOnBoss(c, PickSum(With({"fastforward", "fastforward", "fasterfoe", "relentless", "twofaces", "tides", "doomclock", "kibreaker", "heavyblows"}), 1));
        CHECK(c.basePct == n.basePct + 37 && c.kiPct == 250 && c.kiPct == n.kiPct && c.recoveryPct == 30 && c.dmgPct == n.dmgPct * 115 / 100);
        CHECK(c.cancelChancePct == n.cancelChancePct && c.cancelCdMs == n.cancelCdMs && c.chancePct == n.chancePct + 15 && N3RushClampI(c.chancePct, 0, 100) == c.chancePct && c.slowPct == n.slowPct && c.odPct == n.odPct);
        const PickFx f = PickSum(With({"kibreaker", "kibreaker", "kibreaker"}), 1); CHECK(f.kiDealt == 160 && f.kiDealt * 100 / n.kiPct == 64);  // three Ki Breakers no longer beat Nightmare's Ki (250 %)
        const auto ki = [&](PickRun r, bool elite) { if (elite) r.elite = 1; N3RushCfg k = n; PickOnBoss(k, PickSum(r, 1)); CHECK(k.hpPct == n.hpPct); return k.kiPct; };
        CHECK(ki(With({"thickhide"}), false) == 300 && ki(With({"thickhide", "thickhide", "thickhide"}), false) == 400 && ki(With({}), true) == 350 && ki(With({"thickhide", "thickhide", "thickhide"}), true) == 400);
        N3RushCfg p = n; PickOnBoss(p, PickSum(With({}), 1)); CHECK(!std::memcmp(&p, &n, sizeof p));
    }
    std::printf("rush_picks_weird: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
