// menustate_abi.h - Menu State service v1 (tools plan 3.3 "Menu State", batch D). C and C++. No code that runs.
// EngineFix publishes it as "menustate": what the game's own menus and the mod menu are doing, and the pad mask lease. Readers
// fall back when it is absent (EngineFix off): no mod menu, game-menu state from their own static read (e.g. Jumpscare's B11 read).
// Any thread, non-blocking.
// native_modal is NOT part of v1: nothing in EngineFix reads the game's Yes/No box state today (the old Nioh3EngineFix_NativeModal
// lookup in Training never had a provider). Append it here, with its byte-pattern read, when one exists.
#ifndef N3_MENUSTATE_ABI_H
#define N3_MENUSTATE_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_MENUSTATE_SVC "menustate"
#define N3_MENUSTATE_VERSION 2  // v2: take_action (2.0.28 layers audit)
enum { N3MS_GATE_GAME_MENU = 1, N3MS_GATE_MOD_MENU = 2 };
enum { N3MS_CAP_TAKE_ACTION = 1u };  // caps: take_action is there (check N3_SVC_HAS too)

typedef struct N3MenuStateApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION)
    uint32_t caps;    // N3MS_CAP_*
    uint32_t reserved;
    int (*game_menu_gate)(void);  // N3MS_GATE_GAME_MENU: a game menu / time stop holds the pad (debounced); N3MS_GATE_MOD_MENU: mod menu open
    int (*overlay_hide)(void);    // 1 while mod overlays should hide for an open game menu ([Menu] HideOverlaysInGameMenus)
    int (*menu_open)(void);       // 1 while the mod menu is open
    int (*menu_close)(const char* why);  // ask the mod menu to close (runs on the next Present); returns 1 if it was open
    int (*mask_buttons)(int mask, int ms);  // hide these XInput buttons from the GAME (not from mod menus) for ms; ms 0 ends it
    // The page and row of the mod-menu action accepted last (Boss Match / Fight now rows, human #121835), taken once: 1 = filled and
    // cleared, 0 = none, or older than 3 s. page / row get "" on 0. Training logs it on Fight now (2.0.28: was Nioh3Training_SetMenuAction).
    int (*take_action)(char* page, int pageCap, char* row, int rowCap);
    // ---- append below, bump N3_MENUSTATE_VERSION ----
} N3MenuStateApi;
N3_SVC_ASSERT_HDR(N3MenuStateApi);

#endif
