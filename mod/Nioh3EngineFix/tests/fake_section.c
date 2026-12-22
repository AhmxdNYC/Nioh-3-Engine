/* fake_section.c - stand-in performance DLL for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Its Nioh3Mod_Init
   publishes "section.EngineFix.Game.FramePacing" (shared/abi/sections_abi.h): two rows and one status line the test finds in place
   on Optimizations > Game, presses by key, and sees disappear when the owner is off (audit #1). Not FramePacing's real section. */
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/sections_abi.h"
static char g_anchor[48] = "General.FullRate120";
static int g_on = 0, g_level = 2, g_hideFirst = 0, g_full = 0;
static int Count(uint32_t* n) { *n = g_hideFirst ? 3u : 4u; return N3SEC_OK; }
static int Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    uint32_t k;
    if (bytes < sizeof(N3SectionRow)) return N3SEC_BAD_ARG;
    k = 11u + i + (g_hideFirst ? 1u : 0u);
    memset(o, 0, sizeof *o);
    o->key = k;
    snprintf(o->header, sizeof o->header, "%s", "Fake pacing");
    if (k == 11u) { snprintf(o->label, sizeof o->label, "Fake switch"); snprintf(o->value, sizeof o->value, "%s", g_on ? "ON" : "OFF"); o->flags = N3SEC_ROW_RESET; }
    else if (k == 12u) { snprintf(o->label, sizeof o->label, "Fake level"); snprintf(o->value, sizeof o->value, "< %d >", g_level); o->flags = N3SEC_ROW_STEPPER | N3SEC_ROW_RESET; }
    else if (k == 13u) { snprintf(o->label, sizeof o->label, "Fake status"); snprintf(o->value, sizeof o->value, "idle"); o->flags = N3SEC_ROW_INFO; }
    else {  /* anchored: stands in for EngineFix's [General] FullRate120 catalog row, in its place (the test owns that key) */
        o->header[0] = 0;
        snprintf(o->label, sizeof o->label, "Fake full rate");
        snprintf(o->value, sizeof o->value, "%s", g_full ? "ON" : "OFF");
        o->flags = N3SEC_ROW_RESET;
        if (bytes >= sizeof(N3SectionRow)) snprintf(o->anchor, sizeof o->anchor, "%s", g_anchor);
    }
    snprintf(o->what, sizeof o->what, "Fake help for %s.", o->label);
    snprintf(o->effect, sizeof o->effect, "Saved in Nioh3FramePacing.ini.");
    return N3SEC_OK;
}
static int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    if (key == 11u && dir == N3SEC_DIR_RESET) g_on = 0;
    else if (key == 11u && !g_hideFirst) g_on = !g_on;
    else if (key == 12u && dir == N3SEC_DIR_RESET) g_level = 2;
    else if (key == 12u) g_level += dir < 0 ? -1 : dir > 0 ? 1 : 0;
    else if (key == 14u) g_full = dir == N3SEC_DIR_RESET ? 0 : !g_full;
    else return N3SEC_NO_ROW;
    snprintf(note, cap, "fake note %u", key);
    return N3SEC_OK;
}
static int Reset(char* note, uint32_t cap) { g_on = 0; g_level = 2; g_full = 0; snprintf(note, cap, "reset"); return N3SEC_OK; }
static const N3SectionProvider kSec = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "FramePacing", "EngineFix.Game", 0, 0,
                                       Count, Row, Change, Reset};
__declspec(dllexport) void FakeSectionAnchor(const char* a) { snprintf(g_anchor, sizeof g_anchor, "%s", a); }
__declspec(dllexport) void FakeSectionHideFirst(int h) { g_hideFirst = h; }
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("section.EngineFix.Game.FramePacing", N3_SECTIONS_VERSION, &kSec, (uint32_t)sizeof kSec, "FramePacing");
}
