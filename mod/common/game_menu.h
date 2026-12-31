// game_menu.h - "is a game menu open / is the game paused or loading" for any mod (C and C++), from the hidden GameState tool
// (service "gamestate", shared/abi/gamestate_abi.h). Declare Uses=GameState. Engine Fix is not asked.
// What is NOT here: "is OUR mod menu open", closing it, hiding buttons, and the player's "hide overlays in game menus" switch. Those
// belong to whoever draws the mod menu (service "menustate"); a caller hands that service's function in where both are needed.
// Answers: 1 = yes, 0 = no, -1 = UNKNOWN (tool missing, not on this game version, or no sample yet). Unknown is never "closed": the
// caller decides, and logs *why once (N3GameMenu hands the text out a single time).
// One state per translation unit. Any thread; nothing blocks. The first call holds the service for the session, which makes the tool
// sample once per game frame, so a mod that asks only now and then (a button press) calls
// N3GameStateStart in its Init.
#ifndef N3_GAME_MENU_H
#define N3_GAME_MENU_H
#include <windows.h>
#include <stdint.h>
#include "tool_bind.h"
#include "../shared/abi/gamestate_abi.h"

#ifdef __cplusplus
#define N3GM_FN static inline
#else
#define N3GM_FN static __attribute__((unused))
#endif

#define N3GM_MISSING "the GameState tool is missing (Mods\\Tools\\GameState)"
#define N3GM_MISSING_MS 10000u    // the tool loads before the mods; still absent after this = missing
#define N3GM_NO_SAMPLE_MS 60000u  // found, but never a sample and no game tick to wait for (the title screen has none yet: that is no fault)

typedef struct N3Gm {
    const N3GameStateApi* volatile api;
    volatile LONG held, told;
    ULONGLONG first, tried;
    int tick;  // Core's tick_state(): -1 = there is no game tick on this game version, so no sample will come
} N3Gm;

// The state of any bit of mask in s. have = what get() returned.
N3GM_FN int N3GmOf(const N3GameState* s, int have, uint32_t mask) {
    if (!have) return -1;
    if (s->on & mask) return 1;
    return (s->known & mask) == mask ? 0 : -1;
}
// The capabilities the bits of mask come from.
N3GM_FN uint32_t N3GmCaps(uint32_t mask) {
    return ((mask & (N3GS_PAUSED | N3GS_LOADING)) ? N3GS_CAP_FLAGS : 0u) | ((mask & (N3GS_MENU | N3GS_MENU_NOW)) ? N3GS_CAP_MENU : 0u) |
           ((mask & (N3GS_CONTROL_OFF | N3GS_CONTROL_NOW)) ? N3GS_CAP_CONTROL : 0u) | ((mask & N3GS_STICK_SCREEN) ? N3GS_CAP_BLOCKS : 0u);
}
// Why the answer is unknown, once it will not get better by itself; NULL = just starting.
N3GM_FN const char* N3GmWhy(const N3Gm* m, int have, uint32_t mask, ULONGLONG now) {
    const ULONGLONG d = now - m->first;
    uint32_t caps;
    if (!m->api) return d >= N3GM_MISSING_MS ? N3GM_MISSING : NULL;
    caps = m->api->caps();
    if (!(caps & N3GS_CAP_SEARCHED)) return NULL;
    if (N3GmCaps(mask) & ~caps) return "the GameState tool does not find every menu signal on this game version";
    return !have && m->tick < 0 && d >= N3GM_NO_SAMPLE_MS ? "the GameState tool takes no samples (Core did not find the game's tick on this game version)" : NULL;
}
// m->api set or NULL: the answer, and *why once.
N3GM_FN int N3GmRead(N3Gm* m, uint32_t mask, ULONGLONG now, const char** why) {
    N3GameState s;
    int have = 0, r = -1;
    if (why) *why = NULL;
    if (!m->first) m->first = now ? now : 1;
    if (m->api) {
        memset(&s, 0, sizeof s);
        s.size = sizeof s;
        have = m->api->get(&s);
        r = N3GmOf(&s, have, mask);
    }
    if (r < 0 && why && !m->told) {
        const char* w = N3GmWhy(m, have, mask, now);
        if (w && !InterlockedExchange(&m->told, 1)) *why = w;
    }
    return r;
}

static N3Gm g_n3gm;
// The table, or NULL. Looked up at most once a second until it is there; holds the service from then on.
N3GM_FN const N3GameStateApi* N3GameStateGet(const char* user) {
    if (!g_n3gm.api) {
        const ULONGLONG now = GetTickCount64();
        if (!g_n3gm.first) g_n3gm.first = now ? now : 1;
        if (!g_n3gm.tried || now - g_n3gm.tried >= 1000) {
            const N3GameStateApi* t = (const N3GameStateApi*)N3ToolGet(N3_GAMESTATE_SVC, 1, NULL);
            g_n3gm.tried = now ? now : 1;
            if (t && !InterlockedExchange(&g_n3gm.held, 1)) N3ToolAcquire(N3_GAMESTATE_SVC, user, NULL);
            if (t) g_n3gm.api = t;
        }
    }
    return g_n3gm.api;
}
// From Nioh3Mod_Init: holds the service. Returns N3GM_MISSING when it is absent (tools load before mods), to be logged now; the
// later calls do not say it again.
N3GM_FN const char* N3GameStateStart(const char* user) {
    if (N3GameStateGet(user)) return NULL;
    return InterlockedExchange(&g_n3gm.told, 1) ? NULL : N3GM_MISSING;
}
// mask = N3GS_GATE_PAD (a menu or a time stop holds the pad), N3GS_GATE_OVERLAY (overlays hide), or single N3GS_* bits.
N3GM_FN int N3GameMenu(const char* user, uint32_t mask, const char** why) {
    const Nioh3CoreApi* core = N3ToolCore();
    N3GameStateGet(user);
    if (!g_n3gm.told && core && core->tick_state) g_n3gm.tick = core->tick_state();
    return N3GmRead(&g_n3gm, mask, GetTickCount64(), why);
}

// 1 = hide our own overlay because a game menu or the mod menu is open. overlayHide = the mod menu's rule when there is one (it knows the
// player's switches and which page is open: tools/menu/menu/overlay_rule.h); without a mod menu the tool answers and the switch counts as on, its default.
// Unknown = stay visible (as before without Engine Fix): an overlay that never shows is worse than one over a menu.
N3GM_FN int N3OverlayHideNow(const char* user, int (*overlayHide)(void), const char** why) {
    if (why) *why = NULL;
    if (overlayHide) return overlayHide();
    return N3GameMenu(user, N3GS_GATE_OVERLAY, why) > 0;
}

// "Is any menu up right now" for a mod that must not act over one. live = menu_now() (-1 = no answer: own = the mod's own copy of the
// getters, 0 without one), gate = N3GameMenu(N3GS_GATE_PAD), modMenu = the mod menu is open. An unknown gate does not count as open:
// the caller reads the game's pause flags itself.
N3GM_FN int N3MenuUp(int live, int own, int gate, int modMenu) {
    return (live >= 0 ? live != 0 : own != 0) || gate > 0 || modMenu != 0;
}

// Why the game stands still: N3GS_REASON_*. live = stop_flags() at this moment, or -1: loading is read live, because the sample is
// one game frame old and a long frame is often the first one of a load.
N3GM_FN int N3GmReason(const N3GameState* s, int have, int live) {
    if (live >= 0 && (live & N3GS_STOP_LOADING)) return N3GS_REASON_LOADING;
    if (!have) return N3GS_REASON_UNKNOWN;
    if (s->reason != N3GS_REASON_LOADING || live < 0) return s->reason;
    return (s->on & N3GS_MENU) ? N3GS_REASON_MENU : (s->on & N3GS_PAUSED) ? N3GS_REASON_PAUSED
         : (s->known & N3GS_MENU) ? N3GS_REASON_NONE : N3GS_REASON_UNKNOWN;
}
#endif
