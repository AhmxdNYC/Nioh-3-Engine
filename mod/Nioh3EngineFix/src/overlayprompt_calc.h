// overlayprompt_calc.h - first-launch "keep the top-right shortcuts?" prompt: pure decision logic (no Windows, no game reads).
// The top-right corner note is the mod menu reminder ("Mod menu: F10 / Esc x3 / Start x3", [Menu] PauseHint, menu row
// "Mod menu reminder (top-right)" on the Menu tab). Players kept asking how to remove it, so the first launch of a build with
// this prompt asks once: Keep or Hide. Hide = PauseHint 0 (the row's OFF). Either answer sets [Menu] OverlayPromptShown = 1.
//
// When it may show (all of them, for kSettleMs in a row, so it never flashes up during a transition):
//   - not answered yet ([Menu] OverlayPromptShown = 0) and the reminder is on (PauseHint 1 or 2): a player who already turned it
//     off is never asked (seen once at 0 this session = never asked this session, even if it is turned on again later);
//   - the reminder is on screen right now under its own rule (2 always, 1 while a game menu is open), so the prompt can point at it;
//   - a safe moment: the idle title screen (title gate, not loading), or game time is stopped (the pause menu's 58B / 58C stop
//     flags). A game menu that keeps game time running (inventory, shrine, ...) is NOT safe: enemies still act there;
//   - nothing else owns the screen or the input (mod menu, Report box, load / transition covers, loading).
// While it shows, it takes the menu buttons (A / B / D-pad / Enter / Esc / arrows) from the game. The moment the safe condition
// ends (the game unpaused, a load started, the mod menu opened) it hides again without an answer and input passes through; it
// comes back at the next safe moment.
#pragma once
#include <cstdint>

namespace overlayprompt {

constexpr uint64_t kSettleMs = 1500;  // the safe moment must last this long before the popup appears
constexpr uint64_t kGraceMs = 250;    // presses in the first 250 ms after it appears are ignored (a press meant for the game)
constexpr uint64_t kPulseMs = 1200;   // highlight pulse period

constexpr const char* kLine1 = "See the shortcuts in the top-right corner?";
constexpr const char* kLine2 = "Keep showing them?";
constexpr const char* kKeep = "Keep";
constexpr const char* kHide = "Hide";
// the exact top tab and row label of the mod menu (menu/actions.h BuildDefaultPackTabs "Menu", menu/items.h kHint label)
constexpr const char* kWhere = "You can change this anytime in the mod menu > Menu > Mod menu reminder (top-right).";

enum class Phase : uint8_t { Pending, Showing, Done };
enum class Answer : uint8_t { None, Keep, Hide };

struct Inputs {
    bool shown = true;       // [Menu] OverlayPromptShown (true = never ask)
    int pauseHint = 2;       // [Menu] PauseHint: 0 off, 1 in game menus, 2 always
    bool hintPaused = false; // the reminder's own "a game menu is open" signal (menu.cpp g_paused)
    bool titleIdle = false;  // idle title screen (titlegate candidate, not loading)
    bool timeStopped = false;  // game time stopped (engine stop flags 58B / 58C held >= 250 ms)
    bool loading = false;    // a load is running (stop flag 58A, or a mod load screen)
    bool busy = false;       // the mod menu, the Report box, a transition / loading cover or a corner notice owns the screen
};
struct Press {
    bool left = false, right = false, up = false, down = false, ok = false, back = false;
    bool Any() const { return left || right || up || down || ok || back; }
};
struct State {
    Phase phase = Phase::Pending;
    int sel = 0;              // 0 Keep (default), 1 Hide
    uint64_t safeSince = 0;   // first tick of the current safe stretch (0 = not safe)
    uint64_t shownAt = 0;     // when the popup (last) appeared
    int shows = 0;            // times it appeared (it hides again without an answer when the safe moment ends)
};

// the reminder is drawn right now (menu/draw.h DrawImpl rule)
inline bool HintVisible(int pauseHint, bool hintPaused) { return pauseHint == 2 || (pauseHint == 1 && hintPaused); }
inline bool SafeMoment(const Inputs& in) { return !in.busy && !in.loading && (in.titleIdle || in.timeStopped); }
inline bool Eligible(const Inputs& in) { return HintVisible(in.pauseHint, in.hintPaused) && SafeMoment(in); }

// One Present tick. Returns the player's answer on the tick it is given (then the phase is Done), else Answer::None.
inline Answer Step(State& s, const Inputs& in, const Press& p, uint64_t now) {
    if (s.phase == Phase::Done) return Answer::None;
    if (in.shown || in.pauseHint <= 0) {  // answered before, or the player turned the reminder off: never ask (this session)
        s.phase = Phase::Done;
        return Answer::None;
    }
    if (!Eligible(in)) {
        s.safeSince = 0;
        if (s.phase == Phase::Showing) s.phase = Phase::Pending;  // hide without an answer; input goes back to the game
        return Answer::None;
    }
    if (s.phase == Phase::Pending) {
        if (!s.safeSince) s.safeSince = now ? now : 1;
        if (now - s.safeSince < kSettleMs) return Answer::None;
        s.phase = Phase::Showing;
        s.sel = 0;
        s.shownAt = now;
        ++s.shows;
        return Answer::None;  // presses already queued belong to the moment before it appeared
    }
    if (now - s.shownAt < kGraceMs || !p.Any()) return Answer::None;
    if (p.back) { s.phase = Phase::Done; return Answer::Keep; }  // B / Esc = Keep (the safe answer: nothing changes)
    if (p.left) s.sel = 0;
    else if (p.right) s.sel = 1;
    else if (p.up || p.down) s.sel ^= 1;
    if (p.ok) { s.phase = Phase::Done; return s.sel ? Answer::Hide : Answer::Keep; }
    return Answer::None;
}

// highlight strength 0..1 (smooth triangle wave, kPulseMs period, starts at 1 when the popup appears)
inline float Pulse(uint64_t sinceShownMs) {
    const float ph = (float)(sinceShownMs % kPulseMs) / (float)kPulseMs;  // 0..1
    const float tri = ph < 0.5f ? 1.0f - 2.0f * ph : 2.0f * ph - 1.0f;   // 1 -> 0 -> 1
    return tri * tri * (3.0f - 2.0f * tri);                              // smoothstep
}

}  // namespace overlayprompt
