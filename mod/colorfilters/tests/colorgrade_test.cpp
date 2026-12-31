// colorgrade_test: settings / preset / macro checks for common/colorgrade_calc.h. Prints the preset macros as JSON lines for
// run_colorgrade_test.py, which checks them against gpu-shaders/post/mkgrade.py PRESETS (one source of truth each side).
#include "../../common/colorgrade_calc.h"
#include <cstdio>
#include <cstring>
using namespace colorgrade;
static int fails = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
int main() {
    Settings s;
    CHECK(!Active(s));                                    // default = Off, nothing bound
    s.saturation = 5; CHECK(Active(s));                   // a slider alone turns it on (Custom)
    s = Settings{}; s.filter = 99; CHECK(Sanitize(s).filter == kFilterCount - 1);
    s.filter = -3; CHECK(Sanitize(s).filter == kOff);
    s = Settings{}; s.saturation = 500; s.contrast = -500; s.brightness = 99; s.warmth = -99;
    Settings c = Sanitize(s);
    CHECK(c.saturation == 50 && c.contrast == -30 && c.brightness == 10 && c.warmth == -10);
    Grade n = Resolve(Settings{});
    CHECK(n.sat == 1.0f && n.contrast == 1.0f && n.bright == 0.0f && n.warm == 0.0f && n.black == 0.0f);
    s = Settings{}; s.filter = kVivid; s.saturation = 20;
    Grade v = Resolve(s);
    CHECK(v.sat > 1.49f && v.sat < 1.51f);                // 1.25 * 1.2
    s = Settings{}; s.filter = kWarm; s.warmth = -6;
    CHECK(Resolve(s).warm > -0.001f && Resolve(s).warm < 0.001f);  // 0.6 - 0.6
    Macros m; ToMacros(Preset(kCinematic), m);
    CHECK(std::strcmp(m.shadow, "float3(-0.02,0.005,0.03)") == 0);
    CHECK(std::strcmp(m.sat, "0.92") == 0);
    for (int f = 0; f < kFilterCount; ++f) {
        ToMacros(Preset(f), m);
        std::printf("{\"name\":\"%s\",\"N3G_SAT\":\"%s\",\"N3G_CONTRAST\":\"%s\",\"N3G_BRIGHT\":\"%s\",\"N3G_WARM\":\"%s\","
                    "\"N3G_BLACK\":\"%s\",\"N3G_SHADOW\":\"%s\",\"N3G_HIGHLIGHT\":\"%s\"}\n",
                    kFilterNames[f], m.sat, m.contrast, m.bright, m.warm, m.black, m.shadow, m.highlight);
    }
    std::printf("%s %d colorgrade checks\n", fails ? "FAILED" : "PASS", checks);
    return fails ? 1 : 0;
}
