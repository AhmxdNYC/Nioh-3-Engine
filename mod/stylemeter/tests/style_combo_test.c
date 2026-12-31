// style_combo_test.c - the Style Meter's combos read through Core services (style_meter/style_combo.h, common/soul_form_tick.h):
// Boss Rush (a run, One boss) and Soul Cores missing, publishing later, a table of another version / size, and no Core at all.
#include <stdio.h>
#include <string.h>
#include "../../style_meter/style_combo.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// a fake Core v4 with Core's own svc_get rule: the published table when its version is new enough
static const N3BossRushSvc* g_br;
static const N3SoulCoresSvc* g_sc;
static const N3MatchSvc* g_ma;
static int g_gets;
// Core's switches: Soul Cores and Boss Rush
static volatile long g_swSc = 1, g_swBr = 1;
static const volatile long* Flag(const char* a, const char* b) {
    if (strcmp(a, "StyleMeter")) return 0;
    return !strcmp(b, "SoulCores") ? &g_swSc : !strcmp(b, "BossRush") ? &g_swBr : 0;
}
static const N3CombosApi g_combos = {N3_SVC_HDR(N3CombosApi, N3_COMBOS_VERSION), 0, 0, Flag, 0, 0, 0};
static int g_withCombos;
static const void* Get(const char* name, uint32_t min, uint32_t* size) {
    const N3SvcHeader* h = !strcmp(name, "bossrush") ? (const N3SvcHeader*)g_br : !strcmp(name, "soulcores") ? (const N3SvcHeader*)g_sc : !strcmp(name, "match") ? (const N3SvcHeader*)g_ma : g_withCombos && !strcmp(name, "combos") ? &g_combos.hdr : 0;
    ++g_gets;
    if (!h || h->version < min) return 0;
    if (size) *size = h->size;
    return h;
}
static int32_t g_hold;
static int32_t Hold(void) { return g_hold; }
static uint32_t g_tick;
static uint32_t Tick(void) { return g_tick; }

static int32_t g_in, g_phase;
static int32_t In(void) { return g_in; }
static int32_t Phase(void) { return g_phase; }

int main(void) {
    int in = 9, phase = 9;
    static const N3MatchSvc ma = {N3_SVC_HDR(N3MatchSvc, N3_MATCH_SVC_VERSION), In, Phase, 0};
    Nioh3CoreApi core;
    static const N3BossRushSvc br = {N3_SVC_HDR(N3BossRushSvc, N3_BOSSRUSH_SVC_VERSION), Hold};
    static const N3SoulCoresSvc sc = {N3_SVC_HDR(N3SoulCoresSvc, N3_SOULCORES_SVC_VERSION), Tick, 0, 0, 0};
    static const N3SoulCoresSvc old = {{(uint32_t)sizeof(N3SoulCoresSvc), 0}, Tick, 0, 0, 0};
    memset(&core, 0, sizeof core); core.version = 4; core.size = sizeof core; core.svc_get = Get;
    g_hold = 1; g_tick = 777;
    // no Core, or one older than v4: no combo, no crash
    CHECK(SmRushHoldAt(NULL, 1000) == 0 && N3SoulFormTick(NULL, 1000) == 0);
    core.version = 3; CHECK(SmRushHoldAt(&core, 2000) == 0 && N3SoulFormTick(&core, 2000) == 0); core.version = 4;
    // both mods off or not installed: 0, and Core is asked at most once a second
    g_gets = 0;
    CHECK(SmRankCardAt(&core, 2500) == 1);  // a Core without the switches: on
    g_gets = 0; g_withCombos = 1;
    CHECK(SmRushHoldAt(&core, 3000) == 0 && N3SoulFormTick(&core, 3000) == 0 && g_gets == 2);
    CHECK(SmRushHoldAt(&core, 3999) == 0 && N3SoulFormTick(&core, 3999) == 0 && g_gets == 2);
    // a table older than what we need counts as missing
    g_sc = &old; CHECK(N3SoulFormTick(&core, 4000) == 0);
    // they load after us: found on the next look, one independent of the other
    g_br = &br; CHECK(SmRushHoldAt(&core, 5000) == 1 && N3SoulFormTick(&core, 5000) == 0);
    g_sc = &sc; CHECK(N3SoulFormTick(&core, 6000) == 777);
    // bound for the session: live values, no more lookups
    g_gets = 0; g_hold = 0; g_tick = 888;
    CHECK(SmRushHoldAt(&core, 6001) == 0 && N3SoulFormTick(&core, 6001) == 888 && g_gets == 0);
    // One boss: no Core, missing, loading later, then live; missing = no result card (0) and no match
    CHECK(SmMatchAt(NULL, 7000, &in, &phase) == 0 && in == 0 && phase == N3MATCH_IDLE);
    in = phase = 9; CHECK(SmMatchAt(&core, 8000, &in, &phase) == 0 && in == 0 && phase == N3MATCH_IDLE);
    g_ma = &ma; g_in = 1; g_phase = N3MATCH_RUNNING; CHECK(SmMatchAt(&core, 8500, &in, &phase) == 0);
    CHECK(SmMatchAt(&core, 9000, &in, &phase) == 1 && in == 1 && phase == N3MATCH_RUNNING);
    g_in = 0; g_phase = N3MATCH_ENDED; CHECK(SmMatchAt(&core, 9001, &in, &phase) == 1 && in == 0 && phase == N3MATCH_ENDED);
    // switched off by the player: at once, and only the bonus. The cards still wait for Boss Rush and the match is still read
    CHECK(SmRankCardAt(&core, 9100) == 1);
    g_swSc = g_swBr = 0; g_hold = 1;
    CHECK(N3SoulFormTick(&core, 9101) == 0 && SmRankCardAt(&core, 9101) == 0 && SmRushHoldAt(&core, 9101) == 1 && SmMatchAt(&core, 9101, &in, &phase) == 1);
    g_swSc = g_swBr = 1;
    CHECK(N3SoulFormTick(&core, 9102) == 888 && SmRankCardAt(&core, 9102) == 1);
    // a run without a service of its own holds by calling: until 1.5 s after the last call, or released at once
    CHECK(!SmRunHoldAt(100)); SmRunHoldSet(10000, 1);
    CHECK(SmRunHoldAt(10000) && SmRunHoldAt(11499) && !SmRunHoldAt(11500));
    SmRunHoldSet(11000, 1); CHECK(SmRunHoldAt(12000)); SmRunHoldSet(12000, 0); CHECK(!SmRunHoldAt(12000));
    printf(g_fail ? "style_combo_test: %d FAILED\n" : "style_combo_test: ok\n", g_fail);
    return g_fail != 0;
}
