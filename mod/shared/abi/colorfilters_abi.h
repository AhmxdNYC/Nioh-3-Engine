// colorfilters_abi.h - the Color Filters service (Nioh3ColorFilters.dll, mod/colorfilters; tools/README-tools.md). C and C++.
// Color Filters owns the color filter: its settings ([Look] in its own Nioh3ColorFilters.ini, moved once out of
// Nioh3EngineFix.ini), its page ("page.ColorFilters", Display Overlays > Color Filter / QoL & Visuals > Color Filter) and the grade
// math (common/colorgrade_calc.h). It publishes this table from Nioh3Mod_Init so whatever draws the grade (today Color Filters' own
// cf_look.cpp on the Pso tool) reads the saved look and every change through Core, never
// through an export or another mod's ini (audit crossmod #1 / #7; user rules 2, 12, 13).
//   current(out, live): the look to draw now, sanitized: the saved settings, or all 0 (Off) while Color Filters is off (Core flag 0).
//                       *live = [Look] Live (arm the hook at start even with the filter Off). Returns the generation: >= 1, bumped by
//                       every change (page, Mod Forge writing the ini, the mod turned on / off). Poll it (cheap, any thread).
//   active / sanitize / resolve: the preset table and slider math (common/colorgrade_calc.h).
// The drawer writes ctx key N3CTX_LOOK_ARMED = 1 when its hook is armed this session; the page then says "applies in about a second"
// instead of "after one game restart" (absent key = not armed).
// Types only, no code that runs. Fields are append-only (bump N3_COLORFILTERS_VERSION).
#ifndef N3_COLORFILTERS_ABI_H
#define N3_COLORFILTERS_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_COLORFILTERS_SVC "colorfilters"  // offered to others: the saved look, for any mod that draws the grade itself
#define N3_COLORFILTERS_VERSION 1
#define N3CTX_LOOK_ARMED "look.armed"

typedef struct N3CfSettings {
    int32_t filter;      // 0 Off, 1 Vivid, 2 Cinematic, 3 Warm, 4 Cold, 5 Custom
    int32_t saturation;  // -50..50
    int32_t contrast;    // -30..30
    int32_t brightness;  // -10..10
    int32_t warmth;      // -10..10
    int32_t sharpen;     // 0..100
} N3CfSettings;

typedef struct N3CfGrade {
    float sat;
    float contrast;
    float bright;
    float warm;
    float black;
    float shadow[3];
    float highlight[3];
} N3CfGrade;

typedef struct N3ColorFiltersApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3ColorFiltersApi, N3_COLORFILTERS_VERSION)
    int32_t filter_count;
    uint32_t reserved;
    const char* const* filter_names;  // filter_count names ("Off", "Vivid", ...)
    uint32_t (*current)(N3CfSettings* out, int32_t* live);
    int32_t (*active)(const N3CfSettings* s);
    void (*sanitize)(N3CfSettings* s);
    void (*resolve)(const N3CfSettings* s, N3CfGrade* out);
} N3ColorFiltersApi;
N3_SVC_ASSERT_HDR(N3ColorFiltersApi);

#endif
