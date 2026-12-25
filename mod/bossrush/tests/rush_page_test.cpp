// rush_page_test.cpp - Boss Rush's own page in the real mod (bossrush.cpp itself): common/tests/boss_run_page_test.h, and what only Boss Rush has. No cards here.
// Built and run by mod/tests/contracts/run_contract_tests.py.
#include "../bossrush.cpp"
#include "../../common/tests/boss_run_page_test.h"
// One boss (one/) is not in this test: no fight of its own is ever on, and it never starts
namespace addon {
bool Boot(HMODULE) { return false; }
void MatchRead(MatchNow& m) { m = MatchNow{}; }
void Say(const char*, ...) {}
const char* StartWhy() { return "not in this test"; }
}  // namespace addon
void OwnPageChecks(N3TripsApi*) {
    // the cards are Roguelike's: nothing on the page speaks of them, and an old "picks=1" of the lists file changes nothing but stays in it
    CHECK(WriteTextAtomic(RushPath(), "preset=story\npicks=1\npick_code=4711\n"));
    g_rushCfg = brush::Settings{}; g_rushCfgLoaded = false; RushLoad();
    CHECK(g_rushCfg.picks && RushPickTag().empty() && !RushPickShuffle() && RushSave());
    std::string t; CHECK(ReadText(RushPath(), t) && t.find("picks=1") != std::string::npos && t.find("pick_code=4711") != std::string::npos);
    UiOpen(false);
    for (int it : List()) { char x[112] = ""; uint32_t c = 0; if (it != kItBack) CHECK(RushRowText(it, false, " ", x, sizeof x, &c) && !strstr(x, "Roguelike") && !strstr(x, "cards") && !strstr(RushFooter(it), "cards") && !strstr(RushFooter(it), "a card")); }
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
