// boss_run_page_test.h - the page of a run of bosses (common/boss_run) in the mod itself, on the shipped boss list, with stand-in tools: every row can be reached with
// the pad, has a text, a header and a help line. Included by the test of each mod that has such a page, after its whole .cpp: bossrush/tests/rush_page_test.cpp (no cards)
// and roguelike/tests/rl_boss_page_test.cpp (BR_CARDS: cards, run code, "How to play"). Built and run by mod/tests/contracts/run_contract_tests.py (the boss list is another
// mod's file). The mod's test says what only it has: OwnPageChecks(), and its settings (OwnSettingsChecks).
//   <test> <boss list> [<folder>]   with a folder: each page as it is drawn, one N3PageSnapshot per file (run_menu_look_test.py paints them)
#pragma once
#include <algorithm>
#include <map>
#include "reset_fake.h"
using namespace bossrush;
static int g_checks, g_failed;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failed; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint64_t Zero() { return 0; }
static uint64_t One() { return 1; }
static int g_state;  // the Trips tool's state(): 1 = there is a spot to go back to
static int State() { return g_state; }
// a tool that is there: every capability, every call answers `f`
template <class T> static T* Tool(uint32_t version, uint64_t (*f)()) {
    static T t;
    memset(&t, 0, sizeof t);
    for (size_t at = 16; at + 8 <= sizeof t; at += 8) memcpy((char*)&t + at, &f, 8);
    ((N3SvcHeader*)&t)->size = sizeof t; ((N3SvcHeader*)&t)->version = version;
    return &t;
}
static std::set<int> g_seen;
static std::string g_dump;
static void Look(const char* name) {  // the page the player is on now
    static int it[kItemsCap];
    const int n = Items(it, kItemsCap), keep = g_sel;
    CHECK(n > 0 && it[n - 1] == kItBack);
    std::set<int> here;
    for (int i = 0; i < n; ++i) {
        CHECK(here.insert(it[i]).second);  // no row twice
        g_seen.insert(it[i]);
        if (it[i] == kItBack || it[i] == kItListFilter || it[i] >= N3_RESET_ROW) continue;
        char text[112] = ""; uint32_t color = 0;
        const bool ok = RushRowText(it[i], false, " ", text, sizeof text, &color) && text[0] && strcmp(text, "  ?");
        const char* foot = RushFooter(it[i]);
        if (!ok || !foot || !foot[0]) printf("  %s: row 0x%X '%s' help '%s'\n", name, it[i], text, foot ? foot : "none");
        CHECK(ok && foot && foot[0]);
        if (foot && (it[i] == kItRushDiff || it[i] == kItRushMode || it[i] == kItRushKiColors || (it[i] >= kItRushMod && it[i] < kItRushMod + brush::kModCount))) CHECK(strlen(foot) < sizeof(N3PageSnapshot{}.footer));  // the whole help reaches the menu
        if (g_uiPages.page == uRush) { if (!RushGroup(it[i])) printf("  no header: %s\n", text); CHECK(RushGroup(it[i]) != nullptr); }
    }
    g_sel = keep;
    if (g_dump.empty()) return;
    static N3PageSnapshot s;
    memset(&s, 0, sizeof s);
    s.row_count = (uint32_t)UiFill(s.rows, (int)N3PAGES_MAX_ROWS, s.footer, sizeof s.footer);
    if (FILE* f = fopen((g_dump + "/" + name + ".page").c_str(), "wb")) { fwrite(&s, sizeof s, 1, f); fclose(f); }
}
static bool Go(int item) {  // the cursor on that row, as the pad moves it
    static int it[kItemsCap];
    const int n = Items(it, kItemsCap);
    g_sel = 0;
    for (int i = 0; i < n; ++i) { if (it[g_sel] == item) return true; UiMove(1); }
    return false;
}
static void Page(int row, int page, const char* name) {  // A opens it, B comes back to the same row
    CHECK(Go(row));
    CHECK(!UiAct() && g_uiPages.page == page);
    g_msg[0] = 0;
    Look(name);
    CHECK(!UiBack());
    CHECK(g_uiPages.page == uRush);
    CHECK(Go(row) && !UiAct() && Go(kItBack) && !UiAct() && g_uiPages.page == uRush);  // the page's own last row does the same as B
}
static void Leave() {  // the first page: B and its last row both close it, on keyboard and pad alike
    CHECK(g_uiPages.page == uRush && UiBack());
    UiOpen(false);
    CHECK(Go(kItBack) && UiAct());
    UiOpen(false);
}
static bool Seen(int item) { if (!g_seen.count(item)) printf("  never listed: 0x%X\n", item); return g_seen.count(item) != 0; }

#if BR_CARDS
constexpr int kCards = kItPicksOpen;
#else
constexpr int kCards = kItRushFight;  // no such row: the one before it
#endif
static std::vector<int> List() { static int it[kItemsCap]; const int n = Items(it, kItemsCap); return std::vector<int>(it, it + n); }
// these rows are all on the page, in this order (other rows may stand between them)
static bool InOrder(std::initializer_list<int> want) {
    const auto l = List();
    auto at = l.begin();
    for (int w : want) { at = std::find(at, l.end(), w); /* the same row twice in a row is one */ if (at == l.end()) { printf("  not in its place: 0x%X\n", w); return false; } }
    return true;
}
#if BR_CARDS
static void NoCards() { g_pk = brush::PickRun{}; }
#else
static void NoCards() {}
#endif
static bool Shows(const N3PageSnapshot& s, int rows, const char* t) { for (int i = 0; i < rows; ++i) if (strstr(s.rows[i].text, t)) return true; return false; }

void OwnPageChecks(N3TripsApi* trips);  // the mod's own test: with its tools there and no run on
void OwnSettingsChecks();
static int RunPageTest(int argc, char** argv) {
    if (argc < 2) { printf("the boss list?\n"); return 2; }
    if (argc > 2) g_dump = argv[2];
    InitializeCriticalSection(&g_logcs);
    B = (uintptr_t)GetModuleHandleA(nullptr);
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);  // its own folder: nothing saved before, nothing left behind
    swprintf(g_wdir, MAX_PATH, L"%srushpage%lu", tmp, GetCurrentProcessId());
    CreateDirectoryW(g_wdir, nullptr);
    WideCharToMultiByte(CP_ACP, 0, g_wdir, -1, g_dir, sizeof g_dir, nullptr, nullptr);
    const std::wstring own = g_wdir;
    wcscat_s(g_wdir, L"\\");
    swprintf(g_ini, MAX_PATH, L"%s" BR_INI, g_wdir);
    GrInit(B, Log);

    static Nioh3CoreApi core;
    memset(&core, 0, sizeof core);
    core.version = 4; core.size = sizeof core;
    core.svc_get = [](const char*, uint32_t, uint32_t*) -> const void* { return nullptr; };
    core.svc_acquire = core.svc_release = [](const char*, const char*) { return 0; };
    core.ctx_get = [](const char*, int64_t def) { return def; };
    core.ctx_set = [](const char*, int64_t) {};
    g_core = &core;
    N3TripsApi* trips = Tool<N3TripsApi>(N3_TRIPS_VERSION, Zero);
    trips->caps = 0xFFFFFFFFu; trips->state = State; trips->can_start = [](uint32_t, char*, int) { return 1; };
    g_trips = trips;
    // the Bosses tool is missing: every other row stays, the page says what it needs, and Start does not start
    static N3PageSnapshot bare;
    RushCatalogueLoad();
    CHECK(g_rows.empty() && !g_summon);
    UiOpen(false); Look("rush-no-bosses");
    const std::set<int> without = g_seen;
    const int bareRows = UiFill(bare.rows, (int)N3PAGES_MAX_ROWS, bare.footer, sizeof bare.footer);
    int bareLines = 0;
    for (int i = 0; i < bareRows; ++i) bareLines += strncmp(bare.rows[i].text + strspn(bare.rows[i].text, " "), "-- ", 3) != 0;
    const bool bareAll = bareLines == 1 + (int)List().size();  // the title and every row
    CHECK(!strncmp(bare.rows[bareRows - 1].text, "  Back", 6));  // the way out never falls off the page
    CHECK(Shows(bare, bareRows, n3cat::kNoListRow[0]));  // what is missing shows at once; what to do is one row on and in every help line
    CHECK(Go(kItRushNoListFix)); const int down = UiFill(bare.rows, (int)N3PAGES_MAX_ROWS, bare.footer, sizeof bare.footer);
    CHECK(Shows(bare, down, n3cat::kNoListRow[1]) && !strcmp(bare.footer, n3cat::kNoListHelp));
    CHECK(Seen(kItRushNoList) && Seen(kItRushNoListFix) && RushGroup(kItRushNoList) == std::string("Bosses in this run"));
    CHECK(Go(kItRushStart) && !UiAct() && !g_rush.Active() && strstr(g_msg, "needs the Bosses tool"));
    static N3BossesApi noList; noList.caps = N3_BOSSES_CAP_PLAYERDIED;  // the tool is there, its table is not
    g_summon = Tool<N3SummonApi>(1, One); g_bosses = &noList;
    CHECK(!UiAct() && !g_rush.Active() && !strcmp(g_msg, n3cat::kNoListHelp));
    g_summon = nullptr; g_bosses = nullptr; g_msg[0] = 0;
    CHECK(Go(kItRushNoList) && !UiAct() && g_uiPages.page == uRush);
    Page(kItRushArenaBoss, uRushArenas, "rush-arenas-no-bosses");
    CHECK(Go(kItRushEdit) && !UiAct() && Go(kItRushAddOpen) && !UiAct() && g_uiPages.page == uRushAdd);
    g_seen.clear(); g_msg[0] = 0; Look("rush-add-no-bosses"); CHECK(Seen(kItRushNoList) && !UiBack() && !UiBack());
    g_seen.clear();
    Sleep(600);  // the default arena is looked up twice a second

    std::string text;
    wchar_t list[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, argv[1], -1, list, MAX_PATH);
    CHECK(ReadText(list, text) && rcore::ParseCatalogue(text, g_rows, kMaxRows) > 100);
    N3SummonApi* summon = Tool<N3SummonApi>(1, One); summon->caps = 0xFFFFFFFFu; g_summon = summon;
    N3CombatApi* combat = Tool<N3CombatApi>(N3_COMBAT_VERSION, One); combat->caps = 0xFFFFFFFFu; g_combat = combat;

    // no run
    UiOpen(false);
    Look("rush");
    CHECK(!g_seen.count(kItRushNoList) && !g_seen.count(kItRushNoListFix));
    for (int item : g_seen) CHECK(without.count(item) || item == kItRushLineupOpen);  // only the bosses are gone
    static N3PageSnapshot full;
    const int fullRows = UiFill(full.rows, (int)N3PAGES_MAX_ROWS, full.footer, sizeof full.footer);
    printf("lines on the page: %d, without the Bosses tool %d\n", fullRows, bareRows);
    if (bareRows < fullRows) for (int i = 0; i < fullRows; ++i) printf("  %-70.70s | %s\n", full.rows[i].text, i < bareRows ? bare.rows[i].text : "");
    CHECK(bareAll);  // without the bosses the whole page fits
    for (int i = 0; i < fullRows; ++i) CHECK(!strstr(full.rows[i].text, "Mod menu   ") && !strstr(full.rows[i].text, "Close   "));
    Leave();
    CHECK(Seen(kItRushStart) && !g_seen.count(kItRushReturn));
#if BR_CARDS
    CHECK(Seen(kItPlay) && Seen(kItPicksOpen));
#endif
    // the order of use: Start under the cursor, what the run is, its results, the look last
    CHECK(g_sel == BR_CARDS && List()[BR_CARDS] == kItRushStart);  // how to play stands above it where there is a choice
    RushRhythmSet(true);
    CHECK(InOrder({kItRushStart, kItRushPreset, kItRushLineupOpen, kItRushEdit, kItRushDiff, kItRushRhythm, kItRushMode, kItRushModsOpen, kItRushFight, kCards, kItRushArenaBoss, kItRushRecord, kItRushHudOpen, kItBack}));
    CHECK(List()[List().size() - 2] == kItRushHudOpen);
    CHECK(Go(kItRushStart)); Look("rush-start");
    CHECK(Go(kItRushArenaBoss) && !UiAct() && InOrder({kItListFilter, kItRushArenaFirst, kItRushArenaPick + RushDefaultArenaRow()}));
    CHECK(g_sel >= 1 && List()[(size_t)g_sel] == (BR_CARDS ? kItRushArenaFirst : kItRushArenaPick + RushDefaultArenaRow()) && !UiBack());  // the cursor is on the run's arena
    CHECK(Go(kItRushModsOpen) && !UiAct() && InOrder({kItRushDiff, kItRushMode, kItRushMod + brush::kMHpPct, kItRushMod + brush::kMRecovery, kItRushKiColors, kItBack}) && !UiBack());
    Page(kItRushHudOpen, uRushHud, "rush-hud");
    { const bool hud = g_rushCfg.hud; CHECK(Go(kItRushHudOpen)); UiChange(hud ? -1 : 1); CHECK(g_rushCfg.hud != hud); UiChange(hud ? 1 : -1); CHECK(g_rushCfg.hud == hud); g_msg[0] = 0; }
    Page(kItRushLineupOpen, uRushLineup, "rush-lineup"); CHECK(Seen(kItRushEntry));
    Page(kItRushPreset, uRushPresets, "rush-runs");
    Page(kItRushArenaBoss, uRushArenas, "rush-arenas");
    Page(kItRushModsOpen, uRushMods, "rush-values");
    {   // the boss rhythm: a switch with cards (Roguelike), a line that says beta without
        char t[200]; const brush::Mods was = g_rushCfg.mods; const int diff = g_rushCfg.difficulty; g_rushCfg.difficulty = brush::kDiffDemon; g_rushCfg.mods = brush::DiffMods(brush::kDiffDemon);
        CHECK(Go(kItRushRhythm) && !UiAct() && RushRhythmWant() == !BR_CARDS); CHECK(RushRowText(kItRushRhythm, false, "", t, sizeof t, nullptr) && strstr(t, BR_CARDS ? "Boss rhythm (Beta): OFF" : rhythm::kNote) && !strncmp(RushRhythmHelp(), N3_RHYTHM_BETA, strlen(N3_RHYTHM_BETA)));
        if (BR_CARDS) {
            CHECK(!Go(kItRushMode) && Go(kItRushModsOpen) && !UiAct() && InOrder({kItRushDiff, kItRushMod + brush::kMBaseSpd, kItRushMod + brush::kMDmgPct, kItBack}) && !Go(kItRushMod + brush::kMChance) && !Go(kItRushMode) && !Go(kItRushKiColors));
            CHECK(RushRecDiff().find(brush::kRecSteady) != std::string::npos && !brush::RecOld("a|" + RushRecDiff() + "|b") && !brush::RecRhythm("a|" + RushRecDiff() + "|b") && RushDiffText() == "Demon" && RushSteadySpeed() == rhythm::SpeedOf(brush::kDiffDemon));
            CHECK(RushChange(kItRushMod + brush::kMDmgPct, 1) && g_rushCfg.difficulty == brush::kDiffCustom && RushSteadySpeed() == rhythm::SpeedOf(brush::kDiffDemon)); CHECK(!UiBack());
            g_rushCfg.difficulty = brush::kDiffDemon; RushRhythmSet(true); CHECK(RushRecDiff().find(brush::kRecSteady) == std::string::npos && RushDiffText() == "Demon, Rhythm (Beta)" && brush::RecRhythm("a|" + RushRecDiff() + "|b"));
        } else CHECK(RushDiffText() == "Demon");
        g_rushCfg.difficulty = diff; g_rushCfg.mods = was; g_msg[0] = 0;
    }
    if (RushRhythm()) {  // the player's own values of the rhythm: on the page, and dim with the reason while the Combat tool does not read them
        N3CombatApi* const t = const_cast<N3CombatApi*>(g_combat); const auto caps = t->caps_now; char b[200]; uint32_t c = 0;
        for (int f = brush::kMGapOften; f <= brush::kMInside; ++f) {
            t->caps_now = []() -> uint32_t { return 1; }; CHECK(RushRowText(kItRushMod + f, false, "", b, sizeof b, &c) && strstr(b, "needs a newer Combat tool") && c == cDim);
            t->caps_now = []() -> uint32_t { return N3CB_CAP_FEEL; }; CHECK(RushRowText(kItRushMod + f, false, "", b, sizeof b, &c) && !strstr(b, "needs"));
        }
        t->caps_now = caps;
    }
    Page(kItRushFight, uRushFight, "fight-options");
    {   // the three weights are switches: Off = 0, On again = Nightmare's, the faster ones with both their weights; the saved line keeps every field
        const brush::Mods was = g_rushCfg.mods; const int diff = g_rushCfg.difficulty;
        g_rushCfg.mods = brush::DiffMods(brush::kDiffVeteran);
        const int od = g_rushCfg.mods.v[brush::kMOdW];
        CHECK(RushChange(kItRushMod + brush::kMOdW, 1) && g_rushCfg.mods.v[brush::kMOdW] == od);  // on already: its own weight stays
        CHECK(RushChange(kItRushMod + brush::kMFastW, -1) && !g_rushCfg.mods.v[brush::kMFastW] && !g_rushCfg.mods.v[brush::kMTempoW] && brush::ModText(g_rushCfg.mods, brush::kMFastW) == "Off");
        CHECK(RushChange(kItRushMod + brush::kMFastW, 0) && g_rushCfg.mods.v[brush::kMFastW] == brush::DiffMods(brush::kDiffNightmare).v[brush::kMFastW] && g_rushCfg.mods.v[brush::kMTempoW] > 0);
        CHECK(brush::ModsText(brush::ModsParse(brush::ModsText(g_rushCfg.mods), was)) == brush::ModsText(g_rushCfg.mods));
        g_rushCfg.mods = was; g_rushCfg.difficulty = diff; g_msg[0] = 0;
    }
    Page(kItRushEdit, uRushEdit, "rush-custom");
    Page(kItRushRecord, uRushRecords, "rush-records");
#if BR_CARDS  // the page of the cards: a code of the player's own, every card
    CHECK(g_rushCfg.picks && Go(kItPicksOpen) && !UiAct() && g_uiPages.page == uRushPicks);
    Look("rush-picks");
    CHECK(!g_seen.count(kItPicksCode));
    CHECK(Go(kItPicksMode)); UiChange(1);
    CHECK(g_rushCfg.pickCode != 0);
    g_pk.code = g_rushCfg.pickCode == 1 ? 2 : 1;  // the last run had another code
    g_msg[0] = 0; Look("rush-picks-code");
    CHECK(Seen(kItPicksCode) && Seen(kItPicksLast));
    for (int i = 0; i < brush::PickCount(); ++i) CHECK(Seen(kItPicksCard + i));
    CHECK(Go(kItPicksLast) && !UiAct() && g_rushCfg.pickCode == g_pk.code);
    CHECK(!UiBack() && g_uiPages.page == uRush);
#else
    CHECK(RushPickTag().empty() && !RushPickShuffle());
#endif
    // the custom list: add a boss, take it out
    CHECK(Go(kItRushEdit) && !UiAct() && Go(kItRushAddOpen) && !UiAct() && g_uiPages.page == uRushAdd);
    g_msg[0] = 0; Look("rush-add");
    g_sel = 0; CHECK(!UiAct() && g_rushCfg.custom.size() == 1 && !UiBack());
    g_msg[0] = 0; Look("rush-custom-one");
    CHECK(Seen(kItRushEdEntry) && Seen(kItRushClearList) && Seen(kItRushCopy));
    CHECK(InOrder({kItRushAddOpen, kItRushCopy, kItRushEdEntry, kItRushClearList, kItBack}) && !UiBack());
    CHECK(Go(kItRushEdit) && !UiAct() && g_sel == 0 && List()[0] == kItRushAddOpen);  // no boss (A removes) under the cursor when the page opens
    {   const auto keep = g_rushCfg.custom; const auto ids = RushListIds(brush::kStory);  // the last boss taken out: the cursor goes to the one before it, not to "Clear"
        g_rushCfg.custom.assign(ids.begin(), ids.begin() + 2);
        CHECK(Go(kItRushEdEntry + 1) && !UiAct() && g_rushCfg.custom.size() == 1 && List()[(size_t)g_sel] == kItRushEdEntry);
        CHECK(!UiAct() && g_rushCfg.custom.empty() && List()[(size_t)g_sel] == kItRushCopy);
        g_rushCfg.custom = keep; g_msg[0] = 0; CHECK(!UiBack()); }
    // the arena table: read in the first seconds in the world. Start waits for it and then goes off, with an end to the waiting
    {
        const uint32_t noTable = N3TRIPS_CAP_SWAP | N3TRIPS_CAP_XWORLD | N3TRIPS_CAP_RETURN | N3TRIPS_CAP_MATCH_SWAP;  // 0xAA, as in the game's log
        const uint32_t table = noTable | N3TRIPS_CAP_TABLE | N3TRIPS_CAP_TRAVEL | N3TRIPS_CAP_NATIVE;
        const N3BossesApi* const bosses = g_bosses;
        static N3BossesApi dies; dies.caps = N3_BOSSES_CAP_PLAYERDIED; g_bosses = &dies;
        static const char* blocked; blocked = nullptr;
        trips->can_start = [](uint32_t, char* w, int n) { if (blocked) snprintf(w, (size_t)n, "%s", blocked); return blocked ? 0 : 1; };
        const std::vector<int> arenas = RushArenaRows(); CHECK(!arenas.empty());
        const auto over = [] { g_rush = brush::Run{}; NoCards(); g_rushRunArena = -1; g_startClose = false; g_startWait.Cancel(); g_confirm = -9; g_msg[0] = 0; };
        const auto press = [] { UiOpen(false); g_rushMenuOpen = true; CHECK(Go(kItRushStart)); return UiAct(); };
        const auto row = [] { static char t[112]; uint32_t c = 0; CHECK(RushRowText(kItRushStart, false, " ", t, sizeof t, &c)); return std::string(t); };
        // ready: A asks, A again starts, nothing waits
        trips->caps = table;
        CHECK(!RushTravelWhy() && !press() && !g_startWait.On() && strstr(g_msg, "A confirm") && UiAct() && g_rush.Active()); over();
        // not ready, then ready
        for (uint32_t early : {0u, noTable}) {
            trips->caps = early;
            CHECK(strstr(RushTrainTripWhy(arenas[0]), "still loading") && !strstr(RushTrainTripWhy(arenas[0]), "not available") && strstr(CanArena(arenas[0]), "still loading"));
            CHECK(!press() && !g_rush.Active() && g_startWait.On() && strstr(g_msg, "still loading") && strstr(row().c_str(), "waiting for arenas to load"));
            const uint64_t until = g_startWait.until;
            CHECK(!UiAct() && g_startWait.until == until);  // a second press does not make it longer
            RushStartWaitTick(until - 5000); CHECK(g_startWait.On() && !g_rush.Active());
            trips->caps = table; blocked = "loading"; RushStartWaitTick(until - 4000); CHECK(g_startWait.On() && !g_rush.Active());  // the game is not ready yet
            blocked = "paused"; RushStartWaitTick(until - 3000); CHECK(!g_startWait.On() && g_rush.Active() && g_startClose);         // paused by this menu: it starts and the page closes
            blocked = nullptr; over();
        }
        // the page is closed while it waits
        trips->caps = noTable; CHECK(!press()); g_rushMenuOpen = false; trips->caps = table; RushStartWaitTick(g_startWait.until - 1); CHECK(g_rush.Active()); over();
        // never ready: it ends with a message, and nothing starts later
        trips->caps = noTable; CHECK(!press()); { const uint64_t until = g_startWait.until; RushStartWaitTick(until - 1); CHECK(g_startWait.On()); RushStartWaitTick(until); }
        CHECK(!g_startWait.On() && !g_rush.Active() && strstr(g_msg, "did not load within 20 s")); trips->caps = table; RushStartWaitTick(Ms() + 100000); CHECK(!g_rush.Active() && !g_startClose); over();
        // B takes it back
        trips->caps = noTable; CHECK(!press() && !UiBack() && !g_startWait.On() && g_uiPages.page == uRush); trips->caps = table; RushStartWaitTick(Ms()); CHECK(!g_rush.Active()); over();
        // not on this game version: said at once, nothing waits; also when that turns out during the wait
        for (uint32_t never : {(uint32_t)N3TRIPS_CAP_TABLE, (uint32_t)N3TRIPS_CAP_MATCH_SWAP, (uint32_t)(N3TRIPS_CAP_SWAP | N3TRIPS_CAP_TABLE)}) {
            trips->caps = never;
            CHECK(strstr(RushTrainTripWhy(arenas[0]), "not available on this game version") && !press() && !g_startWait.On() && !g_rush.Active() && g_msg[0] && !strstr(g_msg, "still loading")); over();
        }
        trips->caps = 0; CHECK(!press() && g_startWait.On()); trips->caps = N3TRIPS_CAP_MATCH_SWAP; RushStartWaitTick(Ms()); CHECK(!g_startWait.On() && !g_rush.Active() && g_msg[0] && !strstr(g_msg, "still loading")); over();
        // the first line and the arena row say the real reason, with the tools there (the Ally on 2.02: "ready", "none available (needs the Trips and Bosses tools)")
        {   static N3PageSnapshot snap; static N3SummonApi noSpawn; noSpawn = *g_summon; noSpawn.caps = N3_SUMMON_CAP_CATALOG;
            const N3SummonApi* const can = g_summon; const std::string pick = g_rushCfg.arenaBoss; UiOpen(false);
            const auto page = [&](const char* status, const char* arena) {  // status after ") - "; arena = the text of the row up to the mark of its page
                Sleep(510); UiFill(snap.rows, (int)N3PAGES_MAX_ROWS, snap.footer, sizeof snap.footer);
                const char* st = strstr(snap.rows[0].text, ") - ");
                char t[112]; uint32_t c = 0; const bool ok = RushRowText(kItRushArenaBoss, false, " ", t, sizeof t, &c); if (char* a = strstr(t, "   >")) *a = 0;
                const bool good = ok && st && !strcmp(st + 4, status) && (!arena || !strcmp(t, arena)) && !strstr(t, "needs the") == !strstr(status, "needs the");
                if (!good) printf("  '%s' / '%s'\n", snap.rows[0].text, t);
                return good; };
            g_rushCfg.arenaBoss.clear();
            trips->caps = table; CHECK(page("ready", nullptr));
            blocked = "loading"; CHECK(page("loading", nullptr)); blocked = nullptr;
            trips->caps = noTable; CHECK(page("still loading", "  Arena: < still loading >"));
            trips->caps = 0; CHECK(page("still loading", "  Arena: < still loading >"));
            for (uint32_t c : {(uint32_t)N3TRIPS_CAP_TABLE, (uint32_t)(N3TRIPS_CAP_TABLE | N3TRIPS_CAP_COVER)}) for (const N3SummonApi* s : {can, (const N3SummonApi*)&noSpawn}) {
                trips->caps = c; g_summon = s; blocked = "loading";  // no waiting helps: said before "loading"
                CHECK(page("not on this game version", "  Arena: < none >   (not on this game version)")); }
            blocked = nullptr; g_rushCfg.arenaBoss = brush::kArenaFirstBoss; CHECK(page("not on this game version", BR_CARDS ? "  Arena: < none >   (not on this game version)" : "  Arena: < First boss's arena >   (not on this game version)")); g_rushCfg.arenaBoss.clear();
            CHECK(!press() && !strstr(g_msg, "needs the") && strstr(g_msg, "on this game version")); over();
            trips->caps = table; CHECK(page("ready", nullptr));                                      // the arena trip brings them, the tool's own summon is not needed
            dies.caps = 0; CHECK(page("not on this game version", nullptr)); dies.caps = N3_BOSSES_CAP_PLAYERDIED;
            g_summon = nullptr; CHECK(page(NeedSummon(), nullptr)); g_summon = can;
            g_trips = nullptr; CHECK(page(NeedTrips(), nullptr)); g_trips = trips;
            g_rushCfg.arenaBoss = pick; Sleep(510); }
        trips->caps = 0xFFFFFFFFu; trips->can_start = [](uint32_t, char*, int) { return 1; }; g_bosses = bosses; g_rushMenuOpen = false; UiOpen(false);
    }
    // still in the arena of the last run: the way back
    g_state = 1; Look("rush-return"); CHECK(Seen(kItRushReturn) && InOrder({kItRushStart, kItRushReturn, kItRushPreset})); g_state = 0;
    // a run is going, with a pick to take; then it is over
    const auto ids = RushListIds(brush::kStory);
    CHECK(ids.size() >= 3);
    for (size_t i = 0; i < 3 && i < ids.size(); ++i) { brush::Entry e; e.id = ids[i]; e.name = RushNameOf(ids[i]); g_rush.e.push_back(e); }
    g_rush.label = "Main story"; g_rush.diff = "Default"; g_rush.phase = brush::kQueued; g_rush.cur = 1; g_rush.e[0].cleared = true;
    CHECK(g_rush.Active());
    if (RushRhythm()) {  // during a run: the cursor reaches every value of the rhythm, Left / Right change it at once
        N3CombatApi* const t = const_cast<N3CombatApi*>(g_combat); const auto caps = t->caps_now; t->caps_now = []() -> uint32_t { return N3CB_CAP_FEEL; };
        const brush::Mods was = g_rushCfg.mods; const int diff = g_rushCfg.difficulty; const std::string shown = g_rush.diff;
        UiOpen(true); CHECK(Go(kItRushModsOpen) && !UiAct() && g_uiPages.page == uRushMods);
        for (int f = brush::kMGapOften; f <= brush::kMInside; ++f) {
            CHECK(Go(kItRushMod + f)); const int v = g_rushCfg.mods.v[f]; g_rushModsAt = 1;
            UiChange(1); CHECK(g_rushCfg.mods.v[f] > v && !g_rushModsAt && g_rush.Active()); UiChange(-1); CHECK(g_rushCfg.mods.v[f] == v);
        }
        CHECK(!UiBack() && g_uiPages.page == uRush);
        g_rushCfg.mods = was; g_rushCfg.difficulty = diff; g_rush.diff = shown; t->caps_now = caps; g_msg[0] = 0;
    }
#if BR_CARDS
    brush::PickStart(g_pk, true, 12345);
    CHECK(brush::PickDraw(g_pk, 1, 0xFFFFFFFFu) && brush::PickOpen(g_pk));
#endif
    UiOpen(false); Look("rush-running");
#if BR_CARDS
    for (int i = 0; i < brush::kPickOffer; ++i) CHECK(Seen(kItPicksTake + i));
    CHECK(InOrder({kItPicksTake, kItRushNow}));
    { const auto l = List(); CHECK(std::find(l.begin(), l.end(), kItPlay) == l.end()); }  // no change of the way to play in the middle of a run
#endif
    CHECK(Seen(kItRushNow) && Seen(kItRushEnd) && Seen(kItRushSplit) && Seen(kItRushSplit + 2));
    CHECK(InOrder({kItRushNow, kItRushEnd, kItRushDiff, kItRushRhythm, kItRushMode, kItRushModsOpen, kItRushFight, kCards, kItRushArenaBoss, kItRushRecord, kItRushSplit, kItRushHudOpen, kItBack}));
    // the menu closed and opened again: the same row, and never End run or the way back in its place once the run is over
#if BR_CARDS
    CHECK(Go(kItPicksOpen)); UiRemember(); { const brush::PickRun k = g_pk; g_pk = brush::PickRun{}; UiOpen(true); CHECK(List()[(size_t)g_sel] == kItPicksOpen); g_pk = k; }
#endif
    CHECK(Go(kItRushEnd)); UiRemember(); { const int ph = (int)g_rush.phase; g_rush.phase = brush::kDone; g_state = 1; UiOpen(true); CHECK(List()[(size_t)g_sel] == kItRushStart); g_state = 0; g_rush.phase = static_cast<decltype(g_rush.phase)>(ph); }
    NoCards(); UiOpen(false); Look("rush-running-now"); CHECK(List()[0] == kItRushNow);
    g_rush.phase = brush::kDone; NoCards();
    UiOpen(false); Look("rush-over");
    CHECK(!g_rush.Active());
    CHECK(InOrder({kItRushStart, kItRushPreset, kItRushRecord, kItRushSummary, kItRushSplit, kItRushSplit + 2, kItRushClear, kItRushHudOpen}));
    CHECK(Go(kItRushClear) && !UiAct() && !Go(kItRushClear)); UiOpen(false);
    // the Return object after the run: Boss Rush holds it while the end of its run is on, its page opens when the object was used
    {   static N3TripsApi* const t = const_cast<N3TripsApi*>(g_trips);
        static N3GateReq held; static int holds, drops, used, homes;
        const N3TripsApi was = *t;
        t->gate_hold = [](const N3GateReq* r) { held = *r; ++holds; return N3GATE_HELD | N3GATE_UP; };
        t->gate_drop = [](const char* o) { if (!strcmp(o, BR_ID)) ++drops; };
        t->gate_used = [](const char* o) { const int u = !strcmp(o, BR_ID) && used; used = 0; return u; };
        t->return_home = [] { ++homes; return 1; };
        used = 1; CHECK(!RushGateUsed()); CHECK(!drops);                                              // nothing held: nothing is ours
        g_rushScene = brush::EndScene{}; brush::EndSceneOpen(g_rushScene, RushEndNow());
        RushGateHold();
        CHECK(holds == 1 && held.size == sizeof held && held.flags == (N3GATE_F_OBJECT | N3GATE_F_PLACE | N3GATE_F_LAST_ARENA | N3GATE_F_CLOSE));
        CHECK(!strcmp(held.owner, BR_ID) && !strcmp(held.page, BR_PAGE));
        used = 0; UiOpen(false); CHECK(g_uiPages.page == uRush);
        CHECK(Go(kItRushPreset) && !UiAct() && g_uiPages.page == uRushPresets); UiRemember();
        used = 1; UiOpen(true); CHECK(g_uiPages.page == uRushReturn);                                // over the remembered page
        CHECK(Go(kItRushAgain) && Go(kItRushReturn));
        g_state = 1; Look("rush-gate"); g_state = 0;
        CHECK(Go(kItRushReturn) && UiAct() && homes == 1);                                           // home, the menu closes
        UiRemember(); UiOpen(true); CHECK(g_uiPages.page == uRushPresets);                           // the tab opened by hand is as it was
        used = 1; CHECK(RushShowReturn() && UiBack());                                               // the tab was open already; B closes it
        RushSceneClose("test"); CHECK(drops == 1 && !g_rushScene.open);
        CHECK(!Go(kItRushAgain) && Go(kItRushReturn));                                               // over: only the way home is left
        used = 1; CHECK(!RushShowReturn()); RushSceneClose("test"); CHECK(drops == 1);
        t->gate_hold = [](const N3GateReq*) { ++holds; return 0; }; RushGateHold(); CHECK(!g_rushGateSaid); RushGateDrop();
        ((N3SvcHeader*)t)->size = (uint32_t)offsetof(N3TripsApi, gate_hold); holds = 0; RushGateHold(); CHECK(!holds && !RushGateUsed());  // an older tool
        *t = was; UiOpen(false);
    }
    g_rush = brush::Run{}; NoCards(); UiOpen(false);
    OwnPageChecks(trips);
    OwnSettingsChecks();
    // nothing of the first page and its settings is left out
    for (int item : {kItRushStart, kItRushPreset, kItRushHud, kItRushEdit, kItRushSummary, kItRushClear, kItRushDiff, kItRushRhythm, kItRushMode, kItRushModsOpen, kItRushArenaBoss,
                     kItRushRecord, kItRushHudX, kItRushHudY, kItRushHudScale, kItRushHudOpen, kItRushKiColors, kCards, kItRushArenaFirst})
        CHECK(Seen(item));
    for (int i = 0; i < brush::kModRows; ++i) CHECK(Seen(kItRushMod + brush::ModPageOrder(i)));
    CHECK(!g_seen.count(kItRushMod + brush::kMOdSec) && !g_seen.count(kItRushMod + brush::kMTempoW));  // they do nothing of their own
    for (int r : {N3_BR_FINAL_BLOW, N3_BR_NO_GRAPPLE, N3_BR_LOOT, N3_BR_DEATH_ANIM, N3_BR_INF_HEALTH, N3_BR_DAMAGE, N3_BR_NUMBERS}) CHECK(Seen(fightopt::kItem + r));
    for (int i = 0; i < brush::kPresetCount; ++i) CHECK(Seen(kItRushPresetPick + i));
    printf("rows seen: %d\nboss_run_page_test: %d checks, %d failed\n", (int)g_seen.size(), g_checks, g_failed);
    for (const wchar_t* f : {L"\\" BR_LISTS, L"\\" BR_INI, L"\\" BR_RECORDS, L"\\Nioh3BossRush.log", L"\\Nioh3Roguelike.log", L"\\Nioh3Roguelike_records.tsv"}) DeleteFileW((own + f).c_str());
    RemoveDirectoryW(own.c_str());
    fflush(stdout);
    return g_failed != 0;
}
