// ef_svc.h - the overlay and menu-state calls any mod makes into EngineFix, bound through its tool services first (C and C++).
// EngineFix publishes "overlay" (shared/abi/overlay_abi.h) and "menustate" (shared/abi/menustate_abi.h) through Core v4
// (tools plan 3.3, batch D). N3Ef() returns one table of function pointers: each comes from those services when Core v4 has them,
// else from EngineFix's old Nioh3EngineFix_* export of the same function (an older EngineFix / Core; removing that fallback later is a
// deletion here). A NULL entry = EngineFix absent or too old: the caller keeps its own fallback, as before.
// Cheap: a filled table is returned as is; an incomplete one is looked up again at most once a second (EngineFix / Core may load
// after the caller; at most 2 minutes). Pointers are written whole (x64), so any thread may call. Nothing here hooks or runs at load.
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
    int from_services;  // 1 = the overlay / menustate services filled it (else the exports)
} N3EfFns;

N3EF_FN FARPROC N3EfExport(const char* name) {
    HMODULE ef = N3ModA("Nioh3EngineFix");
    if (!ef) ef = GetModuleHandleA("Nioh3EngineFix.dll");
    return ef ? GetProcAddress(ef, name) : NULL;
}
N3EF_FN int N3EfComplete(const N3EfFns* f) {
    return f->game_menu_gate && f->overlay_hide && f->menu_open && f->menu_close && f->mask_buttons && f->layer_set && f->layer_hide &&
           f->layer_live && f->fade && f->fade_alpha && f->note && f->entry_tip && f->load_screen;
}
// Fill f from the services (each table only when present), then fill what is still NULL from the exports.
N3EF_FN void N3EfFill(N3EfFns* f, const N3OverlayApi* ov, const N3MenuStateApi* ms) {
    if (ms) {
        f->game_menu_gate = ms->game_menu_gate; f->overlay_hide = ms->overlay_hide; f->menu_open = ms->menu_open;
        f->menu_close = ms->menu_close; f->mask_buttons = ms->mask_buttons;
    }
    if (ov) {
        f->layer_set = ov->layer_set; f->layer_hide = ov->layer_hide; f->layer_live = ov->layer_live; f->fade = ov->fade;
        f->fade_alpha = ov->fade_alpha; f->note = ov->note; f->entry_tip = ov->entry_tip; f->load_screen = ov->load_screen;
    }
    f->from_services = ov && ms;
    if (!f->game_menu_gate) f->game_menu_gate = (int (*)(void))(void*)N3EfExport("Nioh3EngineFix_GameMenuGate");
    if (!f->overlay_hide) f->overlay_hide = (int (*)(void))(void*)N3EfExport("Nioh3EngineFix_OverlayHide");
    if (!f->menu_open) f->menu_open = (int (*)(void))(void*)N3EfExport("Nioh3EngineFix_MenuOpen");
    if (!f->menu_close) f->menu_close = (int (*)(const char*))(void*)N3EfExport("Nioh3EngineFix_MenuClose");
    if (!f->mask_buttons) f->mask_buttons = (int (*)(int, int))(void*)N3EfExport("Nioh3EngineFix_MaskGameButtons");
    if (!f->layer_set) f->layer_set = (int (*)(int, int, int, int, int, int, int, const void*, int, float))(void*)N3EfExport("Nioh3EngineFix_LayerSet");
    if (!f->layer_hide) f->layer_hide = (void (*)(int))(void*)N3EfExport("Nioh3EngineFix_LayerHide");
    if (!f->layer_live) f->layer_live = (int (*)(void))(void*)N3EfExport("Nioh3EngineFix_LayerLive");
    if (!f->fade) f->fade = (int (*)(int, int))(void*)N3EfExport("Nioh3EngineFix_Fade");
    if (!f->fade_alpha) f->fade_alpha = (int (*)(void))(void*)N3EfExport("Nioh3EngineFix_FadeAlpha");
    if (!f->note) f->note = (int (*)(const char*))(void*)N3EfExport("Nioh3EngineFix_Note");
    if (!f->entry_tip) f->entry_tip = (int (*)(int))(void*)N3EfExport("Nioh3EngineFix_EntryTip");
    if (!f->load_screen) f->load_screen = (int (*)(int, const char*, const char*))(void*)N3EfExport("Nioh3EngineFix_LoadScreen");
}

N3EF_FN const N3EfFns* N3Ef(void) {
    static N3EfFns fns;
    static volatile LONG done;
    static ULONGLONG at;
    static int tries;
    if (!done) {
        const ULONGLONG now = GetTickCount64();
        if (!at || now - at >= 1000) {
            const N3OverlayApi* ov = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, N3_OVERLAY_VERSION, NULL);
            const N3MenuStateApi* ms = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 1, NULL);  // v1 fields only here
            at = now;
            N3EfFill(&fns, ov, ms);
            // final: the services, or the exports with no v4 Core, or 2 minutes of an EngineFix that never published (it gives up then too)
            if (fns.from_services || (N3EfComplete(&fns) && (!N3ToolCore() || ++tries >= 120))) InterlockedExchange(&done, 1);
        }
    }
    return &fns;
}
#endif
