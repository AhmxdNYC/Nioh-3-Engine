// menu_rules_test.cpp - batch B8 of the 2.0.26 audit (Boss Rematch menu cleanup), offline. Run from mod/Nioh3BossRematch (build.bat does).
// 1. boss_rematch/menu/menu_rules_calc.h: removed switches, live rows, the Training-off / Enemy AI texts, the [General] Enabled move.
// 2. Every live key names a real 0/1-or-key row of the generated settings catalogue (a rename there must not make a row silently restart-only).
// 3. Source contract: no code reads the removed switches; no other mod's row (Controller features, DPS, Arts Proficiency) is left on the
//    Boss Rematch pages; Boss Rush links to Boss Matches' rules instead of embedding them and says "Training is off" when it is.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "../../boss_rematch/menu/menu_rules_calc.h"
#include "../../boss_rematch/menu/settings_catalog.h"
#include "rematch_src.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string Slurp(const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static int Count(const std::string& s, const std::string& w) { int k = 0; for (size_t at = s.find(w); at != std::string::npos; at = s.find(w, at + 1)) ++k; return k; }

int main() {
    using namespace brmenu;
    // 1. rules
    CHECK(RemovedSwitch("General", "Enabled") && RemovedSwitch("Rematch", "Enable") && RemovedSwitch("Menu", "Overlay"));
    CHECK(!RemovedSwitch("Training", "Enable") && !RemovedSwitch("General", "DecryptWaitSeconds") && !RemovedSwitch(nullptr, nullptr));
    CHECK(LiveOf("Rematch", "ShowAll") == kShowAll && LiveOf("Menu", "Hotkey") == kHotkey && LiveOf("Menu", "PadGesture") == kPadGesture);
    CHECK(LiveOf("General", "DecryptWaitSeconds") == kLiveNone && LiveOf("Training", "Observe") == kLiveNone && LiveOf("Remote", "Pipe") == kLiveNone);
    for (int i = 0; i < kLiveN; ++i) CHECK(LiveOf(LiveNameOf(i).section, LiveNameOf(i).key) == i && !RemovedSwitch(LiveNameOf(i).section, LiveNameOf(i).key));
    CHECK(std::strstr(LiveHelp(), "at once") && !std::strstr(LiveHelp(), "restart the game"));
    CHECK(std::strstr(TrainingNeed(false), "Mods page") && !std::strstr(TrainingNeed(false), "newer"));  // M24: off is not "old"
    CHECK(std::strstr(TrainingNeed(true), "newer"));
    CHECK(EnemyAiNeed(true, true) == nullptr && std::strstr(EnemyAiNeed(true, false), "Enemy AI") && EnemyAiNeed(false, false) == TrainingNeed(false));
    CHECK(MoveGeneralOff(0) && !MoveGeneralOff(1) && !MoveGeneralOff(-1));  // only an explicit 0 moves onto the Mods page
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
    const std::string rem = RematchSource("../boss_rematch"), mainc = Slurp("../boss_rematch/main.cpp"), ui = Slurp("../boss_rematch/ui.cpp"),
                      pdef = Slurp("../boss_rematch/menu/page_defaults_menu.h"),
                      tb = Slurp("../training/menu/training_bosses_menu.h");  // F-tr: Training's own tab now
    CHECK(!rem.empty() && !mainc.empty() && !ui.empty() && !pdef.empty() && !tb.empty());
    // M20: the removed switches are not read (the one-time [General] Enabled move reads it with a -1 default, never as a switch)
    CHECK(rem.find("L\"Rematch\", L\"Enable\"") == std::string::npos && mainc.find("L\"Rematch\", L\"Enable\"") == std::string::npos);
    CHECK(ui.find("L\"Overlay\"") == std::string::npos && mainc.find("L\"General\", L\"Enabled\", 1") == std::string::npos);
    CHECK(mainc.find("brmenu::MoveGeneralOff(genEnabled)") != std::string::npos && mainc.find("L\"Mods\", L\"BossRematch\", L\"0\"") != std::string::npos);
    CHECK(rem.find("!brmenu::RemovedSwitch(kConfigSettings[i].section, kConfigSettings[i].key)") != std::string::npos);  // never listed
    CHECK(pdef.find("brmenu::RemovedSwitch(d.section, d.key)) continue;") != std::string::npos);  // never reset (written)
    // M27: live rows apply at once and never say "restart"
    CHECK(rem.find("bool ApplyLiveSetting(int index, bool log) {") != std::string::npos && rem.find("if (ApplyLiveSetting(index))") != std::string::npos);
    CHECK(ui.find("void SetMenuKeys(const wchar_t* hotkey, int gesture) {") != std::string::npos);
    // M23 / M31 / M3: no other mod's rows on Boss Rematch pages, no dead handlers
    for (const char* gone : {"kItCtlFeat", "kItDps", "kItApInfo", "CtlFeatToggle", "DpsToggle", "DpsTimerStep", "ApInfoToggle", "ControllerFeaturesSave"})
        CHECK(rem.find(gone) == std::string::npos && pdef.find(gone) == std::string::npos);
    CHECK(rem.find("controller_features.h") == std::string::npos);
    CHECK(rem.find("bossrush/") == std::string::npos && rem.find("RushTick") == std::string::npos && ui.find("RushTick") == std::string::npos);  // Boss Rush is not here any more
    // M24 / audit #15-#16 (G-br): no Boss Rematch row needs Training or Enemy AI, so no "needs" helper is left (Training off is not
    // "too old" either: nothing asks)
    CHECK(rem.find("TrainingNeedWhy") == std::string::npos && rem.find("EnemyAiNeedWhy") == std::string::npos && rem.find("Nioh3EnemyAI") == std::string::npos);
    // 2.0.28: aggro / reset are Training's own code again, so its rows check no other mod (no EnemyAiNeedWhy on its tab)
    CHECK(Count(tb, "EnemyAiNeedWhy") == 0);  // F-tr: the rows are Training's
    // M11 (with B10): a reset result < 0 is a failure (empty slot), not a success
    CHECK(tb.find("if (rc < 0)") != std::string::npos);  // F-tr: the old Reset boss position row (never listed) is gone from rematch.cpp
    // M1: the settings rows are re-read at every open (a Mod Forge edit is never written back over)
    CHECK(rem.find("if (g_configSaveState.load() != 1 && !g_configSavePending) UiSettingsPrepare();") != std::string::npos);
    CHECK(rem.find("st.Reload(kConfigSettings, IniPath())") != std::string::npos && rem.find("if (st && st != g_configStamp) {") != std::string::npos);  // B4 API + ini watch

    printf("menu_rules_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
