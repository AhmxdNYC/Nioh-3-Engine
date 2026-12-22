// fp_rows_calc.h - Frame Pacing's two live switch rows, TR and RTP (pure, no Windows: tests/fp_rows_test.cpp).
//
// The other rows are plain catalog rows (common/catsec_calc.h). These two show the running switch, not only the saved value, with
// the name and help they have always had in the mod menu:
//   saved 0 = nothing installed, 1 = on, 2 = installed with the switch off (so the live switch is there at the next launch)
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../shared/abi/sections_abi.h"

namespace fprows {

constexpr uint32_t kGreen = 0x00B0D98Au, kGray = 0x0098A3AAu, kYellow = 0x0067B5E5u, kDim = 0x007A848Au;  // the mod menu's colors

struct Text {
    const char* key;  // [Patches] <key>
    const char *label, *tech, *what, *effect;
};
inline const Text kSwitches[] = {
    {"TR", "Steady timer resolution", "(TR)", "Holds the 1 ms Windows timer for the session instead of the pad-reader threads switching it ~250x/s.",
     "Picture unchanged. Applies now. Windows only (no effect on Proton). Steadier Sleep timing; the log shows the call rate."},
    {"RTP", "Render threads first", "(RTP)", "Draw prep, D3D12 submit and Present threads get a higher Windows priority than the logic workers.",
     "Picture unchanged. Applies now. For CPUs that are fully busy (6 cores and less); the logic ticks on the CPU time left."},
};
inline const Text* Find(const char* section, const char* key) {
    if (std::strcmp(section, "Patches")) return nullptr;
    for (const Text& t : kSwitches)
        if (!std::strcmp(t.key, key)) return &t;
    return nullptr;
}

struct State {
    bool started = false;    // the features have started (before that, "installed" says nothing)
    bool installed = false;  // the live switch exists
    bool on = false;         // the live switch now
    bool knownBuild = true;
};
inline bool Wanted(const char* saved) { return std::atoi(saved) == 1; }

inline void Value(const State& s, const char* saved, const char* launch, char* out, size_t cap, uint32_t& color) {
    if (s.installed) {
        std::snprintf(out, cap, "%s", s.on ? "ON" : "OFF");
        color = s.on ? kGreen : kGray;
        return;
    }
    const bool now = Wanted(saved), changed = now != Wanted(launch);
    if (s.started && now && !changed) {
        std::snprintf(out, cap, "%s", s.knownBuild ? "failed - see the log" : "not found on this game version - see the log");
        color = kDim;
        return;
    }
    std::snprintf(out, cap, "%s%s", now ? "ON" : "OFF", changed ? "  * restart" : "  (ini)");
    color = changed ? kYellow : now ? kGreen : kGray;
}

// A press flips the row: the value to save.
inline const char* Pressed(const State& s, const char* saved) {
    if (s.installed) return s.on ? "2" : "1";
    return Wanted(saved) ? "0" : "1";
}

inline void Fill(const Text& t, uint32_t key, const State& s, const char* saved, const char* launch, N3SectionRow* o, uint32_t bytes) {
    std::memset(o, 0, bytes < (uint32_t)sizeof(N3SectionRow) ? bytes : sizeof(N3SectionRow));
    o->key = key;
    o->flags = N3SEC_ROW_RESET;
    std::snprintf(o->label, sizeof o->label, "%s", t.label);
    std::snprintf(o->tech, sizeof o->tech, "%s", t.tech);
    Value(s, saved, launch, o->value, sizeof o->value, o->value_color);
    std::snprintf(o->what, sizeof o->what, "%s", t.what);
    std::snprintf(o->effect, sizeof o->effect, "%s", t.effect);
    if (bytes >= (uint32_t)sizeof(N3SectionRow)) std::snprintf(o->anchor, sizeof o->anchor, "Patches.%s", t.key);
}

}  // namespace fprows
