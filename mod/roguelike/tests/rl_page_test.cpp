// rl_page_test.cpp - Roguelike: the page (rl_page.h) through its provider table as the menu calls it, the records (rl_records_calc.h) and the three pictures (the choice with gear
// and doors, the HUD, the end card). With a folder name it writes the pictures there as .bmp, over a stand-in for the game behind them.
#include "rl_scenes.h"
#include "../../common/tests/reset_fake.h"
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if (!(c)) { if (++fails < 40) std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

namespace roguelike {
uint64_t g_ses = 0; N3PageSnapshotV4 g_snap; std::string g_all;
void Look() {
    memset(&g_snap, 0, sizeof g_snap); N3PageSnapshot* s = (N3PageSnapshot*)&g_snap; s->size = sizeof g_snap; s->version = N3PAGES_SNAPSHOT_VERSION_TALL;
    CHECK(RlPages_copy(g_ses, s, sizeof g_snap) == N3PG_OK);
    g_all.clear(); for (uint32_t i = 0; i < g_snap.row_count; ++i) { g_all += i < N3PAGES_MAX_ROWS ? s->rows[i].text : g_snap.more_rows[i - N3PAGES_MAX_ROWS].text; g_all += '\n'; }
    CHECK(strlen(s->footer) + 1 < sizeof s->footer);  // no help text is cut
}
bool Has(const char* t) { Look(); return g_all.find(t) != std::string::npos; }
size_t At(const char* t) { Look(); return g_all.find(t); }
void Do(uint32_t a) { Look(); const N3PageSnapshot* s = (const N3PageSnapshot*)&g_snap; CHECK(RlPages_post(g_ses, s->generation, a) == N3PG_OK); }
bool Go(int id) { for (int i = 0; i < 80; ++i) { Look(); if (g_rlPageKit.sel[g_rlPageKit.depth - 1] == id) return true; Do(N3PG_DOWN); } return false; }
void Open(int scene) { SetScene(scene); Do(N3PG_OPEN); }
bool Closed() { Look(); return (((N3PageSnapshot*)&g_snap)->flags & N3PG_F_CLOSE_REQ) != 0; }

const N3ResetOwner kTestOwner = {sizeof kTestOwner, 0, "Roguelike", "Roguelike", nullptr, [](int32_t p) -> int32_t { return RlCfgDiffer(p != 0); }, [](int32_t p) -> int32_t { RlCfgReset(p != 0); return 0; }, nullptr};
void ResetStart() { static N3Reset r; r.api = fakereset::Api(); r.id = r.api->add(&kTestOwner); r.owner = &kTestOwner; g_rlPageKit.reset = r; }
void Pages() {
    SceneData(); ResetStart(); SetScene(0); CHECK(RlPages_attach(1, &g_ses) == N3PG_OK && !strcmp(RlPages_provider.title, "Roguelike"));
    // before a run: how to play, Start, then the choices, the rare rows last
    Open(kScNone); Look(); CHECK(g_rlPageKit.sel[0] == kRwPlay && Has("How to play\t< Full run >") && At("How to play") < At("Start a run") && At("Start a run") < At("Class\t") && At("Class\t") < At("Difficulty\t") && At("Difficulty\t") < At("Run code\t") && At("Run code\t") < At("Records\t") && At("Records\t") < At("HUD\t"));
    CHECK(Go(kRwStart)); Do(N3PG_ACCEPT); CHECK(g_shot.starts == 1 && Closed());
    Open(kScNone); CHECK(Go(kRwStart)); snprintf(g_shot.v.no, sizeof g_shot.v.no, "load your character first"); CHECK(Has("not now") && Has("Load your character first.")); Do(N3PG_ACCEPT); CHECK(!g_shot.starts && !Closed());
    Open(kScNone); CHECK(Go(kRwClass)); Do(N3PG_RIGHT); CHECK(RlCfgGet().cls == 1 && Has("< Ninja >")); Do(N3PG_LEFT); Do(N3PG_LEFT); CHECK(RlCfgGet().cls == 2);
    Do(N3PG_ACCEPT); CHECK(Has("chosen") && g_rlPageKit.sel[1] == kRwPick + 2 && Has("Onmyo Mage starts with") && Has("Talismans: Fire, Sloth, Barrier") && Has("Elixirs: 5")); CHECK(Go(kRwPick)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().cls == 0 && g_rlPageKit.depth == 1);
    CHECK(Go(kRwTier)); Do(N3PG_LEFT); CHECK(RlCfgGet().tier == 3 && Has("Nightmare")); Do(N3PG_ACCEPT); CHECK(RlCfgGet().tier == 0);
    CHECK(At("Difficulty\t") < At("Boss rhythm (Beta)\t[OFF]") && At("Boss rhythm (Beta)") < At("Run code") && Go(kRwRhythm)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().rhythm == 1 && Has("Boss rhythm (Beta)\t[ON]")); Do(N3PG_LEFT); CHECK(!RlCfgGet().rhythm && strlen(RlpHelp(&g_rlPageKit, kPgRoot, kRwRhythm)) < 239);
    CHECK(Go(kRwCode) && !Has("Code\t< [")); Do(N3PG_ACCEPT); CHECK(RlCfgGet().code == 12345 && Has("My own")); CHECK(Go(kRwDigits)); Do(N3PG_ACCEPT); Do(N3PG_RIGHT); CHECK(RlCfgGet().code == 13345); CHECK(Go(kRwCode)); Do(N3PG_RIGHT); CHECK(!RlCfgGet().code);
    // who you play: a new character has a class, my build has none; the code says which it is
    Open(kScNone); CHECK(At("How to play") < At("Who you play") && At("Who you play") < At("Start a run") && Has("< New character >")); CHECK(Go(kRwWho)); Do(N3PG_RIGHT); CHECK(RlCfgGet().who == 1 && RlCfgCls(RlCfgGet()) == rl::kMine && Has("< My build >") && !Has("Class\t")); CHECK(Go(kRwStart)); Look();
    Open(kScAgain); CHECK(Has("again: 07315")); CHECK(Go(kRwLast)); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().who && RlCfgGet().code == 7315); g_shot.v.end.cls = rl::kMine; CHECK(Has("again: M07315")); CHECK(Go(kRwLast)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().who == 1 && Has("Code M") && !Has("last run's code")); RlCfgSet(RlCfg{});
    Open(kScAgain); CHECK(Has("Last run: 23 rooms, 4 bosses, 18:32")); CHECK(Go(kRwLast)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().code == 7315 && !Has("last run's code"));
    CHECK(Go(kRwRecords)); Do(N3PG_ACCEPT); CHECK(Has("Best runs") && At("Best runs") < At("With help from Training") && Has("Samurai, Default\t31 rooms in")); Do(N3PG_BACK);
    CHECK(Go(kRwHud)); Do(N3PG_ACCEPT); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().hud && Has("[OFF]")); CHECK(Go(kRwHudX)); Do(N3PG_LEFT); CHECK(RlCfgGet().x == 980); CHECK(Go(kRwHudSize)); Do(N3PG_RIGHT); CHECK(RlCfgGet().scale == 115);
    CHECK(Has("Reset this page") && Go(N3PK_RESET + kPgHud)); fakereset::g_run = true; Do(N3PG_ACCEPT); CHECK(RlCfgGet().x == 980); fakereset::g_run = false;  // not during a run
    Do(N3PG_ACCEPT); CHECK(RlCfgGet().hud && RlCfgGet().x == 990 && RlCfgGet().scale == 100); Do(N3PG_BACK); CHECK(g_rlPageKit.depth == 1);
    // the whole mod: asks first; the run code stays
    { RlCfg c = RlCfgGet(); c.cls = 2; c.tier = 3; c.who = 0; c.code = 7315; RlCfgSet(c); } CHECK(At("HUD\t") < At("Reset this mod") && Go(N3PK_RESET)); Do(N3PG_ACCEPT); CHECK(RlCfgGet().tier == 3); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().tier && !RlCfgGet().cls && RlCfgGet().code == 7315);
    CHECK(At("HUD\t") < At("Load the next room early\t[ON]") && Go(kRwEarly)); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().early && Has("early\t[OFF]")); Do(N3PG_RIGHT); CHECK(RlCfgGet().early == 1 && strlen(RlpHelp(&g_rlPageKit, kPgRoot, kRwEarly)) < 239);
    // the last run still leaves: the next one can be asked for, and taken back
    Open(kScLeaving); g_shot.v.again = false; CHECK(Has("Start a new run")); Do(N3PG_ACCEPT); CHECK(g_shot.agains == 1 && Has("The next run is coming")); Do(N3PG_ACCEPT); CHECK(!g_shot.v.again && !g_shot.starts);
    // after a death, still in the arena: a new run or the way back, both at once
    Open(kScRest); CHECK(Has("Start a new run") && Has("Back to my character") && Has("starts right here") && !Has("End the run") && !Has("title")); Do(N3PG_ACCEPT); CHECK(g_shot.agains == 1 && !g_shot.starts && !g_shot.leaves && Closed());
    Open(kScRest); CHECK(Go(kRwReally)); Do(N3PG_ACCEPT); CHECK(g_shot.leaves == 1 && !g_shot.agains && Closed()); Open(kScRest); CHECK(Go(kRwWho)); Do(N3PG_RIGHT); CHECK(RlCfgGet().who == 1 && Has("when your own character is loaded again") && !Has("Class")); RlCfgSet(RlCfg{});
    // a run: the choice first
    Open(kScDoors); Look(); CHECK(g_rlPageKit.sel[0] == kRwTake && At("Choose a door") < At("Your build") && At("Your build") < At("End the run") && At("End the run") < At("Records") && !Has("Start a run"));
    for (int i = 0; i < 3; ++i) CHECK(Has(g_shot.v.face[i].name));
    CHECK(Go(kRwTake + 1)); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 1 && Closed());
    Open(kScGear); CHECK(Has("Take: ") && Has("Keep: ")); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 0 && !Closed());
    Open(kScTwo); CHECK(Has("You already carry two") && Has("Swap out the ") && Has("Leave it") && !Has("Take: ") && !Has("Keep: ")); CHECK(Go(kRwTake + 1)); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 1);
    for (int i = 0; i < 3; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); CHECK(strstr(h, i < 2 ? "A: it goes, the new weapon takes its place." : "A: keep yours.") && strlen(h) < 239); }
    CHECK(Go(kRwBuild)); Do(N3PG_ACCEPT); CHECK(Has("Second weapon, level 28") && strstr(RlpHelp(&g_rlPageKit, kPgBuild, kRwSecond), rl::WeaponName(g_shot.r.second[0].weapon)));
    Open(kScSecond); CHECK(Has("Take or keep") && Has("Take: ") && Has("Leave it") && Has("Second weapon") && strstr(RlpHelp(&g_rlPageKit, kPgRoot, kRwTake), "you lose nothing"));
    // the shop: a row under the doors that does not close the menu, then what there is and the way back
    Open(kScDoors); g_shot.v.choice = 4; g_shot.have = 1500; rl::ShopSee(g_shot.shop, 2, 2000); Faces(); Look(); CHECK(Has("Spend Amrita") && Has("You have 1,500")); CHECK(Go(kRwTake + 3)); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 3 && !Closed());
    g_shot.v.state = kRlShop; Faces(); Look(); CHECK(Has("New Rewards") && Has("One Elixir") && Has(" Amrita") && Has("Back to the Doors") && !Has("Choose a door"));
    for (int i = 0; i < 4; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); CHECK(h[0] && strlen(h) < 239); }
    CHECK(Go(kRwTake + 1)); Do(N3PG_ACCEPT); CHECK(g_shot.took3 == 1 && !Closed());
    Open(kScPick); CHECK(Has("Choose a weapon") && Has(g_shot.v.face[2].name));
    Open(kScHold); CHECK(!Has("Your build") && Has("End the run") && Has("The game saves"));
    Open(kScFight); CHECK(Has("3 left")); CHECK(Go(kRwEnd)); Do(N3PG_ACCEPT); CHECK(Has("End the run?") && g_rlPageKit.sel[1] == kRwStay); Do(N3PG_ACCEPT); CHECK(!g_shot.leaves && g_rlPageKit.depth == 1);
    Do(N3PG_ACCEPT); CHECK(Go(kRwReally)); Do(N3PG_ACCEPT); CHECK(g_shot.leaves == 1 && Closed());
    // the doors of many runs: the whole help of each is there
    for (int code = 1; code <= 300; ++code) {
        Open(kScDoors); g_shot.r = Played(code * 31, code % 3, code % 40, false); Faces();
        for (int i = 0; i < 3; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); const bool fits = strlen(h) < 239; CHECK(fits); if (!fits) printf("  %d: %s\n", (int)strlen(h), h); }
    }
    // the build of many runs: every thing the player has is a row with a help text, and nothing is cut
    for (int code = 1; code <= 60; ++code) for (int cls = 0; cls < rl::kClasses; ++cls) {
        Open(kScFight); g_shot.r = Played(code * 97, cls, code % 40, false); CHECK(Go(kRwBuild)); Do(N3PG_ACCEPT);
        N3PkSink s; static N3PkLine line[N3PK_MAXROWS]; s.line = line; s.n = 0; s.cap = N3PK_MAXROWS; RlpBuild(&s); int things = 0, have = 0;
        for (int i = 0; i < s.n; ++i) { CHECK(strlen(line[i].text) < 100); if (line[i].id < 0) continue; const char* h = RlpHelp(&g_rlPageKit, kPgBuild, line[i].id); CHECK(h[0] && strlen(h) < 240); things += line[i].id < kRwGear; }
        for (int d = 0; d < rl::kDefs; ++d) have += g_shot.r.rank[d] > 0;
        CHECK(things == have && things > 0);
    }
}
rl::Meta g_own;
void MetaPage() {  // the upgrades: the switch first, then what can be bought, dear and cheap; nothing is cut
    Open(kScNone); CHECK(!Has("Upgrades\t"));  // no Embers here: no row
    g_rlp.meta = [](rl::Meta* o) { *o = g_own; }; g_rlp.metaBuy = [](int i) { return rl::MetaBuy(g_own, i); }; g_rlp.metaRefund = [] { return rl::MetaRefund(g_own); };
    g_own = rl::Meta{}; g_own.embers = 100; g_own.miles = 1; Open(kScNone); CHECK(Has("Upgrades\ton, 100 upgrade points") && At("Difficulty\t") < At("Upgrades\t") && At("Upgrades\t") < At("Run code\t"));
    CHECK(Go(kRwMeta)); CHECK(strlen(RlpHelp(&g_rlPageKit, kPgRoot, kRwMeta)) < 239); Do(N3PG_ACCEPT); Look(); CHECK(g_rlPageKit.depth == 2 && g_rlPageKit.sel[1] == kRwMetaOn && Has("Use my upgrades\t[ON]") && Has("You have 100 upgrade points") && !Has("Give all") && Has("Beat one act boss in a run: done") && Has(": 400 upgrade points"));
    CHECK(At("Use my upgrades") < At("One more Elixir") && At("Second accessory or soul core") < At("Milestones"));
    for (int i = 0; i < rl::kMetaCount; ++i) { CHECK(Go(kRwMetaBuy + i)); const char* h = RlpHelp(&g_rlPageKit, kPgMeta, kRwMetaBuy + i); CHECK(!strcmp(h, rl::MetaAt(i).text) && strlen(h) < 239); }
    CHECK(Go(kRwMetaBuy + rl::kMetaFlask)); Do(N3PG_ACCEPT); CHECK(g_own.embers == 40 && g_own.rank[rl::kMetaFlask] == 1 && Has("One more Elixir, 1 of 1\tcomplete")); Do(N3PG_ACCEPT); Do(N3PG_LEFT); CHECK(g_own.embers == 40 && g_own.rank[rl::kMetaFlask] == 1);
    CHECK(Go(kRwMetaRefund) && Has("A: +60 upgrade points")); CHECK(strlen(RlpHelp(&g_rlPageKit, kPgMeta, kRwMetaRefund)) < 239); Do(N3PG_ACCEPT); CHECK(g_own.embers == 100 && !g_own.rank[rl::kMetaFlask] && !Has("Give all"));
    for (int& r : g_own.rank) r = rl::kMetaMaxRank; g_own.embers = 123456789; CHECK(Has("More gear with a bonus, 3 of 3\tcomplete") && Has("You have 123456789 upgrade points")); { RlCfg c = RlCfgGet(); c.code = 7315; RlCfgSet(c); }
    CHECK(Go(kRwMetaOn)); CHECK(strlen(RlpHelp(&g_rlPageKit, kPgMeta, kRwMetaOn)) < 239); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().metaOn && Has("Use my upgrades\t[OFF]")); Do(N3PG_BACK); CHECK(Has("Upgrades\toff") && !Has(kRlMetaCode));
    { RlCfg c = RlCfgGet(); c.metaOn = 1; RlCfgSet(c); } CHECK(Has(kRlMetaCode));
    { const rl::Meta was = g_own; CHECK(Go(N3PK_RESET)); Do(N3PG_ACCEPT); Do(N3PG_ACCEPT); CHECK(g_own.embers == was.embers && g_own.rank[0] == 3 && RlCfgGet().metaOn == 1); }  // a reset is for settings
    { RlCfg c = RlCfgGet(); c.code = 0; RlCfgSet(c); } g_rlp.meta = nullptr; g_rlp.metaBuy = nullptr; g_rlp.metaRefund = nullptr;
}
void SharePage() {  // copy or paste a setup: the rows only leave a wish; what the worker answers is shown
    static RlShareView shown; static int asked; shown = RlShareView{};
    Open(kScAgain); CHECK(!Has("Copy or paste a setup"));  // no codes here: no row
    g_rlp.share = [](int a) { asked = a; }; g_rlp.shared = [](RlShareView* o) { *o = shown; };
    snprintf(shown.last, sizeof shown.last, "23 rooms, 4 bosses, 18:32.00");
    CHECK(At("Copy or paste a setup") < At("Records\t")); CHECK(Go(kRwShare)); Do(N3PG_ACCEPT); CHECK(asked == kCaOpen && g_rlPageKit.depth == 2 && Has("Copy code\t") && Has("It went to: 23 rooms") && !Has("Back to your setup"));
    for (const auto& w : {std::pair<int, int>{kRwCopy, kCaCopy}, {kRwCopyLast, kCaLast}, {kRwPaste, kCaPaste}}) { CHECK(Go(w.first)); asked = 0; Do(N3PG_LEFT); CHECK(!asked); Do(N3PG_ACCEPT); CHECK(asked == w.second && strlen(RlpHelp(&g_rlPageKit, kPgShare, w.first)) < 239); }
    shown.good = false; snprintf(shown.say, sizeof shown.say, "This is a Boss Rush code. Paste it under Bosses > Boss Rush > A run > Saved runs and codes, and not here, of course."); CHECK(Has("This is a Boss Rush code.") && Has("of course."));
    shown.look = shown.good = true; shown.say[0] = 0; shown.n = 2; shown.line[0] = {"In this setup", "Difficulty: Demon", kPgWhite}; shown.line[1] = {"Bosses", "One", kPgWhite};
    CHECK(Has("Pasted setup") && Has("Difficulty: Demon") && Has("Bosses") && !Has("Copy code")); CHECK(Go(kRwUse)); Do(N3PG_ACCEPT); CHECK(asked == kCaUse); CHECK(Go(kRwDrop)); Do(N3PG_ACCEPT); CHECK(asked == kCaDrop);
    shown = RlShareView{}; shown.before = true; CHECK(Go(kRwBefore)); Do(N3PG_ACCEPT); CHECK(asked == kCaBefore); Do(N3PG_BACK); CHECK(g_rlPageKit.depth == 1);
    // start weapons only a pasted setup brings: shown, given back, and gone with another class
    { RlCfg c = RlCfgGet(); c.who = 0; c.cls = 1; c.sam = 2; c.nin = 8; RlCfgSet(c); } CHECK(Has("Start weapons\t") && RlCfgArm(RlCfgGet(), 1) == 7); CHECK(Go(kRwArms)); Do(N3PG_ACCEPT); CHECK(!RlCfgGet().sam && !RlCfgGet().nin && !Has("Start weapons\t"));
    { RlCfg c = RlCfgGet(); c.sam = 2; RlCfgSet(c); } CHECK(Has("your choice") && Go(kRwClass)); Do(N3PG_RIGHT); CHECK(!RlCfgGet().sam);
    g_rlp.share = nullptr; g_rlp.shared = nullptr;
}
void MyBuildPage() {
    n3run::PickOwn w; w.known = 1; w.weapons = 0x0202; w.arts = w.ninjutsu = w.talismans = w.cores = 3; int stat[rl::kStats]; for (int& s : stat) s = 45;
    for (int code = 1; code <= 60; ++code) {
        Open(kScFight); rl::Run r; rl::Orders o; CHECK(rl::RunStartOwn(r, code * 97, w, 120, stat, rl::kLevelCap)); for (int i = 0; i < code; ++i) { rl::RunEnter(r, i % 3); rl::RunClear(r, o); rl::RunGear(r, false, o); }
        g_shot.r = r; g_shot.v.cls = rl::kMine; g_shot.v.state = kRlDoors; g_shot.v.choice = 3; Faces();
        for (int i = 0; i < 3; ++i) { const char* h = RlpHelp(&g_rlPageKit, kPgRoot, kRwTake + i); CHECK(h[0] && strlen(h) < 239); if (strlen(h) >= 239) printf("  %d: %s\n", (int)strlen(h), h); }
        CHECK(Go(kRwBuild)); Do(N3PG_ACCEPT); CHECK(!Has("Weapons") && !Has("Armour") && !Has("Class"));
        N3PkSink s; static N3PkLine line[N3PK_MAXROWS]; s.line = line; s.n = 0; s.cap = N3PK_MAXROWS; RlpBuild(&s); int things = 0, have = 0;
        for (int i = 0; i < s.n; ++i) { if (line[i].id < 0) continue; const char* h = RlpHelp(&g_rlPageKit, kPgBuild, line[i].id); CHECK(h[0] && strlen(h) < 240); if (strlen(h) >= 240) printf("  %s\n", h); things += line[i].id < kRwGear; }
        for (int d = 0; d < rl::kDefs; ++d) have += r.rank[d] > 0; CHECK(things == have);
    }
}
void RecordRules() {
    rl::Records t; rl::Record a; a.cls = 1; a.tier = 2; a.rooms = 5; a.bosses = 1; a.ms = 100000; a.code = 7; snprintf(a.date, sizeof a.date, "2026-12-25");
    CHECK(!t.Count() && rl::RecordRun(t, a) && t.Count() == 1);
    rl::Record b = a; b.ms = 90000; CHECK(rl::RecordRun(t, b)); b.ms = 95000; CHECK(!rl::RecordRun(t, b)); b.rooms = 6; b.ms = 900000; CHECK(rl::RecordRun(t, b));
    b.rooms = 90; b.assisted = 1; CHECK(rl::RecordRun(t, b)); const rl::Record& r = t.r[rl::RecordAt(1, 2, false, false)]; CHECK(r.rooms == 6 && r.runs == 4 && t.Count() == 2);
    b = a; b.cls = 0; b.rooms = 0; CHECK(!rl::RecordRun(t, b) && t.r[rl::RecordAt(0, 2, false, false)].runs == 1); b.cls = 9; CHECK(!rl::RecordRun(t, b));
    rl::Records u; char line[256]; for (const rl::Record& x : t.r) if (x.runs) { rl::RecordLine(x, line, sizeof line); rl::Record y; CHECK(rl::RecordParse(line, &y) && rl::RecordPut(u, y)); }
    for (int i = 0; i < rl::kRecords; ++i) CHECK(u.r[i].rooms == t.r[i].rooms && u.r[i].ms == t.r[i].ms && u.r[i].runs == t.r[i].runs && !strcmp(u.r[i].date, t.r[i].date));
    for (const char* bad : {"", "# x", "L1", "L2\t0\t0\t0\t1\t0\t1\t1\t1\td", "L1\t4\t0\t0\t1\t0\t1\t1\t1\td", "L1\t0\t4\t0\t1\t0\t1\t1\t1\td", "L1\t0\t0\t2\t1\t0\t1\t1\t1\td", "L1\t0\t0\t0\t-1\t0\t1\t1\t1\td", "L1\t0\t0\t0\t1x\t0\t1\t1\t1\td", "L1\t0\t0\t0\t1\t0\t1\t100000\t1\td", "L1\t0\t0\t0\t1\t0\t1\t1\t0\td"})
        { rl::Record y; CHECK(!rl::RecordParse(bad, &y)); }
    rl::Record y; CHECK(rl::RecordParse("L1\t0\t0\t0\t1\t0\t1\t1\t1\td\tlater field\n", &y) && y.rooms == 1 && y.rhythm); CHECK(rl::RecordParse("L1\t0\t0\t0\t1\t0\t1\t1\t1\td\n", &y) && y.rhythm); CHECK(rl::RecordParse("L1\t0\t0\t0\t1\t0\t1\t1\t1\td\t0\n", &y) && !y.rhythm);  // an old one had the rhythm
    b = a; b.rhythm = 1; b.rooms = 50; CHECK(rl::RecordRun(t, b) && t.r[rl::RecordAt(1, 2, false, true)].rooms == 50 && t.r[rl::RecordAt(1, 2, false, false)].rooms == 6);
}
void Bmp(const char* dir, const char* name, const std::vector<uint32_t>& a, int w, int h) {
    if (!dir) return;
    std::vector<uint32_t> o(a);
    for (int i = 0; i < w * h; ++i) { const uint32_t p = a[(size_t)i]; const unsigned al = 255 - (p >> 24); const auto c = [&](int s, unsigned bg) { return ((p >> s & 255) + bg * al / 255) << s; }; o[(size_t)i] = c(0, 74) | c(8, 78) | c(16, 70); }
    BITMAPFILEHEADER f{}; BITMAPINFOHEADER b{}; b.biSize = sizeof b; b.biWidth = w; b.biHeight = -h; b.biPlanes = 1; b.biBitCount = 32;
    f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof b; f.bfSize = f.bfOffBits + (DWORD)(o.size() * 4);
    const std::string to = std::string(dir) + "/" + name + ".bmp";
    if (FILE* fp = nullptr; !fopen_s(&fp, to.c_str(), "wb")) { std::fwrite(&f, sizeof f, 1, fp); std::fwrite(&b, sizeof b, 1, fp); std::fwrite(o.data(), 4, o.size(), fp); std::fclose(fp); } else CHECK(!"the picture can be written");
}
template <class Pic, class Paint> std::vector<uint32_t> Painted(const Pic& p, int wide, int tall, int H, Paint paint, bool back = true) {
    const int w = PkPx(wide, H), h = PkPx(tall, H); std::vector<uint32_t> a((size_t)w * h);
    CHECK(paint(a.data(), w, h, H, p));
    size_t bad = 0; for (uint32_t q : a) { const unsigned al = q >> 24; bad += (back && !al) || (q & 255) > al || (q >> 8 & 255) > al || (q >> 16 & 255) > al; }
    CHECK(!bad);  // its back is everywhere; premultiplied
    return a;
}
bool Fits(HDC dc, const char* s, int w) { wchar_t t[200]; MultiByteToWideChar(CP_UTF8, 0, s, -1, t, 200); SIZE z; GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z); return z.cx <= w; }
template <class Pick> void LastLook(Pick pick) {  // all of what he starts with, with every upgrade, for every class and weapon
    static rl::StartText t; static rl::Run r; static rl::Orders o; rl::MetaBonus m; m.elixirs = 1; m.startSpiritPct = 30; m.bonusStat = 3;
    for (int c = 0; c < rl::kClasses; ++c) for (int w = 0; w < 8; ++w) {
        m.pouch = w % 3; rl::StartOf(c, w, 7 - w, w % rl::kSpirits, 42 + w, m, t, r, o); PkView v; memset((void*)&v, 0, sizeof v); v.half = 1; v.places = 2; for (int i = 0; i < 2; ++i) PkSet(v, i, rl::StartFace(i));
        snprintf(v.head, sizeof v.head, "What you start with"); snprintf(v.next, sizeof v.next, "%s", rl::ClassAt(c).name); snprintf(v.take, sizeof v.take, "A / Enter"); snprintf(v.foot, sizeof v.foot, "Run code 42810");
        int n = 0; for (int i = 0; i < t.n; ++i) n += snprintf(v.list + n, sizeof v.list - (size_t)n, "%s%s", i ? "\n" : "", t.line[i]);
        char name[32]; snprintf(name, sizeof name, "start-%d-%d", c, w); if (w) pick("start-other", v); else pick(name, v);
    }
}
void Pictures(const char* dir) {
    const auto choice = [](int sel) {  // as RlChoose
        PkView v; memset((void*)&v, 0, sizeof v); const Shot& s = g_shot; const int is = s.v.state;
        v.half = 1; v.sel = sel; v.places = is == kRlPick ? 8 : is == kRlGear ? s.v.choice : 3; snprintf(v.next, sizeof v.next, "%s", is == kRlPick ? rl::ClassAt(s.v.cls).name : s.next); snprintf(v.foot, sizeof v.foot, "Run code 42810"); snprintf(v.take, sizeof v.take, "A / Enter");
        snprintf(v.head, sizeof v.head, "%s", is == kRlPick ? "Your Samurai weapon" : is == kRlGear ? rl::GearHead(s.r) : "Choose a door");
        for (int i = 0; i < v.places; ++i) PkSet(v, i, s.v.face[i]);
        if (is == kRlPick) rl::ArtLines(rl::StartWeapon(s.v.cls, 0, sel), s.v.combos, v.list, sizeof v.list); else if (is == kRlGear) snprintf(v.list, sizeof v.list, "%s", s.list[0] ? s.list : "You got: Shuriken 2"); else rl::DoorLine(s.r, sel, s.v.combos, v.list, sizeof v.list);
        return v;
    };
    const auto fits = [](const PkView& v) { for (int H : {720, 1080, 2160}) { int cut = -1; CHECK(PkPaint(nullptr, PkPx(PkWide(v), H), PkPx(PkTall(v), H), H, v, &cut)); CHECK(!cut); if (cut) for (int i = 0; i < v.places; ++i) printf("  %d cut: %s | %s | %s\n", cut, v.face[i].name, v.face[i].text, v.face[i].foot); } };
    const auto pick = [&](const char* name, const PkView& v) { fits(v); for (int H : {720, 1080, 2160}) { const auto a = Painted(v, PkWide(v), PkTall(v), H, [](uint32_t* px, int w, int h, int l, const PkView& u) { return PkPaint(px, w, h, l, u); }, false); if (H == 1080) Bmp(dir, name, a, PkWide(v), PkTall(v)); } };
    SetScene(kScPick); pick("choice-1-weapon", choice(0)); pick("choice-1-weapon-right", choice(6));
    SetScene(kScDoors); pick("choice-2-doors", choice(1));
    SetScene(kScGear); pick("choice-3-take", choice(0)); pick("choice-4-keep", choice(1));
    SetScene(kScTwo); pick("choice-5-two", choice(0)); SetScene(kScSecond); pick("choice-6-second", choice(0)); SetScene(kScGear);
    { PkView v = choice(0); snprintf(v.face[0].name, sizeof v.face[0].name, "Apprentice's Hoko & Shield"); v.face[0].icon = n3run::kIcNinjaHoko; pick("choice-3-long-name", v); }
    RlHudPic p{}; snprintf(p.room, sizeof p.room, "Room 13"); snprintf(p.time, sizeof p.time, "12:14"); snprintf(p.title, sizeof p.title, "Elite: Yamanba"); snprintf(p.left, sizeof p.left, "3 left      Loop 3      2 bosses down");
    const char* cards[] = {"Perfect Ki Pulse heals x2", "Martial Arts x2, cost health", "More damage per win: +20%", "More damage, half health"}; for (const char* c : cards) snprintf(p.line[p.n++], sizeof p.line[0], "%s", c);
    for (int H : {540, 720, 1080, 2160}) { const auto a = Painted(p, kRlHudW, RlHudTall(p), H, RlPaintHud); if (H == 1080) Bmp(dir, "hud", a, kRlHudW, RlHudTall(p)); }
    {   // after a death, as RlEndView
        PkView v; memset((void*)&v, 0, sizeof v); v.half = 1; v.places = 2; v.face[0].icon = n3run::kIcDice; v.face[1].icon = n3run::kIcGate; v.face[1].kind = n3run::kPkPlain;
        snprintf(v.head, sizeof v.head, "You died"); snprintf(v.next, sizeof v.next, "31 rooms, 6 bosses, 29:44.3. New best!"); snprintf(v.take, sizeof v.take, "A / Enter"); snprintf(v.score, sizeof v.score, "Samurai, Default"); snprintf(v.foot, sizeof v.foot, "Run code 42810");
        snprintf(v.face[0].name, sizeof v.face[0].name, "New run"); snprintf(v.face[0].text, sizeof v.face[0].text, "Starts by itself when you have loaded your character again."); snprintf(v.face[0].tag, sizeof v.face[0].tag, "New");
        snprintf(v.face[1].name, sizeof v.face[1].name, "Back to my character"); snprintf(v.face[1].text, sizeof v.face[1].text, "Your own gear and level, as before."); snprintf(v.face[1].tag, sizeof v.face[1].tag, "Leave");
        pick("end-card", v);
        v.places = 3; v.face[2].icon = n3run::kIcUp; v.face[2].kind = n3run::kPkPlain; snprintf(v.face[2].name, sizeof v.face[2].name, "Copy code"); snprintf(v.face[2].tag, sizeof v.face[2].tag, "Share");
        int k = 0; for (const char* t : {"For a friend: the same run to try, and how far you came.", "This run could not be made into a code.", "Copied, with how far you came. Paste it into a chat."}) { snprintf(v.face[2].text, sizeof v.face[2].text, "%s", t); pick(k++ ? "end-card-copied" : "end-card-code", v); }
    }
    for (int H : {720, 1080, 2160}) {  // every name of a card in the HUD of a fight, also twice and with what it is doing; every starting power in its row
        HDC dc = CreateCompatibleDC(nullptr); const int z = PkPx(15, H); HFONT f = CreateFontW(-(z < 9 ? 9 : z), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); const HGDIOBJ was = SelectObject(dc, f);
        for (int i = 0; i < n3run::PickCount(); ++i) for (const char* more : {" x2", ": boss only"}) { char t[96]; snprintf(t, sizeof t, "%s%s", n3run::PickAt(i).name, more); const bool ok = Fits(dc, t, PkPx(kRlHudW - 28, H)); CHECK(ok); if (!ok) printf("  too long: %s\n", t); }
        for (int twice = 1; twice < 3; ++twice) for (int foe : {(int)n3run::kFoeGroup, (int)n3run::kFoeBoss}) {  // and with the plain words, as the HUD asks for it
            n3run::PickRun pr; n3run::PickStart(pr, true, 5); n3run::PickRooms(pr); pr.foe = foe; for (int i = 0; i < n3run::PickCount(); ++i) pr.taken[i] = twice;
            const std::string all = n3run::PickList(pr, 0, nullptr, true); CHECK(twice > 1 || all.find("Glass Cannon: more damage, half health") != std::string::npos);
            for (size_t at = all.find('\n'); at != std::string::npos;) { const size_t e = all.find('\n', at + 1); const std::string l = all.substr(at + 1, e == std::string::npos ? e : e - at - 1); const bool ok = Fits(dc, l.c_str(), PkPx(kRlHudW - 28, H)); CHECK(ok); if (!ok) printf("  too long: %s\n", l.c_str()); at = e; }
        }
        SelectObject(dc, was); DeleteObject(f); DeleteDC(dc);
    }
    for (int code = 1; code < 60; ++code) { PkView v; memset((void*)&v, 0, sizeof v); v.half = 1; v.places = 3; snprintf(v.head, sizeof v.head, "Choose a starting power"); snprintf(v.take, sizeof v.take, "A / Enter"); for (int i = 0; i < 3; ++i) PkSet(v, i, rl::PowerFace(code, i, 140)); if (code == 5) pick("choice-power", v); else fits(v); }
    {   // every card behind a door, new and better, alone and with a second reward, with the row of the shop
        static rl::Run r; static rl::Orders o; rl::RunStart(r, 7, 0, 0, 1, o, rl::kLevelCap); const rl::Combos cb = TestCombos(1); PkView v; memset((void*)&v, 0, sizeof v); v.half = 1; v.sel = 1; snprintf(v.head, sizeof v.head, "Choose a door"); snprintf(v.take, sizeof v.take, "A / Enter"); snprintf(v.foot, sizeof v.foot, "Run code 42810");
        for (int room : {0, 9}) for (int rank = 0; rank < 2; ++rank) { r.room = room; int n = 0; for (int d = rl::kArtDefs; d < rl::kDefs; ++d) if (rl::DefAt(d).kind == rl::kItCard && rank < rl::DefAt(d).max) {
            r.rank[d] = rank; rl::Door& w = r.door[n % 3]; w.nRewards = 1 + n % 2; w.reward[0] = rl::MakeOffer(r, d); w.reward[1] = rl::MakeOffer(r, rl::DefByKey("glasscannon")); PkSet(v, n % 3, rl::DoorFace(r, n % 3, cb)); r.rank[d] = 0;
            if (++n % 3 == 0) for (int places : {3, 4}) { v.places = places; PkSet(v, 3, rl::ShopRow(r, 123456)); rl::DoorLine(r, 1, cb, v.list, sizeof v.list); fits(v); }
        } }
        const char* const three[] = {"glasscannon", "titansheart", "bloodarts"}; r.room = 1; rl::RunDoors(r); for (int i = 0; i < 3; ++i) { r.door[i].reward[0] = rl::MakeOffer(r, rl::DefByKey(three[i])); PkSet(v, i, rl::DoorFace(r, i, cb)); }
        v.places = 4; rl::DoorLine(r, 1, cb, v.list, sizeof v.list); pick("choice-cards", v);
    }
    // every find and every door fits its row
    PkView v; memset((void*)&v, 0, sizeof v); v.half = 1; snprintf(v.head, sizeof v.head, "Take or keep"); snprintf(v.take, sizeof v.take, "A / Enter");
    for (int code = 1; code <= 400; ++code) {
        const rl::Combos cb = TestCombos(1 + code % 3); const rl::Run r = Played(code, code % 3, code % 30, true); v.places = rl::GearRows(r); for (int i = 0; i < v.places; ++i) PkSet(v, i, rl::GearFace(r, i, cb)); rl::GearLine(r, cb, "You got: Shuriken 2", v.list, sizeof v.list); fits(v);
        const rl::Run q = Played(code, code % 3, code % 30, false); v.places = 3; for (int i = 0; i < 3; ++i) { PkSet(v, i, rl::DoorFace(q, i, cb)); rl::DoorLine(q, i, cb, v.list, sizeof v.list); if (i == 2) for (int k = 0; k < 3; ++k) { v.sel = k; rl::DoorLine(q, k, cb, v.list, sizeof v.list); fits(v); } }
        v.places = 4; PkSet(v, 3, rl::ShopRow(q, 123456)); fits(v); if (code == 5) pick("choice-7-doors-shop", v);  // the row of the shop under the doors, and the shop
        rl::Shop sh; rl::ShopSee(sh, 5, 40000); for (int i = 0; i < 4; ++i) PkSet(v, i, rl::ShopFace(q, sh, i, 123456, true)); fits(v); if (code == 5) pick("choice-8-shop", v);
    }
    for (int H : {720, 1080, 2160}) for (int places = 2; places <= 8; ++places) for (int i = 0; i < places; ++i) {  // every row ends above the line below the rows
        PkArt a = {}; a.w = PkPx(kPsW, H); a.h = PkPx(kPsH, H); a.H = H; const PkRowAt at = PkRowOf(a, places, i, 1); CHECK(at.y + at.h <= a.P(PsEnd(places)) && at.x + at.w <= a.w - a.P(12) && PsEnd(places) + 6 + 3 * kPsLine + kPsFoot <= kPsH);
    }
    for (int c = 0; c < rl::kClasses; ++c) for (int s = 0; s < 2; ++s) { v.places = 8; for (int show = 1; show <= 3; ++show) { const rl::Combos k = TestCombos(show); for (int i = 0; i < 8; ++i) PkSet(v, i, rl::WeaponFace(c, s, i, k)); for (int i = 0; i < 8; ++i) { rl::ArtLines(rl::StartWeapon(c, s, i), k, v.list, sizeof v.list); fits(v); } } }
    // two rows, one of them with four lines: the row grows with them, and none stands in the next one
    v.places = 2; for (int i = 0; i < 2; ++i) { n3run::PickFace f; f.icon = n3run::kIcStar; snprintf(f.name, sizeof f.name, i ? "Ryukyu Hoko & Shield" : "Brigand's Hatchets"); snprintf(f.text, sizeof f.text, i ? "Level 15. No special trait." : "Level 13. After a weapon or style swap: first hit +70%%."); snprintf(f.right, sizeof f.right, i ? "You wear this" : "Hatchets"); snprintf(f.tag, sizeof f.tag, i ? "Keep" : "Take");
        if (!i) { snprintf(f.foot, sizeof f.foot, "Brings three moves, like: Dual Hawks"); snprintf(f.keys, sizeof f.keys, "LB + Y"); } PkSet(v, i, f); }
    v.sel = 1; snprintf(v.next, sizeof v.next, "Room 2, act 1.  Tokugawa Kunimatsu in 3 rooms"); snprintf(v.list, sizeof v.list, "You got: Magic +10"); pick("choice-9-four-lines", v); CHECK(PsFull(v) && PsRow(2, true) >= 30 + 27 + 23 + 23 && PkTall(v) <= kPsH);
    LastLook(pick);
}
}  // namespace roguelike
int main(int argc, char** argv) {
    roguelike::Pages(); roguelike::MetaPage(); roguelike::SharePage(); roguelike::MyBuildPage(); roguelike::RecordRules(); roguelike::Pictures(argc > 1 ? argv[1] : nullptr);
    std::printf("rl_page: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
