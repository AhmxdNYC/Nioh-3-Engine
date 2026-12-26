// ef_svc.h - the overlay and menu-state calls any mod makes, bound through Core's tool services only (C and C++).
// Menu & Overlay publishes "overlay" (shared/abi/overlay_abi.h) and "menustate" (shared/abi/menustate_abi.h) through Core v4 from its
// Nioh3Mod_Init, so both are there before the loader starts the next mod. N3Ef() returns one table of function pointers taken from
// those services. Nothing here knows or looks up its DLL (rule 13; tools/fastrel/tests/test_links.py): a NULL entry = nobody
// publishes that service (the tool is missing or off, or a Core older than v4) and the caller keeps its own fallback.
// Cheap: a filled table is returned as is; an incomplete one is looked up again at most once a second (the publisher may load after
// the caller, e.g. for a tool). Pointers are written whole (x64), so any thread may call. Nothing here hooks or runs at load.
#ifndef N3_EF_SVC_H
#define N3_EF_SVC_H
#include <windows.h>
#include <stdint.h>
#include "tool_bind.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/menustate_abi.h"

#ifdef __cplusplus
#define N3EF_FN static inline
#else
#define N3EF_FN static __attribute__((unused))
#endif

typedef struct N3EfFns {
    // menustate
    int (*game_menu_gate)(void);
    int (*overlay_hide)(void);
    int (*menu_open)(void);
    int (*menu_close)(const char* why);
    int (*mask_buttons)(int mask, int ms);
    // overlay
    int (*layer_set)(int id, int x, int y, int w, int h, int refW, int refH, const void* px, int stride, float alpha);
    void (*layer_hide)(int id);
    int (*layer_live)(void);
    int (*fade)(int on, int ms);
    int (*fade_alpha)(void);
    int (*note)(const char* text);
    int (*entry_tip)(int on);
    int (*load_screen)(int on, const char* title, const char* stage);
    int (*panel_at)(int i, int r[6]);  // overlay v7; NULL = an older one
    int from_services;  // 1 = both services were there and filled it
} N3EfFns;

// Fill f from the services, each table only when present (the entries of an absent one stay as they are: NULL in a fresh table).
N3EF_FN void N3EfFill(N3EfFns* f, const N3OverlayApi* ov, const N3MenuStateApi* ms) {
    if (ms) {
        f->game_menu_gate = ms->game_menu_gate; f->overlay_hide = ms->overlay_hide; f->menu_open = ms->menu_open;
        f->menu_close = ms->menu_close; f->mask_buttons = ms->mask_buttons;
    }
    if (ov) {
        f->layer_set = ov->layer_set; f->layer_hide = ov->layer_hide; f->layer_live = ov->layer_live; f->fade = ov->fade;
        f->panel_at = N3_SVC_HAS(ov, N3OverlayApi, panel_at) ? ov->panel_at : NULL;
        f->fade_alpha = ov->fade_alpha; f->note = ov->note; f->entry_tip = ov->entry_tip; f->load_screen = ov->load_screen;
    }
    f->from_services = ov && ms;
}

N3EF_FN const N3EfFns* N3Ef(void) {
    static N3EfFns fns;
    static volatile LONG done;
    static ULONGLONG at;
    if (!done) {
        const ULONGLONG now = GetTickCount64();
        if (!at || now - at >= 1000) {
            const N3OverlayApi* ov = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, NULL);        // v1 fields only here
            const N3MenuStateApi* ms = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 1, NULL);  // v1 fields only here
            at = now;
            N3EfFill(&fns, ov, ms);
            if (fns.from_services) InterlockedExchange(&done, 1);  // final
        }
    }
    return &fns;
}
// 1 = the calling mod's overlay hides now, over a game menu or the mod menu (the menu's one rule, overlay_hide). No menu mod = 0.
N3EF_FN int N3OverlayHidden(void) {
    const N3EfFns* f = N3Ef();
    return f->overlay_hide ? f->overlay_hide() : 0;
}
#endif
