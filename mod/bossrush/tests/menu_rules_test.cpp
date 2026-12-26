// menu_rules_test.cpp - batch B8 of the 2.0.26 audit (Boss Rematch menu cleanup), offline. Run from mod/bossrush (build.bat does).
// 1. bossrush/one/menu/menu_rules_calc.h: removed switches, live rows, the [General] Enabled move.
// 2. Every live key names a real 0/1-or-key row of the generated settings catalogue (a rename there must not make a row silently restart-only).
// 3. Source contract: no code reads the removed switches; no other mod's row (Controller features, DPS, Arts Proficiency) is left on the
//    Boss Rematch pages; Boss Rush links to Boss Matches' rules instead of embedding them and says "Training is off" when it is.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "../one/menu/menu_rules_calc.h"
#include "../one/menu/settings_catalog.h"
#include "rematch_src.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string Slurp(const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static int Count(const std::string& s, const std::string& w) { int k = 0; for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++k; return k; }

int main() {
    using namespace brmenu;
    // 1. rules
    CHECK(RemovedSwitch("General", "Enabled") && RemovedSwitch("Rematch", "Enable") && RemovedSwitch("Menu", "Overlay"));
    CHECK(RemovedSwitch("General", "DecryptWaitSeconds") && RemovedSwitch("Rematch", "FightNow") && RemovedSwitch("Rematch", "FightNowWarp") && RemovedSwitch("Rematch", "FightNowSpawn") && RemovedSwitch("Rematch", "ShowUnverified"));
    CHECK(!RemovedSwitch("Rematch", "ShowAll") && !RemovedSwitch(nullptr, nullptr));
    CHECK(LiveOf("Rematch", "ShowAll") == kShowAll && LiveOf("Menu", "Hotkey") == kLiveNone && LiveOf("Menu", "PadGesture") == kLiveNone);  // the old window's keys: ignored
    CHECK(LiveOf("General", "DecryptWaitSeconds") == kLiveNone && LiveOf("Remote", "Pipe") == kLiveNone);
    for (int i = 0; i < kLiveN; ++i) CHECK(LiveOf(LiveNameOf(i).section, LiveNameOf(i).key) == i);
    CHECK(std::strstr(LiveHelp(), "at once") && !std::strstr(LiveHelp(), "restart the game"));
    CHECK(FlagOf("1", false) && !FlagOf("0", true) && FlagOf("", true) && !FlagOf("x", false) && FlagOf("10", true) && !FlagOf(nullptr, false));

    // 2. live keys against the generated catalogue
    for (int i = 0; i < kLiveN; ++i) {
        int at = -1;
        for (int k = 0; k < kConfigN; ++k)
            if (KeyIs(kConfigSettings[k].section, kConfigSettings[k].key, LiveNameOf(i).section, LiveNameOf(i).key)) at = k;
        CHECK(at >= 0);
        if (at >= 0) CHECK(kConfigSettings[at].kind == setting_ui::Kind::Choice);
        if (at < 0) printf("  live key [%s] %s is not in menu/settings_catalog.h\n", LiveNameOf(i).section, LiveNameOf(i).key);
    }

    // 3. source contract
    // (Boss Rush's own rows are checked by Boss Rush's tests: mod/bossrush/tests/boss_rush_test.cpp; it is its own DLL since 2.0.28)
    const std::string rem = RematchSource("one"), mainc = Slurp("one/main.cpp"), ui = Slurp("one/ui.cpp"),
                      pdef = Slurp("one/menu/page_defaults_menu.h");
    CHECK(!rem.empty() && !mainc.empty() && !ui.empty() && !pdef.empty());
    // M20: the removed switches are not read (the one-time [General] Enabled move reads it with a -1 default, never as a switch)
    CHECK(rem.find("L\"Rematch\", L\"Enable\"") == std::string::npos && mainc.find("L\"Rematch\", L\"Enable\"") == std::string::npos);
    CHECK(ui.find("L\"Overlay\"") == std::string::npos && mainc.find("L\"General\", L\"Enabled\", 1") == std::string::npos);
    CHECK(rem.find("!brmenu::RemovedSwitch(kConfigSettings[i].section, kConfigSettings[i].key)") != std::string::npos);  // never listed
    CHECK(pdef.find("&& !brmenu::RemovedSwitch(d.section, d.key)) f(i, d);") != std::string::npos);  // never reset (written)
    // M27: live rows apply at once and never say "restart"
    CHECK(rem.find("bool ApplyLiveSetting(int index, bool log) {") != std::string::npos && rem.find("if (ApplyLiveSetting(index))") != std::string::npos);
    // the mod menu is the only window: no own overlay, key or pad hook, and no Mod menu / Close rows
    for (const char* gone : {"CreateWindow", "GetAsyncKeyState", "XInput", "Hotkey", "PadGesture"}) CHECK(ui.find(gone) == std::string::npos);
    CHECK(rem.find("kItClose") == std::string::npos && rem.find("Mod menu   A") == std::string::npos);
    // M23 / M31 / M3: no other mod's rows on Boss Rematch pages, no dead handlers
    for (const char* gone : {"kItCtlFeat", "kItDps", "kItApInfo", "CtlFeatToggle", "DpsToggle", "DpsTimerStep", "ApInfoToggle", "ControllerFeaturesSave"})
        CHECK(rem.find(gone) == std::string::npos && pdef.find(gone) == std::string::npos);
    CHECK(rem.find("controller_features.h") == std::string::npos);
    CHECK(rem.find("bossrush/") == std::string::npos && rem.find("RushTick") == std::string::npos && ui.find("RushTick") == std::string::npos);  // Boss Rush is not here any more
    // M24 / audit #15-#16 (G-br): no Boss Rematch row needs Training or Enemy AI, so no "needs" helper is left (Training off is not
    // "too old" either: nothing asks)
    CHECK(rem.find("TrainingNeedWhy") == std::string::npos && rem.find("EnemyAiNeedWhy") == std::string::npos && rem.find("Nioh3EnemyAI") == std::string::npos);
    // Boss Matches and Training are separate: no row, text or call here leads to the other mod
    const std::string prov = Slurp("one/menu/pages_provider_impl.h"), mani = Slurp("manifest.ini"), tcl = Slurp("one/trips_client.h");
    CHECK(!prov.empty() && !mani.empty() && !tcl.empty());
    for (const char* gone : {"page.Training", "Nioh3Training.dll", "Train here", "Train in this arena", "N3_TRAINING_SVC", "N3TRIP_TRAINING"})
        for (const std::string* s : {&rem, &mainc, &ui, &prov, &tcl}) CHECK(s->find(gone) == std::string::npos);
    CHECK(Count(mani, "Training") == 1 && mani.find("\nCategory=Bosses & Training") != std::string::npos);  // only the heading it is listed under
    CHECK(Count(rem, "N3CTX_MATCH_HELD") == 1 && Count(rem, "N3CTX_FIGHT_HELD") >= 1);
    // M1: the settings rows are re-read at every open (a Mod Forge edit is never written back over)
    CHECK(rem.find("if (g_configSaveState.load() != 1 && !g_configSavePending) UiSettingsPrepare();") != std::string::npos);
    CHECK(rem.find("st.Reload(kConfigSettings, IniPath())") != std::string::npos && rem.find("if (st && st != g_configStamp) {") != std::string::npos);  // B4 API + ini watch

    printf("menu_rules_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
