// ef_rows_vrs.cpp - Engine Fix's World shading row (hardware VRS; ef_rows.h). One row, six [Perf] keys: Off + the strengths 1-6 of
// perf/vrs_menu.h. "menu set VRS" stays a switch, 0 or 1.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../../perf/extraperf.h"
#include "../../perf/gpuopt.h"
#include "../../perf/vrs_menu.h"
#include "ef_rows.h"

namespace efrows {
namespace {
enum Key { kLayouts, kRate, kKeep, kSkip, kWide, kCeiling };  // the enable key last, as vrsmenu::SaveValues writes them
vrsmenu::Values g_vals;       // what the row shows and a save writes
bool g_edited = false;        // the keys are saved only once somebody chose
bool g_fromHandheld = false;  // #150788: turned on by a Handheld preset, not by hand
vrsmenu::Values g_before;     // what A brings back: the last values that were on, or what the ini still tells of them

bool On() { return g_vals.mode != 0; }
void Changed() {  // live at once where the game started with VRS
    g_edited = true;
    gpuopt::VrsSetLive(g_vals);
}
void Choose(const vrsmenu::Values& v) {
    if (On() && !v.mode) g_before = g_vals;
    g_vals = v;
    Changed();
}
void Turn(bool on) {
    vrsmenu::Values off = g_vals;  // the other keys keep the strength for the next start (StrengthBeforeOff)
    off.mode = 0;
    Choose(on ? g_before : off);
}

bool Shown(const Row&) { return gpuopt::VrsSupport() >= 0; }  // a card that cannot do it has no row
const char* Missing(const Row&, bool) { return gpuopt::VrsSupport() == 1 ? nullptr : "waiting for the graphics card"; }
Now NowOf(const Row&) {
    const bool live = vrsmenu::RowEffect(vrsmenu::kRowStrength, g_vals, gpuopt::VrsBootMode(), gpuopt::VrsBootTracking()) == vrsmenu::kLive;
    return {Say(On() ? kGreen : kGray, "%s (%s)", vrsmenu::StrengthName(vrsmenu::StrengthOf(g_vals), gpuopt::Vrs4x4() != 0), live ? "live" : "next launch"), On()};
}
void Press(const Row&, int dir) {  // Left / Right = the strength, A = Off / back to the strength before
    g_fromHandheld = false;        // a choice by hand wins
    if (!dir) return Turn(!On());
    vrsmenu::Values v = g_vals;
    if (vrsmenu::Step(v, vrsmenu::kRowStrength, dir)) Choose(v);
}
void Set(const Row& r, int v) { if (On() != (v != 0)) Press(r, 0); }
void Reset(const Row&, int) {  // #190505: strength 2; the packaged ini holds 0 and the first start turns it on
    Choose(vrsmenu::StrengthValues(vrsmenu::kDefaultStrength));
}
void NoSave(const Row&, Sink&) {}  // the key rows below do

void KeySave(const Row& r, Sink& out) {
    if (!g_edited) return;
    const vrsmenu::Values v = vrsmenu::Clamped(g_vals);
    Put(out, r.section, r.key, r.arg == kLayouts ? v.layouts : r.arg == kRate ? v.rate : r.arg == kKeep ? v.keep : r.arg == kSkip ? v.skip : r.arg == kWide ? v.wide : v.mode);
}
void KeyFile(const Row& r, int v) {
    if (gpuopt::VrsSupport() < 0) return;
    if (r.arg == kLayouts) g_vals.layouts = v;
    else if (r.arg == kRate) g_vals.rate = v;
    else if (r.arg == kKeep) g_vals.keep = v != 0;
    else if (r.arg == kSkip) g_vals.skip = v != 0;
    else if (r.arg == kWide) g_vals.wide = v;
    else {
        if (On() && !vrscfg::Mode(v)) g_before = g_vals;
        g_vals.mode = v;
    }
    g_vals = vrsmenu::Clamped(g_vals);
    gpuopt::VrsSetLive(g_vals);
}
constexpr Row KeyRow(const char* key, int arg) {
    Row r{};
    r.section = "Perf";
    r.key = key;
    r.save = KeySave;
    r.file = KeyFile;
    r.arg = arg;
    r.key_only = true;
    return r;
}

const Row kRows[] = {
    {{101, "VRS", "World shading strength", "(VRS)",
      "Colours the world in larger dots. Off, then 1 (weakest) to 6 (most FPS, softest). 1-2: world surfaces only. 3-4: the whole picture in dots of 2x2. 5-6: dots of 4x4. 3 and 5 keep everything that moves sharp. A: Off, and back to the strength before it.",
      "Changes the look. 4 instead of Off, measured: about 11-15 % more FPS on an RX 9070, 3-5 % on the Ally. The others were never measured. Switching it on needs a restart.",
      N3SEC_KIND_NONE, true, true, 0, 0, 0},
     "Perf", "VrsCeiling", Shown, Missing, NowOf, nullptr, Set, Reset, NoSave, nullptr, 0, Press, false, true},
    KeyRow("VrsLayouts", kLayouts), KeyRow("VrsRate", kRate), KeyRow("VrsKeepCharacters", kKeep), KeyRow("VrsSkipSkinned", kSkip),
    KeyRow("VrsWideExclude", kWide), KeyRow("VrsCeiling", kCeiling),
};
}  // namespace

Page VrsRows() { return {kRows, (int)(sizeof kRows / sizeof kRows[0])}; }
void VrsStart() {
    auto key = [](const wchar_t* k, int missing) { return (int)GetPrivateProfileIntW(L"Perf", k, missing, IniPath()); };
    vrsmenu::Values v;
    v.mode = key(L"VrsCeiling", 0);
    v.layouts = key(L"VrsLayouts", 7);
    v.rate = key(L"VrsRate", 0);
    v.skip = key(L"VrsSkipSkinned", 1) != 0;
    v.keep = key(L"VrsKeepCharacters", 1) != 0;
    v.wide = key(L"VrsWideExclude", 0);
    g_before = vrsmenu::StrengthValues(vrsmenu::StrengthBeforeOff(v.wide));
    // #150301/#897: a Handheld preset in the ini turns World shading on at boot (gpuopt.cpp): show and save the same
    g_edited = v.mode == 0 && extraperf::PresetWantsWorldShading((int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, IniPath()));
    g_fromHandheld = g_edited;  // leaving the preset ends it, as after a pick in the menu
    if (g_edited) {
        v = vrsmenu::Values{};
        v.mode = 1;
        v.wide = extraperf::kHandheldVrsWide;
    }
    g_vals = vrsmenu::Clamped(v);
}
void VrsForPreset(int preset) {
    const bool wants = extraperf::PresetWantsWorldShading(preset);
    if (wants && !On()) {  // #150301/#151155: Handheld presets include it (glitter guard, characters sharp)
        g_vals = vrsmenu::Values{};
        g_vals.mode = 1;
        g_vals.wide = extraperf::kHandheldVrsWide;
    } else if (!wants && g_fromHandheld) {  // #150788: leaving Handheld undoes it, its strength in the other keys too
        g_vals = g_before;
        g_vals.mode = 0;
    } else {
        return;
    }
    g_fromHandheld = wants;
    Changed();
}
}  // namespace efrows
