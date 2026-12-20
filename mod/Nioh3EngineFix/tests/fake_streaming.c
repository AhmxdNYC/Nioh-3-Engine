/* fake_streaming.c - stand-in Nioh3Streaming.dll for menu_tabbar_test.cpp (built by run_menu_tabbar_test.py). Publishes
   "section.EngineFix.Cpu.Streaming" with one row per anchor the test hands it (FakeStSetAnchors: every catalog row whose
   kConfigOwner is "Streaming"), so the test can check that each page composes exactly as before, row for row in place
   (audit #1). The real rows and texts are Nioh3Streaming.dll's own (mod/streaming; its tests check the texts). */
#include <stdio.h>
#include <string.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/sections_abi.h"
static char g_anchor[48][48];
static int g_n = 0;
static int Count(uint32_t* n) { *n = (uint32_t)g_n; return N3SEC_OK; }
static int Row(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    if (bytes < sizeof(N3SectionRow) || (int)i >= g_n) return N3SEC_BAD_ARG;
    memset(o, 0, sizeof *o);
    o->key = i + 1u;
    snprintf(o->label, sizeof o->label, "st %s", g_anchor[i]);
    snprintf(o->value, sizeof o->value, "v");
    o->flags = N3SEC_ROW_RESET;  /* like the real rows (common/catsec_calc.h): the page keeps its Reset row */
    snprintf(o->anchor, sizeof o->anchor, "%s", g_anchor[i]);
    return N3SEC_OK;
}
static int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) { (void)key; (void)dir; (void)note; (void)cap; return N3SEC_OK; }
static const N3SectionProvider kSec = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "Streaming", "EngineFix.Cpu", 0, 0,
                                       Count, Row, Change, NULL};
__declspec(dllexport) void FakeStSetAnchors(const char* const* a, int n) {
    int i;
    g_n = n > 48 ? 48 : n;
    for (i = 0; i < g_n; ++i) snprintf(g_anchor[i], sizeof g_anchor[i], "%s", a[i]);
}
__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* core) {
    if (!NIOH3_CORE_HAS_V4(core) || !core->svc_publish) return 0;
    return core->svc_publish("section.EngineFix.Cpu.Streaming", N3_SECTIONS_VERSION, &kSec, (uint32_t)sizeof kSec, "Streaming");
}
