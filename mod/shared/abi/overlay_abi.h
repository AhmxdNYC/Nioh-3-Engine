// overlay_abi.h - Overlay service v1 (tools plan 3.3 "Overlay", batch D). C and C++. No code that runs.
// Menu & Overlay (Mods\Tools\Menu) draws into the game's frames through the Present tool and publishes this table as "overlay". Any mod
// draws through it.
// Absent table (the tool is missing, off or older) = no overlay: a user falls back to its own window or hides its drawing; nothing breaks.
// Every call is any-thread and non-blocking. Returns 1 = accepted (the overlay may still not be drawing: layer_live tells).
//
// Layer ids (fixed, one owner each): 0 Style Meter meter, 1 Style Meter result card, 2 Beyond Infinity trainer, 3 Ki Pulse trainer,
// 4 Boss Rush HUD (drawn by card()), 5 the mod menu's own picture (the menu only, layer_set refuses it),
// 6 Attack Names (an overlay before v5 refuses it: use your own window), 7 Combo Trials (v6, the same), 8 Roguelike (v8, the same), 9 Enemy AI's screen-edge pulse (v9, the same), 10 the Roguelike's moves (v10, the same). A new user asks for a new id in this list (append; the overlay grows its layer table).
#ifndef N3_OVERLAY_ABI_H
#define N3_OVERLAY_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_OVERLAY_SVC "overlay"
#define N3_OVERLAY_VERSION 11  // v11: layer 11; v10: layer 10; v9: layer 9; v8: layer 8; v7: panel_at; v2: notice_show, notice_done; v3: tip_allowed; v4: ef_status; v5: layer 6; v6: layer 7
enum { N3OV_LAYER_SM_METER = 0, N3OV_LAYER_SM_CARD = 1, N3OV_LAYER_BIF = 2, N3OV_LAYER_KIPULSE = 3, N3OV_LAYER_RUSH = 4, N3OV_LAYER_ATTACKS = 6, N3OV_LAYER_TRIALS = 7, N3OV_LAYER_ROGUE = 8, N3OV_LAYER_ENEMYAI = 9, N3OV_LAYER_ROGUE_MOVES = 10, N3OV_LAYER_WEAPONS = 11 };
enum { N3OV_PANEL_INPUTS = 8, N3OV_PANEL_PAD = 9, N3OV_PANEL_ROGUE = 10 };  // numbers of panel_at, not layers: 8 and 9 were taken there before layer 8 came
// panel_at also knows the mod menu itself, while it is open. Not one of the numbers counted through until -1: a mod asks for it to keep its own overlay
// readable beside its settings page. An older overlay answers -1.
enum { N3OV_PANEL_MENU = 100 };
enum { N3OV_CAP_LAYERS = 1u, N3OV_CAP_FADE = 2u, N3OV_CAP_NOTE = 4u, N3OV_CAP_LOADSCREEN = 8u, N3OV_CAP_CARD = 16u };

struct N3RushHud;   // shared/rush_hud_abi.h (its own size + version)
struct N3EfStatus;  // efstatus_abi.h (its own size + version)

typedef struct N3OverlayApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3OverlayApi, N3_OVERLAY_VERSION)
    uint32_t caps;    // N3OV_CAP_*
    uint32_t reserved;
    // Image layer: x, y top-left in the game window's client pixels, refW x refH that client size; px premultiplied BGRA rows stride
    // bytes apart (copied), or NULL to keep the last image and only move it / change alpha (0..1) / keep it alive. A layer not set for
    // 1 s is hidden.
    int (*layer_set)(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha);
    void (*layer_hide)(int id);
    int (*layer_live)(void);  // 1 while the overlay draws into the game's frames (else use your own window)
    // Full-screen black fade: on 1 ramps to black over ms, 0 back to clear (from the current alpha).
    int (*fade)(int on, int ms);
    int (*fade_alpha)(void);  // 0..255 drawn last frame, -1 = not drawing yet
    // One line on the game view (no box), 8 s; NULL / "" clears it.
    int (*note)(const char* text);
    // Training's entry tip on the loading cover (1 on / 0 off).
    int (*entry_tip)(int on);
    // Full-screen loading screen until on = 0; title / stage NULL = keep.
    int (*load_screen)(int on, const char* title, const char* stage);
    // Boss Rush run HUD / end card (layer 4). NULL or mode HIDE hides it; refresh at least every N3RUSHHUD_STALE_MS.
    int (*card)(const struct N3RushHud* hud);
    // A short message on the game view, like note() but with its own color (COLORREF 0x00BBGGRR) and time (ms, 500..15000).
    int (*toast)(const char* text, uint32_t color, int ms);
    // v2. The one-time notice box: up to 4 lines (first orange, second white, rest grey, copied) for `seconds`, shown once the startup
    // popup is gone. notice_show: 1 = accepted, 0 = another notice is waiting or on screen (wait for notice_done, then ask again).
    // notice_done: 1 = the newest notice was on screen for its full time or was dismissed. NULL = this publisher has no notice box
    // (check N3_SVC_HAS and the pointers).
    int (*notice_show)(const char* const* lines, int n, float seconds);
    int (*notice_done)(void);
    // v3 (check N3_SVC_HAS and the pointer). 1 while a loading cover with an entry tip (entry_tip above, or a cover lease) is up and
    // fresh: the load's "press a button" prompt under it may be answered. Never waits. The Trips tool asks at each prompt check.
    int (*tip_allowed)(void);
    // v4 (check N3_SVC_HAS and the pointer). Engine Fix hands over what the startup popup and the menu's corner say about it. The table is
    // kept, not copied: it stays valid for the session. NULL takes it back. 1 = accepted. Never handed over = nothing is said about it.
    int (*ef_status)(const struct N3EfStatus* st);
    // v7 (check N3_SVC_HAS and the pointer). What is on the game picture now, so a panel can choose a free place: i = 0..7 the layers by id,
    // N3OV_PANEL_INPUTS the Input Display, N3OV_PANEL_PAD the controller display, N3OV_PANEL_ROGUE (v8) layer 8. r = x, y, w, h and the size of the picture they are measured in.
    // 1 = it is there, 0 = not now, -1 = there is no panel i.
    int (*panel_at)(int i, int r[6]);
    // ---- append below, bump N3_OVERLAY_VERSION ----
} N3OverlayApi;
N3_SVC_ASSERT_HDR(N3OverlayApi);

#endif
