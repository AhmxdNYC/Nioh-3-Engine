// menustate_abi.h - Menu State service v1 (tools plan 3.3 "Menu State", batch D). C and C++. No code that runs.
// Menu & Overlay (Mods\Tools\Menu) publishes it as "menustate": what the game's own menus and the mod menu are doing, and the pad mask lease. Readers
// fall back when it is absent (tool missing or off): no mod menu, game-menu state from their own static read (e.g. Jumpscare's B11 read).
// Any thread, non-blocking.
// native_modal is NOT part of v1: nothing in the menu reads the game's Yes/No box state today (the old Nioh3EngineFix_NativeModal
// lookup in Training never had a provider). Append it here, with its byte-pattern read, when one exists.
#ifndef N3_MENUSTATE_ABI_H
#define N3_MENUSTATE_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_MENUSTATE_SVC "menustate"
#define N3_MENUSTATE_VERSION 8  // v2: take_action (2.0.28 layers audit); v3: last_right_stick; v4: the test-tool part (remote_get .. virtual_input); v5: swallow_message .. input_tail; v6: mask_buttons_as; v7: open_page; v8: button_style
// A service without functions, published with menustate. Its Core reference opens the write functions of v4 (svc_acquire): a test tool, never shipped, holds it,
// and Engine Fix does for the length of one write of LiveCtl ([Debug] LiveCtl = 1, a file a tester writes). While nobody does,
// remote_set and virtual_input change nothing and answer N3MS_REFUSED, and what was set through them has no effect.
#define N3_MENUSTATE_WRITE "menustate.write"
#define N3MS_REFUSED (-10)
enum { N3MS_GATE_GAME_MENU = 1, N3MS_GATE_MOD_MENU = 2 };
enum { N3MS_CAP_TAKE_ACTION = 1u, N3MS_CAP_REMOTE = 2u };  // caps: take_action is there (check N3_SVC_HAS too)

typedef struct N3MenuStateApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION)
    uint32_t caps;    // N3MS_CAP_*
    uint32_t reserved;
    int (*game_menu_gate)(void);  // N3MS_GATE_GAME_MENU: a game menu / time stop holds the pad (debounced); N3MS_GATE_MOD_MENU: mod menu open
    int (*overlay_hide)(void);    // 1 while the overlays of the mod that calls should hide: a game menu is open ([Menu] HideOverlaysInGameMenus) or the
                                  // mod menu is ([Menu] HideOverlaysInModMenu) on a page that is not this mod's. Call it from the mod's own DLL
    int (*menu_open)(void);       // 1 while the mod menu is open
    int (*menu_close)(const char* why);  // ask the mod menu to close (runs on the next Present); returns 1 if it was open
    int (*mask_buttons)(int mask, int ms);  // hide these XInput buttons from the GAME (not from mod menus) for ms; ms 0 ends it
    // The page and row of the mod-menu action accepted last (Boss Match / Fight now rows, human #121835), taken once: 1 = filled and
    // cleared, 0 = none, or older than 3 s. page / row get "" on 0. Training logs it on Fight now (2.0.28: was Nioh3Training_SetMenuAction).
    int (*take_action)(char* page, int pageCap, char* row, int rowCap);
    // v3. The right stick as the game's last pad read saw it (raw, -32768..32767) and when that was (GetTickCount64 ms, 0 = never).
    // Called every frame from the frame-generation thread: plain atomic loads only, no lock, no memory, no log. NULL = this publisher
    // does not give it (check N3_SVC_HAS and the pointer).
    void (*last_right_stick)(int* rx, int* ry, uint64_t* at_ms);
    // v4, for test tools. A mod menu item by its key ("GF", "FPS", "HideHudIds"): read it, or set it as a menu press does. Runs on the
    // next Present and waits up to timeout_ms; >= 0 = done, reply = one line; < 0 = not done, reply says why. text: HideHudIds only.
    int (*remote_get)(const char* key, char* reply, uint32_t cap, uint32_t timeout_ms);
    int (*remote_set)(const char* key, int value, const char* text, char* reply, uint32_t cap, uint32_t timeout_ms);
    int (*repeat_gate)(void);  // bit 0 hold-repeat in a game menu, bit 1 the game took control, bit 2 left stick centred for the game
    // Scripted input: keys() sees each 256-byte keyboard read of the game first (non-zero = the game gets a good read);
    // is_virtual() says if the last read of dev 0 (pad slot idx) / 1 (keyboard) carried scripted input. NULLs end it. 1 = set.
    int (*virtual_input)(int (*keys)(uint8_t* keys, int read_ok), int (*is_virtual)(int dev, uint32_t idx));
    // v5: what the menu's own input hooks know, for modules that hook the game elsewhere. Any thread, never blocks, no log line.
    // A window message (const MSG*) the game is about to get, asked by whoever hooks its message pump: 1 = the menu takes it, the game
    // must not see it. The menu remembers it as input, so ask once per message, on the thread that got it.
    // No caller today: the menu hooks the message pump itself.
    int (*swallow_message)(const void* msg);
    int (*report_held)(void);           // 1 = game time is stopped by the menu, or the Report box is open: keep "the last seconds" as they are
    uint64_t (*report_anchor_ms)(void);  // ms since the time a report is about ended (game time last ran); 0 = it runs until now. No reader today: the Report box sends it itself
    int (*tip_skip_allowed)(void);      // 1 = the "press a button" page after a load may be confirmed for the player: a mod's cover is on it
    // The newest real key / button release (mod menu closed): 1 = age_ms since it, held_ms how long it was down; 0 = none yet.
    int (*last_release)(int64_t* age_ms, int64_t* held_ms);
    int (*any_down)(void);              // 1 while a pad button, a gameplay key or a mouse button the menu can see is down
    // The newest max_n input edges and menu choices as comma-separated JSON objects, oldest first. Returns the bytes written, *n = how
    // many there were (at most max_n; n may be NULL).
    int (*input_tail)(char* dst, int cap, int max_n, int* n);
    // v6: mask_buttons with a lease of its own for `who` (a fixed name, e.g. the mod's): callers do not end each other's, and the game
    // misses all leased buttons together. mask_buttons stays one lease that all its callers share. A button that is down when its lease
    // ends stays hidden until it is let go. 1 = hidden, 0 = not (menu off, no name, or 8 names in use already). Any thread.
    int (*mask_buttons_as)(const char* who, int mask, int ms);
    // v7: open the mod menu on a mod's own page (svc = its page service, e.g. "page.X") because something in the game asked for it: that page is
    // then the whole menu, Back closes it. 1 = it opens with the next frame; 0 = it cannot (menu off, page absent, its mod off, menu open already). Any thread.
    int (*open_page)(const char* svc);
    // v8: which button icons the menu shows: 0 Xbox, 1 PlayStation, 2 Nintendo (common/pad_family.h: the connected controller, or the player's
    // [Menu] ButtonStyle). Any thread, one plain read.
    int (*button_style)(void);
    // ---- append below, bump N3_MENUSTATE_VERSION ----
} N3MenuStateApi;
N3_SVC_ASSERT_HDR(N3MenuStateApi);

#endif
