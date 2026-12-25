// The boss Ki bar hooks (KiBarStyle call site 1D220C1, UiQuadBuild 1CD7CD), the quad walk and the paint helpers moved to the Combat tool
// (tools/combat/combat_kibar.h). Training is one Combat Ki bar user (TrKbWant / TrKbQuad, registered in TrRegisterCombat) at order 100, before
// the Boss Rush colours at 200: the Ki-break gold, the test aids, then the GoldKiColors tint.
static void GoldKiHooks(const char* why) { TcbWant(N3CB_CAP_KIBAR, why); g_gold_hooked = 1; }
// ---- user #6781 gold Ki bar, real tint (round 3). The colour lives in the HUD layout's VertexColor FCurves (no static field), so it is overridden in the
// UI vertex buffer: hook UiQuadBuild 1CD690 at 1CD7CD (after every element wrote its vertices, before the alpha pass / unmap). GoldWalk replays the alpha
// pass's own walk (groups of [obj+100h] vtbl+18h/+8, nodes from [obj+28h]; node +10h element, +24h vertex count; element type vtbl+8 and widget 1CEA08
// vtbl+90h decide quad (0xB0 B = 4 x 0x2C vertices, RGBA at +24h) or skip count*0x2C) so it runs whether or not the alpha pass is on.
// GoldKiColors (exact RGBA) tints quads of those colours; GoldKiDump = 1 logs 120 walked quads once. The boss Ki itself is never read or written here.
// There was also a search for the Ki bar (GoldKiLearn, #7234: the quad whose width follows the boss Ki). It is gone: the bar's width does not
// follow the Ki, the fill is drawn through its UVs (below), so it could only find wrong elements, and it kept the quad walk running every frame.
static int g_cfg_goldki_dump = 0, g_goldki_dumped; static uint32_t g_goldki_cols[8]; static int g_goldki_ncols;
static uint8_t g_gold_r = 255, g_gold_g = 200, g_gold_b = 50;
// The tint helpers are the tool's (its strip list, 'nofinstrips' / 'nofinuv' set it through ki_strips_set); g_tcb is bound before any user runs.
static void GoldPaint(uint8_t* q) { g_tcb->quad_paint(q, g_gold_r, g_gold_g, g_gold_b); }
static int NfStrip(const uint8_t* q, float v) { return g_tcb->ki_strip_is(q, v); }
static int NfIsKiFill(const uint8_t* q) { return g_tcb->ki_fill_is(q); }
static int KiFillTint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) { return g_tcb->ki_fill_tint(q, r, g, b); }
// #7465 KiBreakNoFinisher gold: the boss Ki fill quad, identified by its geometry + atlas strip (live dump 23:30 log 'GOLDKI vtx', pc/jumpfix2 GoldKiTest=5
// screenshot captures/goldki/k5_crop.png: only the Ki bar gold, HP bar untouched). Boss-bar quads are local-space x -440.5..440.5, y -6..6 (881 x 12);
// the bar width does not follow Ki (the fill is shader/UV driven). Ki fill = atlas v 0.688..0.746 (u 0..0.645);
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
    if (g_nf_dumpN <= 0) return;  // no slow reads from the upload buffer for nothing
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
// Combat Ki bar user. want: walk this frame (any gold / test aid / colour list), GOLD = the Ki-break gold owns the bar.
static uint32_t TrKbWant(void* ctx) {
    (void)ctx;
    const int gold = g_nf_gold || g_nf_goldw > 0.0f;
    const int want = gold || g_nf_dumpN > 0 || g_nf_test ||
                     (g_cfg_goldki && (g_goldki_ncols || (g_cfg_goldki_dump && g_goldki_dumped < 120)));
    return (want ? N3CB_WALK_WANT : 0u) | (gold ? N3CB_WALK_GOLD : 0u);
}
static int TrKbColors(uint8_t* q, uint64_t el) {  // GoldKiColors / GoldKiDump
    const uint32_t rgba = *(uint32_t*)(q + 0x24);
    for (int i = 0; i < g_goldki_ncols; ++i) if ((g_goldki_cols[i] & 0x00FFFFFF) == (rgba & 0x00FFFFFF)) { GoldPaint(q); return 1; }
    if (g_cfg_goldki_dump && g_goldki_dumped < 120) {
        const float* f = (const float*)q; g_goldki_dumped++;
        Log("GOLDKI dump: elem %p rgba %08X box %.1f %.1f - %.1f %.1f", (void*)el, rgba, f[0], f[23], f[11], f[1]);
    }
    return 0;
}
static int TrKbQuad(void* ctx, uint8_t* q, uint64_t el, uint32_t walkFlags) {
    (void)ctx;
    GqDump(q);
    if (g_nf_test) { GqTest(q); return 1; }  // test aid 'nofintest 1': every boss-bar quad (881 x 12) coloured by its atlas strip
    if (GqGold(q)) return 1;
    if (!g_cfg_goldki || (walkFlags & N3CB_WALK_RUSH_OWNS)) return 0;  // test11: during a rush the rush colours own the bar
    return TrKbColors(q, el);
}
static volatile LONG g_ticks;
static DWORD g_phase_ms = 500, g_lastTickT;
static struct { DWORD t0, last, lastTick, lastBeat, window; LONG ticks0, lastTicks; int hadPlayer, active; uint32_t id, lastReg; float lastPos[4]; } g_ms;
