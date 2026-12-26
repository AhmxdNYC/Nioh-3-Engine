// What is left after a run's end (src: bossrush_end_calc.h, bossrush_hud_calc.h). Pure, offline, built and run by build.bat. One worker tick is
// 33 ms, as in the game. In 2.0.28 the Defeated card stayed over the next fight and A no longer closed it.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "../../bossrush/bossrush_ident.h"
#include "../../common/boss_run/bossrush_end_calc.h"
#include "../../common/boss_run/bossrush_hud_calc.h"
using namespace brush;
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Run Fresh() {
    std::vector<Entry> e(2);
    e[0].id = "R0001"; e[0].name = "Alpha"; e[1].id = "R0002"; e[1].name = "Beta";
    Run r; Begin(r, e, "Test", 1000); Posted(r, 1100); Started(r);
    return r;
}
// the driver's end: the card and the scene, one tick after another
struct End {
    Run r; EndCard card; EndScene scene; EndNow now; uint64_t t = 0; int ends = 0; std::string why;
    void Over(Outcome o) {
        const bool was = r.Active();
        if (o == kDiedEnd) Died(r, t); else Finish(r, o, t, "x");
        ends += was && !r.Active();
        EndCardOpen(card, t, 0); EndSceneOpen(scene, now);
    }
    bool Tick(bool a = false, bool canPress = true) {  // true = the card is on screen
        t += 33;
        if (const char* w = EndSceneStep(scene, now, t)) { why = w; card.open = false; }
        if (card.open) EndCardTick(card, t, canPress, a);
        static N3RushHud h; HudInputs in; in.summaryUntil = EndCardUntil(card);
        return FillHud(r, t, in, h);
    }
    void Run_(uint64_t ms) { for (const uint64_t e = t + ms; t < e;) Tick(); }
    bool Back(uint64_t ms) { for (const uint64_t e = t + ms; t < e;) if (Tick()) return true; return false; }
};
static End Make(Outcome o, bool bossStands) {
    End x; x.t = 50000; x.r = Fresh();
    x.now.posted = 4; x.now.fights = 7; x.now.bossActive = bossStands; x.now.trips = N3TRIPS_ST_HOME | N3TRIPS_ST_ARRIVED;
    x.Over(o);
    return x;
}

int main() {
    const Outcome all[] = {kDiedEnd, kCleared, kAborted, kFailed};
    for (Outcome o : all) for (int boss = 0; boss < 2; ++boss) {
        // every end: once, the card up, gone by itself after 12 s, never back
        { End x = Make(o, boss != 0); CHECK(x.ends == 1 && x.r.phase == kDone && !x.r.Active());
          x.Run_(1700); x.now.bossActive = false; x.now.trips |= N3TRIPS_ST_RUNNING; CHECK(x.Tick());  // Training fades the boss out: still this end
          x.Run_(600); x.now.trips &= ~N3TRIPS_ST_RUNNING; CHECK(x.Tick() && x.scene.open);
          x.Run_(9000); CHECK(x.Tick()); x.Run_(1000); CHECK(!x.Tick() && !x.Back(60000));
          CHECK(x.scene.open);  // "Fight again" still starts the run over
          Died(x.r, x.t); Finish(x.r, kAborted, x.t, "again"); Won(x.r, x.t); CHECK(x.r.outcome == o); }  // a run ends once
        // A at any moment
        { End x = Make(o, boss != 0); x.Run_(5000); CHECK(!x.Tick(true) || x.card.st.closed); x.Run_(400); CHECK(!x.Tick() && !x.Back(30000) && x.scene.open); }
        // whatever begins next closes it at once, for good
        const struct { const char* what; void (*go)(EndNow&); uint64_t ms; } next[] = {
            {"a new fight began", [](EndNow& n) { ++n.posted; }, 40}, {"a new fight began", [](EndNow& n) { ++n.fights; }, 40},
            {"a new fight began", [](EndNow& n) { n.bossActive = true; }, 40},
            {"a trip began", [](EndNow& n) { n.trips |= N3TRIPS_ST_PENDING | N3TRIPS_ST_RUNNING; }, 40},
            {"a return began", [](EndNow& n) { n.trips |= N3TRIPS_ST_RETURNING; }, 40},
            {"a load began", [](EndNow& n) { n.loading = true; }, 600}, {"no player", [](EndNow& n) { n.player = false; }, 600}};
        for (const auto& k : next) {
            End x = Make(o, boss != 0); x.Run_(2000); x.now.bossActive = false; x.Run_(2000);
            const EndNow before = x.now; k.go(x.now); x.Run_(k.ms);
            CHECK(x.why == k.what && !x.Tick() && !x.scene.open);
            x.now = before; CHECK(!x.Back(60000) && !x.scene.open);
        }
        // a load flag of a few frames is no load
        { End x = Make(o, boss != 0); x.Run_(2000); x.now.loading = true; x.Run_(300); x.now.loading = false; CHECK(x.Tick() && x.scene.open);
          x.now.loading = true; x.Run_(300); CHECK(x.Tick()); }
    }
    // "Fight again" / a new run: the same bosses, nothing kept of the old run; never while a run is on
    { Run r = Fresh(); CHECK(Restart(r).empty()); Won(r, 5000); Posted(r, 9000); Started(r); Died(r, 12000);
      const std::vector<Entry> e = Restart(r); CHECK(e.size() == 2 && e[0].id == "R0001" && e[1].id == "R0002");
      for (const Entry& x : e) CHECK(!x.cleared && !x.deaths && !x.splitMs);
      const std::string label = r.label; CHECK(Begin(r, e, label, 20000) && r.phase == kQueued && !r.cur && !r.Cleared() && r.Elapsed(20000) == 0 && r.label == "Test"); }
    // Start with this menu open: the pause is the menu's
    CHECK(!StartBlocked(nullptr, true) && !StartBlocked("", false) && !StartBlocked("paused", true) && StartBlocked("paused", false) && StartBlocked("loading", true));
    // leaving the arena: a load, then 3 s somewhere else. Not a cutscene's load, not the run's own trip, not a walk out of the box
    { LeftWatch w; uint64_t t = 1000; bool left = false;
      for (; t < 20000; t += 33) left = left || w.Step(true, false, true, false, t);
      CHECK(!left);
      for (; t < 30000; t += 33) left = left || w.Step(true, true, false, false, t);
      CHECK(!left);
      const uint64_t in = t; for (; !left && t < 60000; t += 33) left = w.Step(true, false, true, false, t);
      CHECK(left && t - in >= kLeftMs && t - in < kLeftMs + 100); }
    { LeftWatch w; w.Step(true, true, true, false, 1000); CHECK(!w.Step(true, false, true, true, 2000) && !w.Step(true, false, true, false, 9000) && !w.Step(true, false, true, false, 19000)); }
    { LeftWatch w; w.Step(true, true, true, false, 1000); w.Step(false, true, true, false, 1033); CHECK(!w.Step(true, false, true, false, 9000) && !w.Step(true, false, true, false, 19000)); }
    // a boss posted with its trip is no fight until the trip is over: in 2.0.28 "Fighting" began 70 ms after the post, under the loading screen
    CHECK(!FightBegan(false, false, true, true) && FightBegan(false, false, true, false) && FightBegan(false, true, true, true) && FightBegan(true, false, false, true) && !FightBegan(false, false, false, false));
    { Run r = Fresh(); r.phase = kQueued; Posted(r, 0); CHECK(!StartTimedOut(r, 120000) && StartTimedOut(r, 120001) && !StartTimedOut(r, 120001, true) && StartTimedOut(r, 300001, true)); }
    // the driver uses them
    { std::ifstream f("../common/boss_run/bossrush_driver.h", std::ios::binary); std::stringstream ss; ss << f.rdbuf(); const std::string d = ss.str();
      for (const char* k : {"brush::EndSceneStep(g_rushScene, RushEndNow(), now)", "brush::EndSceneOpen(g_rushScene, RushEndNow());", "g_trips->again_take(BR_ID) && RushAgain()",
                            "brush::FightBegan(", "g_rushLeft.Step(", "RushSceneClose(why);\n            else RushGateHold();", "\n    RushGateDrop();\n}"}) CHECK(d.find(k) != std::string::npos);
      // a new run starts full, also Fight again (RushAgain -> RushBegin); nobody asks between its bosses, and the end of the run takes the wish back
      std::ifstream f2("../common/boss_run/menu/boss_rush_menu.h", std::ios::binary); std::stringstream s2; s2 << f2.rdbuf(); const std::string m = s2.str();
      const size_t b = m.find("bool RushBegin("), e = m.find("\n}", b), at = m.find("TripsRefill(true)");
      CHECK(b != std::string::npos && at > b && at < e && m.find("TripsRefill(true)", at + 1) == std::string::npos && d.find("TripsRefill(true)") == std::string::npos);
      CHECK(m.find("if (TripsFightAgain(\"Return page\") || RushAgain())") != std::string::npos);  // its own page asks the Trips tool like every other way in
      const size_t r = d.find("void RushEnd("), off = d.find("TripsRefill(false)"); CHECK(r != std::string::npos && off > r && off < d.find("\n}", r)); }
    printf("rush_end_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
