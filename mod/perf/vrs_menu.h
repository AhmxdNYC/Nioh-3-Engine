#pragma once
#include "vrs_limits.h"
// Shared by menu persistence and the offline preset regression test.
namespace vrsmenu {
inline bool Supported(bool queryOk, unsigned tier) { return queryOk && tier >= 1; }
// #79098 live tuning page. No Windows or D3D here: range, stepping, what each row can do this session, and persistence.
struct Values { int mode = 0, layouts = 7, rate = 0; bool skip = true, keep = true; int wide = 0; };
enum Row { kRowStrength, kRowLevel, kRowAdvanced, kRowMode, kRowLayouts, kRowRate, kRowSkip, kRowKeep, kRowWide, kRowReset, kRowN };
// #79382 the one setting most players need: higher = more fps, softer picture. All levels stay in Selective,
// because the whole-frame modes also coarsen menus and effects and sparkle.
// #79445 surface layouts and coarse rate always at their max (All, 2x2): the human saw no difference, so no level trades them away.
enum Level { kLevelCustom = -1, kLevelOff, kLevelMedium, kLevelHigh, kLevelTop = kLevelHigh };
// Same out-of-range answers as gpuopt's ini read (vrs_limits.h): an unknown mode is off, unknown layouts are all, unknown
// rate is 2x2; the #119891 VrsWideExclude mask outside 0-255 is 0 here (boot keeps the low 8 bits, B6).
inline Values Clamped(Values v) {
    v.mode = vrscfg::Mode(v.mode);
    v.layouts = (int)vrscfg::Layouts(v.layouts);
    v.rate = vrscfg::Rate(v.rate);
    v.wide = vrscfg::WideMenu(v.wide);
    return v;
}
inline Values LevelValues(int level) {
    Values v;  // Off, and the defaults every level starts from: all surfaces, 2x2, both protections on
    if (level >= kLevelMedium && level <= kLevelHigh) v.mode = 3;
    if (level == kLevelHigh) v.skip = v.keep = false;
    return v;
}
// Any mode 0 is Off whatever the other values are; anything else that is not exactly a level is Custom.
inline int LevelOf(const Values& v) {
    if (v.mode == 0) return kLevelOff;
    for (int level = kLevelMedium; level <= kLevelTop; ++level) {
        const Values l = LevelValues(level);
        if (v.mode == l.mode && v.layouts == l.layouts && v.rate == l.rate && v.skip == l.skip && v.keep == l.keep) return level;
    }
    return kLevelCustom;
}
inline const char* LevelName(int level) {
    return level == kLevelOff ? "Off" : level == kLevelMedium ? "Medium" : level == kLevelHigh ? "High" : "Custom";
}
// #150941 (human #150939 "have 123456 as sliders for vrs"): ONE strength row, Off + 1-6 from weakest to strongest. Every
// step is live after a boot with whole-frame VRS + glitter guard (the integrated-GPU default) or Selective; otherwise next launch.
// 1-2 = Selective Medium / High, 3 = whole frame 2x2 with characters, see-through, post/UI and motion draws kept sharp,
// 4 = whole frame 2x2 + glitter guard (the shipped World shading), 5 = 2x2 on every draw (the Handheld preset),
// 6 = 4x4 on every draw (the GPU's 2x2 when it has no 4x4: log 'fourByFour=0').
constexpr int kStrengthTop = 6;
constexpr int kWideGuard = 2 | 4;  // the glitter guard: alpha blend + depth off stay 1x1 (lights, fog, effects, post, HUD)
constexpr int kWideSharpChars = kWideGuard | 64;  // #151155 + skinned (characters): Main PC GPU busy 8.05 -> 8.10 ms, +0.6 %
constexpr int kWideKeepCharacters = 1 | kWideSharpChars | 32;  // + unknown and motion draws
inline Values StrengthValues(int s) {
    Values v;
    if (s == 1) v = LevelValues(kLevelMedium);
    else if (s == 2) v = LevelValues(kLevelHigh);
    else if (s == 3) { v.mode = 1; v.wide = kWideKeepCharacters; }
    else if (s == 4) { v.mode = 1; v.wide = kWideSharpChars; }
    else if (s == 5) { v.mode = 2; v.wide = kWideKeepCharacters; }
    else if (s == 6) { v.mode = 2; v.wide = kWideSharpChars; }
    return v;
}
// #190505 (human #190501 'try vrs level 2 as default on ... we can revert if not'): strength 2 (Selective high) is the
// default World shading on discrete GPUs. The packaged ini keeps VRS off (0 / 0) and the one-time boot migration in
// dllmain.cpp (marker [Perf] VrsL2DefaultV = 1) turns it on, so fresh installs and upgrades get it the same way and a
// later manual Off sticks. Integrated / UMA GPUs keep their tested strength 4 (#150571, VrsHandheldDefaultV); a user on
// the Handheld preset (its own World shading) or with any VRS already set is left alone; unknown GPU class waits a boot.
constexpr int kDefaultStrength = 2;
inline bool DefaultStrengthFlip(int ceiling, int wide, bool presetWantsWorldShading, int uma) {
    return uma == 0 && ceiling == 0 && wide == 0 && !presetWantsWorldShading;
}
// The strength an ini that says Off had before. Off writes only VrsCeiling = 0 over the strength's own values, so the mask still tells
// 3 (or 5) from 4 (or 6); the weaker one is taken, never a softer picture than the player had. 1 leaves what a new ini has: the default.
inline int StrengthBeforeOff(int wide) {
    return wide == kWideKeepCharacters ? 3 : wide == kWideSharpChars ? 4 : kDefaultStrength;
}
// Mode 0 is Off whatever else is held; -1 = Custom (no strength matches exactly).
inline int StrengthOf(const Values& v) {
    if (v.mode == 0) return 0;
    for (int s = 1; s <= kStrengthTop; ++s) {
        const Values l = StrengthValues(s);
        const bool wideMatters = l.mode == 1 || l.mode == 2;
        if (v.mode == l.mode && v.layouts == l.layouts && v.rate == l.rate && v.skip == l.skip && v.keep == l.keep && (!wideMatters || v.wide == l.wide)) return s;
    }
    return -1;
}
inline const char* StrengthName(int s, bool fourByFour) {
    static const char* const k[kStrengthTop + 1] = {"Off", "1 Selective medium", "2 Selective high", "3 2x2, moving sharp", "4 2x2", "5 4x4, moving sharp", "6 4x4"};
    if (s == 5 && !fourByFour) return "5 (=3, no 4x4 here)";
    if (s == 6 && !fourByFour) return "6 (=4, no 4x4 here)";
    return s >= 0 && s <= kStrengthTop ? k[s] : "Custom";
}
inline int StepInt(int v, int dir, int top) {
    if (dir == 0) return v >= top ? 0 : v + 1;  // A / Enter wraps, left / right stop at the ends
    const int next = v + (dir < 0 ? -1 : 1);
    return next < 0 ? 0 : next > top ? top : next;
}
// true = the value changed. The Reset row only answers A / Enter, so a stray left / right cannot wipe a tune.
inline bool Step(Values& v, int row, int dir) {
    const Values was = v;
    switch (row) {
        case kRowLevel: {
            const int level = LevelOf(v);  // Custom has no place on the scale: any press lands on Medium
            v = LevelValues(level == kLevelCustom ? kLevelMedium : StepInt(level, dir, kLevelTop));
            if (level == kLevelOff && LevelOf(v) == kLevelOff) v = was;  // already at the end: keep what Off is holding
            break;
        }
        case kRowStrength: {
            const int s = StrengthOf(v);  // Custom has no place on the scale: any press lands on 4 (the shipped World shading)
            v = StrengthValues(s < 0 ? 4 : StepInt(s, dir, kStrengthTop));
            if (s == 0 && StrengthOf(v) == 0) v = was;  // already Off at the end: keep what Off is holding
            break;
        }
        case kRowMode: v.mode = StepInt(v.mode, dir, 3); break;
        case kRowLayouts: v.layouts = StepInt(v.layouts, dir, 7); break;
        case kRowRate: v.rate = StepInt(v.rate, dir, 2); break;
        case kRowSkip: v.skip = !v.skip; break;
        case kRowKeep: v.keep = !v.keep; break;
        case kRowWide:  // Off (0) or the tested glitter mask (blend + depth-off = 6). A custom mask steps onto one of those.
            if (v.wide != 0 && v.wide != 6) v.wide = dir < 0 ? 0 : 6;
            else if (dir < 0) v.wide = 0;
            else if (dir > 0) v.wide = 6;
            else v.wide = v.wide == 6 ? 0 : 6;
            break;
        case kRowReset: if (dir == 0) v = Values{}; break;
        default: break;
    }
    return was.mode != v.mode || was.layouts != v.layouts || was.rate != v.rate || was.skip != v.skip || was.keep != v.keep || was.wide != v.wide;
}
enum Effect { kLive, kNextLaunch, kSelectiveOnly };
// bootMode / bootTracking are what the game started with: the draw hooks and the shader data cannot be added later.
inline Effect RowEffect(int row, const Values& v, int bootMode, bool bootTracking) {
    if (!bootMode) return kNextLaunch;
    if (row == kRowReset || row == kRowAdvanced) return kLive;
    if (row == kRowStrength) return bootTracking ? kLive : kNextLaunch;  // #150941 its steps change the glitter mask and Selective
    // The mask is applied on the next draw only when this boot already captured draw classes and shading is whole-frame.
    if (row == kRowWide) return bootTracking && (v.mode == 1 || v.mode == 2) ? kLive : kNextLaunch;
    if (row == kRowMode || row == kRowLevel) return v.mode == 3 && !bootTracking ? kNextLaunch : kLive;
    if (!bootTracking) return kNextLaunch;
    return v.mode == 3 ? kLive : kSelectiveOnly;
}
// The mode the draw hooks may use now. Selective without shader data would quietly draw everything at full rate.
inline int LiveMode(int wanted, int current, int bootMode, bool bootTracking) {
    if (!bootMode) return 0;
    return wanted == 3 && !bootTracking ? current : wanted;
}
inline const char* ModeName(int mode) {
    return mode == 1 ? "Whole frame 2x2" : mode == 2 ? "Whole frame 4x4" : mode == 3 ? "Selective" : "Off";
}
inline const char* RateName(int rate) { return rate == 1 ? "1x2" : rate == 2 ? "2x1" : "2x2"; }
inline const char* WideName(int wide) { return wide == 6 ? "On" : wide == 0 ? "Off" : "Custom"; }
inline const char* LayoutsName(int layouts) {
    static const char* const k[8] = {"None", "6 targets", "7 targets", "6 + 7", "8 targets", "6 + 8", "7 + 8", "All"};
    return layouts >= 0 && layouts <= 7 ? k[layouts] : k[7];
}
// The enable key goes last, as in the preset below.
template<class Write> void SaveValues(const Values& raw, Write write) {
    static const wchar_t* const digit[8] = {L"0", L"1", L"2", L"3", L"4", L"5", L"6", L"7"};
    const Values v = Clamped(raw);
    write(L"Perf", L"VrsLayouts", digit[v.layouts]);
    write(L"Perf", L"VrsRate", digit[v.rate]);
    write(L"Perf", L"VrsKeepCharacters", v.keep ? L"1" : L"0");
    write(L"Perf", L"VrsSkipSkinned", v.skip ? L"1" : L"0");
    wchar_t wide[4];
    const int w = v.wide;
    auto place = [](int n) { return static_cast<wchar_t>(L'0' + n); };
    if (w >= 100) { wide[0] = place(w / 100); wide[1] = place((w / 10) % 10); wide[2] = place(w % 10); wide[3] = 0; }
    else if (w >= 10) { wide[0] = place(w / 10); wide[1] = place(w % 10); wide[2] = 0; }
    else { wide[0] = place(w); wide[1] = 0; }
    write(L"Perf", L"VrsWideExclude", wide);  // before the enable key, same order as the other values
    write(L"Perf", L"VrsCeiling", digit[v.mode]);
}
template<class Write> void Save(bool on, Write write) {
    // #121288: the On switch is the tested whole-frame 2x2 with the glitter guard (VrsCeiling 1 + VrsWideExclude 6:
    // see-through and depth-off draws stay 1x1). Mask before the enable key. Off only clears the enable key.
    if (on) write(L"Perf", L"VrsWideExclude", L"70");  // #151155 = kWideSharpChars (characters sharp too)
    write(L"Perf", L"VrsCeiling", on ? L"1" : L"0");
}
}
