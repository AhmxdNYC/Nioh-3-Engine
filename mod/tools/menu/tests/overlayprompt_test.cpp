// overlayprompt_test.cpp - offline proof for the first-launch "keep the top-right shortcuts?" decision logic (overlayprompt_calc.h).
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../overlayprompt_calc.h"

static int g_fail = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } \
    } while (0)

using namespace overlayprompt;

static Inputs Fresh() {  // not asked yet, reminder always on, title screen
    Inputs in;
    in.shown = false;
    in.pauseHint = 2;
    in.titleScreen = true;
    return in;
}
static Inputs Gameplay() {  // in the field, time running (v2.0.16 review: never a safe moment)
    Inputs in;
    in.shown = false;
    in.pauseHint = 2;
    return in;
}
static Press P(const char* k) {
    Press p;
    p.left = !strcmp(k, "left"); p.right = !strcmp(k, "right"); p.up = !strcmp(k, "up"); p.down = !strcmp(k, "down");
    p.ok = !strcmp(k, "ok"); p.back = !strcmp(k, "back");
    return p;
}
// runs ticks every 16 ms from t until the popup shows (or limit); returns the time it showed (0 = never)
static uint64_t ShowAt(State& s, const Inputs& in, uint64_t t, uint64_t limit = 10000) {
    for (uint64_t e = t + limit; t < e; t += 16) {
        Step(s, in, Press{}, t);
        if (s.phase == Phase::Showing) return t;
    }
    return 0;
}

int main() {
    // safe moments: the title screen (test1 bug: the boot title never counted), or a pause (never live gameplay)
    {
        Inputs in = Fresh();
        CHECK(OpenCtx(in) == Ctx::Title);
        in.titleScreen = false; CHECK(OpenCtx(in) == Ctx::None);
        in.timeStopped = true; CHECK(OpenCtx(in) == Ctx::Paused);
        in.loading = true; CHECK(OpenCtx(in) == Ctx::None && !Holds(in));  // never while loading
        in.loading = false; in.busy = true; CHECK(OpenCtx(in) == Ctx::None && !Holds(in));
        // v2.0.16 review: live gameplay (time running, idle or not) is never a safe moment and never holds it up
        CHECK(OpenCtx(Gameplay()) == Ctx::None && !Holds(Gameplay()));
        Inputs ld = Gameplay(); ld.loading = true; CHECK(OpenCtx(ld) == Ctx::None);
        // PauseHint 1 (game menus only) is asked too: the popup draws the reminder itself
        Inputs one = Fresh(); one.pauseHint = 1; CHECK(OpenCtx(one) == Ctx::Title);
    }
    // waiting reasons (the log line)
    {
        char b[200];
        WaitReason(Gameplay(), b, sizeof b); CHECK(strstr(b, "first pause") != nullptr);
        Inputs ld = Fresh(); ld.loading = true; WaitReason(ld, b, sizeof b); CHECK(!strcmp(b, "loading"));
        Inputs none; none.shown = false; WaitReason(none, b, sizeof b); CHECK(strstr(b, "no safe moment") != nullptr);
    }
    // the title screen: about 1 s after it is up (no long idle), context Title
    {
        State s;
        const uint64_t at = ShowAt(s, Fresh(), 5000);
        CHECK(at >= 5000 + kSettleMs && at < 5000 + kSettleMs + 32 && s.ctx == Ctx::Title);
        // stays up while the title holds even if a game menu signal flickers (nothing in Inputs for it: modal)
        Step(s, Fresh(), Press{}, at + 3000); CHECK(s.phase == Phase::Showing);
    }
    // skipped the title fast: never in gameplay (a boss fight, idle or not), shows at the first pause; unpause hides it
    {
        State s; uint64_t t = 1000;
        for (; t < 60000; t += 16) Step(s, Gameplay(), Press{}, t);
        CHECK(s.phase == Phase::Pending && s.shows == 0);
        Inputs pause = Gameplay(); pause.timeStopped = true;
        const uint64_t at = ShowAt(s, pause, t);
        CHECK(at >= t + kSettleMs && s.ctx == Ctx::Paused);
        Step(s, Gameplay(), Press{}, at + 100); CHECK(s.phase == Phase::Pending);  // unpaused: hidden at once, no answer
    }
    // grace: an OK pressed in the first kGraceMs never answers (the menu side keeps it from the game too)
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 16);
        Press ok; ok.ok = true;
        CHECK(Step(s, Fresh(), ok, at + kGraceMs - 1) == Answer::None && s.phase == Phase::Showing);
        CHECK(Step(s, Fresh(), ok, at + kGraceMs) == Answer::Keep && s.phase == Phase::Done);
    }
    // settles kSettleMs before showing, starts on Keep
    {
        State s;
        const uint64_t at = ShowAt(s, Fresh(), 1000);
        CHECK(at >= 1000 + kSettleMs && at < 1000 + kSettleMs + 32);
        CHECK(s.sel == 0 && s.shows == 1 && s.shownAt == at);
    }
    // a short safe stretch (a transition) never shows it; the stretch restarts
    {
        State s; Inputs in = Fresh(); uint64_t t = 100;
        for (; t < 100 + kSettleMs - 100; t += 16) Step(s, in, Press{}, t);
        Inputs off = in; off.titleScreen = false; Step(s, off, Press{}, t);
        CHECK(s.phase == Phase::Pending && s.safeSince == 0);
        const uint64_t at = ShowAt(s, in, t + 16);
        CHECK(at >= t + 16 + kSettleMs);
    }
    // already answered: never shown, done. v2.0.16: the reminder being off no longer skips it (everyone is asked once)
    {
        State s; Inputs in = Fresh(); in.shown = true;
        CHECK(ShowAt(s, in, 0, 5000) == 0 && s.phase == Phase::Done);
        State s2; Inputs off = Fresh(); off.pauseHint = 0;
        CHECK(ShowAt(s2, off, 16, 5000) >= 16 + kSettleMs && s2.phase == Phase::Showing);
    }
    // v2.0.16 one-time migration: unanswered + PauseHint 0 -> shipped 2; answered or already on -> unchanged
    {
        CHECK(MigratePauseHint(false, 0) == 2 && MigratePauseHint(false, -1) == 2 && kPauseHintDefault == 2);
        CHECK(MigratePauseHint(true, 0) == 0);   // answered (Hide) earlier: their choice stays
        CHECK(MigratePauseHint(false, 1) == 1 && MigratePauseHint(false, 2) == 2 && MigratePauseHint(true, 2) == 2);
    }
    // A on Keep; Right + A = Hide; B / Esc = Keep; Up/Down flip; grace ignores early presses
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 0);
        CHECK(Step(s, Fresh(), P("ok"), at + 10) == Answer::None && s.phase == Phase::Showing);  // in the grace window
        CHECK(Step(s, Fresh(), P("ok"), at + kGraceMs) == Answer::Keep && s.phase == Phase::Done);
        CHECK(Step(s, Fresh(), P("ok"), at + kGraceMs + 20) == Answer::None);  // done: nothing more
    }
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 0), t = at + kGraceMs;
        CHECK(Step(s, Fresh(), P("right"), t) == Answer::None && s.sel == 1);
        CHECK(Step(s, Fresh(), P("left"), t + 16) == Answer::None && s.sel == 0);
        CHECK(Step(s, Fresh(), P("down"), t + 32) == Answer::None && s.sel == 1);
        CHECK(Step(s, Fresh(), P("ok"), t + 48) == Answer::Hide && s.phase == Phase::Done);
    }
    {
        State s; const uint64_t at = ShowAt(s, Fresh(), 0), t = at + kGraceMs;
        Step(s, Fresh(), P("right"), t);
        CHECK(Step(s, Fresh(), P("back"), t + 16) == Answer::Keep);  // B is always Keep, even with Hide selected
    }
    {   // Back wins a mixed frame
        State s; const uint64_t at = ShowAt(s, Fresh(), 0);
        Step(s, Fresh(), P("right"), at + kGraceMs);
        Press mix = P("ok"); mix.back = true;
        CHECK(Step(s, Fresh(), mix, at + kGraceMs + 16) == Answer::Keep);
    }
    // the safe moment ends while it is up (game unpaused, mod menu opened, load): hidden, no answer, back later on Keep
    {
        State s; Inputs in = Fresh(); in.titleScreen = false; in.timeStopped = true;
        const uint64_t at = ShowAt(s, in, 0);
        Step(s, in, P("right"), at + kGraceMs);
        Inputs running = in; running.timeStopped = false;
        CHECK(Step(s, running, P("ok"), at + kGraceMs + 16) == Answer::None && s.phase == Phase::Pending);
        Inputs menu = in; menu.busy = true;
        CHECK(Step(s, menu, Press{}, at + 1000) == Answer::None && s.phase == Phase::Pending);
        const uint64_t again = ShowAt(s, in, at + 2000);
        CHECK(again >= at + 2000 + kSettleMs && s.sel == 0 && s.shows == 2);
        // v2.0.16: the reminder turned off from elsewhere (menu row, Mod Forge) while it is up: still asks (the overlay key
        // ends it through OverlayPromptShown = 1, menu side)
        Inputs off = in; off.pauseHint = 0;
        CHECK(Step(s, off, Press{}, again + 500) == Answer::None && s.phase == Phase::Showing);
    }
    // ---- the second popup (how to report)
    {
        Inputs title = Fresh(), pause = Gameplay(), play = Gameplay(), load = Fresh(), menu = Fresh();
        pause.timeStopped = true; load.loading = true; menu.busy = true;
        auto show = [](TipState& s, const Inputs& in, bool ready, uint64_t t) {
            for (uint64_t e = t + 5000; t < e; t += 16) { StepTip(s, in, ready, false, Press{}, t); if (s.phase == Phase::Showing) return true; }
            return false;
        };
        for (const char* k : {"ok", "back"}) {  // right after the first one, in the same tick, on the title and in a pause; one button closes it
            for (const Inputs& in : {title, pause}) {
                TipState s;
                CHECK(!StepTip(s, in, true, true, P("ok"), 1000) && s.phase == Phase::Showing);  // the press that closed the first one is not its own
                CHECK(!StepTip(s, in, true, false, P(k), 1000 + kGraceMs - 1) && s.phase == Phase::Showing);
                CHECK(!StepTip(s, in, true, false, P("left"), 1000 + kGraceMs) && s.phase == Phase::Showing);
                CHECK(StepTip(s, in, true, false, P(k), 1000 + kGraceMs) && s.phase == Phase::Done);
                CHECK(!show(s, in, true, 5000));  // never again
            }
        }
        { TipState s; CHECK(show(s, title, true, 1000) && s.ctx == Ctx::Title); }  // answered the first one in an earlier session: next title screen
        for (const Inputs& in : {play, load, menu}) { TipState s; CHECK(!show(s, in, true, 1000)); StepTip(s, in, true, true, Press{}, 9000); CHECK(s.phase == Phase::Pending); }
        { TipState s; StepTip(s, title, true, false, Press{}, 1000); CHECK(!show(s, pause, true, 2000)); }  // past the title: a pause may be a paused fight
        { TipState s; CHECK(show(s, pause, true, 1000)); }  // no title signal in this game version: the first pause
        { TipState s; CHECK(!show(s, title, false, 1000) && !show(s, pause, false, 9000)); StepTip(s, title, false, true, Press{}, 20000); CHECK(s.phase == Phase::Pending); }  // nothing to report with
        { TipState s; show(s, title, true, 1000); StepTip(s, load, true, false, P("ok"), 9000); CHECK(s.phase == Phase::Pending); CHECK(show(s, title, true, 10000)); }  // a load hides it, unread
        for (const char* l : {kTip1, kTip2, kTipWhy, kTipSent, kTipSend}) CHECK(strlen(l) <= strlen(kWhere));
    }
    // ---- the question about data
    {
        Inputs title = Fresh(), pause = Gameplay(), play = Gameplay(), load = Fresh(), menu = Fresh();
        pause.timeStopped = true; load.loading = true; menu.busy = true;
        const auto up = [&](uint64_t at) { ShareState s; StepShare(s, title, true, Press{}, kSelNone, at); CHECK(s.phase == Phase::Showing && s.sel == kSelNone); return s; };
        const uint64_t t = 1000 + kGraceMs;
        for (const Inputs& in : {pause, play, load, menu}) for (bool after : {false, true}) {  // only at the title
            ShareState s;
            for (uint64_t k = 0; k < 8000; k += 16) StepShare(s, in, after, P("ok"), kSelYes, k);
            CHECK(s.phase == Phase::Pending);
        }
        { ShareState s; StepShare(s, title, false, Press{}, kSelNone, 1000); StepShare(s, title, false, Press{}, kSelNone, 1000 + kSettleMs - 1); CHECK(s.phase == Phase::Pending);
          StepShare(s, title, false, P("ok"), kSelNone, 1000 + kSettleMs); CHECK(s.phase == Phase::Showing); }
        { ShareState s = up(1000); for (int i = 0; i < 50; ++i) CHECK(StepShare(s, title, false, P("ok"), kSelNone, t + i * 16) == ShareAnswer::None); CHECK(s.phase == Phase::Showing); }  // A alone never answers
        { ShareState s = up(1000); CHECK(StepShare(s, title, false, P("back"), kSelNone, t) == ShareAnswer::No && s.phase == Phase::Done); }
        { ShareState s = up(1000); CHECK(StepShare(s, title, false, P("back"), kSelNone, t - 1) == ShareAnswer::None && StepShare(s, title, false, Press{}, kSelYes, t - 1) == ShareAnswer::None); }
        { ShareState s = up(1000); StepShare(s, title, false, P("left"), kSelNone, t); CHECK(s.sel == kSelYes && StepShare(s, title, false, P("ok"), kSelNone, t + 16) == ShareAnswer::Yes); }
        { ShareState s = up(1000); StepShare(s, title, false, P("right"), kSelNone, t); CHECK(s.sel == kSelNo && StepShare(s, title, false, P("ok"), kSelNone, t + 16) == ShareAnswer::No); }
        { ShareState s = up(1000); StepShare(s, title, false, P("left"), kSelNone, t); Press m = P("ok"); m.back = true; CHECK(StepShare(s, title, false, m, kSelNone, t + 16) == ShareAnswer::No); }  // back wins
        for (const char* k : {"up", "down"}) {  // the link by pad; it does not close the question
            ShareState s = up(1000); StepShare(s, title, false, P(k), kSelNone, t);
            CHECK(s.sel == kSelLink && StepShare(s, title, false, P("ok"), kSelNone, t + 16) == ShareAnswer::Link && s.phase == Phase::Showing);
            StepShare(s, title, false, P("down"), kSelNone, t + 32); CHECK(s.sel == kSelNo);
        }
        { ShareState s = up(1000); CHECK(StepShare(s, title, false, Press{}, kSelLink, t) == ShareAnswer::Link && StepShare(s, title, false, Press{}, kSelNo, t) == ShareAnswer::No); }
        { ShareState s = up(1000); CHECK(StepShare(s, title, false, Press{}, kSelYes, t) == ShareAnswer::Yes); }
        { ShareState s = up(1000); StepShare(s, title, false, P("left"), kSelNone, t); CHECK(StepShare(s, load, false, P("ok"), kSelYes, t + 16) == ShareAnswer::None && s.phase == Phase::Pending);
          StepShare(s, title, true, Press{}, kSelNone, 9000); CHECK(s.phase == Phase::Showing && s.sel == kSelNone); }  // hidden = no answer; back with nothing chosen
        CHECK(strlen(kShareYes) <= 26 && strlen(kShareNo) <= 26);
    }
    // pulse: 1 at the start and each period, 0 at half, always 0..1
    CHECK(Pulse(0) > 0.999f && Pulse(kPulseMs) > 0.999f && Pulse(kPulseMs / 2) < 0.001f);
    for (uint64_t ms = 0; ms < 5000; ms += 7) CHECK(Pulse(ms) >= 0.f && Pulse(ms) <= 1.f);
    // texts the player sees
    CHECK(!strcmp(kWhere, "You can change this anytime in the mod menu > Menu > Mod menu reminder (top-right)."));
    CHECK(strlen(kLine1) + 1 + strlen(kLine2) == strlen("See the shortcuts in the top-right corner? Keep showing them?"));

    if (g_fail) { printf("overlayprompt_test: %d FAILED\n", g_fail); return 1; }
    puts("PASS: overlay prompt logic (title ~1 s, pause, never in gameplay, grace, never while loading, wait reasons, never re-ask, Keep/Hide/B, hide on unsafe, pulse)");
    return 0;
}
