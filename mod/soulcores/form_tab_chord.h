#pragma once
// GH #332 (GameSir player, 2026-12-18): "can't change shortcut tabs for the duration of a soul core animation". During a soul core
// form, FormBlockPad hides every action button from the game ([Spirit] FormBlockPad = 0xFF4F), which includes RB and the d-pad,
// so the game's shortcut-tab switch (RB held + d-pad LEFT / RIGHT; the report's pad rows: RB held 1-4 s while d-pad L/R is tapped)
// never reached it. [Spirit] FormShortcutTabs = 1 (default) lets exactly that chord through:
//   * RB is shown to the game only while a d-pad LEFT / RIGHT press made WITH RB held is down, and always one poll before that
//     d-pad bit, so the game sees "RB held, then d-pad" (a chord), never a bare d-pad press (a bare d-pad LEFT is a soul core use).
//   * a d-pad LEFT / RIGHT that went down while RB was not held stays hidden until it is released (no soul core use mid-form);
//     so does a chord d-pad bit whose RB is let go first.
//   * RB alone (guard), the other d-pad directions and every other button stay masked as before.
// Pure logic (no Windows types): tests/form_tab_chord_test.cpp.
#include <cstdint>

namespace formtab {

constexpr uint16_t kDLeft = 0x0004, kDRight = 0x0008, kRB = 0x0200;
constexpr uint16_t kTabs = kDLeft | kDRight;

struct State {
    uint16_t eaten = 0;   // d-pad L/R bits hidden until released (pressed without RB, or RB let go first)
    uint16_t live = 0;    // d-pad L/R bits of a chord shown to the game
    uint16_t pend = 0;    // d-pad L/R bits of a chord pressed this poll: shown from the next poll (RB leads by one poll)
    bool rbShown = false; // RB was shown to the game on the previous poll
};

inline void Reset(State& s) { s = State{}; }

// One pad read while the form mask is active. raw = the player's buttons (before masking). Returns the bits to show to the game
// although the form mask would hide them (0 = nothing).
inline uint16_t Step(State& s, uint16_t raw) {
    const uint16_t tabs = raw & kTabs;
    const bool rb = (raw & kRB) != 0;
    s.eaten &= tabs;  // released bits are free again
    s.live &= tabs;
    s.pend &= tabs;
    if (!rb) {  // RB let go (or never held): every held tab bit is hidden until it is released
        s.eaten |= tabs;
        s.live = s.pend = 0;
        s.rbShown = false;
        return 0;
    }
    const uint16_t fresh = (uint16_t)(tabs & ~(s.eaten | s.live | s.pend));
    if (s.rbShown) s.live |= s.pend;  // RB was shown last poll: the pending chord bits go live now
    s.pend = s.rbShown ? fresh : (uint16_t)(s.pend | fresh);
    if (!s.live && !s.pend) {
        s.rbShown = false;
        return 0;
    }
    s.rbShown = true;
    return (uint16_t)(kRB | s.live);
}

}  // namespace formtab
