// cf_settings_test: the Color Filter rows (cf_settings_calc.h) behave as 2.0.27's EngineFix rows did (menu/actions.h ChangeLook,
// draw.h value texts), the drawer sees Off while the mod is off, and the migration candidates are right.
#include "../cf_settings_calc.h"
#include <cstdio>
#include <cstring>
#include <string>
using namespace cfrows;
static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static std::string T(const colorgrade::Settings& s, int k) { char b[40]; ValueText(s, k, b, sizeof b); return b; }
int main() {
    colorgrade::Settings s;
    // filter wraps both ways
    s = Step(s, kFilter, -1); CHECK(s.filter == colorgrade::kCustom);
    s = Step(s, kFilter, +1); CHECK(s.filter == colorgrade::kOff);
    s = Step(s, kFilter, +1); CHECK(s.filter == colorgrade::kVivid && T(s, kFilter) == "< Vivid >");
    // slider steps and clamps
    s = colorgrade::Settings{};
    s = Step(s, kSat, +1); CHECK(s.saturation == 5 && T(s, kSat) == "< +5 >");
    s = Step(s, kCon, -1); CHECK(s.contrast == -3 && T(s, kCon) == "< -3 >");
    s = Step(s, kSharp, +1); CHECK(s.sharpen == 10 && T(s, kSharp) == "< 10% >");
    s = Step(s, kBri, +1); CHECK(s.brightness == 1);
    s = Step(s, kWarm, -1); CHECK(s.warmth == -1);
    for (int i = 0; i < 30; ++i) s = Step(s, kSat, +1);
    CHECK(s.saturation == 50);
    s = Step(s, kSharp, -1); s = Step(s, kSharp, -1); CHECK(s.sharpen == 0 && T(s, kSharp) == "< 0 (off) >");
    // A / Enter = back to 0
    s = Step(s, kSat, 0); CHECK(s.saturation == 0 && T(s, kSat) == "< 0 >");
    // Off + a slider = Custom (regression nit #194439)
    s = colorgrade::Settings{}; s.warmth = 2;
    CHECK(T(s, kFilter) == "< Custom >");
    s.warmth = 0; CHECK(T(s, kFilter) == "< Off >");
    // the mod turned off: the drawer gets Off; on: the saved look, sanitized
    colorgrade::Settings saved; saved.filter = 2; saved.saturation = 99;
    CHECK(!colorgrade::Active(Effective(saved, false)));
    CHECK(Effective(saved, true).filter == 2 && Effective(saved, true).saturation == 50);
    CHECK(Same(saved, saved) && !Same(saved, colorgrade::Settings{}));
    // notes and help (2.0.27 texts)
    char n[200];
    ChangeNote(saved, false, n, sizeof n); CHECK(std::strstr(n, "after one game restart") != nullptr);
    ChangeNote(saved, true, n, sizeof n); CHECK(std::strcmp(n, "Color filter on. Saved. Applies in about a second.") == 0);
    ChangeNote(colorgrade::Settings{}, true, n, sizeof n); CHECK(std::strstr(n, "Color filter off") == n);
    CHECK(std::strstr(How(true), "about a second") && std::strstr(How(false), "restart"));
    CHECK(std::strstr(What(kSharp), "Sharpens") && std::strstr(What(kFilter), "Vivid") && std::strstr(What(kSat), "Fine-tunes"));
    // out of range rows change nothing
    s = saved; CHECK(Same(Step(s, 99, 1), colorgrade::Sanitize(saved)));
    // migration: layout 2 first, then layout 1; the [Look] keys incl. Live
    char c[2][260];
    CHECK(OldIniCandidates("C:\\G\\Mods\\ColorFilters\\", c) == 2);
    CHECK(std::strcmp(c[0], "C:\\G\\Mods\\ColorFilters\\..\\..\\Performance\\EngineFix\\Nioh3EngineFix.ini") == 0);
    CHECK(std::strcmp(c[1], "C:\\G\\Mods\\ColorFilters\\Nioh3EngineFix.ini") == 0);
    CHECK(OldIniCandidates("", c) == 0);
    CHECK(kMoveKeyN == 7 && std::strcmp(kMoveKeys[6], "Live") == 0);
    for (int k = 0; k < kRowN; ++k) CHECK(std::strcmp(kMoveKeys[k], kKeys[k]) == 0);
    std::printf("cf_settings_test: %s\n", fails ? "FAIL" : "OK");
    return fails ? 1 : 0;
}
