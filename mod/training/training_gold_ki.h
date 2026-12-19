static __attribute__((noinline)) uint8_t KiStyleHook(uint64_t charParam) {
    if (charParam < 0x10000 || charParam >= 0x00007FFFFFFF0000ull) {
        if (InterlockedIncrement(&g_ki_bad) <= 5) Log("GOLDKI: #31 guard: bad charParam %p, native KiBarStyle skipped (style %d kept)", (void*)charParam, g_ki_last);
        return g_ki_last;
    }
    uint8_t s = g_ki_last; int ok = 0;
    __try { s = ((uint8_t (*)(uint64_t))(B + Grva(0x5D4434)))(charParam); ok = 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!ok) { if (InterlockedIncrement(&g_ki_bad) <= 5) Log("GOLDKI: #31 guard: KiBarStyle faulted on charParam %p (style %d kept)", (void*)charParam, g_ki_last); return g_ki_last; }
    g_ki_last = s;
    static int logged; if (!logged) { logged = 1; int v = -1; __try { v = charParam ? *(int32_t*)(charParam + 0x80) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) {} Log("GOLDKI: first boss Ki row: charParam+0x80 = %d, native style %d, GoldKiBar %d", v, s, g_cfg_goldki); }
    g_ki_seen = GetTickCount();  // the boss Ki row is being drawn: enables the vertex tint (GoldQuad)
    return s;
}
static int g_gk_site_ok, g_gk_quad_ok;  // HookGoldKi / HookGoldQuad went in (both needed to paint the boss Ki bar)
static int HookGoldKi(void) {  // 1 = the call site is hooked (Boss Rush Ki colours need it too)
    uint8_t* site = (uint8_t*)(B + Grva(0x1D220C1));
    if (site[0] != 0xE8 || (uintptr_t)(site + 5) + *(int32_t*)(site + 1) != B + Grva(0x5D4434)) { Log("GOLDKI: call site 1D220C1 is not 'call 5D4434', not hooked"); PSkip_Off("Training", "GOLDKI call site 1D220C1", "GoldKiBar");  /* #163749 */ return 0; }
    uint8_t* stub = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site + 0x70000000 && !stub; a += 0x10000) stub = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) { Log("GOLDKI: no near stub"); return 0; }
    stub[0] = 0x48; stub[1] = 0xB8; *(uint64_t*)(stub + 2) = (uint64_t)KiStyleHook; stub[10] = 0xFF; stub[11] = 0xE0;
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5)); DWORD old; VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    InterlockedExchange((volatile LONG*)(site + 1), rel); VirtualProtect(site, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("GOLDKI: boss Ki bar style hook at 1D220C1 on (GoldKiBar %d)", g_cfg_goldki);
    g_gk_site_ok = 1; return 1;
}
// ---- user #6781 gold Ki bar, real tint (round 3). The colour lives in the HUD layout's VertexColor FCurves (no static field), so it is overridden in the
// UI vertex buffer: hook UiQuadBuild 1CD690 at 1CD7CD (after every element wrote its vertices, before the alpha pass / unmap). GoldWalk replays the alpha
// pass's own walk (groups of [obj+100h] vtbl+18h/+8, nodes from [obj+28h]; node +10h element, +24h vertex count; element type vtbl+8 and widget 1CEA08
// vtbl+90h decide quad (0xB0 B = 4 x 0x2C vertices, RGBA at +24h) or skip count*0x2C) so it runs whether or not the alpha pass is on.
// #7234: NO gameplay change. The round-3 probe (b61d665) held the boss Ki at 40 % for 1.5 s to find the bar: the user saw the boss stamina drop, and the probe
// still picked the wrong quad (a transparent 0.9 px element, log 22:50:58) because its 256-slot table was full before the Ki fill was drawn. Now a PASSIVE
// learner (e22edb6 idea): the boss Ki only changes by itself (attacks, guard, hits, regen); every visible quad drawn while the boss Ki row is up goes into
// a 4096-slot hash table; a quad whose width / its max width follows the boss Ki ratio (|r - Ki| < 0.06, Ki < 0.95, Ki not close to the HP ratio) on
// 3 separate Ki changes is the Ki fill -> repainted GoldKiRGB every frame. The boss Ki value is only READ ([actor+0x3A0]+0xAC / +0xB0, notes/boss-ki-bar-re).
// GoldKiColors (exact RGBA) also tints; GoldKiDump = 1 logs 120 walked quads once; a 'GOLDKI diag' line every 5 s while learning.
static volatile float g_ki_ratio = -1.0f, g_hp_ratio = -1.0f;
static int g_cfg_goldki_dump = 0, g_goldki_dumped, g_cfg_goldki_learn = 1; static uint32_t g_goldki_cols[8]; static int g_goldki_ncols;
static uint8_t g_gold_r = 255, g_gold_g = 200, g_gold_b = 50;
#define GK_N 4096
static struct { uint64_t e; float maxW, lastKi; int score; } g_gk[GK_N]; static int g_ngk;
static uint64_t g_gold_el[8]; static volatile LONG g_ngold;
static volatile int g_gk_best; static volatile uint64_t g_gk_bestEl; static volatile LONG g_gk_walks;
static __attribute__((noinline)) void GoldKiRatios(void) {  // pump: READ-ONLY Ki / HP ratios of the summoned boss (the gauge actor)
    uint64_t a = (g_cfg_goldki && g_nsp > 0) ? (uint64_t)g_sp_actor[g_nsp - 1] : 0;
    if (!a) { g_ki_ratio = -1.0f; return; }
    __try {
        uint64_t st = *(uint64_t*)(a + 0x3A0); if (!st) { g_ki_ratio = -1.0f; return; }
        float cur = *(float*)(st + 0xAC), mx = *(float*)(st + 0xB0); uint64_t hm = *(uint64_t*)(st + 0x50), hc = *(uint64_t*)(st + 0x58);
        float r = mx > 0 ? (cur < 0 ? 0 : cur / mx) : -1.0f; if (r > 1.0f) r = 1.0f;
        g_ki_ratio = r; g_hp_ratio = hm ? (float)((double)hc / (double)hm) : -1.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_ki_ratio = -1.0f; }
    static DWORD tDiag; DWORD now = GetTickCount();
    if (g_cfg_goldki_learn && !g_ngold && now - g_ki_seen < 250 && now - tDiag >= 5000) {
        tDiag = now; Log("GOLDKI diag (learning, boss Ki read only): Ki %.2f HP %.2f, quads tracked %d, walks %ld, best score %d (%p), gold elements %ld", g_ki_ratio, g_hp_ratio, g_ngk, g_gk_walks, g_gk_best, (void*)g_gk_bestEl, g_ngold);
    }
}
// The boss Ki bar tint: every vertex of quad q takes colour (r, g, b) at the quad's own brightness (floor 110). Shared by the gold bar
// (GoldKiBar / the Ki-break gold) and the Boss Rush speed-event colours (rush_kicolor_calc.h).
static void KiTintPaint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) {
    for (int v = 0; v < 4; ++v) { uint8_t* c = q + v * 0x2C + 0x24; int l = c[0] > c[1] ? c[0] : c[1]; if (c[2] > l) l = c[2]; if (l < 110) l = 110; c[0] = (uint8_t)(r * l / 255); c[1] = (uint8_t)(g * l / 255); c[2] = (uint8_t)(b * l / 255); }
}
static void GoldPaint(uint8_t* q) { KiTintPaint(q, g_gold_r, g_gold_g, g_gold_b); }
// #7465 KiBreakNoFinisher gold: the boss Ki fill quad, identified by its geometry + atlas strip (live dump 23:30 log 'GOLDKI vtx', pc/jumpfix2 GoldKiTest=5
// screenshot captures/goldki/k5_crop.png: only the Ki bar gold, HP bar untouched). Boss-bar quads are local-space x -440.5..440.5, y -6..6 (881 x 12);
// the bar width does not follow Ki (the fill is shader/UV driven, why the width learner never matched). Ki fill = atlas v 0.688..0.746 (u 0..0.645);
// HP / frame / back quads use v 0.000, 0.062, 0.188, 0.500, 0.625 strips. Vertex = 11 floats: x y z u v ..., RGBA at +0x24.
// Live 01:49 (Yamagata, native Ki break): while Ki-broken the Ki fill is NOT the 0.688 strip: the broken (pink) fill and the in-break regen fill use other strips
// (dump: 0.375 and 0.438 appear only while broken). The Ki-fill strips are a list (strip start v, height ~0.058), run-time 'nofinstrips <v*1000> ...'.
// Live 02:00 strip colour test (nofintest 1, Yamagata): boss bar = two quad groups per frame. Ki row: frame (v 0.000, u 0.212..0.856), 0.500 (the pink
// Ki-broken flash layer), 0.438 (only while broken), 0.625, 0.375 (the Ki fill, blue in normal state). HP row: frame, 0.188, 0.062 (HP fill). While gold:
// Ki-row strips are tinted gold and the pink 0.500 flash layer is made transparent (pink x gold reads salmon, live 02:01), HP row untouched.
// User play 2026-10-16 15:41: no gold on a boss with Ki bar style 0 (log 'GOLDKI: first boss Ki row: charParam+0x80 = 1, native style 0'). The strips above
// were found on Yamagata = style 1 (charParam+0x80 = 0). Style-0 Ki row (pc/jumpfix2 dump 23:30 'GOLDKI vtx' k0..k3): frame 0.000, 0.500, 0.625, Ki fill
// 0.688 (gold-verified by GoldKiTest=5, captures/goldki/k5_crop.png, user #7394); style 1 never draws 0.688 (all nofindump lines), HP row neither. -> 0.688 added.
static float g_nf_strip[8] = {0.375f, 0.438f, 0.625f, 0.688f}; static int g_nf_nstrip = 4; static float g_nf_hide = 0.500f; static volatile LONG g_nf_dumpN; static int g_nf_test;
static int NfStrip(const uint8_t* q, float want) {  // boss-bar quad (12 units high) on the atlas strip starting at v = want
    const float* f = (const float*)q; float y0 = f[1], y1 = f[22 + 1], v0 = f[4], v2 = f[22 + 4];
    float h = y0 > y1 ? y0 - y1 : y1 - y0, dv = v2 - v0, w = f[11] - f[0]; if (w < 0) w = -w;
    // size test by SHAPE (881 x 12 = 73:1), not absolute pixels: with a non-default resolution / UI scale the walked vertices are not 12 units high (user play 15:41,
    // gold Ki bar never painted although the NOFIN gold state ran 4 s)
    int shape = (h > 10.0f && h < 14.0f) || (h > 1.0f && w > 100.0f && w / h > 55.0f && w / h < 95.0f);
    return shape && dv > 0.045f && dv < 0.070f && v0 > want - 0.010f && v0 < want + 0.010f;
}
static int NfIsKiFill(const uint8_t* q) { for (int i = 0; i < g_nf_nstrip; ++i) if (NfStrip(q, g_nf_strip[i])) return 1; return 0; }
// Live 02:09: the Ki-broken fill texture is pink, so pink x gold reads orange-red. g_nf_uv: sample the white HP-fill strip instead (v 0.062, atlas column
// u + 0.212, same 0.645 width) so the gold tint shows as gold. Run time 'nofinuv 0|1'.
static int g_nf_uv = 1;
static void NfGoldUv(uint8_t* q) {
    float u0 = ((float*)q)[3], v0 = ((float*)q)[4], base = (float)(int)(v0 / 0.0625f + 0.5f) * 0.0625f, du = u0 < 0.1f ? 0.212f : 0.0f;  // column 0 -> HP column
    for (int v = 0; v < 4; ++v) { float* f = (float*)(q + v * 0x2C); f[3] += du; f[4] = f[4] - base + 0.0625f; }
}
// q is a boss Ki fill quad: sample the white strip (g_nf_uv) and paint it (r, g, b); 1 = painted. The gold path and the rush colours.
static int KiFillTint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) {
    if (!NfIsKiFill(q)) return 0;
    if (g_nf_uv) NfGoldUv(q);
    KiTintPaint(q, r, g, b);
    return 1;
}
#include "rush_kicolor_calc.h"  // Boss Rush speed-event Ki bar colours (pure)
// Boss Rush speed-event colour (rush_kicolor_calc.h): RushKiTick (game thread, rush_speed_game.h) stores the decision + its time; the
// render thread paints it only while it is fresh and the Ki-break gold is not on.
static volatile LONG g_rk_vis, g_rk_at, g_rk_live;
// test12 flicker fix: the rush verdict is taken ONCE per UI walk (GoldWalk, render thread) with the signed freshness test
// (rush_kicolor_calc.h N3RkFresh: the game thread's GetTickCount()|1 stamp may be ahead of the render thread's now) and every quad of
// that walk uses it; before, each quad re-read GetTickCount and the unsigned age flashed ~9 % of frames stock.
static int g_rk_walkVis, g_rk_walkOwns; static N3RkRgb g_rk_walkRgb;
// test11/12 paint log: per walk, how many boss Ki fill quads took the rush colour. Every walk while the rush wants a colour is counted
// in one bucket (N3RK_WALK_*: painted / stale / Ki-break gold / Ki row not drawn / Ki fill not matched); one RUSHKI paint line per 5 s
// with the buckets and the longest gap between two painted walks (a gap of several frames is a frame left stock = visible flicker).
static volatile LONG g_rk_walkQuads, g_rk_walksN, g_rk_gapMax, g_rk_whyN[N3RK_WALK_N]; static volatile DWORD g_rk_lastPaint, g_rk_logAt;
// Ki fill not matched on a walk that wanted a colour: the bar-shaped quads of that walk (first 8 such walks per session are logged).
static struct { float w, h, u0, v0, dv; uint32_t rgba; } g_rk_barQ[6]; static int g_rk_nBarQ, g_rk_barLogs;
static inline __attribute__((always_inline)) void GqDump(uint8_t* q) {  // test aid 'nofindump [n]': log the next n boss-bar-sized quads (geometry, u range of the top edge, v strip, colour, matcher verdict)
    const float* f = (const float*)q; float w = f[11] - f[0], hh = f[1] - f[23]; if (hh < 0) hh = -hh;
    // #8827: only bar-shaped quads (width > 100, w/h 20..150): the 16:09 auto dump spent its 36 lines on icons / squares before the boss bar rows
    if (g_nf_dumpN > 0 && (w > 100.0f || w < -100.0f) && hh > 0.5f && (w < 0 ? -w : w) / hh > 20.0f && (w < 0 ? -w : w) / hh < 150.0f && InterlockedDecrement(&g_nf_dumpN) >= 0)
        Log("NOFIN goldquad: x %.1f..%.1f y %.1f..%.1f u %.3f..%.3f v %.3f..%.3f rgba %08X kifill %d gold %d", f[0], f[11], f[1], f[23], f[3], f[14], f[4], f[26], *(uint32_t*)(q + 0x24), NfIsKiFill(q), g_nf_gold);
}
static inline __attribute__((always_inline)) void GqTest(uint8_t* q) {  // test aid 'nofintest 1': every boss-bar quad (881 x 12) coloured by its atlas strip, to see which strip is the Ki fill
    const float* f = (const float*)q; float w = f[11] - f[0], h = f[1] - f[23]; if (w < 0) w = -w; if (h < 0) h = -h;
    if (w > 100.0f && h > 1.0f && w / h > 55.0f && w / h < 95.0f) { int k = (int)(f[4] / 0.0625f + 0.5f) & 15;  // strip index: v 0.000=0, 0.062=1, 0.188=3, 0.375=6, 0.438=7, 0.500=8, 0.625=10, 0.688=11
        static const uint8_t pal[16][3] = {{0,255,255},{255,0,255},{128,128,128},{255,255,0},{255,128,0},{0,0,0},{0,0,255},{0,255,0},{255,0,0},{128,0,255},{255,255,255},{255,200,50},{0,128,0},{128,0,0},{0,0,128},{64,64,64}};
        for (int v = 0; v < 4; ++v) { uint8_t* c = q + v * 0x2C + 0x24; c[0] = pal[k][0]; c[1] = pal[k][1]; c[2] = pal[k][2]; } }
}
static inline __attribute__((always_inline)) int GqGold(uint8_t* q) {
    if (g_nf_gold) {
        if (g_nf_hide > 0 && NfStrip(q, g_nf_hide)) { for (int v = 0; v < 4; ++v) q[v * 0x2C + 0x24 + 3] = 0; return 1; }  // pink broken flash layer: alpha 0
        if (KiFillTint(q, g_gold_r, g_gold_g, g_gold_b)) return 1;
    } else if (g_nf_goldw > 0.0f) {  // #9133 blend back: native strip / UVs, vertex colour native -> gold by the weight, pink flash layer faded in
        float w = g_nf_goldw; if (w > 1.0f) w = 1.0f;
        if (g_nf_hide > 0 && NfStrip(q, g_nf_hide)) { for (int v = 0; v < 4; ++v) { uint8_t* c = q + v * 0x2C + 0x24; c[3] = (uint8_t)(c[3] * (1.0f - w)); } return 1; }
        if (NfIsKiFill(q)) { uint8_t org[16]; for (int v = 0; v < 4; ++v) memcpy(org + v * 4, q + v * 0x2C + 0x24, 4);
            GoldPaint(q); for (int v = 0; v < 4; ++v) { uint8_t* c = q + v * 0x2C + 0x24; for (int k = 0; k < 3; ++k) c[k] = (uint8_t)(org[v * 4 + k] + (c[k] - org[v * 4 + k]) * w); }
            return 1; }
    } else {  // Boss Rush speed event: the Ki fill in the event's colour (stock = nothing painted, the native bar this frame)
        if (g_rk_walkVis) {  // latched for the whole walk (GoldWalk)
            if (KiFillTint(q, g_rk_walkRgb.r, g_rk_walkRgb.g, g_rk_walkRgb.b)) { InterlockedIncrement(&g_rk_walkQuads); return 1; }
            const float* f = (const float*)q; float w = f[11] - f[0], h = f[1] - f[23]; if (w < 0) w = -w; if (h < 0) h = -h;
            if (g_rk_barLogs < 8 && g_rk_nBarQ < 6 && w > 100.0f && h > 0.5f && w / h > 20.0f && w / h < 150.0f) {  // diag only
                g_rk_barQ[g_rk_nBarQ].w = w; g_rk_barQ[g_rk_nBarQ].h = h; g_rk_barQ[g_rk_nBarQ].u0 = f[3]; g_rk_barQ[g_rk_nBarQ].v0 = f[4];
                g_rk_barQ[g_rk_nBarQ].dv = f[22 + 4] - f[4]; g_rk_barQ[g_rk_nBarQ].rgba = *(uint32_t*)(q + 0x24); ++g_rk_nBarQ;
            }
        }
    }
    return 0;
}
static inline __attribute__((always_inline)) void GqLearn(uint64_t el, float w, float ki, float hp, uint32_t rgba, float y0, float y1) {
    int k = -1; uint32_t hsh = (uint32_t)((el >> 4) * 0x9E3779B1u) & (GK_N - 1);
    for (int n = 0; n < 32; ++n, hsh = (hsh + 1) & (GK_N - 1)) {
        if (g_gk[hsh].e == el) { k = (int)hsh; break; }
        if (!g_gk[hsh].e) { if (g_ngk >= GK_N * 3 / 4) return; k = (int)hsh; g_ngk++; g_gk[k].e = el; g_gk[k].maxW = w; g_gk[k].lastKi = -1; g_gk[k].score = 0; break; }
    }
    if (k < 0) return;
    if (w > g_gk[k].maxW) g_gk[k].maxW = w;
    if (g_gk[k].maxW < 8.0f || fabsf(ki - g_gk[k].lastKi) < 0.04f) return;  // judge once per Ki change of >= 4 %
    if (!N3GoldBarShape(g_gk[k].maxW, y1 - y0)) return;  // test11: only bar-shaped elements (the boss Ki bar is 881 x 12); icons were mis-picked
    g_gk[k].lastKi = ki;
    if (ki > 0.95f || (hp >= 0 && fabsf(ki - hp) < 0.1f)) return;  // full Ki = every full-width quad matches; Ki near HP = the HP bar would match
    float r = w / g_gk[k].maxW;
    if (fabsf(r - ki) < 0.06f) {
        int sc = ++g_gk[k].score; if (sc > g_gk_best) { g_gk_best = sc; g_gk_bestEl = el; }
        if (sc >= 3 && g_ngold < 8) {
            for (LONG i = 0; i < g_ngold; ++i) if (g_gold_el[i] == el) return;
            g_gold_el[g_ngold] = el; InterlockedIncrement(&g_ngold);
            Log("GOLDKI: element %p follows the boss Ki ratio (width %.1f of %.1f, Ki %.2f, HP %.2f, rgba %08X, box y %.1f-%.1f): Ki bar, tinted gold (boss Ki untouched)", (void*)el, w, g_gk[k].maxW, ki, hp, rgba, y0, y1);
        }
    } else if (g_gk[k].score > 0) g_gk[k].score--;
}
static void GoldQuad(uint8_t* q, uint64_t el) {
    GqDump(q);
    if (g_nf_test) {  // test aid 'nofintest 1': every boss-bar quad (881 x 12) coloured by its atlas strip, to see which strip is the Ki fill
        GqTest(q);
        return;
    }
    if (GqGold(q)) return;
    if (!g_cfg_goldki || !N3GoldLearnOn(g_rk_walkOwns)) return;  // test11: during a rush the rush colours own the bar: no GoldKiBar learn / paint
    for (LONG i = 0; i < g_ngold; ++i) if (g_gold_el[i] == el) { GoldPaint(q); return; }
    uint32_t rgba = *(uint32_t*)(q + 0x24);
    for (int i = 0; i < g_goldki_ncols; ++i) if ((g_goldki_cols[i] & 0x00FFFFFF) == (rgba & 0x00FFFFFF)) { GoldPaint(q); return; }
    int dump = g_cfg_goldki_dump && g_goldki_dumped < 120;
    float ki = g_ki_ratio, hp = g_hp_ratio;
    if (!dump && (!g_cfg_goldki_learn || g_ngold >= 2 || ki < 0)) return;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; int alpha = 0;
    for (int v = 0; v < 4; ++v) { float x = *(float*)(q + v * 0x2C), y = *(float*)(q + v * 0x2C + 4); if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; if (q[v * 0x2C + 0x27]) alpha = 1; }
    if (dump) { g_goldki_dumped++; Log("GOLDKI dump: elem %p rgba %08X box %.1f %.1f - %.1f %.1f (Ki %.2f HP %.2f)", (void*)el, rgba, x0, y0, x1, y1, ki, hp); }
    float w = x1 - x0;
    if (!g_cfg_goldki_learn || g_ngold >= 2 || ki < 0 || !alpha || !(w >= 0.0f) || w > 1e5f || y1 - y0 < 2.0f) return;  // invisible / degenerate quads (the b61d665 mis-pick) never qualify
    GqLearn(el, w, ki, hp, rgba, y0, y1);
}
static void GoldWalkQuads(uint8_t* obj, uint8_t* base, int rk) {
    if (!g_cfg_goldki && !g_nf_gold && g_nf_goldw <= 0.0f && g_nf_dumpN <= 0 && !g_nf_test && !rk) return;
    if (!rk && !g_nf_gold && g_nf_goldw <= 0.0f && g_nf_dumpN <= 0 && !g_nf_test && !g_ngold && !g_goldki_ncols && !(g_cfg_goldki_learn && g_ki_ratio >= 0) && !(g_cfg_goldki_dump && g_goldki_dumped < 120)) return;
    __try {
        // pc/jumpfix2 d86350e: walk from the alpha pass's real vertex base (rbp at 1CD7CD; obj+358h is only the map out-param = misaligned walk) and skip
        // non-quad nodes only at the START of a group, then cnt consecutive quads, as the native alpha pass does.
        uint8_t* q = base; if (!q) return;
        uint64_t node = *(uint64_t*)(obj + 0x28), sent = (uint64_t)obj + 0x60, grpObj = (uint64_t)obj + 0x100;
        uint64_t* gv = *(uint64_t**)grpObj;
        uint32_t ng = ((uint32_t (*)(uint64_t))gv[3])(grpObj);
        int guard = 0;
        for (uint32_t g = 0; g < ng && g < 4096; ++g) {
            uint64_t grp = ((uint64_t (*)(uint64_t, uint32_t))gv[1])(grpObj, g); if (!grp) return;
            uint32_t cnt = *(uint32_t*)(grp + 4);
            if (!cnt) continue;
            for (;;) {
                if (!node || node == sent || ++guard > 200000) return;
                uint64_t el = *(uint64_t*)(node + 0x10); if (!el) return;
                int type = ((int (*)(uint64_t))(*(uint64_t**)el)[1])(el);
                uint64_t wdg = ((uint64_t (*)(uint64_t))(B + Grva(0x1CEA08)))(el);
                if (!(type & ~4) && (!wdg || ((int (*)(uint64_t))(*(uint64_t**)wdg)[0x90 / 8])(wdg) != 1)) break;
                q += (uint64_t)*(uint32_t*)(node + 0x24) * 0x2C; node = *(uint64_t*)(node + 8);
            }
            while (cnt) {
                if (!node || node == sent || ++guard > 200000) return;
                uint64_t el = *(uint64_t*)(node + 0x10); if (!el) return;
                GoldQuad(q, el); q += 0xB0; node = *(uint64_t*)(node + 8); --cnt;
            }
        }
        InterlockedIncrement(&g_gk_walks);
    } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; if (!once++) Log("GOLDKI: quad walk faulted %08lX", GetExceptionCode()); }
}
static __attribute__((noinline)) void __cdecl GoldWalk(uint8_t* obj, uint8_t* base) {
    // test12: one rush verdict per walk (see g_rk_walkVis); signed tick ages (the stamps come from other threads)
    const DWORD now = GetTickCount();
    const int want = (int)g_rk_vis, live = (int)g_rk_live; const uint32_t at = (uint32_t)g_rk_at;
    const int nofin = g_nf_gold || g_nf_goldw > 0.0f, fresh = N3RkFresh(at, now);
    const int rk = N3RkPaint(want, at, now, nofin);
    const int kiRow = N3TickWithin(now, g_ki_seen, 250);
    g_rk_walkVis = rk; g_rk_walkRgb = N3RkColor(rk, now); g_rk_walkOwns = live && fresh;
    InterlockedExchange(&g_rk_walkQuads, 0); g_rk_nBarQ = 0;
    if (kiRow) GoldWalkQuads(obj, base, rk);
    if (!(live && want > N3RK_STOCK)) { g_rk_lastPaint = 0; g_rk_logAt = 0; return; }
    // test12 paint log: every walk while the rush wants a colour, in its bucket (rush_kicolor_calc.h N3RkWalkWhy)
    const LONG nq = InterlockedExchange(&g_rk_walkQuads, 0);
    const int why = N3RkWalkWhy(fresh, nofin, kiRow, (int)nq);
    InterlockedIncrement(&g_rk_walksN); InterlockedIncrement(&g_rk_whyN[why]);
    if (why == N3RK_WALK_PAINTED) { if (g_rk_lastPaint) { const LONG gap = (LONG)(now - g_rk_lastPaint); if (gap > g_rk_gapMax) g_rk_gapMax = gap; } g_rk_lastPaint = now; }
    else if (why == N3RK_WALK_NO_FILL && g_rk_barLogs < 8) {
        ++g_rk_barLogs;
        Log("RUSHKI paint miss (%s): Ki row drawn, no Ki fill quad matched in UI object %p; %d bar-shaped quads:", N3RkName(want), (void*)obj, g_rk_nBarQ);
        for (int i = 0; i < g_rk_nBarQ; ++i)
            Log("RUSHKI paint miss  quad %d: %.1f x %.1f, u0 %.3f v0 %.3f dv %.3f rgba %08X", i, g_rk_barQ[i].w, g_rk_barQ[i].h, g_rk_barQ[i].u0, g_rk_barQ[i].v0, g_rk_barQ[i].dv, g_rk_barQ[i].rgba);
    }
    if (!g_rk_logAt) g_rk_logAt = now;
    if (now - g_rk_logAt >= 5000) {
        static LONG n; if (InterlockedIncrement(&n) <= 200)
            Log("RUSHKI paint (%s): %ld walks: %ld painted, %ld stale, %ld Ki-break gold, %ld Ki row not drawn, %ld Ki fill not matched; longest gap between painted walks %ld ms",
                N3RkName(want), g_rk_walksN, g_rk_whyN[N3RK_WALK_PAINTED], g_rk_whyN[N3RK_WALK_STALE], g_rk_whyN[N3RK_WALK_GOLD], g_rk_whyN[N3RK_WALK_NO_ROW], g_rk_whyN[N3RK_WALK_NO_FILL], g_rk_gapMax);
        g_rk_logAt = now; g_rk_walksN = 0; g_rk_gapMax = 0; for (int i = 0; i < N3RK_WALK_N; ++i) g_rk_whyN[i] = 0;
    }
}
static int HookGoldQuad(void) {  // 1 = the UiQuadBuild vertex tint is hooked
    uint8_t* site = (uint8_t*)(B + Grva(0x1CD7CD));  // mov rax, [rip+X] (g_UiSettings 4BD0AC0); cmp byte [rax+368h], r12b
    if (site[0] != 0x48 || site[1] != 0x8B || site[2] != 0x05 || (uintptr_t)(site + 7) + *(int32_t*)(site + 3) != B + Grva(0x4BD0AC0)) { Log("GOLDKI: UiQuadBuild 1CD7CD bytes differ, vertex tint off"); PSkip_Off("Training", "GOLDKI UiQuadBuild 1CD7CD", "GoldKiBar");  /* #163749 */ return 0; }
    uint8_t* s = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site + 0x70000000 && !s; a += 0x10000) s = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!s) { Log("GOLDKI: no near stub for 1CD7CD"); return 0; }
    uint8_t* p = s;
    static const uint8_t pre[] = {0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,  // push rax rcx rdx r8 r9 r10 r11 (rsp 16-aligned at the site)
                                  0x48, 0x83, 0xEC, 0x28,                                          // sub rsp, 28h
                                  0x48, 0x89, 0xF9,                                                // mov rcx, rdi (UiQuadBuild object)
                                  0x48, 0x89, 0xEA};                                               // mov rdx, rbp (vertex buffer base, as the alpha pass uses; pc/jumpfix2)
    memcpy(p, pre, sizeof pre); p += sizeof pre;
    *p++ = 0x48; *p++ = 0xB8; *(uint64_t*)p = (uint64_t)GoldWalk; p += 8; *p++ = 0xFF; *p++ = 0xD0;  // mov rax, GoldWalk; call rax
    static const uint8_t post[] = {0x48, 0x83, 0xC4, 0x28, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59, 0x58};
    memcpy(p, post, sizeof post); p += sizeof post;
    *p++ = 0x48; *p++ = 0xB8; *(uint64_t*)p = (uint64_t)(B + Grva(0x4BD0AC0)); p += 8;  // mov rax, &g_UiSettings
    *p++ = 0x48; *p++ = 0x8B; *p++ = 0x00;                                          // mov rax, [rax]
    *p++ = 0xFF; *p++ = 0x25; *(uint32_t*)p = 0; p += 4; *(uint64_t*)p = (uint64_t)(site + 7); p += 8;  // jmp 1CD7D4
    DWORD old; VirtualProtect(site, 16, PAGE_EXECUTE_READWRITE, &old);
    LONG64 o8 = *(volatile LONG64*)site, n8 = o8; uint8_t* nb = (uint8_t*)&n8; nb[0] = 0xE9; *(int32_t*)(nb + 1) = (int32_t)((intptr_t)s - (intptr_t)(site + 5));
    InterlockedCompareExchange64((volatile LONG64*)site, n8, o8);
    VirtualProtect(site, 16, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 16);
    uint64_t us = 0; uint8_t f368 = 0xFF; if (GrRd64(Grva(0x4BD0AC0), &us) && us) f368 = *(uint8_t*)(us + 0x368);
    Log("GOLDKI: vertex tint hook at UiQuadBuild 1CD7CD on (gold %u %u %u, passive learn %d (boss Ki read only), colours %d, dump %d; alpha pass flag %u)", g_gold_r, g_gold_g, g_gold_b, g_cfg_goldki_learn, g_goldki_ncols, g_cfg_goldki_dump, f368);
    g_gk_quad_ok = 1; return 1;
}
// Both tint hooks are in and GoldWalk's element-widget getter 1CEA08 is found on this build: a boss Ki bar colour can be painted.
static int KiTintReady(void) { return g_gk_site_ok && g_gk_quad_ok && Grva(0x1CEA08) != 0; }
static volatile LONG g_ticks;
static DWORD g_phase_ms = 500, g_lastTickT;
static struct { DWORD t0, last, lastTick, lastBeat, window; LONG ticks0, lastTicks; int hadPlayer, active; uint32_t id, lastReg; float lastPos[4]; } g_ms;
