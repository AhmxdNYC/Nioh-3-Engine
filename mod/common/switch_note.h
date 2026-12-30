// switch_note.h - what a shortcut that switches a whole feature says on screen: "Name: Enabled" / "Name: Disabled" and, when something
// follows only later, a second line. The mod menu's corner note draws it (service "overlay", toast), so it also shows while the mod
// overlays are hidden. C and C++. Pure part: N3SwitchText.
#ifndef N3_SWITCH_NOTE_H
#define N3_SWITCH_NOTE_H
#include <stdio.h>
#define N3SW_ON_COLOR 0x0078D878u   // COLORREF 0x00BBGGRR: green
#define N3SW_OFF_COLOR 0x0060A8FFu  // orange
#define N3SW_MS 2800
static inline void N3SwitchText(char* out, size_t cap, const char* name, int on, const char* second) {
    snprintf(out, cap, "%s: %s%s%s", name, on ? "Enabled" : "Disabled", second && second[0] ? "\n" : "", second ? second : "");
}
#ifndef N3_SWITCH_NOTE_TEXT_ONLY
#include "tool_bind.h"
#include "../shared/abi/overlay_abi.h"
#include "../shared/abi/menustate_abi.h"
// 1 = shown. 0 = the mod menu tool is missing or off
static inline int N3SwitchNote(const char* name, int on, const char* second) {
    char m[160];
    const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, "Nioh3Menu");
    N3SwitchText(m, sizeof m, name, on, second);
    return o && o->toast ? o->toast(m, on ? N3SW_ON_COLOR : N3SW_OFF_COLOR, second && second[0] ? N3SW_MS + 700 : N3SW_MS) : 0;
}
// 1 while the mod menu is open: somebody chooses a key or types there
static inline int N3SwitchBusy(void) {
    const N3MenuStateApi* m = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 1, "Nioh3Menu");
    return m && m->menu_open && m->menu_open() != 0;
}
#endif
#endif
