// tr_no_bosses_test.cpp - Boss Practice's two boss lists ('Choose an arena', 'Choose a boss') while the Bosses tool is missing: the real pages
// (training/menu/training_pages.cpp) drawn and driven as the menu does it. They say what is missing and what to do, nothing starts, Back works;
// with a list the two rows are gone. training.c is not in it: its few calls are stubs, and an export that is not there hides its rows.
// Build: py -m ziglang c++ -target x86_64-windows-gnu -std=c++17 tests/tr_no_bosses_test.cpp -o build/tr_no_bosses_test.exe
#include "../../training/menu/training_pages.cpp"

static int g_fail, g_logged;
#define EXPECT(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

extern "C" {
void TrPagesLog(const char* fmt, ...) { g_logged += strstr(fmt, "no boss catalogue from the Bosses tool") != nullptr; }
int TrPagesMissionEra(uint32_t) { return -1; }
int TrPagesBlockChr(uint32_t) { return 0; }
int TrPagesOwnsDlc(int) { return 1; }
static int g_summonState = 1;
int TrPagesSummonState(void) { return g_summonState; }
static const char* g_gate;
const char* TrPagesSummonGate(void) { return g_gate; }
static unsigned g_here, g_slotMission; static int g_hereN, g_slotN, g_hereRc = 1;  // what reached Training
__declspec(dllexport) int Nioh3Training_TrainHere(unsigned mission) { ++g_hereN; g_here = mission; return g_hereRc; }
__declspec(dllexport) int Nioh3Training_SummonSlot(int, unsigned mission) { ++g_slotN; g_slotMission = mission; return 1; }
int TrPagesStuckArena(void) { return 0; }
int TrPagesGateTake(void) { return 0; }
int TrPagesGateAgain(void) { return 0; }
int TrPagesWon(void) { return 0; }
int TrPagesPracticeBlock(void) { return 0; }
void TrPagesEndStuck(void) {}
int TrPagesMoveRows(uint32_t, MstRow*, int) { return 0; }
int TrPagesMoveMatch(uint32_t, int) { return 0; }
int TrPagesMovesTake(void) { return 0; }
int TrPagesMovesKey(int) { return 0; }
int TrPagesDojoGet(int) { return 0; }
int TrPagesDojoSet(int, int) { return 0; }
int TrPagesRhythmState(void) { return 1; }
int TrPagesRhythmSend(const N3RushCfg*) { return 0; }
int TrPagesRhythmCfg(int what, int) { return what; }
int TrPagesEnemyOpen(void) { return 0; }
int TrPagesEnemyVersion(void) { return 0; }
int TrPagesEnemyRegular(void) { return 0; }
unsigned TrPagesEnemyRow(int, char*, int, int*, unsigned*) { return 0; }
int TrPagesEnemySummon(int, int) { return 0; }
int TrPagesEnemyNote(char*, int) { return 0; }
int TrPagesEnemySpawn(int, int) { return 0; }
int TrPagesEnemyAdded(void) { return 0; }
int TrPagesEnemyClear(void) { return 0; }
}

static N3PageRow g_line[pk::kMaxRows];
static char g_foot[240];
static int Draw() { memset(g_line, 0, sizeof g_line); return pk::Fill(g_line, pk::kMaxRows, g_foot, sizeof g_foot); }
static int Lines(const char* text) { int hits = 0; for (int i = 0, n = Draw(); i < n; ++i) hits += strstr(g_line[i].text, text) != nullptr; return hits; }

static void List(int open, int page) {
    pk::detail::OpenTab(0, false);
    EXPECT(!PgAct(open) && pk::Page() == page);
    const int n = Draw();
    EXPECT(!strcmp(g_foot, n3cat::kNoListHelp));  // said at once, wherever the cursor lands
    EXPECT(Lines(n3cat::kNoListRow[0]) == 1 && Lines(n3cat::kNoListRow[1]) == 1 && Lines(" Back") == 1);
    int* it;
    const int items = pk::detail::Items(it);
    EXPECT(it[items - 1] == kItBack && items <= 4);
    pk::Msg()[0] = 0;
    for (int item : {kItNoBossList, kItNoBossListFix}) {
        int at = -1;
        for (int i = 0; i < items; ++i) if (it[i] == item) at = i;
        EXPECT(at >= 0);
        pk::Sel() = at; Draw();
        EXPECT(!strcmp(g_foot, n3cat::kNoListHelp));
        EXPECT(!pk::detail::Accept() && pk::Page() == page);  // A on it: nothing starts, the menu stays
        pk::detail::Change(1); pk::detail::Change(-1);
        EXPECT(pk::Page() == page);
    }
    pk::detail::Items(it);
    pk::Sel() = items - 1;
    EXPECT(!pk::detail::Accept() && pk::Page() == uPracticeHub);
    // with a list: its bosses, no such rows
    Row r{};
    r.missionId = 7; r.route = n3cat::kR; r.fightStart = 1;
    snprintf(r.id, sizeof r.id, "test"); snprintf(r.name, sizeof r.name, "Test Boss");
    g_rows.assign(1, r);
    EXPECT(!PgAct(open) && pk::Page() == page && Lines(n3cat::kNoListRow[0]) == 0 && Lines(n3cat::kNoListRow[1]) == 0);
    g_rows.clear();
    if (g_fail) for (int i = 0; i < n; ++i) printf("  %s\n", g_line[i].text);
}

// The first line and the rows on a game version without the summon or the trips (the Ally on 2.02 read "ready"), while they load, and with a tool missing.
static N3TripsApi g_tripsApi;
static bool g_tripsThere = true;
static bool Status(int page, const char* want) {
    pk::detail::OpenTab(0, false);
    if (page != uPracticeHub) g_uiPages.Enter(page, 0);
    Draw();
    const char* s = strstr(g_line[0].text, ") - ");
    const bool ok = s && !strcmp(s + 4, want);
    if (!ok) printf("  page %d: '%s', wanted '%s'\n", page, g_line[0].text, want);
    return ok;
}
static void Reasons(Nioh3CoreApi& core) {
    core.svc_get = [](const char* name, uint32_t, uint32_t* size) -> const void* { if (!g_tripsThere || strcmp(name, N3_TRIPS_SVC)) return nullptr; if (size) *size = g_tripsApi.hdr.size; return &g_tripsApi; };
    g_tripsApi.hdr.size = offsetof(N3TripsApi, native_route);  /* caps are enough here: its calls are not filled in */ g_tripsApi.hdr.version = N3_TRIPS_VERSION;
    const uint32_t all = N3TRIPS_CAP_SWAP | N3TRIPS_CAP_TABLE | N3TRIPS_CAP_TRAVEL | N3TRIPS_CAP_NATIVE;
    const char *const no = "not on this game version", *const wait = "still loading";
    Row r{}; r.missionId = 7; r.route = n3cat::kR; r.fightStart = 1; snprintf(r.id, sizeof r.id, "test"); snprintf(r.name, sizeof r.name, "Test Boss");
    g_rows.assign(1, r);
    g_tripsApi.caps = all; g_summonState = 1;
    EXPECT(Status(uPracticeHub, "ready") && Status(uTraining, "ready") && Status(uTrainHere, "ready") && Status(uSummon, "ready") && Status(uEnemies, "ready") && Status(uBossNames, "ready") && Status(uDojo, "ready"));
    g_tripsApi.caps = N3TRIPS_CAP_TABLE; g_summonState = -1;  // 2.02
    EXPECT(Status(uPracticeHub, no) && Lines("Train in a boss arena   (not on this game version)") == 1);
    EXPECT(Status(uTraining, no) && Status(uTrainHere, no) && Status(uSummon, no) && Status(uEnemies, no) && Status(uBossNames, no) && Status(uDojo, "ready"));
    g_tripsApi.caps = 0; g_summonState = 0;
    EXPECT(Status(uPracticeHub, wait) && Status(uTraining, wait) && Status(uTrainHere, wait));
    g_tripsApi.caps = N3TRIPS_CAP_SWAP; EXPECT(Status(uTraining, wait) && !strcmp(ArenaWhy(0), wait));  // the table is read once the player is in the world
    g_tripsApi.caps = all; g_summonState = -1; EXPECT(Status(uPracticeHub, "summoning: not on this game version") && Status(uTraining, "ready") && Status(uTrainHere, no));
    g_tripsApi.caps = N3TRIPS_CAP_TABLE; g_summonState = 1; EXPECT(Status(uPracticeHub, "arenas: not on this game version") && Status(uTrainHere, "ready"));
    g_summonState = 0; EXPECT(Status(uPracticeHub, "summoning: still loading, arenas: not on this game version"));
    g_tripsThere = false; g_summonState = 1; EXPECT(Status(uPracticeHub, "arenas: needs the Trips tool") && Status(uTraining, "needs the Trips tool"));
    g_tripsThere = true; g_tripsApi.caps = all; g_rows.clear(); EXPECT(Status(uPracticeHub, "needs the Bosses tool") && Status(uTraining, "needs the Bosses tool"));
    // a pick says it too, and does not blame a running summon
    g_rows.assign(1, r); g_summonState = -1; pk::detail::OpenTab(0, false);
    for (int item : {(int)kItTrainHereOpen, (int)kItBossSumm}) { pk::Msg()[0] = 0; EXPECT(!PgAct(item) && pk::Page() == uPracticeHub && strstr(pk::Msg(), no)); }
    for (int item : {kItTrainHere + 0, kItSummonA + 0}) { pk::Msg()[0] = 0; EXPECT(!PgAct(item) && strstr(pk::Msg(), no) && !strstr(pk::Msg(), "Busy")); }
    g_summonState = 1; g_rows.clear();
}

// A pick in the first seconds is taken and goes off by itself; before, it lay in Training's queue until the hook was there.
static void EarlyPick() {
    Row r{}; r.route = n3cat::kR; r.fightStart = 1; g_rows.clear();
    for (int i = 0; i < 2; ++i) { r.missionId = 7 + i; snprintf(r.id, sizeof r.id, "t%d", i); snprintf(r.name, sizeof r.name, i ? "Second Boss" : "First Boss"); g_rows.push_back(r); }
    const auto start = [] { g_summonState = 0; g_gate = nullptr; g_pick = {}; g_hereN = g_slotN = 0; g_hereRc = 1; pk::detail::OpenTab(0, false); pk::Msg()[0] = 0; };
    // the pages open while it loads; the pick is taken (true = the menu closes, as always) and nothing starts yet
    start(); EXPECT(!PgAct(kItTrainHereOpen) && pk::Page() == uTrainHere);
    EXPECT(PgAct(kItTrainHere + 0) && g_pick.until && !g_hereN && strstr(pk::Msg(), "First Boss starts as soon as it's loaded"));
    EXPECT(Lines("First Boss starts as soon as it's loaded") == 1);
    const uint64_t t = g_pick.until - kPickWaitMs;
    PickWaitTick(t + 40000); EXPECT(g_pick.until && !g_hereN);
    pk::detail::OpenTab(0, false); PickWaitTick(t + 41000); EXPECT(g_pick.until);                                  // the page was left
    g_summonState = 1; g_gate = "a loading screen is running"; PickWaitTick(t + 45000); EXPECT(g_pick.until && !g_hereN);  // a load: it waits on
    g_gate = nullptr; PickWaitTick(t + 46000); EXPECT(!g_pick.until && g_hereN == 1 && g_here == 7);
    PickWaitTick(t + 47000); EXPECT(g_hereN == 1);  // once
    // picked twice: the second one, also from another list
    start(); EXPECT(PgAct(kItTrainHere + 0) && PgAct(kItTrainHere + 1)); g_summonState = 1; PickWaitTick(GetTickCount64()); EXPECT(g_hereN == 1 && g_here == 8);
    start(); EXPECT(PgAct(kItTrainHere + 0) && PgAct(kItSummonA + 1)); g_summonState = 1; g_gate = "x"; PickWaitTick(GetTickCount64());
    EXPECT(PgAct(kItSummonA + 0) && g_pick.until && !g_slotN);  // it is loaded, the first still waits for a load to end: replaced as well
    g_gate = nullptr; PickWaitTick(GetTickCount64()); EXPECT(!g_hereN && g_slotN == 1 && g_slotMission == 7);
    // the hook never comes: said at once when the game version does not have it, else at the time limit
    start(); EXPECT(PgAct(kItTrainHere + 0)); g_summonState = -1; PickWaitTick(GetTickCount64());
    EXPECT(!g_pick.until && !g_hereN && !strcmp(pk::Msg(), "First Boss was not summoned: not on this game version."));
    start(); EXPECT(PgAct(kItTrainHere + 0)); { const uint64_t end = g_pick.until; PickWaitTick(end - 1); EXPECT(g_pick.until); PickWaitTick(end); }
    EXPECT(!g_pick.until && !g_hereN && strstr(pk::Msg(), "First Boss was not summoned: still loading after 90 s"));
    start(); EXPECT(PgAct(kItTrainHere + 0)); g_summonState = 1; g_gate = "you are not in the world yet"; PickWaitTick(g_pick.until); EXPECT(!g_hereN && strstr(pk::Msg(), "not in the world yet"));
    start(); EXPECT(PgAct(kItTrainHere + 0)); g_summonState = 1; g_hereRc = 0; PickWaitTick(GetTickCount64()); EXPECT(g_hereN == 1 && strstr(pk::Msg(), "First Boss was not summoned: Busy"));
    // loaded: a pick goes straight through
    start(); g_summonState = 1; EXPECT(PgAct(kItTrainHere + 1) && !g_pick.until && g_hereN == 1 && g_here == 8);
    start(); g_summonState = 1; g_rows.clear();
}

int main() {
    static Nioh3CoreApi core{};  // Core is there, no tool is
    core.version = 4; core.size = sizeof core;
    core.svc_get = [](const char*, uint32_t, uint32_t*) -> const void* { return nullptr; };
    core.ctx_get = [](const char*, int64_t def) { return def; };
    pk::detail::S().core = &core; pk::detail::S().pages = &kPages;
    List(kItArenas, uTraining);
    List(kItTrainHereOpen, uTrainHere);
    EXPECT(g_logged == 1);  // the log names the tool, once
    Reasons(core);
    EarlyPick();
    printf("tr_no_bosses_test: %s\n", g_fail ? "FAILED" : "PASS");
    return g_fail != 0;
}
