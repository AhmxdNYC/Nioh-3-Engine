// overlayprompt_test.cpp - offline proof for the first-launch "keep the top-right shortcuts?" decision logic (overlayprompt_calc.h).
#include <cstdio>
#include <cstring>

#include "../src/overlayprompt_calc.h"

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
static Inputs Field(uint64_t idle = 5000, uint64_t sinceLoad = 60000) {  // in the field, player in control
    Inputs in;
    in.shown = false;
    in.pauseHint = 2;
    in.field = true;
    in.idleMs = idle;
    in.sinceLoadMs = sinceLoad;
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
    // safe moments: the title screen (test1 bug: the boot title never counted), a pause, or the field when quiet
    {
        Inputs in = Fresh();
        CHECK(OpenCtx(in) == Ctx::Title);
        in.titleScreen = false; CHECK(OpenCtx(in) == Ctx::None);
        in.timeStopped = true; CHECK(OpenCtx(in) == Ctx::Paused);
        in.loading = true; CHECK(OpenCtx(in) == Ctx::None && !Holds(in));  // never while loading
        in.loading = false; in.busy = true; CHECK(OpenCtx(in) == Ctx::None && !Holds(in));
        CHECK(OpenCtx(Field()) == Ctx::Field);
        CHECK(OpenCtx(Field(kFieldIdleMs - 1)) == Ctx::None);         // player active (fighting): wait
        CHECK(OpenCtx(Field(5000, kAfterLoadMs - 1)) == Ctx::None);   // the level just came up: wait
        Inputs menu = Field(); menu.field = false;                     // a game menu / cutscene has control
        CHECK(OpenCtx(menu) == Ctx::None && !Holds(menu));
        CHECK(Holds(Field(0)));  // up already: the idle rule no longer applies (the input is the popup's)
        Inputs ld = Field(); ld.loading = true; CHECK(OpenCtx(ld) == Ctx::None);
        // PauseHint 1 (game menus only) is asked too: the popup draws the reminder itself
        Inputs one = Fresh(); one.pauseHint = 1; CHECK(OpenCtx(one) == Ctx::Title);
    }
    // waiting reasons (the log line)
    {
        char b[200];
        WaitReason(Field(500), b, sizeof b); CHECK(strstr(b, "player input 0.5 s ago") != nullptr);
        WaitReason(Field(5000, 1000), b, sizeof b); CHECK(strstr(b, "load ended 1.0 s ago") != nullptr);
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
    // skipped the title fast: first quiet moment in the field
    {
        State s; uint64_t t = 1000;
        for (; t < 9000; t += 16) Step(s, Field(500), Press{}, t);  // fighting / running around
        CHECK(s.phase == Phase::Pending);
        const uint64_t at = ShowAt(s, Field(), t);
        CHECK(at >= t + kSettleMs && s.ctx == Ctx::Field);
        Step(s, Field(0), Press{}, at + 100); CHECK(s.phase == Phase::Showing);  // modal: our own input keeps it up
        Inputs cut = Field(); cut.field = false;  // the game took control (cutscene, invasion, menu)
        Step(s, cut, Press{}, at + 200); CHECK(s.phase == Phase::Pending);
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
    // pulse: 1 at the start and each period, 0 at half, always 0..1
    CHECK(Pulse(0) > 0.999f && Pulse(kPulseMs) > 0.999f && Pulse(kPulseMs / 2) < 0.001f);
    for (uint64_t ms = 0; ms < 5000; ms += 7) CHECK(Pulse(ms) >= 0.f && Pulse(ms) <= 1.f);
    // texts the player sees
    CHECK(!strcmp(kWhere, "You can change this anytime in the mod menu > Menu > Mod menu reminder (top-right)."));
    CHECK(strlen(kLine1) + 1 + strlen(kLine2) == strlen("See the shortcuts in the top-right corner? Keep showing them?"));

    if (g_fail) { printf("overlayprompt_test: %d FAILED\n", g_fail); return 1; }
    puts("PASS: overlay prompt logic (title ~1 s, pause, quiet field fallback, never while loading, wait reasons, never re-ask, Keep/Hide/B, hide on unsafe, pulse)");
    return 0;
}
