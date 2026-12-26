// reset_keeps.h - what "Reset all mods" and "Reset this mod" leave alone, the same as in Mod Forge (menu_reset_keeps_gen.h, made from mod/settings/catalog.json).
#pragma once
#include <string.h>
#include <string>
#include "menu_reset_keeps_gen.h"

namespace resetrows {
inline bool Kept(const char* section, const char* key) {
    for (const auto& k : resetkeeps::kKeeps)
        if (!_stricmp(k.section, section) && !_stricmp(k.key, key)) return true;
    return false;
}
inline bool KeptAnchor(const char* anchor) {  // "<Section>.<Key>"
    const char* dot = strchr(anchor, '.');
    return dot && Kept(std::string(anchor, dot).c_str(), dot + 1);
}
}  // namespace resetrows
