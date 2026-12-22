// hotkey_calc.h - [Menu] Hotkey of the standalone Boss Rematch overlay (ui.cpp): ini text -> key, and the "Open / close" text.
// Pure, no game access. Tests: Nioh3BossRematch/tests/hotkey_test.cpp.
#pragma once
#include "../shared/key_names.h"

namespace brkey {

constexpr unsigned kDefault = 0x76;  // F7

// 0 = no key (None). An unknown name = the default, *unknown = true.
inline unsigned FromIni(const wchar_t* s, bool* unknown) {
    char name[64];
    size_t n = 0;
    for (; s && s[n] && n + 1 < sizeof name; ++n) name[n] = s[n] < 0x80 ? (char)s[n] : '?';
    name[n] = 0;
    const int vk = n3key::FromName(name);
    *unknown = vk == n3key::kUnknown;
    return *unknown ? kDefault : (unsigned)vk;
}

inline const char* OpenHint(unsigned vk, bool gesture, char* out, size_t cap) {
    char key[24] = "";
    if (vk) n3key::Label((int)vk, key, sizeof key);
    snprintf(out, cap, "Open / close: %s%s%s", key, vk && gesture ? " or " : "",
             gesture ? "hold View + D-pad Up for 1 second" : vk ? "" : "no key set");
    return out;
}

}  // namespace brkey
