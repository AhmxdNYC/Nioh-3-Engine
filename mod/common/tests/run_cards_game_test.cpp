// run_cards_game_test.cpp - common/run_cards_game.h in a mod that is not Boss Rush: a run of rooms in a small stand-in game (run_cards_world.h). The cards do
// what they say on hits, health and Ki, boss cards sleep in a group, a choice that cannot be shown waits and can be taken in the menu, and at the end
// everything is the game's own again. Built by bossrush/build.bat.
#include "run_cards_world.h"
#include "../run_cards_draw.h"
#include "../run_watch_calc.h"

static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

namespace roguetest {
#define RUN_CARDS_OWNER "RunTest"
#define RUN_CARDS_TITLE "Run test"
#define RUN_CARDS_LAYER 5
#include "../run_cards_build.h"
#include "../run_cards_game.h"
struct { bool on = false, fight = false; int room = 0, foeSent = 0; } g_run;
bool RcActive() { return g_run.on; }
bool RcFighting() { return g_run.on && g_run.fight; }
int RcFight() { return g_run.room; }
std::string RcWhere(int fight) { return "room " + std::to_string(fight + 1); }
bool RcFoePart() { return false; }  // nobody can change a boss here
void RcFoeSoon() { ++g_run.foeSent; }
bool RcTripBusy() { return false; }
bool RcCanPress() { return g_canPress != 0; }
int RcFreeHealth() { return g_freeHealth; }

void Pass(int n = 1) { for (int i = 0; i < n; ++i) { Frame(16); Frame(16); RunCardsTick(g_now); } }
void Give(const char* key, int n = 1) { const int i = n3run::PickIndex(key); CHECK(i >= 0); if (i >= 0) g_pk.taken[i] += n; Pass(); }
void Start() { WorldReset(); g_run = {}; g_run.on = true; RunCardsBegin(true, 4711, true); Pass(40); }
void Room(int foe) { g_run.fight = true; n3run::PickRoom(g_pk, foe); Pass(2); }
void Clear() { RunCardsWon(g_run.room, 60000); g_run.fight = false; ++g_run.room; Pass(2); }
bool Said(const char* what) { return g_trace.find(what) != std::string::npos; }

void Test() {
    ToolsReset();
    {   // a group: damage both ways at the hit, no boss card does a thing, half health of an enemy is nothing
        Start(); CHECK(g_pk.rooms && g_pkCan == (n3run::kPnAll & ~(uint32_t)n3run::kPnBoss));  // everything but the boss's own settings
        Room(n3run::kFoeGroup);
        CHECK(Hit(true, 1000, false) == 1000 && Hit(false, 1000, false) == 1000);
        Give("heavyblows"); CHECK(Hit(false, 1000, false) == 1150 && Hit(true, 1000, false) == 1000);
        Give("sharpedge"); CHECK(Hit(true, 1000, false) == 1120);
        Give("firmguard"); CHECK(KiHit(false, 100.f) == 75.f && KiHit(true, 100.f) == 100.f);
        Give("twofaces"); Give("sig_talons"); SetHand(0, 0, 14, 1); Pass(80);
        At<uint64_t>(g_foeSt, 0x58) = 20000; CHECK(Hit(true, 1000, true) == 1120 && Hit(true, 1000, true) == 1120 && Hit(false, 1000, true) == 1150);  // even one that carries the mark
        CHECK(RunCardsList().find("Two Faces: waits for a boss") != std::string::npos);
        Give("doomclock"); Hp() = 10000; Clear(); Room(n3run::kFoeGroup); CHECK(Hit(false, 1000, false) == 1200);  // 15 % and one cleared room
        Clear();
        // the boss: they wake up, and its half counts
        At<uint64_t>(g_foeSt, 0x58) = 50000; Hp() = 10000; Room(n3run::kFoeBoss);
        CHECK(Hit(true, 1000, true) == 560); At<uint64_t>(g_foeSt, 0x58) = 24000; Hit(true, 1000, false); CHECK(Hit(true, 1000, true) == 560 && Hit(true, 1000, true) > 2240);
        CHECK(g_pk.score > 0);
        g_run.on = false; Pass(3); CHECK(Hit(true, 1000, true) == 1000 && Hit(false, 1000, false) == 1000);
    }
    {   // health held back comes back however the run ends; healing cards heal; nothing while something else holds the health
        Start(); Room(n3run::kFoeGroup); Give("glasscannon"); Pass(2); CHECK(Hp() == 5000);
        g_run.on = false; Pass(3); CHECK(Hp() == 10000);
        Start(); Room(n3run::kFoeGroup); Give("livingpulse"); Hp() = 5000; Pulse(true); CHECK(Hp() == 5300); Pulse(false); CHECK(Hp() == 5300);
        g_freeHealth = 1; Give("glasscannon"); Pass(2); CHECK(Hp() == 5300); g_freeHealth = 0; g_run.on = false; Pass(3);
    }
    {   // Death's Bargain in a group: the deadly hit leaves 1 health, the other cards and the clock are gone
        Start(); Room(n3run::kFoeGroup); Give("deathsbargain"); Give("doomclock"); g_pk.doom = 3; Pass(); Hp() = 500; Hit(false, 900, false); CHECK(Hp() == 1);
        Pass(); CHECK(!g_pk.taken[n3run::PickIndex("deathsbargain")] && !g_pk.taken[n3run::PickIndex("doomclock")] && !g_pk.doom && g_run.foeSent > 0);
        RunCardsDied(0); g_run.on = false; Pass(3);
    }
    {   // a choice waits for ever while nothing can be drawn; nothing that is pressed then counts; the picture comes back; the menu can take it any time
        Start(); Room(n3run::kFoeGroup); Clear();
        const n3run::PickHabit h = PkHabit();
        CHECK(n3run::PickDraw(g_pk, 1, g_pkCan, &h)); RunPickOpened(g_now); RunPickLog(1);
        auto step = [&](int n) { bool all = true; for (int i = 0; i < n; ++i) { Pass(); all = RunPickStep(g_now, 1, "Next: room 2", 0) && all; } return all; };
        CHECK(step(30) && g_pkUp && !g_pic.empty());
        g_live = 0; g_pad = 0x1000; CHECK(step(20000) && n3run::PickOpen(g_pk) && !g_pkUp && g_pk.done == 0);  // over ten minutes
        g_live = 1; CHECK(step(40) && n3run::PickOpen(g_pk) && g_pkUp && !g_pic.empty());                       // A is still down: it takes nothing
        CHECK(g_trace.find("it waits, and it is in the menu") == g_trace.rfind("it waits, and it is in the menu"));  // said once
        g_canPress = 0; CHECK(step(3) && !g_pkUp && n3run::PickOpen(g_pk)); g_canPress = 1;                      // a menu is open: its rows are there
        for (int i = 0; i < 3; ++i) CHECK(n3run::PickFaceOf(g_pk, i).name[0]);
        const int want = g_pk.offer[2]; CHECK(RunPickTake(2) && !n3run::PickOpen(g_pk) && (g_pk.taken[want] || g_pk.once == want));
        g_pad = 0;
        // the same with the pad, once the overlay is back
        Room(n3run::kFoeGroup); Clear(); CHECK(n3run::PickDraw(g_pk, 2, g_pkCan, &h)); RunPickOpened(g_now); g_live = 0; step(500); g_live = 1; step(30);
        const int second = g_pk.offer[2]; g_pad = 2; step(1); g_pad = 0; step(1); g_pad = 0x1000; step(1); g_pad = 0;
        CHECK(!n3run::PickOpen(g_pk) && !g_pkUp && g_toast.find(n3run::PickAt(second).name) == 0);
        // a mod that wants a limit still has one (Boss Rush: 5 s)
        CHECK(n3run::PickDraw(g_pk, 3, g_pkCan, &h)); RunPickOpened(g_now); g_live = 0; int n = 0; while (RunPickStep(g_now, 3, "", 5000) && n < 1000) { Pass(); ++n; }
        CHECK(n > 150 && n < 165 && !n3run::PickOpen(g_pk) && g_pk.done == 3); g_live = 1;
        g_run.on = false; Pass(3);
    }
    {   // the picture for a mod's own three places: doors
        PkView v = RunPickBlank(); snprintf(v.head, sizeof v.head, "Choose a door");
        const char* const doors[3] = {"Four Footsoldiers", "An Elite", "Rest"};
        for (int i = 0; i < 3; ++i) { snprintf(v.face[i].name, sizeof v.face[i].name, "%s", doors[i]); snprintf(v.face[i].text, sizeof v.face[i].text, "Reward: a card"); }
        RunPickOpened(g_now); int got = -9; g_pad = 0;
        for (int i = 0; i < 40 && got < 0; ++i) { g_now += 33; g_pad = i == 25 ? 1 : i == 30 ? 0x1000 : 0; got = RunPickInput(g_now); if (got == kSawNothing) RunPickShow(v); }
        CHECK(got == 0 && !g_pic.empty()); g_canPress = 0; CHECK(RunPickInput(g_now) == kSawAway); g_canPress = 1; g_live = 0; CHECK(RunPickInput(g_now) == kSawNoOverlay); g_live = 1; g_pad = 0; RunPickClose(); CHECK(!g_pkUp);
    }
    CHECK(Said("log RunTest: run picks: judge") && Said("hp_add 4 50 RunTest") && Said("hooks_want") && Said("need RunTestPicks 2") && Said("need RunTestPicks 0") && !Said("BossRush") && !Said("Boss Rush"));
}
}  // namespace roguetest

int main() {
    roguetest::Test();
    std::printf("run_cards_game: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
