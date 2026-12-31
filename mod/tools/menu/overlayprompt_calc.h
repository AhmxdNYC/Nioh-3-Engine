// overlayprompt_calc.h - first-launch "keep the top-right shortcuts?" prompt: pure decision logic (no Windows, no game reads).
// The top-right corner note is the mod menu reminder ("Mod menu: F10 / Start x3 / Esc x3", [Menu] PauseHint, menu row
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
//       Paused - game time stopped (the pause menu's 58B / 58C stop flags).
//     v2.0.16 review: never in live gameplay. The old "Field" moment (player idle 2 s in the field) could open it in a boss
//     fight with time running and the pad / keys taken; it is gone. A player who skips the title is asked at the first pause;
//   - nothing else owns the screen or the input (mod menu, Report box, load / transition covers, a corner notice), never loading.
// While it shows it is modal: it takes the menu buttons (A / B / D-pad / Enter / Esc / arrows) from the game (the right stick
// stays live). Presses in the first kGraceMs are ignored: they reach neither the game nor the popup (the game is at its title or
// paused then). It stays up while Title or Paused still holds; it hides without an answer when a load starts, the mod menu /
// a cover opens, or the game leaves the title / unpauses, and comes back at the next safe moment.
#pragma once
#include <cstdint>
#include <cstdio>

namespace overlayprompt {

constexpr uint64_t kSettleMs = 1000;     // the safe moment must last this long before the popup appears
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
enum class Ctx : uint8_t { None, Title, Paused };  // v2.0.16 review: no Field (live gameplay)

struct Inputs {
    bool shown = true;          // [Menu] OverlayPromptShown (true = never ask)
    int pauseHint = 2;          // [Menu] PauseHint: 0 off, 1 in game menus, 2 always
    bool titleScreen = false;   // no local player, mode stack readable, no mode change queued, not loading
    bool timeStopped = false;   // game time stopped (engine stop flags 58B / 58C held >= 250 ms)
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
    return Ctx::None;
}
// it may stay up: only at the title screen or while paused (never in live gameplay)
inline bool Holds(const Inputs& in) { return !in.busy && !in.loading && (in.titleScreen || in.timeStopped); }
inline const char* CtxName(Ctx c) { return c == Ctx::Title ? "title screen" : c == Ctx::Paused ? "game paused" : "none"; }

// why it is not up yet (log text; empty when it may open)
inline void WaitReason(const Inputs& in, char* out, size_t n) {
    if (in.busy) snprintf(out, n, "the mod menu / a cover / a corner notice owns the screen");
    else if (in.loading) snprintf(out, n, "loading");
    else if (in.titleScreen || in.timeStopped) snprintf(out, n, "settling");
    else snprintf(out, n, "no safe moment: not the title screen (a player is loaded or the mode stack is not up) and not paused - waits for the title or the first pause");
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

// ---- the second first-launch popup: how to report (menu/overlayprompt.h) ----------------------------------------------------------
// Once, right after the player closed the first popup ([Menu] ReportTipShown = 0). A player who answered that one in an earlier
// session gets it at the title screen of the next start. A pause may be a paused fight, so a pause opens it only right after the first
// popup, or while no title screen was seen (a game version where it cannot be told). Not shown while there is nothing to report with
// (ready: the Reports tool runs, the menu has a key, the Report tab is not hidden). A / B / Enter / Esc close it for good.
constexpr const char* kTip1 = "Found a bug or a performance drop, or have an idea? Tell us. Anything helps.";
constexpr const char* kTip2 = "Report it right after it happens. The sooner, the better.";
// under step 2 while Share data is off: why to turn it on, and what it sends (the same list as the Share data row in menu/draw.h)
constexpr const char* kTipWhy = "It shows us what you were doing, so we can find the cause faster.";
constexpr const char* kTipSent = "Your report then has recent logs and button presses. Crashes report themselves.";
constexpr const char* kTipSend = "3. Choose Report a problem, type it in, then Send.";
constexpr const char* kTipOk = "OK";

struct TipState {
    Phase phase = Phase::Pending;
    Ctx ctx = Ctx::None;
    bool titleSeen = false;   // this session was at a title screen: this game version has the signal
    uint64_t safeSince = 0, shownAt = 0;
};

// One Present tick of it. after: the first popup was closed in this very tick. true = the player closed it (then the phase is Done).
inline bool StepTip(TipState& s, const Inputs& in, bool ready, bool after, const Press& p, uint64_t now) {
    if (s.phase == Phase::Done) return false;
    s.titleSeen = s.titleSeen || in.titleScreen;
    if (s.phase == Phase::Showing) {
        if (!ready || !Holds(in)) {
            s.phase = Phase::Pending;
            s.safeSince = 0;
            return false;
        }
        if (now - s.shownAt < kGraceMs || !(p.ok || p.back)) return false;
        s.phase = Phase::Done;
        return true;
    }
    const Ctx c = OpenCtx(in);
    if (!ready || c == Ctx::None || (c == Ctx::Paused && !after && s.titleSeen)) {
        s.safeSince = 0;
        return false;
    }
    if (!s.safeSince) s.safeSince = now ? now : 1;
    if (!after && now - s.safeSince < kSettleMs) return false;
    s.phase = Phase::Showing;
    s.ctx = c;
    s.shownAt = now;
    return false;
}

// ---- the question about data (menu/overlayprompt.h), between the two popups above ------------------------------------------------
// Asked once per player, by the game or by Mod Forge, whichever is first ([Report] ShareAsked of the Reports tool, written as it
// appears). Only at the title screen, never over a pause: a pause may be a paused fight. No button is chosen when it opens, so a press
// meant for the game answers nothing. B / Esc = No thanks. Hidden by a load or the mod menu it is no answer: it comes back at the next
// title screen of this session, and in later sessions it stays "no" without asking again.
constexpr const char* kShareTitle = "Share crash and bug data?";
constexpr const char* kShareWhy = "It helps us fix crashes, performance, the gameplay mods and Mod Forge.";
struct ShareLine { const char *head, *text; };  // head "" = the line above goes on
constexpr ShareLine kShareLines[] = {
    {"When", "After a crash, by itself. Your own report: only when you send it."},
    {"What", "Crash details with memory values, mods and their settings,"},
    {"", "programs loaded in the game, PC specs, FPS, mod logs,"},
    {"", "last key and button presses, a random ID."},
    {"Removed", "User name, PC name, e-mail, Steam ID. Saves are never sent."},
    {"Public", "Reports are posted publicly on GitHub. You can see them just"},
    {"", "as we do. Only the zip of a Mod Forge report (logs, settings"},
    {"", "files, file list) stays private with us."},
};
constexpr const char* kShareYes = "Share crash and bug data";
constexpr const char* kShareNo = "No thanks";

enum class ShareAnswer : uint8_t { None, Yes, No, Link };  // Link: open the public list, the question stays
enum ShareSel : int { kSelNone = -1, kSelYes = 0, kSelNo = 1, kSelLink = 2 };
struct ShareState {
    Phase phase = Phase::Pending;
    bool noted = false;       // it appeared in this session (and ShareAsked is written)
    bool looked = false;      // ShareAsked was read once in this session
    int sel = kSelNone;
    uint64_t safeSince = 0, shownAt = 0;
};

inline bool ShareMayOpen(const Inputs& in) { return in.titleScreen && !in.busy && !in.loading; }

// One Present tick. click: what the mouse chose (kSelNone = nothing).
inline ShareAnswer StepShare(ShareState& s, const Inputs& in, bool after, const Press& p, int click, uint64_t now) {
    if (s.phase == Phase::Done) return ShareAnswer::None;
    if (s.phase == Phase::Pending) {
        if (!ShareMayOpen(in)) {
            s.safeSince = 0;
            return ShareAnswer::None;
        }
        if (!s.safeSince) s.safeSince = now ? now : 1;
        if (!after && now - s.safeSince < kSettleMs) return ShareAnswer::None;
        s.phase = Phase::Showing;
        s.sel = kSelNone;
        s.shownAt = now;
        return ShareAnswer::None;
    }
    if (!ShareMayOpen(in)) {
        s.phase = Phase::Pending;
        s.safeSince = 0;
        return ShareAnswer::None;
    }
    if (now - s.shownAt < kGraceMs) return ShareAnswer::None;
    if (p.back) { s.phase = Phase::Done; return ShareAnswer::No; }
    if (p.left) s.sel = kSelYes;
    else if (p.right) s.sel = kSelNo;
    else if (p.up) s.sel = kSelLink;
    else if (p.down) s.sel = s.sel == kSelNone ? kSelLink : s.sel == kSelLink ? kSelNo : s.sel;
    int take = p.ok ? s.sel : kSelNone;
    if (click != kSelNone) take = s.sel = click;
    if (take == kSelLink) return ShareAnswer::Link;
    if (take == kSelNone) return ShareAnswer::None;
    s.phase = Phase::Done;
    return take == kSelYes ? ShareAnswer::Yes : ShareAnswer::No;
}

// highlight strength 0..1 (smooth triangle wave, kPulseMs period, starts at 1 when the popup appears)
inline float Pulse(uint64_t sinceShownMs) {
    const float ph = (float)(sinceShownMs % kPulseMs) / (float)kPulseMs;  // 0..1
    const float tri = ph < 0.5f ? 1.0f - 2.0f * ph : 2.0f * ph - 1.0f;   // 1 -> 0 -> 1
    return tri * tri * (3.0f - 2.0f * tri);                              // smoothstep
}

}  // namespace overlayprompt
