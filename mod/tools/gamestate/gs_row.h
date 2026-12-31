// gs_row.h - the tool's one setting as a row on the menu's pages (page section, shared/abi/sections_abi.h): "Pause hint flags" stands
// where it always was and says it is edited in the ini. Its texts equal mod/settings/catalog.json (checked by mod/settings/test_catalog.py).
#pragma once
#include <stdio.h>
#include <string.h>
#include "../../shared/abi/sections_abi.h"

#define GS_ROW_SVC "section.EngineFix.Game.GameState"
#define GS_ROW_LABEL "Pause hint flags"
#define GS_ROW_HELP "Free-form path/list/text: edit this key in the ini."
static char g_gsRowValue[64] = "58B 58C";  // written in Init, before the section is published

static int GsRowCount(uint32_t* rows) {
    if (!rows) return N3SEC_BAD_ARG;
    *rows = 1;
    return N3SEC_OK;
}
static int GsRowRow(uint32_t index, N3SectionRow* out, uint32_t bytes) {
    N3SectionRowV3 r;
    if (!out || bytes < N3SECTIONS_ROW_V1_SIZE) return N3SEC_BAD_ARG;
    if (index) return N3SEC_NO_ROW;
    memset(&r, 0, sizeof r);
    r.v2.key = 1;
    r.v2.value_color = 0x007A848Au;  // the menu's grey for a value it cannot change
    snprintf(r.v2.label, sizeof r.v2.label, "%s", GS_ROW_LABEL);
    snprintf(r.v2.value, sizeof r.v2.value, "%.48s  (ini only)", g_gsRowValue[0] ? g_gsRowValue : "(empty)");
    snprintf(r.v2.what, sizeof r.v2.what, "[Menu] PauseHintFlags: %s", GS_ROW_HELP);
    snprintf(r.v2.effect, sizeof r.v2.effect, "Edit in Nioh 3 Mod Forge or INI file.");
    snprintf(r.v2.anchor, sizeof r.v2.anchor, "Menu.PauseHintFlags");
    r.kind = N3SEC_KIND_MANUAL;
    r.choice = -1;
    snprintf(r.raw, sizeof r.raw, "%s", g_gsRowValue);
    memcpy(out, &r, bytes < sizeof r ? bytes : sizeof r);
    return N3SEC_OK;
}
static int GsRowChange(uint32_t key, int32_t dir, char* note, uint32_t cap) {  // edited in the ini only: a press changes nothing
    (void)dir;
    if (note && cap) note[0] = 0;
    return key == 1 ? N3SEC_OK : N3SEC_NO_ROW;
}
static const N3SectionProvider g_gsRow = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "GameState", "EngineFix.Game", N3SEC_CAP_STAYS, 0,
                                          GsRowCount, GsRowRow, GsRowChange, NULL, NULL, NULL, NULL, NULL, NULL, NULL, "Game state"};
