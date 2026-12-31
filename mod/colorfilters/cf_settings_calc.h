// cf_settings_calc.h - pure rules of the Color Filter rows (Nioh3ColorFilters.dll page "page.ColorFilters"). Audit crossmod #7:
// the rows were EngineFix's Display Overlays > Color Filter (menu/actions.h ChangeLook, draw.h, 2.0.27); the steps, value texts and
// help are the same, only the owner changed. No Windows calls: tests/cf_settings_test.cpp.
#pragma once
#include <cstdio>
#include <cstring>
#include "../common/colorgrade_calc.h"
#include "../shared/abi/pso_abi.h"

namespace cfrows {

enum Row : int { kFilter = 0, kSat = 1, kCon = 2, kBri = 3, kWarm = 4, kSharp = 5, kRowN = 6 };
inline const char* const kLabels[kRowN] = {"Color filter", "Filter saturation", "Filter contrast", "Filter brightness", "Filter warmth", "Sharpening"};
inline const char* const kKeys[kRowN] = {"Filter", "Saturation", "Contrast", "Brightness", "Warmth", "Sharpen"};  // [Look] keys

inline int* Field(colorgrade::Settings& s, int k) {
    return k == kFilter ? &s.filter : k == kSat ? &s.saturation : k == kCon ? &s.contrast : k == kBri ? &s.brightness : k == kWarm ? &s.warmth : &s.sharpen;
}
inline int Value(const colorgrade::Settings& s, int k) { return *Field(const_cast<colorgrade::Settings&>(s), k); }

// dir -1 / +1 = Left / Right, 0 = A / Enter (back to Off / 0). The filter wraps; sliders step 5 (saturation), 3 (contrast),
// 10 (sharpen) or 1, then clamp (colorgrade::Sanitize).
inline colorgrade::Settings Step(colorgrade::Settings s, int k, int dir) {
    if (k < 0 || k >= kRowN) return colorgrade::Sanitize(s);
    int* v = Field(s, k);
    const int step = k == kSat ? 5 : k == kCon ? 3 : k == kSharp ? 10 : 1;
    if (dir == 0) *v = 0;
    else if (k == kFilter) *v = (*v + (dir > 0 ? 1 : colorgrade::kFilterCount - 1)) % colorgrade::kFilterCount;
    else *v += dir > 0 ? step : -step;
    return colorgrade::Sanitize(s);
}

// "< Vivid >", "< 0 >", "< 0 (off) >", "< 30% >", "< +5 >". Off with a nonzero slider runs as Custom, so it says Custom.
inline void ValueText(const colorgrade::Settings& s, int k, char* out, size_t n) {
    const int v = Value(s, k);
    if (k == kFilter) snprintf(out, n, "< %s >", colorgrade::kFilterNames[!v && colorgrade::Active(s) ? colorgrade::kCustom : v]);
    else if (!v) snprintf(out, n, k == kSharp ? "< 0 (off) >" : "< 0 >");
    else if (k == kSharp) snprintf(out, n, "< %d%% >", v);
    else snprintf(out, n, "< %+d >", v);
}

// Why a filter that is on is not in the picture (binds = N3CTX_PSO_LIST_BINDS from the Pso tool), nullptr = nothing in the way.
inline const char* Blocked(const colorgrade::Settings& s, int64_t binds) {
    if (!colorgrade::Active(s)) return nullptr;
    if (binds == N3PSO_BINDS_WRAPPED)
        return "Not shown: another program (ReShade or similar) sits between the game and DirectX, and hooking it can crash. To try anyway: "
               "AllowProxyLists = 1 in Nioh3EngineFix.ini.";
    if (binds == N3PSO_BINDS_FAILED) return "Not shown: the filter could not be connected to the game's drawing. The log says why. Restart the game to try again.";
    return nullptr;
}
// The filter row's value: "< Vivid > (not shown)" while something is in the way.
inline void FilterText(const colorgrade::Settings& s, int64_t binds, char* out, size_t n) {
    ValueText(s, kFilter, out, n);
    const size_t at = strlen(out);
    if (Blocked(s, binds)) snprintf(out + at, n - at, " (not shown)");
}

inline const char* What(int k) {
    return k == kSharp ? "Sharpens the game picture (contrast adaptive, like AMD CAS). 0% = off, the game's own picture. The HUD is not sharpened."
         : k == kFilter ? "Color look for the game picture: Vivid, Cinematic, Warm, Cold, or Custom (sliders only). Off is the game's own colors. The HUD is not tinted."
                        : "Fine-tunes the chosen filter (or Custom). 0 = the filter as made. Any slider moved with the filter Off turns it on as Custom.";
}
inline const char* How(bool armed) {
    return armed ? "Left / Right changes; A / Enter returns to Off / 0. Saved. Applies in about a second."
                 : "Left / Right changes; A / Enter returns to Off / 0. Saved. The first time it applies after one game restart.";
}
// The note after a change (2.0.27 ChangeLook).
inline void ChangeNote(const colorgrade::Settings& s, bool armed, char* out, size_t n) {
    if (!armed) snprintf(out, n, "Saved. Applies after one game restart (the color pass is only watched when a filter is on at start, or [Look] Live = 1).");
    else snprintf(out, n, "%s. Saved. Applies in about a second.", colorgrade::Active(s) ? "Color filter on" : "Color filter off (the game's own picture)");
}

// What the drawer gets: the saved look while Color Filters is on, Off (all 0) while its Core flag is 0.
inline colorgrade::Settings Effective(const colorgrade::Settings& saved, bool on) { return on ? colorgrade::Sanitize(saved) : colorgrade::Settings{}; }
inline bool Same(const colorgrade::Settings& a, const colorgrade::Settings& b) {
    return a.filter == b.filter && a.saturation == b.saturation && a.contrast == b.contrast && a.brightness == b.brightness &&
           a.warmth == b.warmth && a.sharpen == b.sharpen;
}

}  // namespace cfrows
