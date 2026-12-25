// rl_boss_page_test.cpp - Roguelike's boss run in the real mod (roguelike.cpp itself): its page (common/tests/boss_run_page_test.h, with cards), the one tab with both ways
// to play (rl_play.h) with its real two sides, and that only one of the two runs can be on. Built and run by mod/tests/contracts/run_contract_tests.py.
#include "../roguelike.cpp"
#include "../../common/tests/boss_run_page_test.h"
namespace rl_ = roguelike;
static uint64_t g_ses; static N3PageSnapshot g_s;
static int Copy() { memset(&g_s, 0, sizeof g_s); g_s.size = sizeof g_s; g_s.version = N3PAGES_SNAPSHOT_VERSION; return rl_::kRlPlay.copy_snapshot(g_ses, &g_s, sizeof g_s); }
static void Pass() { ProviderTick(); CHECK(Copy() == N3PG_OK); ProviderTick(); CHECK(Copy() == N3PG_OK); }  // the worker, the menu
static void Press(uint32_t a) { CHECK(rl_::kRlPlay.post(g_ses, g_s.generation, a) == N3PG_OK); Pass(); }
static std::string Under() { for (uint32_t i = 0; i < g_s.row_count; ++i) if (g_s.rows[i].selected) return g_s.rows[i].text; return ""; }
static N3ArenaPlace g_said; static int g_says;
static void ActsChecks(N3TripsApi* trips) {  // another arena for each boss, loaded ahead while the cards are up; one that does not come is no end
    const uint32_t caps = trips->caps; const auto can = trips->can_start; const N3BossesApi* const bosses = g_bosses; const std::string pick = g_rushCfg.arenaBoss;
    static N3BossesApi dies; dies.caps = N3_BOSSES_CAP_PLAYERDIED; g_bosses = &dies;
    trips->caps = 0xAAu | N3TRIPS_CAP_TABLE | N3TRIPS_CAP_TRAVEL | N3TRIPS_CAP_NATIVE; trips->can_start = [](uint32_t, char*, int) { return 1; };
    trips->arena_ahead = [](const char* o, const N3ArenaPlace* p) { CHECK(!strcmp(o, BR_ID)); g_said = *p; ++g_says; return 1; };
    g_rushCfg.arenaBoss.clear(); g_rushMenuOpen = true;
    UiOpen(false); CHECK(Go(kItRushStart) && !UiAct() && strstr(g_msg, "a new arena for each: ") && UiAct() && g_rush.Active());
    CHECK((int)g_acts.size() == g_rush.Total() && g_rush.Total() > 8 && g_rushRunArena == g_acts[0] && RushRecArena() == -1);
    if ((int)g_acts.size() != g_rush.Total() || g_rush.Total() < 9) return;
    uint64_t now = Ms(); g_rush.phase = brush::kFighting; RushActsTick(now); CHECK(g_actsGood == g_acts[0] && !g_says);
    g_rush.cur = 1; g_rush.phase = brush::kQueued; g_rush.readyAt = now; g_rushInArena.store(1); RushActsTick(now);
    CHECK(g_rushRunArena == g_acts[1] && !g_rushInArena.load() && g_rush.readyAt == now + 600 && g_says == 1 && g_said.world == g_rows[(size_t)g_acts[1]].world && g_said.pos[0] != 0.f);
    RushActsTick(now += 500); CHECK(g_says == 1); RushActsTick(now += 600); CHECK(g_says == 2);
    g_rush.phase = brush::kStarting; RushActsTick(now += 2000); CHECK(g_says == 2);
    CHECK(!RushArenaFail(g_rush, now, "test", 100) && g_rushRunArena == g_acts[1] && g_rushArenaFails == 1);                // once more there
    CHECK(!RushArenaFail(g_rush, now, "test", 100) && g_rushRunArena == g_actsGood && g_acts[1] == g_actsGood && !g_rushArenaFails && g_rush.Active() && g_rush.phase == brush::kQueued);  // then where the last fight was
    RushArenaFail(g_rush, now, "test", 100); CHECK(g_rush.Active() && RushArenaFail(g_rush, now, "test", 100) && !g_rush.Active());  // that one twice too: there is no other
    g_rushCfg.arenaBoss = pick; trips->caps = caps; trips->can_start = can; trips->arena_ahead = nullptr; g_bosses = bosses;
    g_rush = brush::Run{}; NoCards(); g_acts.clear(); g_rushRunArena = -1; g_confirm = -9; g_msg[0] = 0; g_rushEndCard = brush::EndCard{}; g_rushScene.open = false; g_rushMenuOpen = false; UiOpen(false);
}
void OwnPageChecks(N3TripsApi* trips) {
    rl_::g_core = g_core; g_rowsLoaded = true;
    rl_::g_plBoss = rl_::RlSide{PgAttach, PgDetach, PgPost, PgCopy, PgLines, PlayFlip};
    rl_::g_rlp = rl_::RlPageData{rl_::RlLook, rl_::RlLookBuild, rl_::RlRecCopy, rl_::RlCfgGet, rl_::RlCfgSet, [](const rl_::RlCfg&) {}, [](bool, const rl_::RlCfg&) {}, rl_::RlAskTake, rl_::RlAskLeave, rl_::RunCardsNewCode};
    n3pk_init(&rl_::g_rlPageKit, &rl_::kRlPageDef);
    CHECK(rl_::kRlPlay.attach(1, &g_ses) == N3PG_OK); Pass(); Press(N3PG_OPEN);
    CHECK(!strcmp(g_s.rows[0].text, "Roguelike") && Under().rfind("Start a run", 0) == 0);
    Press(N3PG_UP); CHECK(Under().rfind("Who you play", 0) == 0); Press(N3PG_UP); CHECK(Under() == "How to play\t< Full run >"); Press(N3PG_RIGHT); Pass();
    CHECK(!strncmp(g_s.rows[0].text, "Roguelike (", 11) && Under().find("How to play: < Boss run >") != std::string::npos && g_pgOpen);
    { N3PageLine l[64]; uint32_t n = 0; CHECK(g_s.row_count == N3PAGES_MAX_ROWS && rl_::kRlPlay.copy_lines(g_ses, g_s.generation, 0, 64, l, sizeof l[0], &n) == N3PG_OK && n > N3PAGES_MAX_ROWS);  // the whole list of bosses
      int sel = 0; size_t rows = 0; for (uint32_t i = 1; i < n && i < 64; ++i) { sel += l[i].row.selected; rows += strncmp(l[i].row.text, "-- ", 3) != 0; } CHECK(sel == 1 && rows == List().size()); }
    Press(N3PG_DOWN); CHECK(Under().find("Start") != std::string::npos);
    Press(N3PG_UP); Press(N3PG_LEFT); Pass(); CHECK(Under() == "How to play\t< Full run >" && rl_::RlCfgGet().play == rl_::kPlayFull && !g_pgOpen);
    { rl_::RlCfg c = rl_::RlCfgGet(); c.play = rl_::kPlayBoss; rl_::RlCfgSet(c); } Pass(); Pass(); CHECK(g_pgOpen);
    rl_::kRlPlay.post(g_ses, 0, N3PG_CLOSE); ProviderTick(); CHECK(!g_pgOpen); CHECK(Copy() == N3PG_OK); Press(N3PG_OPEN); CHECK(Under().find("Start") != std::string::npos);  // opened anew: Start under the cursor
    rl_::kRlPlay.post(g_ses, 0, N3PG_CLOSE); ProviderTick(); CHECK(rl_::kRlPlay.detach(g_ses) == N3PG_OK);
    // never both at once
    CHECK(!RushHostWhy() && !rl_::RlOtherRun());
    for (int st : {(int)rl_::kRlAsk, (int)rl_::kRlFight, (int)rl_::kRlLeaving}) {
        rl_::g_rl.state = st; UiOpen(false);
        CHECK(RushHostWhy() && RushPageWhy(nullptr) == std::string(RushHostWhy()) && Go(kItRushStart) && !UiAct() && !UiAct() && !g_rush.Active() && strstr(g_msg, RushHostWhy()));
        CHECK(!RushAgain()); g_rushScene.open = true; g_startWait.Begin(Ms()); RushPass(); CHECK(!g_rushScene.open && !g_startWait.On());
    }
    rl_::g_rl.state = rl_::kRlOff; g_msg[0] = 0;
    g_rush.e.resize(1); g_rush.phase = brush::kQueued; CHECK(g_rush.Active() && rl_::RlWhyNot() == std::string("a boss run is on")); g_rush = brush::Run{}; CHECK(!rl_::RlOtherRun());
    UiOpen(false);
    ActsChecks(trips);
}
void OwnSettingsChecks() {
    DeleteFileW(RushPath().c_str()); g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad(); CHECK(g_rushCfg.picks);  // cards are what this run is
    CHECK(WriteTextAtomic(RushPath(), "picks=0\npick_code=77\n")); g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad(); CHECK(g_rushCfg.picks && g_rushCfg.pickCode == 77);
}
int main(int argc, char** argv) { return RunPageTest(argc, argv); }
