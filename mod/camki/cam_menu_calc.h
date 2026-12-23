// cam_menu_calc.h - the Camera Customization page's values and steps (CamKi's own page "page.CamKi", cam_pages.h). Moved from
// EngineFix's menu (actions.h ChangeCamera / CamStep / CamValue, draw.h camera rows) so the camera settings live in the camera mod
// (user rules 2, 12, 13). Same rows, same steps, same texts. Pure: no Windows calls (tests/cam_menu_calc_test.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../shared/camki_ini.h"
#include "lock_pull.h"

namespace cammenu {

// Row ids in page order (the order EngineFix showed them in).
enum Row : int { kRight = 0, kUp, kDistance, kLens, kPull, kLockOn, kYaw, kPitch, kMargin, kReset, kRowN };

constexpr float kDistDefault = 585.f, kDistStep = 60.f;
constexpr float kFovDefault = 47.5f, kFovStep = 5.f;
constexpr float kOffStep = 20.f, kAngleStep = 5.f, kMarginStep = 5.f;
constexpr float kYawMax = 180.f, kPitchMax = 80.f;

// The ini values. 0 distance / lens = key absent (the game's own camera); offsets / angles 0 = native.
struct Set {
    float dist = 0.f, fov = 0.f, right = 0.f, up = 0.f, yaw = 0.f, pitch = 0.f;
    float margin = camki_ini::kMarginDefault;
    int lock = 100;
    int pull = 0;  // LockOnPull, 0 = the game
};

inline float Clean(float v, float lo, float hi, float def) { return std::isfinite(v) ? (std::min)(hi, (std::max)(lo, v)) : def; }
// What the page reads back from the ini (EngineFix's CamReadIni ranges).
inline Set Sanitize(Set s) {
    s.right = Clean(s.right, -camki_ini::kOffsetMax, camki_ini::kOffsetMax, 0.f);
    s.up = Clean(s.up, -camki_ini::kOffsetMax, camki_ini::kOffsetMax, 0.f);
    s.lock = (std::min)(100, (std::max)(0, s.lock));
    s.pull = lockpull::Clamp(s.pull);
    s.yaw = Clean(s.yaw, -kYawMax, kYawMax, 0.f);
    s.pitch = Clean(s.pitch, -kPitchMax, kPitchMax, 0.f);
    s.margin = Clean(s.margin, camki_ini::kMarginMin, camki_ini::kMarginMax, camki_ini::kMarginDefault);
    s.dist = Clean(s.dist, 0.f, camki_ini::kDistMax, 0.f);
    s.fov = Clean(s.fov, 0.f, camki_ini::kFovMax, 0.f);
    return s;
}

inline bool Any(const Set& s) {
    return s.dist > 0.f || s.fov > 0.f || s.right != 0.f || s.up != 0.f || s.lock != 100 || s.pull != 0 || s.yaw != 0.f || s.pitch != 0.f ||
           s.margin != camki_ini::kMarginDefault;
}

// Always land on the unset center, also from an old absolute ini value or a clamped endpoint that is not a multiple of the step.
inline float Step(float value, int dir, float step, float lo, float hi) {
    if (!dir) return 0.f;
    if ((value < 0.f && dir > 0 && value >= -step) || (value > 0.f && dir < 0 && value <= step)) return 0.f;
    return std::clamp(value + (dir < 0 ? -step : step), lo, hi);
}

// Shown value of the four position rows: offsets as they are, distance / lens relative to the calibrated reference.
inline float Value(const Set& s, int row) {
    if (row == kRight) return s.right;
    if (row == kUp) return s.up;
    if (row == kDistance) return s.dist > 0.f ? s.dist - kDistDefault : 0.f;
    return s.fov > 0.f ? s.fov - kFovDefault : 0.f;
}

// Row value differs from the default (yellow value text).
inline bool On(const Set& s, int row) {
    switch (row) {
        case kDistance: return s.dist > 0.f;
        case kLens: return s.fov > 0.f;
        case kRight: return s.right != 0.f;
        case kUp: return s.up != 0.f;
        case kPull: return s.pull != 0;
        case kLockOn: return s.lock != 100;
        case kYaw: return s.yaw != 0.f;
        case kPitch: return s.pitch != 0.f;
        case kMargin: return s.margin != camki_ini::kMarginDefault;
        case kReset: return Any(s);
        default: return false;
    }
}

// dir: -1 Left, +1 Right, 0 A (back to the row's default; on Reset, every row). Writes the note shown after the change.
// Returns false when the row does not exist.
inline bool Change(Set& s, int row, int dir, char* note, size_t cap) {
    if (row == kRight || row == kUp) {
        float& v = row == kRight ? s.right : s.up;
        v = Step(v, dir, kOffStep, -camki_ini::kOffsetMax, camki_ini::kOffsetMax);
    } else if (row == kDistance || row == kLens) {
        const bool d = row == kDistance;
        const float ref = d ? kDistDefault : kFovDefault;
        const float v = Step(Value(s, row), dir, d ? kDistStep : kFovStep, (d ? camki_ini::kDistMin : camki_ini::kFovMin) - ref,
                             (d ? camki_ini::kDistMax : camki_ini::kFovMax) - ref);
        (d ? s.dist : s.fov) = v == 0.f ? 0.f : ref + v;
    } else if (row == kReset) {
        if (dir != 0) return true;
        s = Set{};
    } else if (row == kPull) {
        s.pull = (int)Step((float)s.pull, dir, 10.f, (float)lockpull::kMin, (float)lockpull::kMax);
        if (s.pull == 0) snprintf(note, cap, "Lock-on pull is the game's own. Saved. Applies within 2 s.");
        else if (s.pull == lockpull::kMin) snprintf(note, cap, "Lock-on no longer turns the camera. Saved. Applies within 2 s.");
        else snprintf(note, cap, "Lock-on turns the camera at %.0f%% of the game's speed. Saved. Applies within 2 s.", lockpull::Factor(s.pull) * 100.f);
        return true;
    } else if (row == kLockOn) {
        if (dir == 0) s.lock = 100;
        else if (dir > 0) s.lock = (std::min)(100, (s.lock / 10 + 1) * 10);
        else s.lock = (std::max)(0, ((s.lock + 9) / 10 - 1) * 10);
        if (s.lock <= 0) snprintf(note, cap, "Grabs and finishers no longer move the camera. Saved. Applies within 2 s.");
        else if (s.lock >= 100) snprintf(note, cap, "The camera in grabs and finishers is the game's own snap. Saved. Applies within 2 s.");
        else snprintf(note, cap, "Grabs and finishers move the camera %d%% of the way. Saved. Applies within 2 s.", s.lock);
        return true;
    } else if (row == kMargin) {
        s.margin = dir == 0 ? camki_ini::kMarginDefault
                            : std::clamp(s.margin + (dir < 0 ? -kMarginStep : kMarginStep), camki_ini::kMarginMin, camki_ini::kMarginMax);
        snprintf(note, cap, "Moved camera keeps %.0f units from floors and walls%s. Saved. Applies within 2 s.", s.margin,
                 s.margin == camki_ini::kMarginDefault ? " (default)" : "");
        return true;
    } else if (row == kYaw || row == kPitch) {
        float& v = row == kYaw ? s.yaw : s.pitch;
        const float lim = row == kYaw ? kYawMax : kPitchMax;
        v = Step(v, dir, kAngleStep, -lim, lim);
        if (v == 0.f) snprintf(note, cap, "%s is the game's own camera. Saved. Applies within 2 s.", row == kYaw ? "Rotate" : "Tilt");
        else snprintf(note, cap, "%s %+.0f degrees. Saved. Applies within 2 s.", row == kYaw ? "Rotate" : "Tilt", v);
        return true;
    } else return false;
    snprintf(note, cap, "Saved. Applies within 2 s. Zero releases the selected override to the game's own camera.");
    return true;
}

inline const char* Label(int row) {
    static const char* const k[kRowN] = {"Camera left / right", "Camera down / up", "Distance (closer / farther)", "Lens (narrower / wider)",
                                         "Lock-on strength", "Camera in grabs / finishers", "Rotate camera", "Tilt camera", "Camera floor gap", "Return to default camera"};
    return row >= 0 && row < kRowN ? k[row] : "";
}

// The value column. live = the camera hooks are in (0: the Linux / Proton wait, see Active()).
inline void ValueText(const Set& s, int row, bool live, char* out, size_t cap) {
    if (!live && row != kReset && row != kMargin) { snprintf(out, cap, "starts in the world (Linux)"); return; }
    switch (row) {
        case kReset: snprintf(out, cap, "%s", Any(s) ? "A: reset" : "default"); return;
        case kPull:
            if (s.pull == 0) snprintf(out, cap, "< 0 (default) >");
            else snprintf(out, cap, "< %+d >", s.pull);
            return;
        case kLockOn: snprintf(out, cap, "< %d%% >", s.lock); return;
        case kMargin:
            if (s.margin == camki_ini::kMarginDefault) snprintf(out, cap, "< 15 (default) >");
            else snprintf(out, cap, "< %.0f >", s.margin);
            return;
        case kYaw:
        case kPitch: {
            const float v = row == kYaw ? s.yaw : s.pitch;
            if (v == 0.f) snprintf(out, cap, "< 0 (default) >");
            else snprintf(out, cap, "< %+.0f deg >", v);
            return;
        }
        default:
            if (On(s, row)) snprintf(out, cap, row == kLens ? "< %+.1f >" : "< %+.0f >", Value(s, row));
            else snprintf(out, cap, "< 0 (default) >");
    }
}

// Footer for the selected row (EngineFix's ExplainCamKiRows "what" texts).
inline const char* Help(int row) {
    switch (row) {
        case kLockOn: return "How far the camera follows you and the enemy during grabs and finishers. 100% is the game. 0% leaves the camera where it is. A returns to 100%.";
        case kPull: return "How hard lock-on turns the camera to the enemy. Minus = weaker, -100 = not at all. Plus = faster, +100 = three times. A returns to 0, the game's own.";
        case kMargin: return "How close the moved camera (Right / Up offset) may get to floors and walls. Lower = closer, 0 = right up to them. 15 is the default.";
        case kYaw:
        case kPitch: return "Turns the camera around what you look at. 0 degrees is today's camera. A returns to 0. Steps of 5 degrees.";
        default: return "Left / Right adjusts the selected axis; A / Enter resets it. Zero uses the game camera. Return to default resets the camera rows.";
    }
}

}  // namespace cammenu
