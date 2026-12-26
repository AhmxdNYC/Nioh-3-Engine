// slp_row_calc.h - the load prompt's menu row: its texts and its value for every state (pure, no Windows: tests/slp_test.cpp).
// The label, texts and values are the ones Engine Fix's own row had before this mod owned it.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../shared/abi/sections_abi.h"

namespace slprow {

constexpr uint32_t kGreen = 0x00B0D98Au, kGray = 0x0098A3AAu, kDim = 0x007A848Au;  // the mod menu's colors

enum class Hook {
    NoTool,       // the Trips tool is missing, or older than this mod needs
    NotOnThisGame,
    Usable        // hooked, or still being checked at the game's start (the switch is kept until then)
};
struct State {
    Hook hook = Hook::NoTool;
    bool on = false;    // the saved switch
    bool used = false;  // it skipped a prompt since the game started
};
inline bool On(const char* saved) { return std::atoi(saved) != 0; }

inline const char* Value(const State& s) {
    switch (s.hook) {
        case Hook::NoTool: return "needs the Trips tool - see the log";
        case Hook::NotOnThisGame: return "tip-page hook was not found - see the log";
        case Hook::Usable: break;
    }
    return !s.on ? "OFF" : s.used ? "ON  (used)" : "ON";
}
inline const char* What(const State& s) {
    if (s.hook == Hook::NoTool)
        return "The Trips tool (Mods\\Tools\\Trips) is missing or older than this mod, so the prompt shows as in the plain game. "
               "Reinstall the mods to bring it back.";
    return "Presses Continue for you on the tip page when a load finishes. Tips still show while the game is loading.";
}
inline const char* Effect() { return "Off by default. Applies now; saved to the ini at once."; }

// Over the catalog row the section filled in (its key, kind, anchor, reset and "not at its default" stay).
inline void Fill(const State& s, N3SectionRow* o, uint32_t bytes) {
    const bool usable = s.hook == Hook::Usable;
    o->flags = N3SEC_ROW_RESET | (o->flags & N3SEC_ROW_NOT_DEFAULT) | (usable ? 0u : N3SEC_ROW_DIM | N3SEC_ROW_DISABLED);
    std::snprintf(o->label, sizeof o->label, "Skip load tip screen");
    std::snprintf(o->value, sizeof o->value, "%s", Value(s));
    o->value_color = !usable ? kDim : s.on ? kGreen : kGray;
    std::snprintf(o->what, sizeof o->what, "%s", What(s));
    std::snprintf(o->effect, sizeof o->effect, "%s", Effect());
    if (bytes >= (uint32_t)sizeof(N3SectionRowV3)) std::snprintf(reinterpret_cast<N3SectionRowV3*>(o)->raw, sizeof(N3SectionRowV3::raw), "%d", s.on ? 1 : 0);
}

}  // namespace slprow
