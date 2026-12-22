// The boss Ki bar hooks (KiBarStyle call site 1D220C1, UiQuadBuild 1CD7CD), the quad walk and the paint helpers moved to the Combat tool
// (tools/combat/combat_kibar.h). Training keeps its painters as Combat Ki bar users (TrKbWant / TrKbQuadGold / TrKbQuadLearn, registered in
// TrRegisterCombat): the Ki-break gold and the test aids at order 100 (before the Boss Rush colours at 200), the GoldKiBar learner at 300.
#include "../shared/gold_bar_calc.h"  // N3GoldBarShape (pure; tested in tools/combat/tests/rush_kicolor_test.c)
static DWORD TrKiSeen(void) { const N3CombatApi* t = g_tcb; return t && t->ki_row_seen ? t->ki_row_seen() : 0; }
static void GoldKiHooks(const char* why) { TcbWant(N3CB_CAP_KIBAR, why); g_gold_hooked = 1; }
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
static volatile int g_gk_best; static volatile uint64_t g_gk_bestEl;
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
    if (g_cfg_goldki_learn && !g_ngold && now - TrKiSeen() < 250 && now - tDiag >= 5000) {
        tDiag = now; Log("GOLDKI diag (learning, boss Ki read only): Ki %.2f HP %.2f, quads tracked %d, best score %d (%p), gold elements %ld", g_ki_ratio, g_hp_ratio, g_ngk, g_gk_best, (void*)g_gk_bestEl, g_ngold);
    }
}
// The tint helpers are the tool's (its strip list, 'nofinstrips' / 'nofinuv' set it through ki_strips_set); g_tcb is bound before any user runs.
static void GoldPaint(uint8_t* q) { g_tcb->quad_paint(q, g_gold_r, g_gold_g, g_gold_b); }
static int NfStrip(const uint8_t* q, float v) { return g_tcb->ki_strip_is(q, v); }
static int NfIsKiFill(const uint8_t* q) { return g_tcb->ki_fill_is(q); }
static int KiFillTint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) { return g_tcb->ki_fill_tint(q, r, g, b); }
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
static float g_nf_hide = 0.500f; static volatile LONG g_nf_dumpN; static int g_nf_test;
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
    }  // else: the Boss Rush speed-event colour is the tool's own painter (order 200, after this one)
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
// Combat Ki bar users. want: walk this frame (any gold / test aid / learner work), GOLD = the Ki-break gold owns the bar.
static uint32_t TrKbWant(void* ctx) {
    (void)ctx;
    const int gold = g_nf_gold || g_nf_goldw > 0.0f;
    const int want = gold || g_nf_dumpN > 0 || g_nf_test ||
                     (g_cfg_goldki && (g_ngold || g_goldki_ncols || (g_cfg_goldki_learn && g_ki_ratio >= 0) || (g_cfg_goldki_dump && g_goldki_dumped < 120)));
    return (want ? N3CB_WALK_WANT : 0u) | (gold ? N3CB_WALK_GOLD : 0u);
}
static int TrKbQuadGold(void* ctx, uint8_t* q, uint64_t el, uint32_t walkFlags) {  // order 100: test aids, the Ki-break gold
    (void)ctx; (void)el; (void)walkFlags;
    GqDump(q);
    if (g_nf_test) { GqTest(q); return 1; }  // test aid 'nofintest 1': every boss-bar quad (881 x 12) coloured by its atlas strip
    return GqGold(q);
}
static int TrKbQuadLearn(void* ctx, uint8_t* q, uint64_t el, uint32_t walkFlags) {  // order 300: GoldKiBar (learned element / GoldKiColors)
    (void)ctx;
    if (!g_cfg_goldki || (walkFlags & N3CB_WALK_RUSH_OWNS)) return 0;  // test11: during a rush the rush colours own the bar: no GoldKiBar learn / paint
    for (LONG i = 0; i < g_ngold; ++i) if (g_gold_el[i] == el) { GoldPaint(q); return 1; }
    uint32_t rgba = *(uint32_t*)(q + 0x24);
    for (int i = 0; i < g_goldki_ncols; ++i) if ((g_goldki_cols[i] & 0x00FFFFFF) == (rgba & 0x00FFFFFF)) { GoldPaint(q); return 1; }
    int dump = g_cfg_goldki_dump && g_goldki_dumped < 120;
    float ki = g_ki_ratio, hp = g_hp_ratio;
    if (!dump && (!g_cfg_goldki_learn || g_ngold >= 2 || ki < 0)) return 0;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; int alpha = 0;
    for (int v = 0; v < 4; ++v) { float x = *(float*)(q + v * 0x2C), y = *(float*)(q + v * 0x2C + 4); if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; if (q[v * 0x2C + 0x27]) alpha = 1; }
    if (dump) { g_goldki_dumped++; Log("GOLDKI dump: elem %p rgba %08X box %.1f %.1f - %.1f %.1f (Ki %.2f HP %.2f)", (void*)el, rgba, x0, y0, x1, y1, ki, hp); }
    float w = x1 - x0;
    if (!g_cfg_goldki_learn || g_ngold >= 2 || ki < 0 || !alpha || !(w >= 0.0f) || w > 1e5f || y1 - y0 < 2.0f) return 0;  // invisible / degenerate quads (the b61d665 mis-pick) never qualify
    GqLearn(el, w, ki, hp, rgba, y0, y1);
    return 0;
}
static volatile LONG g_ticks;
static DWORD g_phase_ms = 500, g_lastTickT;
static struct { DWORD t0, last, lastTick, lastBeat, window; LONG ticks0, lastTicks; int hadPlayer, active; uint32_t id, lastReg; float lastPos[4]; } g_ms;
