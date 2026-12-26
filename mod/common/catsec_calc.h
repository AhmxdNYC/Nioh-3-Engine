// catsec_calc.h - catalog rows as a page section, the pure part (audit #1). No Windows: common/tests/catsec_test.cpp.
//
// A mod that took over settings rows EngineFix used to draw (mod/settings/catalog.json "owner": "<Mod>") draws them itself as a
// page section (shared/abi/sections_abi.h) anchored to the old row ("<Section>.<Key>"), so the row sits where it always was. The
// row text is exactly what EngineFix's catalog rows showed (menu/draw.h PutConfigRows, ExplainPageRows): the label, the value
// (ON / OFF for 0|1 switches, "(empty)", "(ini only)"), "  * restart to apply" in yellow once changed, the same help lines.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "../settings/model.h"
#include "../shared/abi/sections_abi.h"

namespace catsec {

// the mod menu's colors as COLORREF (0x00BBGGRR; the host adds alpha): cGray / cYellow / cDim of menu/items.h
constexpr uint32_t kGray = 0x0098A3AAu, kYellow = 0x0067B5E5u, kDim = 0x007A848Au;

// Left / Right step a value (numbers and lists that are not a plain 0|1 switch): the mod menu's IsFlatStepper rule.
inline bool Stepper(const setting_ui::Def& d) {
    if (d.kind == setting_ui::Kind::Number) return true;
    return d.kind == setting_ui::Kind::Choice && !(d.choices && !std::strcmp(d.choices, "0|1"));
}

inline uint32_t Kind(const setting_ui::Def& d) {
    if (d.kind == setting_ui::Kind::Manual) return N3SEC_KIND_MANUAL;
    if (d.kind == setting_ui::Kind::Number) return N3SEC_KIND_NUMBER;
    return Stepper(d) ? N3SEC_KIND_CHOICE : N3SEC_KIND_SWITCH;
}

// The value is the shipped default ("1.0" is "1").
inline bool AtDefault(const setting_ui::Def& d, const std::string& v, const char* initial) {
    double a = 0, b = 0;
    if (d.kind == setting_ui::Kind::Number && initial && setting_ui::Number(v, a) && setting_ui::Number(initial, b)) return a == b;
    return v == (initial ? initial : "");
}

// One row: key = the provider's stable id, v = the value now, changed = it differs from the value the game started with. bytes =
// the row the host knows (v1, v2 or v3): nothing past it is written.
inline void Fill(const setting_ui::Def& d, uint32_t key, const std::string& v, bool changed, N3SectionRow* o, uint32_t bytes) {
    const uint32_t n = bytes < (uint32_t)sizeof(N3SectionRowV3) ? bytes : (uint32_t)sizeof(N3SectionRowV3);
    std::memset(static_cast<void*>(o), 0, n);
    o->key = key;
    const bool manual = d.kind == setting_ui::Kind::Manual;
    o->flags = (Stepper(d) ? N3SEC_ROW_STEPPER : 0u) | (manual ? 0u : N3SEC_ROW_RESET) | (manual || AtDefault(d, v, d.initial) ? 0u : N3SEC_ROW_NOT_DEFAULT) | (changed ? N3SEC_ROW_CHANGED : 0u) |
               (changed && d.apply == setting_ui::Apply::NextLaunch ? N3SEC_ROW_RESTART : 0u);
    std::snprintf(o->label, sizeof o->label, "%s", d.label);
    char shown[64];
    std::snprintf(shown, sizeof shown, "%.48s", setting_ui::Shown(d, v));
    std::snprintf(o->value, sizeof o->value, "%s%s", shown, manual ? "  (ini only)"
        : changed ? (d.apply == setting_ui::Apply::NextLaunch ? "  * restart to apply" : "  * changed") : "");
    o->value_color = manual ? kDim : changed ? kYellow : kGray;
    std::snprintf(o->what, sizeof o->what, "[%s] %s: %s", d.section, d.key, d.help);
    std::snprintf(o->effect, sizeof o->effect, "%s", manual ? "Edit in Nioh 3 Mod Forge or INI file."
        : d.apply == setting_ui::Apply::NextLaunch ? "Applies at next launch. Edit, save to ini, then restart." : "Applies live when active.");
    if (bytes >= (uint32_t)sizeof(N3SectionRow)) std::snprintf(o->anchor, sizeof o->anchor, "%s.%s", d.section, d.key);
    if (bytes < (uint32_t)sizeof(N3SectionRowV3)) return;
    N3SectionRowV3* w = reinterpret_cast<N3SectionRowV3*>(o);
    w->kind = Kind(d);
    w->choice = -1;
    if (w->kind == N3SEC_KIND_CHOICE) {
        const auto all = setting_ui::Choices(d.choices);
        w->choice_n = (uint32_t)all.size();
        for (size_t i = 0; i < all.size() && w->choice < 0; ++i)
            if (all[i] == v) w->choice = (int32_t)i;
    } else if (w->kind == N3SEC_KIND_NUMBER) {
        w->lo = d.lo;
        w->hi = d.hi;
        w->step = d.step;
    }
    std::snprintf(w->raw, sizeof w->raw, "%s", v.c_str());
}

// The full help of a row (the row itself holds only its first 319 / 159 characters).
inline void FillHelp(const setting_ui::Def& d, N3SectionHelp* o) {
    N3SectionRow r;
    Fill(d, 1, "", false, &r, sizeof r);
    std::memset(o, 0, sizeof *o);
    std::snprintf(o->what, sizeof o->what, "[%s] %s: %s", d.section, d.key, d.help);
    std::snprintf(o->effect, sizeof o->effect, "%s", r.effect);
}

// Entry i of a list row.
inline bool Choice(const setting_ui::Def& d, uint32_t i, char* raw, uint32_t raw_cap, char* shown, uint32_t shown_cap) {
    if (Kind(d) != N3SEC_KIND_CHOICE) return false;
    const auto all = setting_ui::Choices(d.choices);
    if (i >= all.size()) return false;
    if (raw && raw_cap) std::snprintf(raw, raw_cap, "%s", all[i].c_str());
    if (shown && shown_cap) std::snprintf(shown, shown_cap, "%s", setting_ui::Shown(d, all[i]));
    return true;
}

// A value from outside (N3SectionProvider.set): next = what to save. false = not a value of this row. A number is kept inside its
// range and written the way a step writes it.
inline bool Accept(const setting_ui::Def& d, const char* raw, std::string& next) {
    if (!raw || d.kind == setting_ui::Kind::Manual) return false;
    if (d.kind == setting_ui::Kind::Choice) {
        for (const std::string& c : setting_ui::Choices(d.choices))
            if (c == raw) { next = c; return true; }
        return false;
    }
    double v = 0;
    if (!setting_ui::Number(raw, v)) return false;
    char below[64];  // one step up from v - step: the same clamping, rounding and text as a press
    std::snprintf(below, sizeof below, "%.17g", v - d.step);
    setting_ui::Next(d, below, 1, next);
    return true;
}

// A press: -1 / +1 step, 0 = A (a list wraps, a switch flips), N3SEC_DIR_RESET = the shipped default. false = nothing changes.
inline bool Step(const setting_ui::Def& d, const std::string& cur, int dir, std::string& next) {
    if (d.kind == setting_ui::Kind::Manual) return false;
    if (dir == N3SEC_DIR_RESET) {
        next = d.initial ? d.initial : "";
        return next != cur;
    }
    return setting_ui::Next(d, cur, dir, next);
}

}  // namespace catsec
