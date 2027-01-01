// rush_page_test.cpp - Boss Rush's own page in the real mod (bossrush.cpp itself): common/tests/boss_run_page_test.h, and what only Boss Rush has. No cards here.
// Built and run by mod/tests/contracts/run_contract_tests.py.
#include "../../common/tests/codes_fake.h"
#include "../bossrush.cpp"
#include "../../common/tests/boss_run_page_test.h"
// One boss (one/) is not in this test: no fight of its own is ever on, and it never starts
namespace addon {
bool Boot(HMODULE) { return false; }
void RunTick(bool) {}
void MatchRead(MatchNow& m) { m = MatchNow{}; }
void Say(const char*, ...) {}
const char* StartWhy() { return "not in this test"; }
static int g_one = 2;  // settings of One boss that are not at their default
int OneDiffer(int page) { return page ? -1 : g_one; }
int OneReset(int) { g_one = 0; return 0; }
}  // namespace addon
static void SavedChecks();
static void FightCodeChecks();
static void ResetChecks();
void OwnPageChecks(N3TripsApi*) {
    // the cards are Roguelike's: nothing on the page speaks of them, and an old "picks=1" of the lists file changes nothing but stays in it
    CHECK(WriteTextAtomic(RushPath(), "preset=story\npicks=1\npick_code=4711\n"));
    g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad();
    CHECK(g_rushCfg.picks && RushPickTag().empty() && !RushPickShuffle() && RushSave());
    std::string t; CHECK(ReadText(RushPath(), t) && t.find("picks=1") != std::string::npos && t.find("pick_code=4711") != std::string::npos);
    FightCodeChecks();
    SavedChecks();
    ResetChecks();
    UiOpen(false);
    for (int it : List()) { char x[112] = ""; uint32_t c = 0; if (it != kItBack) CHECK(RushRowText(it, false, " ", x, sizeof x, &c) && !strstr(x, "Roguelike") && !strstr(x, "cards") && !strstr(RushFooter(it), "cards") && !strstr(RushFooter(it), "a card")); }
}
static N3BossesApi* g_rules; static int g_rv[64];
static bool Text(const char* t) { static N3PageSnapshot s; memset(&s, 0, sizeof s); const int n = UiFill(s.rows, (int)N3PAGES_MAX_ROWS, s.footer, sizeof s.footer); return Shows(s, n, t); }
static std::string g_rvKept;
static void FightCodeChecks() {  // the Fight options' code on the page every mode has: copy, look at it, use it, undo (all else: common/tests/fight_code_test.cpp)
    namespace fc = fightopt::code;
    const N3BossesApi* const tool = g_bosses;
    static N3BossesApi rules = *Tool<N3BossesApi>(N3_BOSSES_VERSION, Zero);
    rules.rules_ready = [] { return ~0ull; }; rules.rule = [](int r) { return g_rv[r]; }; rules.rule_set = [](int r, int v, int) { return g_rv[r] = v; };
    rules.rules_before = [](char* o, int n) { if (o && n > 0) snprintf(o, (size_t)n, "%s", g_rvKept.c_str()); return (int)g_rvKept.size(); }; rules.rules_before_set = [](const char* s) { g_rvKept = s ? s : ""; return 1; };
    g_bosses = &rules; for (int& v : g_rv) v = 0;
    for (const auto& r : fightopt::kRows) g_rv[r.rule] = r.def;
    fc::g.asked = true; fc::g.codes = {&codesvc::kCodes, codesvc::Add(&fc::kKind)}; CHECK(fc::g.codes.kind > 0);
    g_rv[N3_BR_LOOT] = 1; g_rv[N3_BR_INF_HEALTH] = 2; g_rv[N3_BR_DAMAGE] = 150; g_rv[N3_BR_BOSS_DAMAGE] = 75; g_rv[N3_BR_BOSS_SPEED] = 120;
    UiOpen(false); CHECK(Go(kItRushFight) && !UiAct() && g_uiPages.page == uRushFight && Go(fc::kCopy) && !UiAct() && strstr(g_msg, "Copied. ") && !wcsncmp(fakeclip::Code(), L"N3FO1-", 6)); g_msg[0] = 0;
    for (const auto& r : fightopt::kRows) g_rv[r.rule] = r.def;
    CHECK(Go(fc::kPaste) && !UiAct() && !g_msg[0] && g_sel == 0 && List()[0] == fc::kUse && Text("Boss loot: OFF -> ON") && Text("Your damage: 100% -> 150%") && !g_rv[N3_BR_LOOT]);  // the cursor is on "Use"
    Look("fight-code");
    g_sel = 0; CHECK(!UiAct() && g_rv[N3_BR_LOOT] == 1 && g_rv[N3_BR_BOSS_DAMAGE] == 75 && g_rv[N3_BR_BOSS_SPEED] == 100 && g_uiPages.page == uRushFight && strstr(g_msg, "undo it")); g_msg[0] = 0;
    CHECK(Go(fc::kUndo)); Look("fight-code-used"); CHECK(Go(fc::kUndo) && !UiAct() && !g_rv[N3_BR_LOOT] && g_rv[N3_BR_DAMAGE] == 100 && g_rvKept.empty() && !Go(fc::kUndo));
    g_msg[0] = 0; fc::g.codes = {}; g_bosses = tool; g_confirm = -9; UiBack(); UiOpen(false);
}
static void SavedChecks() {  // saved runs and their codes, through the page
    const brush::Settings keep = g_rushCfg; const N3BossesApi* const tool = g_bosses;
    UiOpen(false); CHECK(!Seen(kItSaved) || !g_svCodes.api);
    for (int it : List()) CHECK(it != kItSaved);                                          // no service: no row
    g_svCodes = {&codesvc::kCodes, codesvc::Add(&saved::kKind)}; CHECK(g_svCodes.kind > 0);
    static N3BossesApi rules = *Tool<N3BossesApi>(N3_BOSSES_VERSION, Zero); g_rules = &rules; for (int& v : g_rv) v = 0;
    g_rv[N3_BR_FINAL_BLOW] = 1; g_rv[N3_BR_COMBO_MS] = 1000; g_rv[N3_BR_FINAL_BLOW_MS] = 6000; g_rv[N3_BR_BOSS_DAMAGE] = 100;
    rules.rules_ready = [] { return ~0ull; }; rules.rule = [](int r) { return g_rv[r]; }; rules.rule_set = [](int r, int v, int) { return g_rv[r] = v; };
    g_bosses = &rules;
    const auto ids = RushListIds(brush::kStory);
    g_rushCfg.preset = brush::kCustom; g_rushCfg.custom.assign(ids.begin(), ids.begin() + 3); g_rushCfg.difficulty = brush::kDiffVeteran; g_rushCfg.mods = brush::DiffMods(brush::kDiffVeteran); g_rushCfg.mode = brush::kModeSlow; g_rushCfg.arenaBoss = brush::kArenaFirstBoss;
    g_rv[N3_BR_DARK_REALM] = 1; g_rv[N3_BR_BOSS_DAMAGE] = 150; g_rv[N3_BR_INF_HEALTH] = 1;
    UiOpen(false); CHECK(InOrder({kItRushStart, kItRushEdit, kItSaved, kItRushDiff}));
    CHECK(Go(kItSaved) && !UiAct() && g_uiPages.page == uSaved && InOrder({kItSvKeep, kItSvCopyNow, kItSvPaste, kItSvNone, kItBack}));
    g_msg[0] = 0; Look("saved-none");
    // copied, pasted, looked at, not kept, then kept
    CHECK(Go(kItSvCopyNow) && !UiAct() && strstr(g_msg, "Copied. ")); printf("%ls\n", fakeclip::g_clip); const std::wstring code = fakeclip::Code(); CHECK(std::wstring(fakeclip::g_clip) == L"Nioh 3 Boss Rush: \"My run\"\r\nTo use it, copy this whole message, then in the game's mod menu open Boss Rush > A run > Saved runs and codes and choose Paste.\r\n\r\n" + code); CHECK(!code.compare(0, 6, L"N3BR1-") && code.size() < 80);
    printf("three bosses as a code: %d characters\n", (int)code.size());
    fakeclip::Set(L"N3CT1-abc"); CHECK(Go(kItSvPaste) && !UiAct() && g_uiPages.page == uSaved && strstr(g_msg, "mod you do not have"));
    static const N3CodeKind ct = {sizeof ct, 1, "CT", "Combo Trials", "Training > Combo Trials", nullptr, nullptr}; codesvc::Add(&ct); CHECK(!UiAct() && !strcmp(g_msg, "This is a Combo Trials code. Paste it under Training > Combo Trials."));
    fakeclip::Set((L"try this ```" + code + L"```").c_str()); g_rv[N3_BR_DARK_REALM] = 0;
    CHECK(!UiAct() && g_uiPages.page == uSavedNew && InOrder({kItSvSave, kItSvCancel, kItSvInfo, kItBack})); g_msg[0] = 0; Look("saved-pasted");
    CHECK(Text("Pasted run: My run") && Text("Difficulty: Veteran") && Text("Modifiers: Slow only") && Text("The arena: the first boss's") && Text("Permanent Dark Realm: ON") && !Text("Infinite") && Text(RushNameOf(ids[2])));
    CHECK(Go(kItSvCancel) && !UiAct() && g_uiPages.page == uSaved && !saved::Count(g_svBook));
    CHECK(Go(kItSvPaste) && !UiAct() && Go(kItSvSave) && !UiAct() && g_uiPages.page == uSaved && saved::Count(g_svBook) == 1 && List()[(size_t)g_sel] == kItSvRow && strstr(g_msg, "Saved as My run."));
    // another run is picked, one own list is not saved: using the saved one keeps it
    g_rushCfg.custom.assign(ids.begin() + 5, ids.begin() + 9); g_rushCfg.difficulty = brush::kDiffDefault; g_rushCfg.mods = brush::DiffMods(0); g_rushCfg.arenaBoss.clear(); g_rv[N3_BR_BOSS_DAMAGE] = 100; Sleep(600);  // the page looks twice a second
    const auto before = g_rushCfg.custom;
    CHECK(Go(kItSvRow) && !UiAct() && g_uiPages.page == uSavedOne && InOrder({kItSvUse, kItSvCopy, kItSvRename, kItSvDelete, kItSvInfo, kItBack})); g_msg[0] = 0; Look("saved-one");
    CHECK(Text("Boss damage: 150 %") && Go(kItSvUse) && !UiAct() && g_uiPages.page == uRush && List()[(size_t)g_sel] == kItRushStart && strstr(g_msg, "is saved as My run (2)"));
    CHECK(g_rushCfg.preset == brush::kCustom && g_rushCfg.custom.size() == 3 && g_rushCfg.custom[0] == ids[0] && g_rushCfg.difficulty == brush::kDiffVeteran && g_rushCfg.mode == brush::kModeSlow && g_rushCfg.arenaBoss == brush::kArenaFirstBoss);
    CHECK(g_rv[N3_BR_BOSS_DAMAGE] == 150 && g_rv[N3_BR_DARK_REALM] == 1 && g_rv[N3_BR_INF_HEALTH] == 1 && saved::Count(g_svBook) == 2 && saved::At(g_svBook, 1)->run.ids == before);
    // renamed, deleted, read again from the file
    CHECK(Go(kItSaved) && !UiAct() && Go(kItSvRow + 1) && !UiAct() && Go(kItSvUse) && !UiAct() && saved::Count(g_svBook) == 2 && g_rushCfg.custom == before);   // both are saved: nothing new
    CHECK(Go(kItSaved) && !UiAct() && Go(kItSvRow + 1) && !UiAct() && Go(kItSvRename) && !UiAct() && g_uiPages.page == uSavedName);
    CHECK(Go(kItSvErase)); for (int i = 0; i < 4; ++i) CHECK(!UiAct()); CHECK(Go(kItSvNamed) && !UiAct() && !strcmp(g_svRun.name, "My run (2)"));   // taken: a number again
    CHECK(Go(kItSvRename) && !UiAct() && Go(kItSvLetter)); UiChange(1); CHECK(!UiAct()); g_msg[0] = 0; Look("saved-name"); CHECK(Go(kItSvNamed) && !UiAct() && !strcmp(g_svRun.name, "My run (2)b"));
    g_svRead = false; g_svBook = {}; SvLoad(); CHECK(saved::Count(g_svBook) == 2 && !strcmp(saved::At(g_svBook, 1)->run.name, "My run (2)b"));
    g_msg[0] = 0; CHECK(!UiBack()); Look("saved"); CHECK(Go(kItSvRow) && !UiAct() && Go(kItSvDelete) && !UiAct() && saved::Count(g_svBook) == 2 && !UiAct() && saved::Count(g_svBook) == 1 && g_uiPages.page == uSaved);
    CHECK(Go(kItSvKeep) && !UiAct() && saved::Count(g_svBook) == 2);
    // a boss nobody knows, Training off, the clipboard taken, a run is on
    { saved::Run r = SvNow(false); r.ids[1] = "R9999"; r.arena = "R9999"; r.rule[6] = 1; char say[160]; CHECK(g_svCodes.api->copy(g_svCodes.kind, saved::Walk, &r, say, sizeof say)); rules.rules_ready = [] { return 0ull; };
      CHECK(Go(kItSvPaste) && !UiAct() && Text("a boss your version does not know") && Text("one your version does not know (R9999)") && Text("cannot start here now") && Text("turn on Training for it")); g_msg[0] = 0; Look("saved-unknown"); CHECK(Go(kItSvCancel) && !UiAct()); }
    fakeclip::g_busy = 100; CHECK(Go(kItSvCopyNow) && !UiAct() && strstr(g_msg, "in use")); fakeclip::g_busy = 0;
    for (int i = saved::Count(g_svBook); i < saved::kMax; ++i) CHECK(!SvAdd(SvNow(false)).empty());
    CHECK(SvAdd(SvNow(false)).empty() && strstr(g_msg, "64 runs are saved"));
    for (int it = kItSaved; it <= kItSvNone; ++it) CHECK(OwnFooter(it) && strlen(OwnFooter(it)) < 190);
    CHECK(DeleteFileW(SvPath().c_str())); g_svBook = {}; g_svCodes.api = nullptr; g_bosses = tool; g_rushCfg = keep; CHECK(RushSave()); g_msg[0] = 0; g_confirm = -9; UiOpen(false);
}
static void ResetChecks() {  // "Reset this page" and "Reset this mod" (reset_owner.h), with the Menu tool's own service code
    const brush::Settings keep = g_rushCfg; const N3BossesApi* const tool = g_bosses; char say[320];
    UiOpen(false); CHECK(Go(kItRushFight) && !UiAct()); for (int it : List()) CHECK(it < N3_RESET_ROW); CHECK(!UiBack());  // no service: no row
    const N3Reset r = {fakereset::Api(), fakereset::Api()->add(&kResetOwner), &kResetOwner}; pk::detail::S().reset = r;
    static int gear; gear = 0; N3TripsApi trips = *g_trips; const N3TripsApi* const had = g_trips; g_trips = &trips;
    trips.setting = [](int) { return gear; }; trips.set_setting = [](int, int v) { gear = v; return 1; };
    g_bosses = g_rules; g_rules->rules_ready = [] { return ~0ull; }; g_rv[N3_BR_BOSS_DAMAGE] = 150;
    CHECK(Go(kItRushFight) && !UiAct() && Go(N3_RESET_ROW + uRushFight) && !UiAct() && strstr(g_msg, " reset.") && g_rv[N3_BR_BOSS_DAMAGE] == 100 && gear == 1 && Text("Reset this page"));
    CHECK(!UiAct() && strstr(g_msg, "at its default already")); g_msg[0] = 0; CHECK(!UiBack());
    const std::vector<std::string> own = {"R1DEA"};
    g_rushCfg = brush::Settings{}; g_rushCfg.custom = own; g_rushCfg.preset = brush::kCustom; g_rushCfg.difficulty = brush::kDiffNightmare; g_rushCfg.mods = brush::DiffMods(brush::kDiffNightmare);
    g_rushCfg.hud = false; g_rushPlace.x = 100; OneTierSet(3);
    CHECK(BrDiffer(uRushHud) == 2 && Go(kItRushHudOpen) && !UiAct() && Go(N3_RESET_ROW + uRushHud) && !UiAct() && g_rushCfg.hud && RushPlace().x == brush::kHudDefX); g_msg[0] = 0; CHECK(!UiBack());
    CHECK(BrDiffer(0) == 2 + 1 + 2);  // run and difficulty, One boss's difficulty, two of its own pages
    g_rush.phase = brush::kFighting; CHECK(g_rush.Active() && N3ResetPress(&r, 0, say, sizeof say) == N3RESET_REFUSED && strstr(say, "a run is on") && g_rushCfg.preset == brush::kCustom);
    g_rush = brush::Run{}; fakereset::g_run = true; CHECK(N3ResetPress(&r, 0, say, sizeof say) == N3RESET_REFUSED); fakereset::g_run = false;
    CHECK(N3ResetPress(&r, 0, say, sizeof say) == N3RESET_ASK && strstr(say, "Boss Rush: 5 settings") && g_rushCfg.preset == brush::kCustom);
    CHECK(N3ResetPress(&r, 0, say, sizeof say) == N3RESET_DONE); RushResetTick();
    CHECK(g_rushCfg.preset == brush::kStory && g_rushCfg.difficulty == brush::kDiffDefault && g_rushCfg.custom == own && !OneTier() && !BrDiffer(0));
    std::string t; CHECK(ReadText(RushPath(), t) && t.find("preset=story") != std::string::npos && t.find("custom=R1DEA") != std::string::npos);
    g_rushCfg = keep; g_bosses = tool; g_trips = had; CHECK(RushSave()); pk::detail::S().reset = N3Reset{}; g_msg[0] = 0; g_confirm = -9; UiOpen(false);
}
void OwnSettingsChecks() {
    // Random weather of an older lists file: into the ini once, then out of the lists file; the combo row on the Mod Combos page has it from there
    for (int was = 1; was >= 0; --was) {
        DeleteFileW(IniPath());
        CHECK(WriteTextAtomic(RushPath(), was ? "preset=story\nrandom_weather=1\n" : "preset=story\nrandom_weather=0\n"));
        g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad();
        CHECK(IniInt(L"BossRush", L"RandomWeather", 0) == was && g_rushCfg.oldWeather == -1);
        std::string t; CHECK(ReadText(RushPath(), t) && t.find("random_weather") == std::string::npos && t.find("preset=story") != std::string::npos);
        WritePrivateProfileStringW(L"BossRush", L"RandomWeather", was ? L"0" : L"1", IniPath());
        g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad();
        CHECK(IniInt(L"BossRush", L"RandomWeather", 0) == !was);  // never a second time
    }
    WritePrivateProfileStringW(L"BossRush", L"RandomWeather", L"0", IniPath());  // the Mod Combos page was first
    CHECK(WriteTextAtomic(RushPath(), "random_weather=1\n")); g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad();
    CHECK(IniInt(L"BossRush", L"RandomWeather", 1) == 0 && g_rushCfg.oldWeather == -1);
}
int main(int argc, char** argv) { return RunPageTest(argc, argv); }
