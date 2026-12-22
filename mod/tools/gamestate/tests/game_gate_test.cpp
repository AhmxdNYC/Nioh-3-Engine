// game_gate_test.cpp - common/game_gate_calc.h: the menu's gates from the GameState tool's rules, against a copy of the rule the menu
// had before (old_pausedetect.h) on random input, and the cases where the tool is missing, new or silent.
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

#include "../../../common/game_gate_calc.h"
#include "../gamestate_calc.h"
#include "old_pausedetect.h"

static int g_fail, g_n;
#define CHECK(x) do { ++g_n; if (!(x)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
using namespace gamegate;

// the tool on the test's clock: one Step() = one sample
static GsMem g_mem;
static GsIn g_in;
static N3GameState g_out;
static uint64_t g_t = 1000000;
static void Reset() {  // every signal found, nothing on
    g_mem = {};
    g_in = {};
    g_in.flagsOk = g_in.menuOk = g_in.ctlOk = 1;
    g_in.frame = 1;
    GsUnknown(&g_out);
}
static void Step(uint32_t dt = 16) {
    g_t += dt;
    ++g_in.frame;
    GsStep(&g_mem, &g_in, N3GS_STOP_PAUSED, g_t, &g_out);
}
static Gates Now(int source, MenuBlockSeen& seen) { return From(g_out, true, g_in.flagsOk ? g_in.flags : -1, source, seen); }

static void Replay() {
    srand(7);
    for (int run = 0; run < 60; ++run) {
        Reset();
        GsIn& in = g_in;
        Old old = {};
        MenuBlockSeen seen, oldSeen;
        const int source = run % 3;
        const bool menuSig = run % 5 != 0, ctlSig = run % 7 != 0;
        old.lastFrame = 1;
        for (int i = 0; i < 1500; ++i) {
            if (rand() % 25 == 0) in.menuNow = rand() & 1;
            if (rand() % 25 == 0) in.ctlMask = (rand() & 1) ? 0x2905u : 0x1800u;
            if (rand() % 30 == 0) in.flags = (uint8_t)((rand() % 3) ? 0 : (1u << (rand() % 6)));
            if (rand() % 25 == 0) { in.blocks = rand() % 4 - 1; in.stickBlock = in.blocks > 0 && (rand() & 1); }
            in.flagsOk = rand() % 40 != 0;
            in.menuOk = menuSig;
            in.ctlOk = ctlSig;
            Step((uint32_t)(4 + rand() % 40));
            const Gates g = Now(source, seen);
            OldStep(&old, in.flagsOk, in.flags, in.frame, menuSig, in.menuNow, ctlSig, in.ctlMask, 0x18, g_t);
            const bool menuNow = menuSig && in.menuNow, ctlNow = ctlSig && (in.ctlMask & 1);
            const bool stickB = in.blocks > 0 && in.stickBlock;
            const bool live = StickPulseLive(menuNow, in.blocks, oldSeen.Update(menuNow, in.blocks), old.stopPaused, ctlNow, stickB);
            const bool useMenu = source != kSrcStop && menuSig, useStop = source != kSrcMenu || !menuSig;
            const bool same = g.menuShown == !!old.menuShown && g.stopPaused == !!old.stopPaused && g.controlOff == !!old.ctlOff &&
                              g.open == !!old.gameMenuOpen && g.overlay == !!old.ovMenuGate && g.reason == old.reason && g.live == live &&
                              g.stick == StickHeldBack(old.menuShown, old.stopPaused, stickB) &&
                              g.paused == ((useMenu && old.menuShown) || (useStop && old.stopPaused));
            CHECK(same);
            if (!same) return;
        }
    }
}
static bool Closed(const Gates& g) {
    return !g.menuShown && !g.stopPaused && !g.controlOff && !g.open && !g.live && !g.overlay && !g.stick && !g.paused;
}
static void Absent() {
    MenuBlockSeen seen;
    N3GameState s;
    GsUnknown(&s);
    Gates g = From(s, false, -1, kSrcBoth, seen);  // no tool, or it has no sample yet
    CHECK(Closed(g) && g.reason == 0);
    g = From(s, false, N3GS_STOP_LOADING, kSrcBoth, seen);  // the tool is there but takes no samples: a load is still known
    CHECK(Closed(g) && g.reason == 3);
    // a menu is open and then the samples stop while the picture goes on: nothing stays held
    Reset();
    g_in.menuNow = 1;
    g_in.blocks = 1;
    for (int i = 0; i < 20; ++i) Step();
    g = Now(kSrcBoth, seen);
    CHECK(g.open && g.live && g.overlay && g.stick && g.paused && g.reason == 1);
    g_out.age_ms = kStaleMs - 1;
    CHECK(Now(kSrcBoth, seen).open);
    g_out.age_ms = kStaleMs;
    g = Now(kSrcBoth, seen);
    CHECK(Closed(g) && g.reason == 0 && !seen.seen);
}

static void ControlMasks() {  // #183: only bit 0 takes the pad from the player; no list of reasons
    const auto off = [](uint32_t mask, bool readable = true) {
        MenuBlockSeen seen;
        Reset();
        g_in.ctlOk = readable;
        g_in.ctlMask = mask;
        for (int i = 0; i < 20; ++i) Step();
        const Gates g = Now(kSrcBoth, seen);
        CHECK(g.controlOff == g.open && g.open == g.live && g.live == g.overlay && !g.stick && !g.reason);
        return g.controlOff;
    };
    for (uint32_t m : {0x007u, 0x187u, 0x2905u, 0x1807u, 0x2907u, 0x3FD5u, 0x1AC7u}) CHECK(off(m));  // seen in logs: load, fade-out, SetControlOff
    CHECK(!off(7, false));
    for (uint32_t m = 0; m < 0x4000u; m += 2) if (off(m)) { CHECK(!"a mask without bit 0"); break; }  // fights, soul core form, ...
}

int main() {
    ControlMasks();
    Replay();
    Absent();
    printf("%s %d game gate checks\n", g_fail ? "FAIL" : "PASS", g_n);
    return g_fail ? 1 : 0;
}
