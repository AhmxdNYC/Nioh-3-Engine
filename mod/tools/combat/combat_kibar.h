// combat_kibar.h - the boss Ki bar draw (moved here from training/training_gold_ki.h: the Ki row style hook 1D220C1, the UiQuadBuild
// vertex tint 1CD7CD, the quad walk, the Ki fill matcher and tint, and the Boss Rush heat over the bar). Included once by combat.c.
// Training's gold Ki bar (the Ki-break gold, GoldKiColors, its test aids) is a kibar user: it paints through the same walk.
// Paint order per quad: users below order 200 (Training's Ki-break gold), the Boss Rush heat (200), users from 200 on;
// the first painter that returns 1 owns the quad.
#include "rush_kicolor_calc.h"  // Boss Rush: may the bar show heat, how it looks and moves (pure)
static float CbRushHeat(void);  // combat_kistate.h: the pressure to show, 0 = a clean bar (slow time, a Ki break, no fight)
static volatile LONG g_ki_bad; static uint8_t g_ki_last; static volatile DWORD g_ki_seen;
static __attribute__((noinline)) uint8_t KiStyleHook(uint64_t charParam) {
    if (charParam < 0x10000 || charParam >= 0x00007FFFFFFF0000ull) {
        if (InterlockedIncrement(&g_ki_bad) <= 5) Log("COMBAT Ki bar: #31 guard: bad charParam %p, native KiBarStyle skipped (style %d kept)", (void*)charParam, g_ki_last);
        return g_ki_last;
    }
    uint8_t s = g_ki_last; int ok = 0;
    __try { s = ((uint8_t (*)(uint64_t))GrFn(0x5D4434))(charParam); ok = 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!ok) { if (InterlockedIncrement(&g_ki_bad) <= 5) Log("COMBAT Ki bar: #31 guard: KiBarStyle faulted on charParam %p (style %d kept)", (void*)charParam, g_ki_last); return g_ki_last; }
    g_ki_last = s;
    static int logged; if (!logged) { logged = 1; int v = -1; __try { v = charParam ? *(int32_t*)(charParam + 0x80) : -1; } __except (EXCEPTION_EXECUTE_HANDLER) {} Log("COMBAT Ki bar: first boss Ki row: charParam+0x80 = %d, native style %d", v, s); }
    g_ki_seen = GetTickCount();  // the boss Ki row is being drawn: enables the vertex tint walk
    return s;
}
// How much of its bar each boss's Ki fills, as the game showed it last frame. row + 0x28 = what KiRowWidget (235F9A4) keeps: Ki, max Ki.
static struct { uint64_t row; DWORD at; float part; } g_kc_row[4];
static __attribute__((noinline)) uint8_t KiRowHook(uint64_t charParam, uint64_t row) {
    __try {
        const float ki = *(const float*)(row + 0x28), most = *(const float*)(row + 0x2C);
        if (most > 0 && most < 1e9f && ki >= 0 && ki <= most * 1.01f) {
            const DWORD now = GetTickCount(); int k = 0;
            for (int i = 0; i < 4; ++i) { if (g_kc_row[i].row == row) { k = i; break; } if ((int32_t)(g_kc_row[i].at - g_kc_row[k].at) < 0) k = i; }
            g_kc_row[k].row = row; g_kc_row[k].part = ki / most; g_kc_row[k].at = now;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return KiStyleHook(charParam);
}
// The visible part of the bar, 0 .. 1 (-1 = not known). Several bosses on screen: the shortest, so the heat is on the visible end of every bar.
static double KcPart(DWORD now) {
    double p = -1;
    for (int i = 0; i < 4; ++i) if (g_kc_row[i].row && N3TickWithin(now, g_kc_row[i].at, 250) && (p < 0 || g_kc_row[i].part < p)) p = g_kc_row[i].part;
    return p;
}
static uint32_t CbKiRowSeen(void) { return (uint32_t)g_ki_seen; }
static int g_gk_site_ok, g_gk_quad_ok;  // both needed to paint the boss Ki bar
static int HookGoldKi(void) {  // the Ki row call site: call 5D4434 (KiBarStyle) -> KiRowHook; rdi = the row (the pattern holds the lea rdx, [rdi+28h] behind the call)
    uint8_t* site = (uint8_t*)(B + Grva(0x1D220C1));
    int ok = 0;
    __try { ok = Grva(0x1D220C1) && site[0] == 0xE8 && (uintptr_t)(site + 5) + *(int32_t*)(site + 1) == B + Grva(0x5D4434); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("COMBAT Ki bar: call site 1D220C1 is not 'call 5D4434', not hooked"); PSkip_Off("Combat", "Ki bar call site 1D220C1", NULL); return 0; }
    if (!CbClaim((uintptr_t)site, 5, "Ki row 1D220C1")) return 0;
    uint8_t* stub = CbNear(site);
    if (!stub) { Log("COMBAT Ki bar: no near stub"); return 0; }
    static const uint8_t row[3] = {0x48, 0x89, 0xFA};  // mov rdx, rdi
    memcpy(stub, row, 3); stub[3] = 0x48; stub[4] = 0xB8; *(uint64_t*)(stub + 5) = (uint64_t)KiRowHook; stub[13] = 0xFF; stub[14] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 15);
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5)); N3Page pg;
    if (!N3PageOpen(&pg, site, 5, PAGE_EXECUTE_READWRITE)) { Log("COMBAT Ki bar: call site page not writable, not hooked"); return 0; }
    InterlockedExchange((volatile LONG*)(site + 1), rel); N3PageClose(&pg); FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("COMBAT Ki bar: boss Ki bar style hook at 1D220C1 on");
    g_gk_site_ok = 1; return 1;
}
// The boss Ki bar tint: every vertex of quad q takes colour (r, g, b) at the quad's own brightness (floor 110).
static void KiTintPaint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) {
    for (int v = 0; v < 4; ++v) { uint8_t* c = q + v * 0x2C + 0x24; int l = c[0] > c[1] ? c[0] : c[1]; if (c[2] > l) l = c[2]; if (l < 110) l = 110; c[0] = (uint8_t)(r * l / 255); c[1] = (uint8_t)(g * l / 255); c[2] = (uint8_t)(b * l / 255); }
}
// #7465: the boss Ki fill quad, identified by its geometry + atlas strip (boss-bar quads are local-space 881 x 12; Ki fill strips v 0.375,
// 0.438, 0.625 (style 1) and 0.688 (style 0); the HP / frame / back quads use v 0.000, 0.062, 0.188, 0.500, 0.625). Vertex = 11 floats:
// x y z u v ..., RGBA at +0x24. Run-time 'nofinstrips' / 'nofinuv' (Training commands) reach these through ki_strips_set.
static float g_nf_strip[8] = {0.375f, 0.438f, 0.625f, 0.688f}; static int g_nf_nstrip = 4;
static int NfStrip(const uint8_t* q, float want) {  // boss-bar quad (12 units high) on the atlas strip starting at v = want
    // the strip first: the quads lie in the game's upload buffer, where every read is slow, and most quads fail on the first one
    const volatile float* f = (const volatile float*)q; const float v0 = f[4];
    if (!(v0 > want - 0.010f && v0 < want + 0.010f)) return 0;
    const float dv = f[22 + 4] - v0;
    if (!(dv > 0.045f && dv < 0.070f)) return 0;
    const float y0 = f[1], y1 = f[22 + 1]; float h = y0 > y1 ? y0 - y1 : y1 - y0, w = f[11] - f[0]; if (w < 0) w = -w;
    // size test by SHAPE (881 x 12 = 73:1), not absolute pixels (a non-default resolution / UI scale)
    return (h > 10.0f && h < 14.0f) || (h > 1.0f && w > 100.0f && w / h > 55.0f && w / h < 95.0f);
}
static int NfIsKiFill(const uint8_t* q) { for (int i = 0; i < g_nf_nstrip; ++i) if (NfStrip(q, g_nf_strip[i])) return 1; return 0; }
// Live 02:09: the Ki-broken fill texture is pink, so pink x gold reads orange-red. g_nf_uv: sample the white HP-fill strip instead (v 0.062,
// atlas column u + 0.212, same 0.645 width) so a tint shows as itself.
static int g_nf_uv = 1;
static void NfGoldUv(uint8_t* q) {
    float u0 = ((float*)q)[3], v0 = ((float*)q)[4], base = (float)(int)(v0 / 0.0625f + 0.5f) * 0.0625f, du = u0 < 0.1f ? 0.212f : 0.0f;  // column 0 -> HP column
    for (int v = 0; v < 4; ++v) { float* f = (float*)(q + v * 0x2C); f[3] += du; f[4] = f[4] - base + 0.0625f; }
}
// q is a boss Ki fill quad: sample the white strip (g_nf_uv) and paint it (r, g, b); 1 = painted.
static int KiFillTint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) {
    if (!NfIsKiFill(q)) return 0;
    if (g_nf_uv) NfGoldUv(q);
    KiTintPaint(q, r, g, b);
    return 1;
}
static int CbKiFillIs(const uint8_t* q) { return q && NfIsKiFill(q); }
static int CbKiStripIs(const uint8_t* q, float v) { return q && NfStrip(q, v); }
static int CbKiFillTint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) { return q ? KiFillTint(q, r, g, b) : 0; }
static void CbQuadPaint(uint8_t* q, uint8_t r, uint8_t g, uint8_t b) { if (q) KiTintPaint(q, r, g, b); }
static int CbKiStripsSet(const float* v, int n, int uv) {
    if (v && n >= 0) { g_nf_nstrip = 0; for (int i = 0; i < n && i < 8; ++i) g_nf_strip[g_nf_nstrip++] = v[i]; }
    if (uv >= 0) g_nf_uv = uv != 0;
    Log("COMBAT Ki bar: %d Ki fill strips %.3f %.3f %.3f %.3f, white-strip sampling %d", g_nf_nstrip, g_nf_strip[0], g_nf_strip[1], g_nf_strip[2], g_nf_strip[3], g_nf_uv);
    return g_nf_nstrip;
}
// Boss Rush: the heat over the bar (rush_kicolor_calc.h, ki_creep_calc.h). CbRushKiTick (game thread, combat_rush.h) stores whether the bar may
// show heat + the time; the render thread follows CbRushPressure while that is fresh and the Ki-break gold is not on.
static volatile LONG g_rk_vis, g_rk_at, g_rk_live;
// test12 flicker fix: the rush verdict is taken ONCE per UI walk with the signed freshness test (N3RkFresh) and every quad of that walk uses it.
static int g_rk_walkVis; static N3KcMove g_kc; static uint32_t g_rk_walkFlags;  // render thread
// Paint log: per walk, how many bars got heat (N3RK_WALK_* buckets; one RUSHKI paint line per 5 s).
static volatile LONG g_rk_walkQuads, g_rk_walksN, g_rk_gapMax, g_rk_whyN[N3RK_WALK_N]; static volatile DWORD g_rk_lastPaint, g_rk_logAt;
static struct { float w, h, u0, v0, dv; uint32_t rgba; } g_rk_barQ[6]; static int g_rk_nBarQ, g_rk_barLogs;
static volatile LONG g_gk_walks;
static double KcNow(void) { static double f; LARGE_INTEGER t; if (!(f > 0)) { QueryPerformanceFrequency(&t); f = (double)t.QuadPart / 1000; } QueryPerformanceCounter(&t); return (double)t.QuadPart / f; }
// The normal Ki fill (style 1: v 0.375, style 0: v 0.688). The other Ki strips are only seen while the Ki is broken: never heat there.
static int KcIsFill(const uint8_t* q) { return NfStrip(q, 0.375f) || NfStrip(q, 0.688f); }
// One bar that gets heat: found by the walk, its quads written at the end of the UI's own vertices and indices (KcWrite), drawn right after the
// game drew the group its fill is in, with that draw's state (KcAfterDraw). So texture, cut, place and order are the game's own; the fill itself
// is not touched, and if a step does not fit the bar simply stays stock.
static struct KcBar { uint8_t* q; uint64_t el; uint32_t fill, number, start, count; int drawn; } g_kc_bar[4];  // fill = the fill's first index
static int g_kc_n, g_kc_ready, g_kc_drawOk; static DWORD g_kc_tid; static uint32_t g_kc_index, g_kc_number;  // number = the place in its group
static volatile LONG g_kc_draws, g_kc_miss, g_kc_nofit;
static void KcWrite(uint8_t* obj, uint8_t* base) {
    const uint32_t vcap = *(uint32_t*)(obj + 0x394), icap = *(uint32_t*)(obj + 0x398); uint32_t vuse = *(uint32_t*)(obj + 0x39C), iuse = *(uint32_t*)(obj + 0x3A0);
    uint8_t* vb = *(uint8_t**)(obj + 0x358); uint8_t* ib = *(uint8_t**)(obj + 0x360); uint64_t us = 0;
    N3KcStop s[N3KC_STOPS]; const int n = N3KcStops(g_kc.p, g_kc.len, s) - 1; int ok = 0;
    // the buffers are what we think they are: 44-byte vertices, both cursors agree with their byte counts
    if (n < 1 || !vb || !ib || vb != base + vuse || vuse > vcap || iuse > icap || vuse % N3KC_VERT || !GrRd64(Grva(0x4BD0AC0), &us) || !us || *(uint8_t*)(us + 0x368) == 0 || *(uint32_t*)(us + 0x370) != N3KC_VERT) { InterlockedIncrement(&g_kc_nofit); return; }
    uint8_t* const ib0 = ib - iuse;
    for (int b = 0; b < g_kc_n; ++b) {
        struct KcBar* k = &g_kc_bar[b]; uint8_t src[N3KC_QUAD], out[N3KC_QUAD];
        const uint32_t vneed = (uint32_t)n * N3KC_QUAD, ineed = (uint32_t)n * 12, first = vuse / N3KC_VERT, own = (uint32_t)(k->q - base) / N3KC_VERT;
        if (vcap - vuse < vneed || icap - iuse < ineed || first + (uint32_t)n * 4 > 0xFFFF || k->fill * 2 + 12 > iuse || *(uint16_t*)(ib0 + k->fill * 2) != (uint16_t)own) { InterlockedIncrement(&g_kc_nofit); continue; }
        const float op = ((float (*)(uint64_t))(*(uint64_t**)k->el)[0x40 / 8])(k->el);  // the game multiplies its quads by this right after us
        memcpy(src, k->q, sizeof src);
        if (g_nf_uv) NfGoldUv(src);  // on the white strip: the colour shows as itself
        for (int i = 0; i < n; ++i) {
            const uint16_t v = (uint16_t)(first + i * 4), ix[6] = {v, (uint16_t)(v + 1), (uint16_t)(v + 2), (uint16_t)(v + 1), (uint16_t)(v + 3), (uint16_t)(v + 2)};
            N3KcQuad(src, &s[i], &s[i + 1], op < 0 ? 0 : op > 1 ? 1 : op, (float)k->number, out);
            memcpy(vb + i * N3KC_QUAD, out, sizeof out); memcpy(ib + i * 12, ix, sizeof ix);
        }
        k->start = iuse / 2; k->count = (uint32_t)n * 6;
        vb += vneed; ib += ineed; vuse += vneed; iuse += ineed; ok = 1;
    }
    if (!ok) return;
    *(uint8_t**)(obj + 0x358) = vb; *(uint8_t**)(obj + 0x360) = ib; *(uint32_t*)(obj + 0x39C) = vuse; *(uint32_t*)(obj + 0x3A0) = iuse;
    g_kc_tid = GetCurrentThreadId(); g_kc_ready = 1;
}
// The game has just recorded a UI draw of `count` indices; layer + 0x58 = the next index, + 0x40 = the command stream.
static __attribute__((noinline)) void KcAfterDraw(uint8_t* layer, uint32_t count) {
    if (!g_kc_ready || GetCurrentThreadId() != g_kc_tid) return;
    __try {
        const uint32_t end = *(uint32_t*)(layer + 0x58), from = end - count;
        for (int b = 0; b < g_kc_n; ++b) {
            struct KcBar* k = &g_kc_bar[b];
            if (k->drawn || !k->count || count > end || k->fill < from || k->fill >= end) continue;
            k->drawn = 1;
            ((void (*)(uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))GrFn(0x1D42D8))(*(uint64_t*)(layer + 0x40), 3, k->start, k->start + k->count, k->start, k->count);
            InterlockedIncrement(&g_kc_draws);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_kc_ready = 0; static int once; if (!once++) Log("RUSHKI: the heat's draw faulted %08lX", GetExceptionCode()); }
}
// [Perf] KiBarFastWalk (Nioh3Combat.ini, live, on by default): the same picture with fewer reads. The quads lie in the game's upload buffer, where every
// read is slow (profile 23 Dec, Boss Rush fight: this walk 0.7-1.2 ms of a 10 ms frame, on the thread that limits the FPS). A painter that wants
// nothing this walk is not called, and the atlas strip (two reads) rejects a quad before its size is read.
static volatile LONG g_kb_fast = 1;
static int g_kb_fastNow, g_rk_diagNow, g_rk_diagNext;  // render thread; diag: the walk after one without a Ki fill collects the bar-shaped quads
static int RkMaybe(const uint8_t* q) {  // 0 = KcIsFill is false
    const float* f = (const float*)q; const float v0 = f[4];
    if (!((v0 > 0.375f - 0.010f && v0 < 0.375f + 0.010f) || (v0 > 0.688f - 0.010f && v0 < 0.688f + 0.010f))) return 0;
    const float dv = f[22 + 4] - v0;
    return dv > 0.045f && dv < 0.070f;
}
static int CbRushQuad(uint8_t* q, uint64_t el) {  // the Boss Rush heat: remembers the bar's fill (KcWrite draws over it); 1 = it is one
    if (!g_rk_walkVis) return 0;
    if (g_kb_fastNow && !g_rk_diagNow && !RkMaybe(q)) return 0;
    if (KcIsFill(q)) {
        if (g_kc_n < 4) { struct KcBar* k = &g_kc_bar[g_kc_n++]; memset(k, 0, sizeof *k); k->q = q; k->el = el; k->fill = g_kc_index; k->number = g_kc_number; }
        InterlockedIncrement(&g_rk_walkQuads); return 1;
    }
    const float* f = (const float*)q; float w = f[11] - f[0], h = f[1] - f[23]; if (w < 0) w = -w; if (h < 0) h = -h;
    if (g_rk_barLogs < 8 && g_rk_nBarQ < 6 && w > 100.0f && h > 0.5f && w / h > 20.0f && w / h < 150.0f) {  // diag only
        g_rk_barQ[g_rk_nBarQ].w = w; g_rk_barQ[g_rk_nBarQ].h = h; g_rk_barQ[g_rk_nBarQ].u0 = f[3]; g_rk_barQ[g_rk_nBarQ].v0 = f[4];
        g_rk_barQ[g_rk_nBarQ].dv = f[22 + 4] - f[4]; g_rk_barQ[g_rk_nBarQ].rgba = *(uint32_t*)(q + 0x24); ++g_rk_nBarQ;
    }
    return 0;
}
static int g_kb_order[N3CB_MAX], g_kb_n;  // this walk's painters (render thread)
static uint8_t g_kb_hud[N3CB_MAX], g_kb_idle[N3CB_MAX]; static int g_kb_boss = 1;  // painter i asked for N3CB_WALK_HUD; 1 = this walk is for the boss Ki bar
static void CbQuad(uint8_t* q, uint64_t el) {
    int rushDone = 0;
    for (int i = 0; i < g_kb_n; ++i) {
        const N3CbUser* u = &g_cb.u[g_kb_order[i]];
        if (g_kb_hud[i] || g_kb_idle[i]) continue;  // HudWalk; wants nothing
        if (!rushDone && u->order >= 200) { rushDone = 1; if (CbRushQuad(q, el)) return; }
        int r = 0;
        __try { r = ((N3CbQuadFn)u->fn2)(u->ctx, q, el, g_rk_walkFlags); } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
        if (r) return;
    }
    if (!rushDone) CbRushQuad(q, el);
}
// The quads for the HUD painters: every entry of the draw list with its own quads. An entry can have several (a picture cut in parts), so the
// place comes from the entry's vertex count (+24), not from one quad per entry; else each quad after such an entry goes to the wrong painter.
static void HudWalk(uint8_t* obj, uint8_t* base) {
    __try {
        uint8_t* q = base; if (!q) return;
        uint64_t node = *(uint64_t*)(obj + 0x28); const uint64_t sent = (uint64_t)obj + 0x60;
        for (int guard = 0; node && node != sent && guard < 200000; ++guard) {
            const uint32_t v = *(uint32_t*)(node + 0x24);
            for (uint32_t k = 0; !(v & 3) && v <= 64 && k < v / 4; ++k)
                for (int i = 0; i < g_kb_n; ++i) {
                    const N3CbUser* u = &g_cb.u[g_kb_order[i]]; int r = 0;
                    if (!g_kb_hud[i]) continue;
                    __try { r = ((N3CbQuadFn)u->fn2)(u->ctx, q + k * 0xB0, node, g_rk_walkFlags); } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
                    if (r) break;
                }
            q += (uint64_t)v * 0x2C; node = *(uint64_t*)(node + 8);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; if (!once++) Log("COMBAT HUD: quad walk faulted %08lX", GetExceptionCode()); }
}
static void GoldWalkQuads(uint8_t* obj, uint8_t* base) {
    __try {
        // pc/jumpfix2 d86350e: walk from the alpha pass's real vertex base (rbp at 1CD7CD) and skip non-quad nodes only at the START of a
        // group, then cnt consecutive quads, as the native alpha pass does.
        uint8_t* q = base; if (!q) return;
        uint64_t node = *(uint64_t*)(obj + 0x28), sent = (uint64_t)obj + 0x60, grpObj = (uint64_t)obj + 0x100;
        uint64_t* gv = *(uint64_t**)grpObj;
        uint32_t ng = ((uint32_t (*)(uint64_t))gv[3])(grpObj);
        int guard = 0; g_kc_index = 0;  // the first index of the node (+0x28 = how many it has)
        for (uint32_t g = 0; g < ng && g < 4096; ++g) {
            uint64_t grp = ((uint64_t (*)(uint64_t, uint32_t))gv[1])(grpObj, g); if (!grp) return;
            uint32_t cnt = *(uint32_t*)(grp + 4);
            if (!cnt) continue;
            for (;;) {
                if (!node || node == sent || ++guard > 200000) return;
                uint64_t el = *(uint64_t*)(node + 0x10); if (!el) return;
                int type = ((int (*)(uint64_t))(*(uint64_t**)el)[1])(el);
                uint64_t wdg = ((uint64_t (*)(uint64_t))GrFn(0x1CEA08))(el);
                if (!(type & ~4) && (!wdg || ((int (*)(uint64_t))(*(uint64_t**)wdg)[0x90 / 8])(wdg) != 1)) break;
                q += (uint64_t)*(uint32_t*)(node + 0x24) * 0x2C; g_kc_index += *(uint32_t*)(node + 0x28); node = *(uint64_t*)(node + 8);
            }
            for (g_kc_number = 0; cnt; ++g_kc_number) {
                if (!node || node == sent || ++guard > 200000) return;
                uint64_t el = *(uint64_t*)(node + 0x10); if (!el) return;
                CbQuad(q, el); q += 0xB0; g_kc_index += *(uint32_t*)(node + 0x28); node = *(uint64_t*)(node + 8); --cnt;
            }
        }
        InterlockedIncrement(&g_gk_walks);
    } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; if (!once++) Log("COMBAT Ki bar: quad walk faulted %08lX", GetExceptionCode()); }
}
static __attribute__((noinline)) void __cdecl GoldWalk(uint8_t* obj, uint8_t* base) {
    // the kibar users of this walk (render thread): want() says whether each needs the walk and whether the Ki-break gold owns the bar
    uint32_t any = 0;
    g_kb_fastNow = g_kb_fast != 0; g_rk_diagNow = g_rk_diagNext; g_rk_diagNext = 0;
    g_kb_n = N3CbOrder(&g_cb, N3CB_KIND_KIBAR, 0, g_kb_order, N3CB_MAX);
    for (int i = 0; i < g_kb_n; ++i) {
        const N3CbUser* u = &g_cb.u[g_kb_order[i]]; uint32_t w = N3CB_WALK_WANT;
        if (u->fn) { __try { w = ((N3CbWalkFn)u->fn)(u->ctx); } __except (EXCEPTION_EXECUTE_HANDLER) { w = 0; } }
        any |= w; g_kb_hud[i] = (w & N3CB_WALK_HUD) != 0;
        g_kb_idle[i] = g_kb_fastNow && !w;
    }
    // test12: one rush verdict per walk; signed tick ages (the stamps come from other threads)
    const DWORD now = GetTickCount();
    const int live = (int)g_rk_live; const uint32_t at = (uint32_t)g_rk_at;
    const int nofin = (any & N3CB_WALK_GOLD) != 0, fresh = N3RkFresh(at, now), kiRow = N3TickWithin(now, g_ki_seen, 250);
    for (int i = 0; g_kc_ready && i < g_kc_n; ++i) if (g_kc_bar[i].count && !g_kc_bar[i].drawn) InterlockedIncrement(&g_kc_miss);
    g_kc_ready = g_kc_n = 0;
    // No bar on screen, or the Ki-break gold has it: afterwards the heat starts from nothing. Else it follows the pressure, also back out of the bar.
    if (nofin || !kiRow) memset(&g_kc, 0, sizeof g_kc);
    const float press = N3RkPaint((int)g_rk_vis, at, now, 0) ? CbRushHeat() : 0;
    const int rk = !nofin && kiRow && g_kc_drawOk && N3KcStep(&g_kc, N3KcLook(press), KcPart(now), KcNow());
    g_rk_walkVis = rk;
    g_rk_walkFlags = (nofin ? N3CB_WALK_GOLD : 0) | (live && fresh ? N3CB_WALK_RUSH_OWNS : 0);
    InterlockedExchange(&g_rk_walkQuads, 0); g_rk_nBarQ = 0;
    g_kb_boss = kiRow && (rk || (any & N3CB_WALK_WANT));
    if (g_kb_boss) GoldWalkQuads(obj, base);
    if (g_kc_n) { __try { KcWrite(obj, base); } __except (EXCEPTION_EXECUTE_HANDLER) { g_kc_ready = 0; static int once; if (!once++) Log("RUSHKI: writing the heat faulted %08lX", GetExceptionCode()); } }
    if (any & N3CB_WALK_HUD) HudWalk(obj, base);
    if (!(live && rk)) { g_rk_lastPaint = 0; if (!live) g_rk_logAt = 0; return; }
    // paint log: every walk while there is heat, in its bucket (rush_kicolor_calc.h N3RkWalkWhy)
    const LONG nq = InterlockedExchange(&g_rk_walkQuads, 0);
    const int why = N3RkWalkWhy(fresh, nofin, kiRow, (int)nq);
    InterlockedIncrement(&g_rk_walksN); InterlockedIncrement(&g_rk_whyN[why]);
    if (why == N3RK_WALK_PAINTED) { if (g_rk_lastPaint) { const LONG gap = (LONG)(now - g_rk_lastPaint); if (gap > g_rk_gapMax) g_rk_gapMax = gap; } g_rk_lastPaint = now; }
    else if (why == N3RK_WALK_NO_FILL && g_rk_barLogs < 8 && g_kb_fastNow && !g_rk_diagNow) g_rk_diagNext = 1;  // nothing collected this walk
    else if (why == N3RK_WALK_NO_FILL && g_rk_barLogs < 8) {
        ++g_rk_barLogs;
        Log("RUSHKI paint miss (%s): Ki row drawn, no Ki fill quad matched in UI object %p; %d bar-shaped quads:", "heat", (void*)obj, g_rk_nBarQ);
        for (int i = 0; i < g_rk_nBarQ; ++i)
            Log("RUSHKI paint miss  quad %d: %.1f x %.1f, u0 %.3f v0 %.3f dv %.3f rgba %08X", i, g_rk_barQ[i].w, g_rk_barQ[i].h, g_rk_barQ[i].u0, g_rk_barQ[i].v0, g_rk_barQ[i].dv, g_rk_barQ[i].rgba);
    }
    if (!g_rk_logAt) g_rk_logAt = now;
    if (now - g_rk_logAt >= 5000) {
        static LONG n; if (InterlockedIncrement(&n) <= 200)
            Log("RUSHKI paint (heat %.2f, pressure %.2f, Ki %.0f %%): %ld drawn, %ld not drawn by the game, %ld did not fit; %ld walks: %ld painted, %ld stale, %ld Ki-break gold, %ld Ki row not drawn, %ld Ki fill not matched; longest gap between painted walks %ld ms",
                g_kc.p, press, g_kc.len * 100, InterlockedExchange(&g_kc_draws, 0), InterlockedExchange(&g_kc_miss, 0), InterlockedExchange(&g_kc_nofit, 0), g_rk_walksN, g_rk_whyN[N3RK_WALK_PAINTED], g_rk_whyN[N3RK_WALK_STALE], g_rk_whyN[N3RK_WALK_GOLD], g_rk_whyN[N3RK_WALK_NO_ROW], g_rk_whyN[N3RK_WALK_NO_FILL], g_rk_gapMax);
        g_rk_logAt = now; g_rk_walksN = 0; g_rk_gapMax = 0; for (int i = 0; i < N3RK_WALK_N; ++i) g_rk_whyN[i] = 0;
    }
}
static int HookGoldQuad(void) {  // 1 = the UiQuadBuild vertex tint is hooked
    uint8_t* site = (uint8_t*)(B + Grva(0x1CD7CD));  // mov rax, [rip+X] (g_UiSettings 4BD0AC0); cmp byte [rax+368h], r12b
    int ok = 0;
    __try { ok = Grva(0x1CD7CD) && Grva(0x4BD0AC0) && site[0] == 0x48 && site[1] == 0x8B && site[2] == 0x05 && (uintptr_t)(site + 7) + *(int32_t*)(site + 3) == B + Grva(0x4BD0AC0); }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("COMBAT Ki bar: UiQuadBuild 1CD7CD bytes differ, vertex tint off"); PSkip_Off("Combat", "Ki bar UiQuadBuild 1CD7CD", NULL); return 0; }
    if (!CbClaim((uintptr_t)site, 7, "UiQuadBuild 1CD7CD")) return 0;
    uint8_t* s = CbNear(site);
    if (!s) { Log("COMBAT Ki bar: no near stub for 1CD7CD"); return 0; }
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
    FlushInstructionCache(GetCurrentProcess(), s, (SIZE_T)(p - s));
    N3Page pg;
    if (!N3PageOpen(&pg, site, 16, PAGE_EXECUTE_READWRITE)) { Log("COMBAT Ki bar: UiQuadBuild page not writable, no vertex tint"); return 0; }
    LONG64 o8 = *(volatile LONG64*)site, n8 = o8; uint8_t* nb = (uint8_t*)&n8; nb[0] = 0xE9; *(int32_t*)(nb + 1) = (int32_t)((intptr_t)s - (intptr_t)(site + 5));
    InterlockedCompareExchange64((volatile LONG64*)site, n8, o8);
    N3PageClose(&pg); FlushInstructionCache(GetCurrentProcess(), site, 16);
    uint64_t us = 0; uint8_t f368 = 0xFF; if (GrRd64(Grva(0x4BD0AC0), &us) && us) f368 = *(uint8_t*)(us + 0x368);
    Log("COMBAT Ki bar: vertex tint hook at UiQuadBuild 1CD7CD on (alpha pass flag %u)", f368);
    g_gk_quad_ok = 1; return 1;
}
// The heat is drawn right after the game's own UI draw: a call at each of the two places that record one (a group of quads, one quad), on the
// instruction `call [vtbl+0xB8]` behind the draw. count = the register the code adds to the layer's index position, or 6.
static int KcDrawSite(uint8_t* site, const char* what, const uint8_t* add) {
    uint8_t* s = CbNear(site); if (!s) { Log("RUSHKI: no near stub for %s", what); return 0; }
    uint8_t* p = s; const uint8_t layer = add[1] & 7, cnt = add[1] >> 3 & 7;
    static const uint8_t pre[] = {0x51, 0x52, 0x48, 0x83, 0xEC, 0x28};                // push rcx; push rdx; sub rsp, 28h
    memcpy(p, pre, sizeof pre); p += sizeof pre;
    *p++ = 0x48; *p++ = 0x89; *p++ = (uint8_t)(0xC1 | layer << 3);                    // mov rcx, layer
    if (add[0] == 0x01) { *p++ = 0x89; *p++ = (uint8_t)(0xC2 | cnt << 3); }           // mov edx, count
    else { *p++ = 0xBA; *(uint32_t*)p = 6; p += 4; }                                  // mov edx, 6
    *p++ = 0x48; *p++ = 0xB8; *(uint64_t*)p = (uint64_t)KcAfterDraw; p += 8; *p++ = 0xFF; *p++ = 0xD0;
    static const uint8_t post[] = {0x48, 0x83, 0xC4, 0x28, 0x5A, 0x59, 0x48, 0x8B, 0x01, 0xFF, 0xA0, 0xB8, 0x00, 0x00, 0x00};  // add rsp, 28h; pop rdx; pop rcx; mov rax, [rcx]; jmp [rax+B8h]
    memcpy(p, post, sizeof post); p += sizeof post; FlushInstructionCache(GetCurrentProcess(), s, (SIZE_T)(p - s));
    N3Page pg; if (!N3PageOpen(&pg, site, 8, PAGE_EXECUTE_READWRITE)) { Log("RUSHKI: %s page not writable", what); return 0; }
    LONG64 o8 = *(volatile LONG64*)site, n8 = o8; uint8_t* nb = (uint8_t*)&n8; nb[0] = 0xE8; *(int32_t*)(nb + 1) = (int32_t)((intptr_t)s - (intptr_t)(site + 5)); nb[5] = 0x90;
    const int ok = InterlockedCompareExchange64((volatile LONG64*)site, n8, o8) == o8;
    N3PageClose(&pg); FlushInstructionCache(GetCurrentProcess(), site, 8);
    return ok;
}
static int HookKcDraw(void) {
    uint8_t *many = (uint8_t*)(B + Grva(0x1D050D)), *one = (uint8_t*)(B + Grva(0x1590D8)); int ok = 0;
    __try {  // 01 /r 58 = add [layer+58h], count; 83 /0 58 06 = add [layer+58h], 6; the layer and the count sit in registers a call keeps (rbx rbp rsi rdi)
        #define KC_KEPT(r) ((r) == 3 || (r) >= 5)
        ok = Grva(0x1D050D) && Grva(0x1590D8) && Grva(0x1D42D8) && many[0] == 0xFF && many[1] == 0x92 && *(uint32_t*)(many + 2) == 0xB8 && one[0] == 0xFF && one[1] == 0x90 && *(uint32_t*)(one + 2) == 0xB8 &&
             many[-6] == 0x01 && many[-4] == 0x58 && many[-5] >> 6 == 1 && KC_KEPT(many[-5] & 7) && KC_KEPT(many[-5] >> 3 & 7) && (many[-7] & 0xF0) != 0x40 &&
             one[-10] == 0x83 && one[-8] == 0x58 && one[-9] >> 3 == 8 && KC_KEPT(one[-9] & 7);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("RUSHKI: the UI's draw places (1D050D, 1590D8, 1D42D8) are not there: no heat on the Ki bar, it stays stock"); PSkip_Off("Combat", "Ki bar heat 1D050D / 1590D8", NULL); return 0; }
    if (!CbClaim((uintptr_t)many, 6, "UI group draw 1D050D") || !CbClaim((uintptr_t)one, 6, "UI quad draw 1590D8")) return 0;
    if (!KcDrawSite(many, "UI group draw", many - 6) || !KcDrawSite(one, "UI quad draw", one - 10)) return 0;
    Log("RUSHKI: the heat on the boss Ki bar is drawn behind the UI's own draws (1D050D, 1590D8)");
    return 1;
}
// Both tint hooks are in and the walk's element-widget getter 1CEA08 is found on this build: a boss Ki bar colour can be painted.
static int KiTintReady(void) { return g_gk_site_ok && g_gk_quad_ok && Grva(0x1CEA08) != 0; }
static volatile LONG g_kb_state;
static int CbKibarInstall(const char* why) {
    if (InterlockedCompareExchange(&g_kb_state, 1, 0) == 0) {
        HookGoldKi(); HookGoldQuad();
        if (KiTintReady()) g_kc_drawOk = HookKcDraw();
        if (KiTintReady()) { InterlockedOr(&g_cb_caps, N3CB_CAP_KIBAR | N3CB_CAP_HUDWALK); Log("COMBAT Ki bar: tint on for %s", why ? why : "?"); }
        else Log("COMBAT Ki bar: not on this game version (%s%s%s not usable; %s): the bar stays stock", g_gk_site_ok ? "" : "Ki row call site 1D220C1 ",
                 g_gk_quad_ok ? "" : "UiQuadBuild 1CD7CD ", Grva(0x1CEA08) ? "" : "element widget getter 1CEA08", why ? why : "?");
    }
    return KiTintReady();
}
