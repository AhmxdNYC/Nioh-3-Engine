/* fake_skiploadprompt.c - stand-in Nioh3SkipLoadPrompt.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py): its one row, a
   switch a press flips. The real row, its texts and its ini are that mod's own (mod/skiploadprompt/tests). */
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/sections_abi.h"
static int g_on;
static int Count(uint32_t* n) { *n = 1; return N3SEC_OK; }
static int Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    N3SectionRowV3* w = (N3SectionRowV3*)o;
    if (i || bytes < sizeof *w) return N3SEC_BAD_ARG;
    memset(w, 0, sizeof *w);
    o->key = 1;
    o->flags = N3SEC_ROW_RESET;
    snprintf(o->label, sizeof o->label, "Skip load tip screen");
    snprintf(o->value, sizeof o->value, "%s", g_on ? "ON" : "OFF");
    snprintf(o->anchor, sizeof o->anchor, "General.AutoContinueLoad");
    w->kind = N3SEC_KIND_SWITCH;
    snprintf(w->raw, sizeof w->raw, "%d", g_on);
    return N3SEC_OK;
}
static int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) { (void)note; (void)cap; if (key != 1) return N3SEC_NO_ROW; g_on = dir == N3SEC_DIR_RESET ? 0 : !g_on; return N3SEC_OK; }
static const N3SectionProvider kSec = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "SkipLoadPrompt", "EngineFix.Game", 0, 0,
                                       Count, Row, Change, NULL};
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("section.EngineFix.Game.SkipLoadPrompt", N3_SECTIONS_VERSION, &kSec, (uint32_t)sizeof kSec, "SkipLoadPrompt");
}
