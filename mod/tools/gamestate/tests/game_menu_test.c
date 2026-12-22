// game_menu_test.c - common/game_menu.h, what the mods read. (1) The same samples through Engine Fix's detection (old path: its
// "menustate" answers) and through the tool's rules plus the readers (new path) give the same answers. (2) The tool missing, still
// searching, not on this game version, or without samples: unknown, said once, never "closed".
#include <stdio.h>
#include <stdlib.h>
#include "../../../common/game_menu.h"
#include "../../../shared/abi/menustate_abi.h"
#include "../gamestate_calc.h"
#include "old_pausedetect.h"

static int pass, fail;
#define CHECK(c) do { if (c) ++pass; else { ++fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- the tool, driven by the test ----
static uint32_t g_capsNow;
static N3GameState g_state;
static int g_have, g_live, g_getter;
static uint32_t Caps(void) { return g_capsNow; }
static int32_t Get(N3GameState* o) { const uint32_t n = o->size; *o = g_state; o->size = n; return g_have; }
static int32_t Flags(void) { return g_live; }
static int32_t MenuNow(void) { return g_getter; }
static int32_t Sample(void) { return 0; }
static uint32_t Mask(uint32_t m) { return m; }
static const N3GameStateApi kTool = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION), Caps, Get, Flags, MenuNow, Sample, Mask};
#define ALL_CAPS (N3GS_CAP_SEARCHED | N3GS_CAP_FLAGS | N3GS_CAP_MENU | N3GS_CAP_CONTROL | N3GS_CAP_BLOCKS)

// ---- Engine Fix's service on the old detection (menu.cpp: GameMenuRepeatGate bit 0, OverlaysHiddenForGameMenu, GamePauseReason) ----
static Old g_old;
static int g_modMenu, g_hideCfg;
static int OldGate(void) { return (g_old.gameMenuOpen ? N3MS_GATE_GAME_MENU : 0) | (g_modMenu ? N3MS_GATE_MOD_MENU : 0); }
static int OldHide(void) { return g_hideCfg && g_old.ovMenuGate && !g_modMenu; }

static uint32_t Rnd(uint32_t* s) { *s = *s * 1664525u + 1013904223u; return *s >> 8; }

static void Replay(void) {
    long bad[5] = {0}, open = 0, hidden = 0, loads = 0, paused = 0;
    g_capsNow = ALL_CAPS;
    for (uint32_t ses = 0; ses < 40; ++ses) {
        uint32_t r = 991 + ses * 7919;
        GsMem m = {0};
        N3Gm gm = {0};
        GsIn in = {1, 0, 1, 1, 0, 1, 0, 0, 0};
        uint64_t t = 1000 + Rnd(&r) % 100000;
        memset(&g_old, 0, sizeof g_old);
        g_have = 1;
        gm.api = &kTool;
        for (int i = 0; i < 20000; ++i) {
            t += Rnd(&r) % 97 == 0 ? Rnd(&r) % 600 : Rnd(&r) % 34;
            if (Rnd(&r) % 12) in.frame++;
            if (Rnd(&r) % 25 == 0) in.flags = Rnd(&r) % 3 ? (uint8_t)((Rnd(&r) % 4) << 3) : (uint8_t)(Rnd(&r) & 0x3F);
            if (Rnd(&r) % 20 == 0) in.menuNow = !in.menuNow;
            if (Rnd(&r) % 20 == 0) in.ctlMask = Rnd(&r) % 2 ? 0 : Rnd(&r) & 0x3FFF;
            if (Rnd(&r) % 200 == 0) in.flagsOk = !in.flagsOk;
            if (Rnd(&r) % 200 == 0) in.ctlOk = !in.ctlOk;
            if (Rnd(&r) % 60 == 0) g_modMenu = !g_modMenu;
            if (Rnd(&r) % 500 == 0) g_hideCfg = !g_hideCfg;
            OldStep(&g_old, in.flagsOk, in.flags, in.frame, in.menuOk, in.menuNow, in.ctlOk, in.ctlMask, N3GS_STOP_PAUSED, t);
            GsStep(&m, &in, N3GS_STOP_PAUSED, t, &g_state);
            g_state.samples = (uint32_t)i + 1;
            g_live = in.flagsOk ? in.flags : -1;
            g_getter = in.menuNow;
            const int gate = N3GmRead(&gm, N3GS_GATE_PAD, t, NULL);
            // Soul Cores: PickMenuGate
            bad[0] += (OldGate() & 3) != ((gate > 0 ? 1 : 0) | (OldGate() & N3MS_GATE_MOD_MENU));
            // Jumpscare: its own getters | game menu gate | mod menu
            bad[1] += (in.menuNow || (OldGate() & 3)) != N3MenuUp(g_getter, 0, gate, OldGate() & N3MS_GATE_MOD_MENU);
            // the overlays with a mod menu: its rule, the player's switch included
            bad[2] += OldHide() != N3OverlayHideNow("test", OldHide, NULL);
            // the overlays without one: what the mod menu would say with the switch on and no mod menu open
            bad[3] += !g_old.ovMenuGate != !(N3GmRead(&gm, N3GS_GATE_OVERLAY, t, NULL) > 0);
            // Diagnostics
            const int why = N3GmReason(&g_state, 1, g_live);
            bad[4] += g_old.reason != (why > 0 ? why : 0);
            open += g_old.gameMenuOpen; hidden += OldHide(); loads += g_old.reason == 3; paused += g_old.reason == 2;
        }
    }
    for (int i = 0; i < 5; ++i) CHECK(bad[i] == 0);
    CHECK(open > 1000 && hidden > 1000 && loads > 1000 && paused > 1000);  // every state was reached
}

int main(void) {
    const char* why = "x";
    Replay();
    {   // tool missing: unknown, silent while the game starts, said once
        N3Gm m = {0};
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 5000, &why) == -1 && !why);
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 5000 + N3GM_MISSING_MS - 1, &why) == -1 && !why);
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 5000 + N3GM_MISSING_MS, &why) == -1 && why && strstr(why, "missing"));
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 90000, &why) == -1 && !why);
        why = N3GameStateStart("test"); CHECK(why && strstr(why, "GameState")); CHECK(!N3GameStateStart("test"));
        CHECK(N3GameStateGet("test") == NULL && N3GameMenu("test", N3GS_GATE_PAD, &why) == -1);  // no Core in this process
        CHECK(N3OverlayHideNow("test", NULL, &why) == 0);  // no mod menu, no tool: the overlay stays
    }
    {   // searching, then found; a part missing on this version; no samples
        N3Gm m = {0};
        m.api = &kTool;
        g_have = 0; g_capsNow = 0;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 1000, &why) == -1 && !why);
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 200000, &why) == -1 && !why);  // still encrypted: not an error
        g_capsNow = ALL_CAPS;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 200016, &why) == -1 && !why);  // the title screen: the game has no tick there yet, however long
        m.tick = 1;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 900000, &why) == -1 && !why);
        m.tick = -1;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 900016, &why) == -1 && why && strstr(why, "no samples"));
        memset(&m, 0, sizeof m); m.api = &kTool;
        g_have = 1; memset(&g_state, 0, sizeof g_state);
        g_capsNow = ALL_CAPS & ~N3GS_CAP_CONTROL;
        g_state.known = N3GS_MENU | N3GS_PAUSED;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 1000, &why) == -1 && why && strstr(why, "this game version"));  // shrine: cannot tell
        g_state.on = N3GS_MENU;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 1016, &why) == 1 && !why);  // what is known still counts
        g_state.known |= N3GS_CONTROL_OFF; g_state.on = 0;
        CHECK(N3GmRead(&m, N3GS_GATE_PAD, 1032, &why) == 0);
    }
    {   // any menu: the live getters, the mod's own copy only while the tool has no answer, the debounced gate, the mod menu
        CHECK(!N3MenuUp(0, 1, 0, 0) && N3MenuUp(1, 0, 0, 0) && N3MenuUp(2, 0, 0, 0));
        CHECK(N3MenuUp(-1, 1, -1, 0) && !N3MenuUp(-1, 0, -1, 0));  // tool missing: as before without Engine Fix
        CHECK(N3MenuUp(0, 0, 1, 0) && N3MenuUp(0, 0, 0, 2) && !N3MenuUp(0, 0, 0, 0));
    }
    {   // why the game stands still: a load between two samples, and one that just ended
        N3GameState s = {0};
        s.known = N3GS_MENU | N3GS_PAUSED | N3GS_LOADING;
        CHECK(N3GmReason(&s, 1, 4) == N3GS_REASON_LOADING && N3GmReason(&s, 1, 0) == N3GS_REASON_NONE);
        s.reason = N3GS_REASON_LOADING; s.on = N3GS_LOADING | N3GS_MENU;
        CHECK(N3GmReason(&s, 1, 0) == N3GS_REASON_MENU && N3GmReason(&s, 1, -1) == N3GS_REASON_LOADING);
        CHECK(N3GmReason(&s, 0, -1) == N3GS_REASON_UNKNOWN && N3GmReason(&s, 0, 4) == N3GS_REASON_LOADING);
    }
    printf("game_menu_test: %d passed, %d failed\n", pass, fail);
    return fail != 0;
}
