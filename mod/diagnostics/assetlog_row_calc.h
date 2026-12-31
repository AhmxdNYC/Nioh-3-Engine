// assetlog_row_calc.h - the menu row "Asset loading log" ([Debug] AssetLog 0 / 1 / 2): its value text and help (pure, no Windows;
// tests/assetlog_test.cpp). Everything else about the row is the plain catalog row of common/catsec.h.
#pragma once
#include <cstdio>
#include <cstring>

#include "../shared/abi/sections_abi.h"

namespace assetrow {

constexpr const char* kSection = "Debug";
constexpr const char* kKey = "AssetLog";
constexpr const char* kEffect = "Applies now (waits for any load to finish) and is saved. Load times are always in the Report.";

inline bool Is(const char* section, const char* key) { return !std::strcmp(section, kSection) && !std::strcmp(key, kKey); }
inline const char* Name(const char* raw) {
    return !std::strcmp(raw, "0") ? "Off" : !std::strcmp(raw, "1") ? "Basic" : !std::strcmp(raw, "2") ? "Verbose" : raw;
}
// live: the asset log runs, so a change needs no restart
inline void Fill(const char* raw, bool live, N3SectionRow* o) {
    const char* tail = !(o->flags & N3SEC_ROW_CHANGED) ? "" : live ? "  * changed" : "  (takes effect after restart)";
    std::snprintf(o->value, sizeof o->value, "%.30s%s", raw[0] ? Name(raw) : "(empty)", tail);
    std::snprintf(o->effect, sizeof o->effect, "%s", kEffect);
}

}  // namespace assetrow
