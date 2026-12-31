// reset_keeps.h - what "Reset all mods" and "Reset this mod" leave alone: filled from every installed mod's manifest ([Feature] switches
// and ResetKeeps=Section.Key; page_data_calc.h). Nothing of any other mod is baked into the menu.
#pragma once
#include <string.h>
#include <string>
#include <utility>
#include <vector>

namespace resetrows {
inline std::vector<std::pair<std::string, std::string>> g_keeps;
inline void SetKeeps(const std::vector<std::pair<std::string, std::string>>& keeps) { g_keeps = keeps; }
inline bool Kept(const char* section, const char* key) {
    if (!section || !key) return false;
    if (!_stricmp(section, "Menu") && !_stricmp(key, "Enabled")) return true;  // the menu's own master switch even without its manifest
    for (const auto& k : g_keeps)
        if (!_stricmp(k.first.c_str(), section) && !_stricmp(k.second.c_str(), key)) return true;
    return false;
}
inline bool KeptAnchor(const char* anchor) {  // "<Section>.<Key>"
    const char* dot = anchor ? strchr(anchor, '.') : nullptr;
    return dot && Kept(std::string(anchor, dot).c_str(), dot + 1);
}
}  // namespace resetrows
