// combat_kibar.h - the boss Ki bar draw (moved here from training/training_gold_ki.h: the Ki row style hook 1D220C1, the UiQuadBuild
// vertex tint 1CD7CD, the quad walk, the Ki fill matcher and tint, and the Boss Rush speed-event colours). Included once by combat.c.
// Training's gold Ki bar (GoldKiBar learner, the Ki-break gold, its test aids) is a kibar user: it paints through the same walk.
// Paint order per quad: users below order 200 (Training's Ki-break gold), the Boss Rush colour (200), users from 200 on (GoldKiBar);
// the first painter that returns 1 owns the quad.
#include "rush_kicolor_calc.h"  // Boss Rush speed-event Ki bar colours (pure)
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
static uint32_t CbKiRowSeen(void) { return (uint32_t)g_ki_seen; }
static int g_gk_site_ok, g_gk_quad_ok;  // both needed to paint the boss Ki bar
static int HookGoldKi(void) {  // the Ki row call site: call 5D4434 (KiBarStyle) -> KiStyleHook
    uint8_t* site = (uint8_t*)(B + Grva(0x1D220C1));
    int ok = 0;
    __try { ok = Grva(0x1D220C1) && site[0] == 0xE8 && (uintptr_t)(site + 5) + *(int32_t*)(site + 1) == B + Grva(0x5D4434); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("COMBAT Ki bar: call site 1D220C1 is not 'call 5D4434', not hooked"); PSkip_Off("Combat", "Ki bar call site 1D220C1", NULL); return 0; }
    if (!CbClaim((uintptr_t)site, 5, "Ki row 1D220C1")) return 0;
    uint8_t* stub = CbNear(site);
    if (!stub) { Log("COMBAT Ki bar: no near stub"); return 0; }
    stub[0] = 0x48; stub[1] = 0xB8; *(uint64_t*)(stub + 2) = (uint64_t)KiStyleHook; stub[10] = 0xFF; stub[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 12);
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
    const float* f = (const float*)q; float y0 = f[1], y1 = f[22 + 1], v0 = f[4], v2 = f[22 + 4];
    float h = y0 > y1 ? y0 - y1 : y1 - y0, dv = v2 - v0, w = f[11] - f[0]; if (w < 0) w = -w;
    // size test by SHAPE (881 x 12 = 73:1), not absolute pixels (a non-default resolution / UI scale)
    int shape = (h > 10.0f && h < 14.0f) || (h > 1.0f && w > 100.0f && w / h > 55.0f && w / h < 95.0f);
    return shape && dv > 0.045f && dv < 0.070f && v0 > want - 0.010f && v0 < want + 0.010f;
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
// Boss Rush speed-event colour (rush_kicolor_calc.h): CbRushKiTick (game thread, combat_rush.h) stores the decision + its time; the
// render thread paints it only while it is fresh and the Ki-break gold is not on.
static volatile LONG g_rk_vis, g_rk_at, g_rk_live;
// test12 flicker fix: the rush verdict is taken ONCE per UI walk with the signed freshness test (N3RkFresh) and every quad of that walk uses it.
static int g_rk_walkVis; static N3RkRgb g_rk_walkRgb; static uint32_t g_rk_walkFlags;
// test11/12 paint log: per walk, how many boss Ki fill quads took the rush colour (N3RK_WALK_* buckets; one RUSHKI paint line per 5 s).
static volatile LONG g_rk_walkQuads, g_rk_walksN, g_rk_gapMax, g_rk_whyN[N3RK_WALK_N]; static volatile DWORD g_rk_lastPaint, g_rk_logAt;
static struct { float w, h, u0, v0, dv; uint32_t rgba; } g_rk_barQ[6]; static int g_rk_nBarQ, g_rk_barLogs;
static volatile LONG g_gk_walks;
static int CbRushQuad(uint8_t* q) {  // the Boss Rush colour of this walk on a Ki fill quad; 1 = painted
    if (!g_rk_walkVis) return 0;
    if (KiFillTint(q, g_rk_walkRgb.r, g_rk_walkRgb.g, g_rk_walkRgb.b)) { InterlockedIncrement(&g_rk_walkQuads); return 1; }
    const float* f = (const float*)q; float w = f[11] - f[0], h = f[1] - f[23]; if (w < 0) w = -w; if (h < 0) h = -h;
    if (g_rk_barLogs < 8 && g_rk_nBarQ < 6 && w > 100.0f && h > 0.5f && w / h > 20.0f && w / h < 150.0f) {  // diag only
        g_rk_barQ[g_rk_nBarQ].w = w; g_rk_barQ[g_rk_nBarQ].h = h; g_rk_barQ[g_rk_nBarQ].u0 = f[3]; g_rk_barQ[g_rk_nBarQ].v0 = f[4];
        g_rk_barQ[g_rk_nBarQ].dv = f[22 + 4] - f[4]; g_rk_barQ[g_rk_nBarQ].rgba = *(uint32_t*)(q + 0x24); ++g_rk_nBarQ;
    }
    return 0;
}
static int g_kb_order[N3CB_MAX], g_kb_n;  // this walk's painters (render thread)
static void CbQuad(uint8_t* q, uint64_t el) {
    int rushDone = 0;
    for (int i = 0; i < g_kb_n; ++i) {
        const N3CbUser* u = &g_cb.u[g_kb_order[i]];
        if (!rushDone && u->order >= 200) { rushDone = 1; if (CbRushQuad(q)) return; }
        int r = 0;
        __try { r = ((N3CbQuadFn)u->fn2)(u->ctx, q, el, g_rk_walkFlags); } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
        if (r) return;
    }
    if (!rushDone) CbRushQuad(q);
}
static void GoldWalkQuads(uint8_t* obj, uint8_t* base) {
    __try {
        // pc/jumpfix2 d86350e: walk from the alpha pass's real vertex base (rbp at 1CD7CD) and skip non-quad nodes only at the START of a
        // group, then cnt consecutive quads, as the native alpha pass does.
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
                uint64_t wdg = ((uint64_t (*)(uint64_t))GrFn(0x1CEA08))(el);
                if (!(type & ~4) && (!wdg || ((int (*)(uint64_t))(*(uint64_t**)wdg)[0x90 / 8])(wdg) != 1)) break;
                q += (uint64_t)*(uint32_t*)(node + 0x24) * 0x2C; node = *(uint64_t*)(node + 8);
            }
            while (cnt) {
                if (!node || node == sent || ++guard > 200000) return;
                uint64_t el = *(uint64_t*)(node + 0x10); if (!el) return;
                CbQuad(q, el); q += 0xB0; node = *(uint64_t*)(node + 8); --cnt;
            }
        }
        InterlockedIncrement(&g_gk_walks);
    } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; if (!once++) Log("COMBAT Ki bar: quad walk faulted %08lX", GetExceptionCode()); }
}
static __attribute__((noinline)) void __cdecl GoldWalk(uint8_t* obj, uint8_t* base) {
    // the kibar users of this walk (render thread): want() says whether each needs the walk and whether the Ki-break gold owns the bar
    uint32_t any = 0;
    g_kb_n = N3CbOrder(&g_cb, N3CB_KIND_KIBAR, 0, g_kb_order, N3CB_MAX);
    for (int i = 0; i < g_kb_n; ++i) {
        const N3CbUser* u = &g_cb.u[g_kb_order[i]]; uint32_t w = N3CB_WALK_WANT;
        if (u->fn) { __try { w = ((N3CbWalkFn)u->fn)(u->ctx); } __except (EXCEPTION_EXECUTE_HANDLER) { w = 0; } }
        any |= w;
    }
    // test12: one rush verdict per walk; signed tick ages (the stamps come from other threads)
    const DWORD now = GetTickCount();
    const int want = (int)g_rk_vis, live = (int)g_rk_live; const uint32_t at = (uint32_t)g_rk_at;
    const int nofin = (any & N3CB_WALK_GOLD) != 0, fresh = N3RkFresh(at, now);
    const int rk = N3RkPaint(want, at, now, nofin);
    const int kiRow = N3TickWithin(now, g_ki_seen, 250);
    g_rk_walkVis = rk; g_rk_walkRgb = N3RkColor(rk, now);
    g_rk_walkFlags = (nofin ? N3CB_WALK_GOLD : 0) | (live && fresh ? N3CB_WALK_RUSH_OWNS : 0);
    InterlockedExchange(&g_rk_walkQuads, 0); g_rk_nBarQ = 0;
    if (kiRow && (rk || (any & N3CB_WALK_WANT))) GoldWalkQuads(obj, base);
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
// Both tint hooks are in and the walk's element-widget getter 1CEA08 is found on this build: a boss Ki bar colour can be painted.
static int KiTintReady(void) { return g_gk_site_ok && g_gk_quad_ok && Grva(0x1CEA08) != 0; }
static volatile LONG g_kb_state;
static int CbKibarInstall(const char* why) {
    if (InterlockedCompareExchange(&g_kb_state, 1, 0) == 0) {
        HookGoldKi(); HookGoldQuad();
        if (KiTintReady()) { InterlockedOr(&g_cb_caps, N3CB_CAP_KIBAR); Log("COMBAT Ki bar: tint on for %s", why ? why : "?"); }
        else Log("COMBAT Ki bar: not on this game version (%s%s%s not usable; %s): the bar stays stock", g_gk_site_ok ? "" : "Ki row call site 1D220C1 ",
                 g_gk_quad_ok ? "" : "UiQuadBuild 1CD7CD ", Grva(0x1CEA08) ? "" : "element widget getter 1CEA08", why ? why : "?");
    }
    return KiTintReady();
}
