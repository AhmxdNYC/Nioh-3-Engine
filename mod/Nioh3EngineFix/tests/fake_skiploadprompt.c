/* fake_skiploadprompt.c - stand-in Nioh3SkipLoadPrompt.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py): its three rows, switches a
   press flips. The real rows, their texts and their ini are that mod's own (mod/skiploadprompt/tests). */
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/sections_abi.h"
#define N 3
static int g_on[N];
static const char* const kLabel[N] = {"Skip load tip screen", "Skip start logos", "Shorter defeat screen"};
static const char* const kAnchor[N] = {"General.AutoContinueLoad", "General.SkipStartLogos", "General.ShortDeath"};
static int Count(uint32_t* n) { *n = N; return N3SEC_OK; }
static int Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    N3SectionRowV3* w = (N3SectionRowV3*)o;
    if (i >= N || bytes < sizeof *w) return N3SEC_BAD_ARG;
    memset(w, 0, sizeof *w);
    o->key = i + 1;
    o->flags = N3SEC_ROW_RESET;
    snprintf(o->label, sizeof o->label, "%s", kLabel[i]);
    snprintf(o->value, sizeof o->value, "%s", g_on[i] ? "ON" : "OFF");
    snprintf(o->anchor, sizeof o->anchor, "%s", kAnchor[i]);
    w->kind = N3SEC_KIND_SWITCH;
    snprintf(w->raw, sizeof w->raw, "%d", g_on[i]);
    return N3SEC_OK;
}
static int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) { (void)note; (void)cap; if (!key || key > N) return N3SEC_NO_ROW; g_on[key - 1] = dir == N3SEC_DIR_RESET ? 0 : !g_on[key - 1]; return N3SEC_OK; }
static const N3SectionProvider kSec = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "SkipLoadPrompt", "EngineFix.Game", 0, 0,
                                       Count, Row, Change, NULL};
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("section.EngineFix.Game.SkipLoadPrompt", N3_SECTIONS_VERSION, &kSec, (uint32_t)sizeof kSec, "SkipLoadPrompt");
}
