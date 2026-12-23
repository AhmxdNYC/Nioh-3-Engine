// ap_fx_game.h - Arts Proficiency ki colour and the effect log that finds its effects, game side (math: ap_fx_calc.h).
// The game sets up every new effect in 4CB2D4(record): for each particle group it stores D14A0 at group+0x180 and the record at +0x188.
// D14A0(group, particle) then runs for each particle and frame and writes the effect's fade (and a flat colour, when the record has one).
// We hook 4CB2D4 only. For an effect whose id is ours, D14A0 at group+0x180 is replaced by ApFxPaint, which runs D14A0 and tints the
// particle. Every other effect keeps D14A0, so the cost is one id check per started effect, and a few multiplications per particle of ours.
// Record: +0x08 owner object, +0x60 effect id, +0x64 handle, +0x88 / +0x8C fade ranges (4CB2D4 does nothing while both are 0).
// The hook is written the first time the colour or the log is on; until then the game's code is untouched. All places by pattern (Grva).
// Settings [KiColor] in the mod's own ini: On, Preset, Hue, Saturation, Brightness; Log (0: the effect log), FxIds (more ids to colour).
// Needs Log, B, Grva / GrFn / Rd64, HookChainIf, PlayerChar, MtModOn, ApCodeOk (ap_tracker.h), g_ap_ini (ap_panel_game.h).
#ifndef N3_AP_FX_GAME_H
#define N3_AP_FX_GAME_H
#include "ap_fx_calc.h"
// The effects of Arts Proficiency. 10560 = the burst when the gauge fills: the gauge setter 601FC8 plays it (event 1C73) as the gauge
// reaches its maximum; in the game it started with each of 16 fills and never else. What shows while AP runs is not known yet.
static const uint32_t k_apfx_known[] = {10560};
enum { APFX_MAX_IDS = 32, APFX_RING = 1024, APFX_TYPES = 22 };
typedef struct {
    volatile LONG seq;  // n + 1 of the start it holds, written last
    DWORD t; uint32_t id, handle, types, from; uint64_t owner, ownerVt; float fade[2], flat[4]; uint16_t groups, hooked;
} ApFxStart;
static ApFxStart g_fx_ring[APFX_RING];
static volatile LONG g_fx_head;
static LONG g_fx_read;
static volatile LONG g_fx_color, g_fx_log, g_fx_painted;   // colour word (ap_fx_calc.h), log switch, 1 = a particle got our colour, 2 = said
static uint32_t g_fx_ids[APFX_MAX_IDS]; static volatile LONG g_fx_nids;
static int g_fx_state;                                       // 0 not tried, 1 hooked, 2 not possible on this game version
static void (*g_fx_setup)(uint8_t* rec);                     // 4CB2D4
static void (*g_fx_fade)(uint8_t* group, uint8_t* particle); // D14A0
static const uint8_t* g_fx_types;                            // 3BE3CD8: per particle type (0x170 apart) the function that gives its colour
static int g_fx_gauge;                                       // the AP gauge in [player+0x3A0] (now, max), 0 = not found
static ApFxStats g_fx_stats;

static void ApFxPaint(uint8_t* group, uint8_t* particle) {
    g_fx_fade(group, particle);
    const uint32_t c = (uint32_t)g_fx_color;
    if (!c || !particle || !MtModOn()) return;
    const uint32_t type = *(const uint32_t*)(group + 4);
    if (type >= APFX_TYPES) return;
    uint8_t* (*const at)(uint8_t*, uint8_t*) = *(uint8_t* (*const*)(uint8_t*, uint8_t*))(g_fx_types + type * 0x170u);
    uint8_t* px = at ? at(group, particle) : 0;
    if (px) ApFxBytes(c, px);
    float* f[3];
    for (int i = 0; i < 3; ++i) { const int32_t o = *(const int32_t*)(group + 0xB0 + 4 * i); f[i] = o > 0 ? (float*)(particle + o) : 0; }
    ApFxFloats(c, f[0], f[1], f[2]);
    if (!g_fx_painted && (px || f[0] || f[1] || f[2])) InterlockedCompareExchange(&g_fx_painted, 1, 0);
}
static uint8_t* ApFxRel(uint8_t* base, uint32_t i) { uint8_t* s = base + *(const int32_t*)base + 4u * i; return s + *(const int32_t*)s; }
static int ApFxIsList(const uint8_t* g) { const int32_t t = *(const int32_t*)(g + 4); return t == 3 || t == 8; }
static void ApFxGroups(uint8_t* list, int paint, int depth, ApFxStart* e) {  // the walk of 4C9DE8
    const uint32_t n = *(const uint32_t*)(list + 0x220);
    for (uint32_t i = 0; i < n && i < 256; ++i) {
        uint8_t* g = ApFxRel(list + 0x230, i);
        const uint32_t type = *(const uint32_t*)(g + 4);
        ++e->groups; if (type < 32) e->types |= 1u << type;
        if (*(void**)(g + 0x180) == (void*)g_fx_fade || *(void**)(g + 0x180) == (void*)ApFxPaint) {
            ++e->hooked;
            if (paint) *(void* volatile*)(g + 0x180) = (void*)ApFxPaint;
        }
        if (depth < 8 && ApFxIsList(g)) ApFxGroups(g, paint, depth + 1, e);
    }
}
static void ApFxWalk(const uint8_t* rec, int paint, ApFxStart* e) {  // the walk of 4CB2D4
    const uint8_t* p = *(uint8_t* const*)rec; if (!p || !(p = *(uint8_t* const*)(p + 0x28)) || !(p = *(uint8_t* const*)(p + 0xA0))) return;
    const uint32_t parts = *(const uint32_t*)(p + 0xC8);
    for (uint32_t i = 0; i < parts && i < 64; ++i) {
        uint8_t* const* items = *(uint8_t** const*)(p + 0x148 + 0xF0u * i); const uint32_t n = *(const uint32_t*)(p + 0x150 + 0xF0u * i);
        for (uint32_t j = 0; j < n && j < 256; ++j) {
            if (*(const int32_t*)(items[j] + 0x80) != 1) continue;
            uint8_t* set = *(uint8_t**)(items[j] + 0x90); const uint32_t m = *(const uint32_t*)(set + 0x10);
            for (uint32_t k = 0; k < m && k < 256; ++k) { uint8_t* g = ApFxRel(set + 0x20, k); if (ApFxIsList(g)) ApFxGroups(g, paint, 0, e); }
        }
    }
}
static void ApFxSetup(uint8_t* rec) {  // any game thread
    const uint32_t from = (uint32_t)((uintptr_t)__builtin_return_address(0) - B);
    g_fx_setup(rec);
    if (!rec) return;
    __try {
        const uint32_t id = *(const uint32_t*)(rec + 0x60);
        const int ours = ApFxHas(g_fx_ids, (int)g_fx_nids, id), log = g_fx_log != 0;
        if (!ours && !log) return;
        ApFxStart e; memset(&e, 0, sizeof e);
        const int fades = *(const float*)(rec + 0x88) > 0.f || *(const float*)(rec + 0x8C) > 0.f;
        if (fades) ApFxWalk(rec, ours, &e);  // without a fade the game has not looked at the groups either
        if (!log) return;
        e.t = GetTickCount(); e.id = id; e.handle = *(const uint32_t*)(rec + 0x64); e.from = from; e.owner = *(const uint64_t*)(rec + 8);
        if (e.owner) Rd64((uintptr_t)e.owner, &e.ownerVt);
        memcpy(e.fade, rec + 0x88, 8); memcpy(e.flat, rec + 0x1F0, 16);
        const LONG n = InterlockedIncrement(&g_fx_head) - 1; ApFxStart* s = &g_fx_ring[(uint32_t)n % APFX_RING];
        InterlockedExchange(&s->seq, 0);
        memcpy((uint8_t*)s + sizeof s->seq, (const uint8_t*)&e + sizeof e.seq, sizeof e - sizeof e.seq);
        InterlockedExchange(&s->seq, n + 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void ApFxHook(void) {  // game thread, once
    static const uint8_t setup[21] = {0x48, 0x89, 0x4C, 0x24, 0x08, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x28};
    static const uint8_t fade[3] = {0x48, 0x85, 0xC9};
    const uint32_t rSetup = Grva(0x4CB2D4), rFade = Grva(0xD14A0), rTypes = Grva(0x3BE3CD8);
    int chained = 0, rc = 0;
    g_fx_state = 2;
    if (!rSetup || !rFade || !rTypes || memcmp((const void*)(B + rFade), fade, sizeof fade)) {
        Log("ARTS PROFICIENCY KI COLOUR: not found on this game version (effect setup %X, particle fade %X, particle types %X): colour and effect log stay off",
            rSetup, rFade, rTypes);
        return;
    }
    g_fx_fade = (void (*)(uint8_t*, uint8_t*))(B + rFade); g_fx_types = (const uint8_t*)(B + rTypes);
    if (!HookChainIf((void**)&g_fx_setup, 0x4CB2D4, setup, sizeof setup, 5, (void*)ApFxSetup, &chained, &rc)) {
        Log("ARTS PROFICIENCY KI COLOUR: the effect setup at %X has other code or could not be hooked (%d): colour and effect log stay off", rSetup, rc);
        return;
    }
    g_fx_state = 1;
    Log("ARTS PROFICIENCY KI COLOUR: ready (effect setup %X%s, particle fade %X, particle types %X)", rSetup, chained ? ", behind another mod's hook" : "", rFade, rTypes);
}
// --- effect log ---
static void ApFxSummary(const char* why) {
    int shown = 0;
    Log("AP EFFECT LOG: %s. Effects started while AP was on (on = starts with AP on, own = of those the player's, off = starts with AP off):", why);
    for (int pass = 0; pass < 2; ++pass)  // ids never seen with AP off first
        for (int i = 0; i < g_fx_stats.n && shown < 80; ++i) {
            const ApFxStat* s = &g_fx_stats.s[i];
            if (!s->on || (s->off != 0) != pass) continue;
            Log("AP EFFECT LOG:   id %u: on %u, own %u, off %u%s", s->id, s->on, s->mine, s->off, pass ? "" : "  <- only with AP on"); ++shown;
        }
    Log("AP EFFECT LOG: %d ids seen in all%s", g_fx_stats.n, g_fx_stats.lost ? " (the table is full)" : "");
}
static void ApFxGaugeFind(void) {  // the game's own "is the gauge full" test names the two fields
    static int done; if (done) return;
    done = 1;
    const uint32_t r = Grva(0x23AA5A1);
    if (r) {
        const uint8_t* p = (const uint8_t*)(B + r); int32_t a, b; memcpy(&a, p + 4, 4); memcpy(&b, p + 11, 4);
        if (p[0] == 0xF3 && p[8] == 0x0F && b == a + 4 && a > 0 && a < 0x10000) g_fx_gauge = a;
    }
    Log("AP EFFECT LOG: gauge %s (+%X)", g_fx_gauge ? "found" : "not found, not logged", g_fx_gauge);
}
static void ApFxLogTick(DWORD now) {
    static int ap = -1; static DWORD tAp, tGauge; static float last = -1.f;
    const uint64_t me = PlayerChar(); uint64_t obj = 0, st = 0; float g[2] = {0.f, 0.f};
    ApFxGaugeFind();
    if (me && ApCodeOk()) { __try { obj = ((uint64_t (*)(uint64_t, uint32_t))GrFn(0x357818))(me, 0x36D8); } __except (EXCEPTION_EXECUTE_HANDLER) { obj = 0; } }
    if (me && g_fx_gauge && Rd64((uintptr_t)me + 0x3A0, &st) && st) { __try { memcpy(g, (const void*)(uintptr_t)(st + (uint64_t)g_fx_gauge), 8); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    const int on = obj != 0, was = ap;
    // The starts first, with the state before this frame's change: a start in the change frame says so by its time.
    for (int i = 0; i < 128 && g_fx_read != g_fx_head; ++i) {
        if (g_fx_head - g_fx_read > APFX_RING) { Log("AP EFFECT LOG: %ld starts not logged (too many at once)", g_fx_head - g_fx_read - APFX_RING); g_fx_read = g_fx_head - APFX_RING; }
        const ApFxStart* s = &g_fx_ring[(uint32_t)g_fx_read % APFX_RING];
        if (s->seq != g_fx_read + 1) break;  // still being written
        const ApFxStart e = *s; ++g_fx_read;
        const int mine = me && e.owner == me, isAp = on || was > 0;
        if (!ApFxCount(&g_fx_stats, e.id, isAp, mine)) continue;
        Log("AP EFFECT LOG: t %lu id %u handle %u AP %s owner %s (%llX, type %llX) from %X fade %.1f/%.1f colour %.0f/%.0f/%.0f/%.0f groups %u of %u types %X", e.t, e.id, e.handle,
            on != was && was >= 0 ? "changing" : on ? "on" : "off", mine ? "player" : e.owner ? "other" : "none", (unsigned long long)e.owner,
            e.ownerVt > B ? (unsigned long long)(e.ownerVt - B) : 0ull, e.from, e.fade[0], e.fade[1], e.flat[0], e.flat[1], e.flat[2], e.flat[3], e.hooked, e.groups, e.types);
    }
    if (on != was) {
        Log("AP EFFECT LOG: t %lu AP %s after %lu ms, gauge %.1f of %.1f", now, on ? "ON" : "OFF", was < 0 ? 0ul : now - tAp, g[0], g[1]);
        if (was == 1) ApFxSummary("AP ended");
        ap = on; tAp = now;
    }
    if (now - tGauge >= 2000) { tGauge = now; if (g[0] != last) { last = g[0]; Log("AP EFFECT LOG: t %lu gauge %.1f of %.1f, AP %s", now, g[0], g[1], on ? "on" : "off"); } }
}
// --- settings ---
static void ApFxLoad(void) {
    static int first = 1; char b[256];
    const char* f = g_ap_ini;
    const int on = GetPrivateProfileIntA("KiColor", "On", 0, f) != 0, log = GetPrivateProfileIntA("KiColor", "Log", 0, f) != 0;
    const uint32_t shade = ApFxChoice(1, GetPrivateProfileIntA("KiColor", "Preset", 0, f), GetPrivateProfileIntA("KiColor", "Hue", 200, f),
                                      GetPrivateProfileIntA("KiColor", "Saturation", 80, f), GetPrivateProfileIntA("KiColor", "Brightness", 100, f));
    GetPrivateProfileStringA("KiColor", "FxIds", "", b, sizeof b, f);
    uint32_t ids[APFX_MAX_IDS]; int n = 0;
    for (int i = 0; i < (int)(sizeof k_apfx_known / sizeof k_apfx_known[0]); ++i) if (k_apfx_known[i] && n < APFX_MAX_IDS) ids[n++] = k_apfx_known[i];
    n += ApFxIds(b, ids + n, APFX_MAX_IDS - n);
    if (n != (int)g_fx_nids || memcmp(ids, g_fx_ids, sizeof ids[0] * (size_t)n)) { InterlockedExchange(&g_fx_nids, 0); memcpy(g_fx_ids, ids, sizeof ids[0] * (size_t)n); InterlockedExchange(&g_fx_nids, n); }
    if ((on || log) && !g_fx_state) ApFxHook();
    const uint32_t c = on && n && g_fx_state == 1 ? shade : 0;
    static int wasOn = -1, wasLog; static uint32_t wasShade;
    if (on != wasOn || (on && shade != wasShade))
        Log("ARTS PROFICIENCY KI COLOUR: %s", !on ? "off (the game's own colour)" : !n ? "on, but the effects of Arts Proficiency are not known yet: the game's own colour stays" : c ? "on" : "on, but not possible on this game version");
    if (log != wasLog) { if (!log && wasLog) ApFxSummary("log turned off"); else if (log) Log("AP EFFECT LOG: %s", g_fx_state == 1 ? "on" : "not possible on this game version"); }
    if (!first && shade != wasShade) ApFxPreviewShow(shade);
    first = 0; wasOn = on; wasLog = log; wasShade = shade;
    InterlockedExchange(&g_fx_color, (LONG)c); InterlockedExchange(&g_fx_log, log && g_fx_state == 1);
}
static void ApFxTick(DWORD now) {  // game thread, every frame while the mod is on
    static DWORD t; static FILETIME seen; static int read;
    if (g_ap_ini[0] && (!read || now - t >= 250)) {  // the menu writes the ini: read it when the file changed
        WIN32_FILE_ATTRIBUTE_DATA a; FILETIME w = {0, 0};
        t = now; if (GetFileAttributesExA(g_ap_ini, GetFileExInfoStandard, &a)) w = a.ftLastWriteTime;
        if (!read || memcmp(&w, &seen, sizeof w)) { read = 1; seen = w; ApFxLoad(); }
    }
    if (g_fx_log) ApFxLogTick(now);
    if (g_fx_painted == 1) { g_fx_painted = 2; Log("ARTS PROFICIENCY KI COLOUR: first Arts Proficiency effect with our colour"); }
}
#endif
