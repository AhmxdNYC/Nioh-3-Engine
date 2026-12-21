// catsec_calc.h - catalog rows as a page section, the pure part (audit #1). No Windows: tests/catsec_test.cpp.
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

// EngineFix's menu colors as COLORREF (0x00BBGGRR; the host adds alpha): cGray / cYellow / cDim of menu/items.h
constexpr uint32_t kGray = 0x0098A3AAu, kYellow = 0x0067B5E5u, kDim = 0x007A848Au;

// Left / Right step a value (numbers and lists that are not a plain 0|1 switch): EngineFix's IsFlatStepper rule.
inline bool Stepper(const setting_ui::Def& d) {
    if (d.kind == setting_ui::Kind::Number) return true;
    return d.kind == setting_ui::Kind::Choice && !(d.choices && !std::strcmp(d.choices, "0|1"));
}

// One row: key = the provider's stable id, v = the value now, changed = it differs from the value the game started with.
inline void Fill(const setting_ui::Def& d, uint32_t key, const std::string& v, bool changed, N3SectionRow* o, uint32_t bytes) {
    const uint32_t n = bytes < (uint32_t)sizeof(N3SectionRow) ? bytes : (uint32_t)sizeof(N3SectionRow);
    std::memset(o, 0, n);
    o->key = key;
    const bool manual = d.kind == setting_ui::Kind::Manual;
    o->flags = (Stepper(d) ? N3SEC_ROW_STEPPER : 0u) | (manual ? 0u : N3SEC_ROW_RESET);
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
