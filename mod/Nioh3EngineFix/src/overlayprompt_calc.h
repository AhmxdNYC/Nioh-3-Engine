// overlayprompt_calc.h - first-launch "keep the top-right shortcuts?" prompt: pure decision logic (no Windows, no game reads).
// The top-right corner note is the mod menu reminder ("Mod menu: F10 / Esc x3 / Start x3", [Menu] PauseHint, menu row
// "Mod menu reminder (top-right)" on the Menu tab). Players kept asking how to remove it, so the first launch of a build with
// this prompt asks once: Keep or Hide. Hide = PauseHint 0 (the row's OFF). Either answer sets [Menu] OverlayPromptShown = 1.
//
// test2 (2.0.15-test2): test1 never showed it. Its "idle title screen" was the title gate's title object, which only exists
// after a return to title (live reset); the boot title screen is another object (every TITLEGATE / SaveFilesGate line of the
// session said title=0), and the title never raises the 58B / 58C stop flags, so neither safe signal ever came on.
//
// When it shows (the moment must hold kSettleMs in a row, so it never flashes up during a transition):
//   - not answered yet ([Menu] OverlayPromptShown = 0). v2.0.16: everyone is asked once, also a player who had turned the
//     reminder off: MigratePauseHint (menu.cpp config load) turns an unanswered PauseHint 0 back to the shipped 2, and the
//     reminder being off (now or later this session) no longer skips the popup. The popup draws the reminder itself while it
//     is up, so PauseHint 0 / 1 (game menus only) are asked too; Keep then saves the reminder on, Hide saves it off;
//   - a safe moment, the first of:
//       Title  - the title screen: no local player loaded, the game's mode stack is up (readable) with no mode change queued,
//                not loading. Boot title and a return to title alike; ~1 s after it is up;
//       Paused - game time stopped (the pause menu's 58B / 58C stop flags);
//       Field  - in the field and quiet: the player is loaded and in control (no game menu, no control-off: cutscenes, shrine,
//                dialogs), the last load ended >= kAfterLoadMs ago and the player has not touched the pad / keyboard / mouse
//                for kFieldIdleMs (the "not in combat" stand-in: a player in a fight is pressing buttons);
//   - nothing else owns the screen or the input (mod menu, Report box, load / transition covers, a corner notice), never loading.
// While it shows it is modal: it takes the menu buttons (A / B / D-pad / Enter / Esc / arrows) from the game (the right stick
// stays live). It stays up while any safe context still holds (Title / Paused / Field without the idle rule: the input is ours
// now); it hides without an answer only when a load starts, the mod menu / a cover opens, or the game takes control
// (a game menu / cutscene in the field), and comes back at the next safe moment.
#pragma once
#include <cstdint>
#include <cstdio>

namespace overlayprompt {

constexpr uint64_t kSettleMs = 1000;     // the safe moment must last this long before the popup appears
constexpr uint64_t kFieldIdleMs = 2000;  // Field: no player input for this long (not fighting)
constexpr uint64_t kAfterLoadMs = 3000;  // Field: this long after the last load ended (the level is up, the cover gone)
constexpr uint64_t kGraceMs = 250;       // presses in the first 250 ms after it appears are ignored (a press meant for the game)
constexpr uint64_t kPulseMs = 1200;      // highlight pulse period

constexpr const char* kLine1 = "See the shortcuts in the top-right corner?";
constexpr const char* kLine2 = "Keep showing them?";
constexpr const char* kKeep = "Keep";
constexpr const char* kHide = "Hide";
// the exact top tab and row label of the mod menu (menu/actions.h BuildDefaultPackTabs "Menu", menu/items.h kHint label)
constexpr const char* kWhere = "You can change this anytime in the mod menu > Menu > Mod menu reminder (top-right).";
// controller toggle ([Menu] OverlayPad): hold View / Back / Select and press D-pad Down (View + D-pad Up is Boss Rematch's)
constexpr const char* kPadChord = "View+Down";
constexpr int kPauseHintDefault = 2;     // [Menu] PauseHint shipped default (always)

// v2.0.16 one-time migration (config load): not answered yet ([Menu] OverlayPromptShown missing / 0) and the reminder off ->
// the shipped default, so the reminder is visible and the popup asks. The answer then decides; OverlayPromptShown = 1 after
// it, so this runs once.
inline int MigratePauseHint(bool shown, int pauseHint) { return !shown && pauseHint <= 0 ? kPauseHintDefault : pauseHint; }

enum class Phase : uint8_t { Pending, Showing, Done };
enum class Answer : uint8_t { None, Keep, Hide };
enum class Ctx : uint8_t { None, Title, Paused, Field };

struct Inputs {
    bool shown = true;          // [Menu] OverlayPromptShown (true = never ask)
    int pauseHint = 2;          // [Menu] PauseHint: 0 off, 1 in game menus, 2 always
    bool titleScreen = false;   // no local player, mode stack readable, no mode change queued, not loading
    bool timeStopped = false;   // game time stopped (engine stop flags 58B / 58C held >= 250 ms)
    bool field = false;         // local player loaded and in control (no game menu, no control-off)
    uint64_t idleMs = 0;        // ms since the last player input (pad, keyboard, mouse)
    uint64_t sinceLoadMs = ~0ull;  // ms since the last load ended (~0 = none this session)
    bool loading = false;       // a load is running (58A / GameMain load byte, or a mod load screen)
    bool busy = false;          // the mod menu, the Report box, a transition / loading cover or a corner notice owns the screen
};
struct Press {
    bool left = false, right = false, up = false, down = false, ok = false, back = false;
    bool Any() const { return left || right || up || down || ok || back; }
};
struct State {
    Phase phase = Phase::Pending;
    Ctx ctx = Ctx::None;      // the context it (last) appeared in
    int sel = 0;              // 0 Keep (default), 1 Hide
    uint64_t safeSince = 0;   // first tick of the current safe stretch (0 = not safe)
    uint64_t shownAt = 0;     // when the popup (last) appeared
    int shows = 0;            // times it appeared (it hides again without an answer when the safe moment ends)
};

// the safe moment that may open the popup now (None = wait)
inline Ctx OpenCtx(const Inputs& in) {
    if (in.busy || in.loading) return Ctx::None;
    if (in.titleScreen) return Ctx::Title;
    if (in.timeStopped) return Ctx::Paused;
    if (in.field && in.idleMs >= kFieldIdleMs && in.sinceLoadMs >= kAfterLoadMs) return Ctx::Field;
    return Ctx::None;
}
// it may stay up (the input is ours while it shows: the idle rule no longer applies)
inline bool Holds(const Inputs& in) { return !in.busy && !in.loading && (in.titleScreen || in.timeStopped || in.field); }
inline const char* CtxName(Ctx c) {
    return c == Ctx::Title ? "title screen" : c == Ctx::Paused ? "game paused" : c == Ctx::Field ? "in the field, player idle" : "none";
}

// why it is not up yet (log text; empty when it may open)
inline void WaitReason(const Inputs& in, char* out, size_t n) {
    if (in.busy) snprintf(out, n, "the mod menu / a cover / a corner notice owns the screen");
    else if (in.loading) snprintf(out, n, "loading");
    else if (in.titleScreen || in.timeStopped) snprintf(out, n, "settling");
    else if (!in.field) snprintf(out, n, "no safe moment: not the title screen (a player is loaded or the mode stack is not up), not paused, and the player is not in control (game menu / cutscene / dialog)");
    else if (in.sinceLoadMs < kAfterLoadMs) snprintf(out, n, "in the field: load ended %.1f s ago (needs %.0f s)", in.sinceLoadMs / 1000.0, kAfterLoadMs / 1000.0);
    else if (in.idleMs < kFieldIdleMs) snprintf(out, n, "in the field: player input %.1f s ago (needs %.0f s idle)", in.idleMs / 1000.0, kFieldIdleMs / 1000.0);
    else snprintf(out, n, "settling");
}

// One Present tick. Returns the player's answer on the tick it is given (then the phase is Done), else Answer::None.
inline Answer Step(State& s, const Inputs& in, const Press& p, uint64_t now) {
    if (s.phase == Phase::Done) return Answer::None;
    if (in.shown) {  // answered before: never ask (v2.0.16: the reminder being off no longer skips it)
        s.phase = Phase::Done;
        return Answer::None;
    }
    if (s.phase == Phase::Showing) {
        if (!Holds(in)) {  // hide without an answer; input goes back to the game
            s.phase = Phase::Pending;
            s.safeSince = 0;
            return Answer::None;
        }
        if (now - s.shownAt < kGraceMs || !p.Any()) return Answer::None;
        if (p.back) { s.phase = Phase::Done; return Answer::Keep; }  // B / Esc = Keep (the safe answer: nothing changes)
        if (p.left) s.sel = 0;
        else if (p.right) s.sel = 1;
        else if (p.up || p.down) s.sel ^= 1;
        if (p.ok) { s.phase = Phase::Done; return s.sel ? Answer::Hide : Answer::Keep; }
        return Answer::None;
    }
    const Ctx c = OpenCtx(in);
    if (c == Ctx::None) {
        s.safeSince = 0;
        return Answer::None;
    }
    if (!s.safeSince) s.safeSince = now ? now : 1;
    if (now - s.safeSince < kSettleMs) return Answer::None;
    s.phase = Phase::Showing;
    s.ctx = c;
    s.sel = 0;
    s.shownAt = now;
    ++s.shows;
    return Answer::None;  // presses already queued belong to the moment before it appeared
}

// highlight strength 0..1 (smooth triangle wave, kPulseMs period, starts at 1 when the popup appears)
inline float Pulse(uint64_t sinceShownMs) {
    const float ph = (float)(sinceShownMs % kPulseMs) / (float)kPulseMs;  // 0..1
    const float tri = ph < 0.5f ? 1.0f - 2.0f * ph : 2.0f * ph - 1.0f;   // 1 -> 0 -> 1
    return tri * tri * (3.0f - 2.0f * tri);                              // smoothstep
}

}  // namespace overlayprompt
