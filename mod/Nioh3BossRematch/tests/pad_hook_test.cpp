// pad_hook_test.cpp - boss_rematch/pad_hook_calc.h: the overlay log names ControllerFeatures=0 as the reason the pad is not hooked,
// not "no xinput import". Offline; run from mod/Nioh3BossRematch (build.bat does).
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "../../boss_rematch/pad_hook_calc.h"

static int g_n, g_bad;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string Slurp(const char* path) { std::ifstream f(path, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }

int main() {
    using namespace brpad;
    // the setting wins over everything else: off = no slot looked up, and the text says so
    CHECK(PadHookResult(false, false, false) == kSettingOff);
    CHECK(PadHookResult(false, true, true) == kSettingOff);
    CHECK(PadHookResult(true, false, false) == kNoImport);
    CHECK(PadHookResult(true, true, false) == kProtectFailed);
    CHECK(PadHookResult(true, true, true) == kHooked);
    CHECK(std::strstr(PadHookText(kSettingOff), "ControllerFeatures=0") && !std::strstr(PadHookText(kSettingOff), "xinput import"));
    CHECK(std::strstr(PadHookText(kNoImport), "no xinput import"));
    CHECK(std::strstr(PadHookText(kHooked), "XInputGetState") && !std::strstr(PadHookText(kHooked), "NOT"));
    CHECK(std::strstr(PadHookText(kProtectFailed), "NOT hooked"));
    // source contract: ui.cpp logs through PadHookText, the old fixed text is gone from the caller
    const std::string ui = Slurp("../boss_rematch/ui.cpp");
    CHECK(!ui.empty());
    CHECK(ui.find("PadHookText(") != std::string::npos && ui.find("\"NOT hooked (no xinput import)") == std::string::npos);
    printf("pad_hook_test: %d checks, %d failed\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
