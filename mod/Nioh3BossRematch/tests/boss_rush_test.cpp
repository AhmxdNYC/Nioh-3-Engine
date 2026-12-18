// Boss Rush v1 pure rules (boss_rematch/boss_rush_core.h), offline: custom list parse / edit, state file, presets from the catalogue,
// run state transitions, win / death observers. Build: cl /EHsc /std:c++17 /I.. tests\boss_rush_test.cpp; run with the catalogue path.
#include <cstdio>
#include <fstream>
#include <sstream>
#include "boss_rematch/boss_rush_core.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace brush;
using V = std::vector<std::string>;

static std::string Tsv(const std::vector<std::vector<std::string>>& rows) {
    std::string t = "# test\nid\tname\tregion\troute\treplay_mission_id\tmission_class\tstage_mission\tfight_conf\twarning\n";
    for (const auto& r : rows) { for (size_t i = 0; i < r.size(); ++i) { if (i) t += '\t'; t += r[i]; } t += '\n'; }
    return t;
}
int main(int argc, char** argv) {
    // ---- ids / custom list ----
    CHECK(ValidId("R15FF") && ValidId("XYoki") && ValidId("a_1") && !ValidId("") && !ValidId("R1 5") && !ValidId("R|1") && !ValidId(std::string(24, 'A')));
    CHECK(ParseList("") == V{});
    CHECK(ParseList("R1CBC|R15FF") == (V{"R1CBC", "R15FF"}));
    CHECK(ParseList(" R1CBC , R15FF;; R7B35 \r\n") == (V{"R1CBC", "R15FF", "R7B35"}));
    CHECK(ParseList("R1CBC|bad-id|R1CBC|R15FF") == (V{"R1CBC", "R15FF"}));  // invalid and repeated ids dropped
    {
        std::string many;
        for (int i = 0; i < 40; ++i) many += "B" + std::to_string(i) + "|";
        CHECK((int)ParseList(many).size() == kMaxEntries);
    }
    CHECK(JoinList({"R1CBC", "bad id", "R15FF"}) == "R1CBC|R15FF" && JoinList({}).empty());
    CHECK(ParseList(JoinList({"A1", "B2", "C3"})) == (V{"A1", "B2", "C3"}));
    {
        V l;
        CHECK(AddEntry(l, "A1") == kAdded && AddEntry(l, "B2") == kAdded && AddEntry(l, "A1") == kAddDup && AddEntry(l, "x y") == kAddBad);
        CHECK(l == (V{"A1", "B2"}));
        CHECK(MoveAt(l, 1, -1) == 0 && l == (V{"B2", "A1"}));
        CHECK(MoveAt(l, 0, -1) == 0 && l == (V{"B2", "A1"}));  // already first
        CHECK(MoveAt(l, 1, 1) == 1 && MoveAt(l, 5, 1) == -1);
        CHECK(RemoveAt(l, 0) && l == V{"A1"} && !RemoveAt(l, 3) && !RemoveAt(l, -1));
        V full;
        for (int i = 0; i < kMaxEntries; ++i) CHECK(AddEntry(full, "E" + std::to_string(i)) == kAdded);
        CHECK(AddEntry(full, "Z") == kAddFull && (int)full.size() == kMaxEntries);
    }
    // ---- state file ----
    {
        Settings s; s.custom = {"R15FF", "R7B35"}; s.preset = kGauntlet; s.overlay = false;
        Settings t;
        CHECK(LoadText(SaveText(s), t) && t.custom == s.custom && t.preset == kGauntlet && !t.overlay);
        CHECK(SaveText(s).find("on_death") == std::string::npos);  // the death setting is gone
        Settings o;  // a v1 file with on_death: the line is ignored, the rest still loads
        CHECK(LoadText("preset=dlc\non_death=retry\noverlay=0\n", o) && o.preset == kDlc && !o.overlay);
        Settings o2;
        CHECK(!LoadText("on_death=end\n", o2) && o2.preset == kStory && o2.overlay);
        Settings d;
        CHECK(!LoadText("junk\nfoo=bar\npreset=nope\non_death=maybe\n", d) && d.preset == kStory && d.overlay && d.custom.empty());
        CHECK(LoadText("preset = custom\ncustom = A1 | B2 | A1\n", d) && d.preset == kCustom && d.custom == (V{"A1", "B2"}));
    }
    // ---- presets from a synthetic catalogue ----
    {
        const std::string text = Tsv({
            {"R0001", "Alpha", "Sengoku", "R", "0x0001", "main", "100", "high", "-"},
            {"R0002", "Beta & Gamma", "Sengoku", "R", "0x0002", "main", "100", "high", "-"},
            {"R0003", "Delta", "Sengoku", "R", "0x0003", "main", "100", "high", "-"},
            {"R0004", "Eps", "Heian", "R", "0x0004", "main", "100", "high", "Known bug"},          // warning: never in a preset
            {"R0005", "Zeta", "Heian", "R", "0x0005", "main", "100", "high", "-"},
            {"R0006", "Eta", "Heian", "R", "0x0006", "named-linked-battle", "100", "high", "-"},  // not 'main'
            {"R0007", "Theta", "Keian DLC", "R", "0x0007", "main", "100", "high", "-"},
            {"R0008", "Iota", "Keian DLC", "R", "0x0008", "optional-crucible-story", "100", "high", "-"},
            {"R0009", "Kappa", "Rift", "R", "0x0009", "prologue", "100", "high", "-"},
            {"R000A", "Lambda", "Heian", "R", "0x000A", "main", "-", "-", "-"},                  // no Fight now start point
            {"D000B", "Mu", "Heian", "D", "0x000B", "main", "100", "high", "-"},                 // not route R
            {"XNu", "Nu", "Heian", "X", "-", "-", "-", "-", "-"},
        });
        std::vector<rcore::Row> rows;
        CHECK(rcore::ParseCatalogue(text, rows) == 12);
        CHECK(!strcmp(rows[0].missionClass, "main") && !strcmp(rows[8].missionClass, "prologue") && !rows[11].missionClass[0]);
        CHECK(PresetIds(kStory, rows) == (V{"R0009", "R0001", "R0002", "R0003", "R0005"}));
        CHECK(PresetIds(kDlc, rows) == V{"R0007"});
        CHECK(PresetIds(kGauntlet, rows) == (V{"R0003", "R0005"}));  // last single-boss main fight of Sengoku, then Heian
        CHECK(PresetIds(kCustom, rows).empty());
        CHECK(!strcmp(PresetName(kStory), "Main story") && !strcmp(PresetName(9), "?") && !strcmp(PresetKey(kDlc), "dlc"));
        CHECK(PresetIds(kStory, {}).empty());
    }
    // ---- presets from the shipped catalogue (argv[1]) ----
    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        std::stringstream ss; ss << f.rdbuf();
        std::vector<rcore::Row> rows;
        const int n = rcore::ParseCatalogue(ss.str(), rows);
        CHECK(n > 50);
        for (int p = 0; p < kCustom; ++p) {
            const V ids = PresetIds(p, rows);
            std::printf("preset %s (%d):", PresetName(p), (int)ids.size());
            for (const auto& id : ids) for (const auto& r : rows) if (id == r.id) std::printf(" %s=%s;", r.id, r.name);
            std::printf("\n");
            CHECK(!ids.empty() && (int)ids.size() <= kMaxEntries);
            for (const auto& id : ids) {  // every preset id is a catalogue row with a Fight now route and no warning
                const rcore::Row* row = nullptr;
                for (const auto& r : rows) if (id == r.id) row = &r;
                CHECK(row && row->route == rcore::kR && row->fightStart && !row->warning[0]);
            }
        }
        const V story = PresetIds(kStory, rows), dlc = PresetIds(kDlc, rows), g = PresetIds(kGauntlet, rows);
        CHECK(story.front() == "RC1D9" && IndexOf(story, "R1CBC") == 1 && IndexOf(story, "RB24D") < 0);  // prologue first; the warned row is left out
        for (const auto& id : dlc) CHECK(IndexOf(story, id) < 0);
        CHECK(IndexOf(dlc, "RF8CE") >= 0 && IndexOf(dlc, "R1359") >= 0);
        CHECK(g.size() >= 3 && g.size() <= 6);
    }
    // ---- run state ----
    {
        Run r;
        CHECK(!Begin(r, {}, "x", 10) && r.phase == kIdle);
        std::vector<Entry> es(3);
        es[0].id = "A"; es[0].name = "Alpha"; es[1].id = "B"; es[1].name = "Beta"; es[2].id = "C"; es[2].name = "Gamma";
        CHECK(Begin(r, es, "Main story", 1000) && r.Active() && r.phase == kQueued && r.cur == 0 && r.Total() == 3);
        CHECK(!Begin(r, es, "again", 1001));  // one run at a time
        CHECK(WantPost(r, 1000));
        Posted(r, 1100);
        CHECK(r.phase == kStarting && !WantPost(r, 2000) && !StartTimedOut(r, 1100 + kStartTimeoutMs) && StartTimedOut(r, 1101 + kStartTimeoutMs));
        Started(r);
        CHECK(r.phase == kFighting);
        CHECK(Won(r, 61000) && r.phase == kQueued && r.cur == 1 && r.e[0].cleared && r.e[0].splitMs == 60000);
        CHECK(NextInSecs(r, 61000) == 4 && NextInSecs(r, 61001) == 4 && NextInSecs(r, 62000) == 3 && NextInSecs(r, 64001) == 1 && NextInSecs(r, 65000) == 0);  // Next: in 4..1
        CHECK(!WantPost(r, 61000) && WantPost(r, 61000 + kBetweenMs) && r.Segment(62000) == 1000 && r.Elapsed(62000) == 61000);
        CHECK(!Won(r, 62000) && !Died(r, 62000));  // queued: no fight to win or die in
        Posted(r, 66000); Started(r);
        CHECK(Won(r, 91000) && r.e[1].splitMs == 30000 && r.cur == 2);
        Posted(r, 96000); Started(r);
        CHECK(Won(r, 101000) && r.phase == kDone && r.outcome == kCleared && !r.Active() && r.Cleared() == 3 && r.Elapsed(999999) == 100000);
        CHECK(r.Current() && r.Current()->id == "C" && r.Segment(200000) == 0);
        Finish(r, kAborted, 300000, "late");  // a finished run stays finished
        CHECK(r.outcome == kCleared && r.tEnd == 101000);
        // a death always ends the run, and nothing afterwards (the game's retry, Training's auto-retry, a later kill) continues it
        CHECK(Begin(r, es, "Gauntlet", 5) && r.phase == kQueued && r.deaths == 0 && r.Cleared() == 0);
        Posted(r, 10); Started(r);
        CHECK(Won(r, 20) && r.cur == 1);
        Posted(r, 30); Started(r);
        CHECK(Died(r, 40) && r.phase == kDone && !r.Active() && r.outcome == kDiedEnd && r.e[1].deaths == 1 && r.Cleared() == 1);
        CHECK(!strcmp(r.why, "Died to Beta (2/3)") && !strcmp(OutcomeText(r.outcome), "Died") && r.Elapsed(99999) == 35);
        CHECK(!Died(r, 50) && !Won(r, 60) && !WantPost(r, 99999) && NextInSecs(r, 41) == 0);
        Posted(r, 70); Started(r);
        CHECK(r.phase == kDone && r.cur == 1 && r.Cleared() == 1 && r.deaths == 1);
        // a death on the first boss, still starting
        CHECK(Begin(r, es, "Custom", 100) && WantPost(r, 100));
        Posted(r, 110);
        CHECK(Died(r, 120) && r.outcome == kDiedEnd && !strcmp(r.why, "Died to Alpha (1/3)"));
        // abort while queued, then a fresh run
        CHECK(Begin(r, es, "Custom", 50) && !Died(r, 55) && r.Active());  // queued: no fight to die in
        Finish(r, kAborted, 60, "ended from the menu");
        CHECK(r.phase == kDone && r.outcome == kAborted && !strcmp(OutcomeText(r.outcome), "Ended") && !strcmp(r.why, "ended from the menu"));
        CHECK(Begin(r, es, "Custom", 70) && r.Active());
    }
    // ---- win observer ----
    {
        WinWatch w;
        CHECK(!w.Step(1, 1, false, 100));          // not armed
        w.Arm(5);
        CHECK(!w.Step(5, 3, true, 100));           // boss mode on, no end yet
        CHECK(!w.Step(6, 3, false, 200));          // end seen: settling
        CHECK(!w.Step(6, 3, false, 200 + kWinSettleMs - 1));
        CHECK(w.Step(6, 3, false, 200 + kWinSettleMs) && !w.armed);
        CHECK(!w.Step(7, 3, false, 99999));        // fires once
        // a multi-phase fight: the next BossBattleMode starts inside the settle window, so the first end is not the win
        w.Arm(10);
        CHECK(!w.Step(11, 4, false, 1000) && !w.Step(11, 5, true, 2000) && !w.Step(11, 5, true, 9000));
        CHECK(!w.Step(12, 5, false, 10000) && w.Step(12, 5, false, 10000 + kWinSettleMs));
        // Training's roster still pending: held, the settle starts again when it lets go
        w.Arm(0);
        CHECK(!w.Step(1, 1, false, 100) && !w.Step(1, 1, false, 100 + kWinSettleMs, kWinSettleMs, true));
        CHECK(!w.Step(1, 1, false, 200 + kWinSettleMs) && w.Step(1, 1, false, 100 + 2 * kWinSettleMs));
        w.Arm(3); w.Disarm();
        CHECK(!w.Step(9, 9, false, 1 << 30));
    }
    // ---- death observer ----
    {
        DeathEdge d;
        CHECK(!d.Step(true, false));               // first sample dead (a load into a dead state): no edge
        CHECK(!d.Step(true, true) && d.Step(true, false) && !d.Step(true, false));
        CHECK(!d.Step(false, true) && !d.Step(true, true) && !d.Step(false, false) && d.Step(true, false));  // unknown never counts
        d.Reset();
        CHECK(!d.Step(true, false));
    }
    // ---- time text ----
    {
        char b[24];
        CHECK(!strcmp(TimeText(0, b, sizeof b), "0:00.0") && !strcmp(TimeText(61234, b, sizeof b), "1:01.2") && !strcmp(TimeText(3725000, b, sizeof b), "1:02:05"));
    }
    // ---- Rush modifiers: source contract (run from mod/Nioh3BossRematch, as build.bat does) ----
    // The rush page shows the Boss Matches page's own pre-pick rows (AddBossFightItems, the same item ids), so the same row text,
    // handlers and saved values apply to every rush fight. No copy of their logic, no death setting left.
    {
        auto slurp = [](const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
        auto count = [](const std::string& s, const std::string& w) { int k = 0; for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++k; return k; };
        const std::string menu = slurp("../boss_rematch/menu/boss_rush_menu.h"), rem = slurp("../boss_rematch/rematch.cpp");
        CHECK(!menu.empty() && !rem.empty());
        CHECK(count(menu, "AddBossFightItems(add);") == 2);  // idle page and running page
        const size_t pg = rem.find("static void ItemsPageRematch(ItemAdd& add) {");
        CHECK(pg != std::string::npos && rem.find("AddBossFightItems(add);", pg) < rem.find("add.BossList()", pg));  // Boss Matches: the same rows, before the boss list
        CHECK(menu.find("bool IsRushItem(int item) { return item >= kItRushStart && item < 0xF5800; }") != std::string::npos);  // rush handlers never take a modifier row
        for (const char* w : {"DeathCfgToggle", "LvSyncToggle", "NoFinToggle", "TuneStep", "Nioh3Training_SetDeathCfg", "Nioh3Training_SetNoFinisher", "Nioh3Training_SetTuning"})
            CHECK(menu.find(w) == std::string::npos);  // no second copy of their logic
        CHECK(menu.find("kItRushDeath") == std::string::npos && menu.find("onDeath") == std::string::npos);
        // the modifier ids are outside the rush item range (fight rules are negative, Practice stats 0xD0000+)
        CHECK(rem.find("constexpr int kItDeathCut = -20") != std::string::npos);
    }
    std::printf("boss rush: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
