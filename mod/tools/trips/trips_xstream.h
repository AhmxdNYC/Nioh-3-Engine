// trips_xstream.h - the cross-world stream window's game patches and hooks, its ticks, ini and debug commands (C2). MOVED from
// training/dark_realm.h (compiled into Nioh3DarkRealm.dll until C2; step 4c, TASK #195675). Sections as before (trips.c asks for each);
// no include guard on the sections: each site asks for one.
// The API table is once-only (dr_api.h). Step 4a registers the 3B3A28 callback and the
// pump ticks through Common (mod/common/site_hooks.h). Step 4b parses the debug commands here.
// Training does not include this header; it binds these through the tool's Nioh3Trips_Xw* exports.
#ifndef N3_DARK_REALM_API
#define N3_DARK_REALM_API
#include "../../shared/abi/darkrealm_abi.h"
static DarkRealmApi g_dr_api;
#endif
#if defined(N3_DR_AREA)
// [ArenaSwap] CrossWorldAreaObjSkipMs = N (default 0 = off): during a cross-world switch (fnow / oworld), once the TARGET world is current, stage
// init state is 5 and the mission sequencer is in state 5 (MissionLoadStep) or 8 (both wait LoadIsLoadEnd), a 3B3A28(.., area -1) result of 0 is
// reported as 1 after N ms. The placeable loads are not cancelled; they keep streaming in like during normal play. State 4 (old world, before the
// unload) and calls for a single area are never touched.
static int g_cfg_xaoold = 0;  // pc2 8256 (unused after merge: HEAD CrossWorldForceCells covers the old-world gate)
// Common calls the original once, then this callback (the only 3B3A28 callback, registration order).
static __attribute__((noinline)) uint8_t DrAorCb(uint64_t s, uint8_t force, int32_t area, uint8_t r) {
    if (r || area != -1 || !g_xs.on || g_xs.target < 0) return r;
    __try {
        uint32_t q = *(volatile uint32_t*)(B + Grva(0x45BA21C)); uint64_t sm = StageMgr();
        if (g_cfg_xforce && q == 4 && sm && s == sm && *(uint8_t*)(sm + 0x500) == g_xs.w0 && g_xs.w0 != (uint8_t)g_xs.target) {  // old world before the unload: don't wait for its placeables
            if (!g_xs.oldSkips++) { int b, p; AreaObjPending(&b, &p); Log("XSTREAM %s +%lu ms: old-world area-objects wait skipped (CrossWorldForceCells, %d cells blocking, %d placeable loads)", g_xs.tag, GetTickCount() - g_xs.t0, b, p); }
            return 1;
        }
        if (g_cfg_xaoskip <= 0) return r;
        if ((q != 5 && q != 8) || !sm || s != sm || *(uint8_t*)(sm + 0x500) != (uint8_t)g_xs.target || *(uint8_t*)(sm + 0x500 + 0x389) != 5) return r;
        DWORD now = GetTickCount();
        if (!g_xs.tAo) { g_xs.tAo = now; return r; }
        if (now - g_xs.tAo < (DWORD)g_cfg_xaoskip) return r;
        if (g_xs.aoSkips++ < 3) { int b, p; AreaObjPending(&b, &p); Log("XSTREAM %s +%lu ms: area-objects gate passed by CrossWorldAreaObjSkipMs %d (seq state %u, %d cells blocking, %d placeable loads in flight)", g_xs.tag, now - g_xs.t0, g_cfg_xaoskip, q, b, p); }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return r; }
}
static int CellCapSet(int n) {  // returns 1 when both imm8 now hold n
    static const uint8_t a0[] = {0x83, 0xF8}, a1[] = {0x0F, 0x8D, 0x3D, 0x01, 0x00, 0x00}, b0[] = {0x48, 0x83, 0xBB, 0x48, 0x1B, 0x00, 0x00}, b1[] = {0x0F, 0x83, 0x2F, 0x01, 0x00, 0x00};
    uint8_t* pa = (uint8_t*)(B + Grva(0x31E0B2)); uint8_t* pb = (uint8_t*)(B + Grva(0x31E0BB));
    if (n < 1 || n > 0x7F) return 0;
    if (memcmp(pa, a0, 2) || memcmp(pa + 3, a1, 6) || memcmp(pb, b0, 7) || memcmp(pb + 8, b1, 6)) { Log("XSTREAM cell cap: bytes at 31E0B2/31E0BB differ (game version?), not patched"); PSkip_Off("Training", "XSTREAM cell cap 31E0B2/31E0BB", "CrossWorldCellLoads");  /* #163749 */ return 0; }
    if (pa[2] == n && pb[7] == n) return 1;
    DWORD old; if (!VirtualProtect(pa, 0x18, PAGE_EXECUTE_READWRITE, &old)) return 0;
    pa[2] = (uint8_t)n; pb[7] = (uint8_t)n;  // single-byte stores: the game thread sees the old or the new immediate, never a torn instruction
    VirtualProtect(pa, 0x18, old, &old); FlushInstructionCache(GetCurrentProcess(), pa, 0x18);
    Log("XSTREAM cell load cap -> %d (31E0B4 / 31E0C2)", n);
    return 1;
}
static __attribute__((noinline)) int CellStats(uint64_t* n, uint64_t* ready, uint64_t* loading, uint64_t* relq, uint64_t* m) {
    uint64_t s = StageMgr(), a = 0, b = 0; *n = *ready = *loading = *relq = *m = 0;
    if (!s || !Rd64(s + 0x500 + 0x60, n)) return 0;
    if (Rd64(s + 0x19C0, &a) && Rd64(s + 0x19C8, &b) && b >= a && b - a < 0x10000) *loading = (b - a) / 4;
    if (Rd64(s + 0x1AA8, &a) && Rd64(s + 0x1AB0, &b) && b >= a && b - a < 0x10000) *relq = (b - a) / 4;
    Rd64(s + 0x1B48, m);
    for (uint64_t i = 0; i < *n && i < 256; ++i) {
        uint64_t e = 0;
        __try { e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x500 + 0x40, i); if (e && *(uint8_t*)(e + 0xE8)) ++*ready; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }
    return 1;
}
// pc2 #6801: [ArenaSwap] CrossWorldLoaderGateSkip = bit mask (default 0; 1 = G9 only). NOT a gain on pc2: state 5 ends ~8 s earlier but state 6 (223C53C waits until every node of a list at 1C1C61C has +0x138 == 8, ~+24 s) then holds the same total; also skipping that wait (tried, jne at 223C55A) hangs the game at sequencer state 0xF. LoadIsLoadEnd gate G9 (3B3424: 46518() != 0 && 3B2970() != 0, jne at 3B3523 = 75 6E) blocks the mission sequencer states 5 and 8
// while the resource loader [475A420] has +0x248 / +0x249 set (placeable / area loads still queued): measured on pc2 it alone holds state 5 for ~12 s after the stage is ready (+11 -> +23.6 s) and
// state 8 for ~3 s, i.e. the control lock after a cross-world Fight now. NOPs the 2-byte jne from the world request until the switch has streamed (XsEnd, <= 60 s); loads keep running in the background.
static int g_cfg_xlgs = 0;
static const struct { uint32_t rva; uint8_t jcc, rel; int bit; const char* name; } k_lgs[] = {
    {0x3B3523, 0x75, 0x6E, 1, "G9 loader busy (3B2970)"},
};
static __attribute__((noinline)) int LoaderGatePatch(int on) {
    int ok = 0;
    for (int i = 0; i < (int)(sizeof k_lgs / sizeof k_lgs[0]); ++i) {
        if (!(g_cfg_xlgs & k_lgs[i].bit)) continue;
        uint8_t* pa = (uint8_t*)(B + Grva(k_lgs[i].rva)); DWORD old; int done = 0;
        __try {
            if (on && !(pa[0] == k_lgs[i].jcc && pa[1] == k_lgs[i].rel)) { Log("XSTREAM loader gate %s: bytes at %X are %02X %02X, left alone", k_lgs[i].name, k_lgs[i].rva, pa[0], pa[1]); continue; }
            if (!on && !(pa[0] == 0x90 && pa[1] == 0x90)) continue;
            if (VirtualProtect(pa, 2, PAGE_EXECUTE_READWRITE, &old)) { *(volatile uint16_t*)pa = on ? 0x9090 : (uint16_t)(k_lgs[i].jcc | (k_lgs[i].rel << 8)); VirtualProtect(pa, 2, old, &old); FlushInstructionCache(GetCurrentProcess(), pa, 2); done = 1; }
        } __except (EXCEPTION_EXECUTE_HANDLER) { }
        if (done) { ok = 1; Log("XSTREAM loader gate %s (%X) %s", k_lgs[i].name, k_lgs[i].rva, on ? "skipped" : "restored"); }
    }
    return ok;
}
// pc2 placeable-skip: [ArenaSwap] CrossWorldPlaceableSkip = 1 (default 0 = no patch at all, byte-identical): while a cross-world switch runs, placeables
// of the OLD world, and of the NEW world outside the row's arena cells (tsv col 17 wl_cells, else col 16), are not queued on the loader.
// Static facts (Nioh3.exe .text from the fl-bin memory dump, capstone): PlaceableCollisionUpdate D8E00(o = cell object list, ctx) walks the placeables
// of o (+0x180, 16-byte entries); placeable state +0x10D: 0 = not loaded, 3 = load in flight, 5 = loaded. D90B6 movzx eax,[r13+10D]; D90BE test al,al;
// D90C0 je D91FA (0F 84 rel32) is the ONLY entry into the state-0 load block D91FA..D9EF2 (no other jmp/jcc in .text targets that range).
// Both queue sites are inside it: D97E0/D97E8 (shared resource record via D8D90: alloc node, push on loader [475A420]+0x1D8, +0x1E0++, +0x24A = 1,
// record +0x10D = 3, [o]+0x1EC++) and D9EBF/D9EC7 (own resource: 5CE980 push on +0x1D8, +0x24A = 1, placeable +0x10D = 3, o+0x1EC++).
// o = [ctx+0x30]'s +0x30 = D8E00's rcx; e = [o] is the stage cell entry (567A90: [e] & 0xF == 1), cell id = [e] >> 4 (same ids as StageLog / CELLREQ).
// Skip = the native 'not eligible this frame' exit of the state-0 block (D9260 je D9EF2): nothing allocated or queued, +0x10D stays 0, o+0x1EC
// (gate G8 3B3A28) is never incremented, loader +0x24A not set, the placeable is re-evaluated next frame and loads normally once the window closes.
// Patch: the rel32 of D90C0 is retargeted (one locked 4-byte write) to a near stub that calls PsFilter(o, placeable) and jumps to D91FA or D9EF2.
// Window: from XsStart (world request) until the target world is current with stage 5, mission seq state not 4/5/8 and GAMESTATE[2] == 0, XsEnd,
// or CrossWorldPlaceableSkipMaxMs (default 20000). Loads queued BEFORE the window are not cancelled.
static int g_cfg_pskip = 0, g_cfg_pskip_max = 20000;
// pc #8552 (user: "skip them all except what the arena needs"; branch pc/near-arena-only): [ArenaSwap] NearArenaOnly = 1 uses the same D90C0 hook as
// CrossWorldPlaceableSkip, but decides by DISTANCE instead of by cell: during a cross-world Fight now a NEW-world placeable (inside the arena cells too) is
// queued only if it lies within NearArenaRadius (game units = cm; default 15000 = 150 m) of the row's player spawn OR boss spawn point (distance from the
// placeable centre +0x80 minus half its scaled extent |+0x90 * +0x70| / 2, so big terrain pieces that reach the arena still count as near); old-world
// placeables are not queued at all. Why: StageAreasObjectsReady (G8 3B3A28, also the hold's XArenaClear) calls a cell blocking while its area object o has
// o+0x1EC != 0 (placeable loads in flight, ++ at D97E8/D9EC7 when queued, -- in 2007E4), o+0x1F0 == 0 or entry+0x1C0 != 0; on Shingen 3 arena cells carry
// ~3100 queued placeables (pc2 #8542) draining through manager A at 10 in flight. Far placeables held in state 0 are never counted in o+0x1EC, so the cells
// stop blocking as soon as the NEAR set is in and the cross-world hold (AreaWaitCrossMs) ends there instead of at the cap. The window stays open until the
// player has control and the fade-in is done, then the far ones stream normally; NearArenaMaxMs (default 40000) caps it. 0 (default) = off, nothing patched.
static int g_cfg_far = 0, g_cfg_far_radius = 15000, g_cfg_far_max = 40000;
static float g_ps_c[3], g_ps_c2[3]; static int g_ps_far;  // g_ps_far: this window uses the radius rule (player spawn g_ps_c, boss spawn g_ps_c2)
static volatile LONG g_ps_near, g_ps_farn, g_ps_nlog, g_ps_flog;
// g_ps_row: trips_xobjs.h (C2 host edit: the return home sets it too, and is compiled before this section)
static DrPs g_ps;
static volatile LONG g_ps_old, g_ps_new, g_ps_allow, g_ps_logged, g_ps_hooked;
// pc #8552 diagnostics: what each blocking cell waits on (G8 flags): area object o = [entry+0x30]: o+0x1F0 (setup done), o+0x1EC (placeable loads in flight),
// entry+0x1C0 (pending count on the entry); cell id = [[o]] >> 4.
static __attribute__((noinline)) void AreaObjDetail(const char* why) {
    uint64_t s = StageMgr(), n = 0; if (!s || !Rd64(s + 0x560, &n)) return;
    char buf[640]; int k = 0, nb = 0;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            uint64_t a = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(s + 0x540, i), o, e = 0; if (!a) continue;
            o = *(uint64_t*)(a + 0x30); if (!o) continue;
            uint8_t f = *(uint8_t*)(o + 0x1F0); int32_t c = *(int32_t*)(o + 0x1EC), x = *(int32_t*)(a + 0x1C0);
            if (f && !c && !x) continue;
            ++nb; Rd64(o, &e); uint32_t id = 0; if (e) id = *(uint32_t*)e >> 4;
            if (k < (int)sizeof buf - 64) k += snprintf(buf + k, sizeof buf - k, " [%u 1F0=%u 1EC=%d 1C0=%d]", id, f, c, x);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    buf[k] = 0; const uint8_t* gs = GameState();
    Log("AREAOBJ %s: %d of %llu cells blocking%s; GAMESTATE[2] %u, seq state %u%s", why, nb, (unsigned long long)n, k ? buf : "", gs ? gs[2] : 0xFF, *(volatile uint32_t*)(B + Grva(0x45BA21C)),
        g_ps.on && g_ps_far ? "; NearArenaOnly window open" : "");
}
static float PsDist(uint64_t pl) {  // placeable -> nearer of the player / boss spawn point, minus half the scaled extent, >= 0
    const float* p = (const float*)(pl + 0x80); const float* sc = (const float*)(pl + 0x70); const float* ex = (const float*)(pl + 0x90);
    float dx = p[0] - g_ps_c[0], dy = p[1] - g_ps_c[1], dz = p[2] - g_ps_c[2], d1 = dx * dx + dy * dy + dz * dz;
    dx = p[0] - g_ps_c2[0]; dy = p[1] - g_ps_c2[1]; dz = p[2] - g_ps_c2[2]; float d2 = dx * dx + dy * dy + dz * dz;
    float ex0 = ex[0] * sc[0], ex1 = ex[1] * sc[1], ex2 = ex[2] * sc[2];
    float d = __builtin_sqrtf(d1 < d2 ? d1 : d2) - 0.5f * __builtin_sqrtf(ex0 * ex0 + ex1 * ex1 + ex2 * ex2);
    return d != d ? 0.0f : d < 0.0f ? 0.0f : d;  // NaN -> 0 (= keep: load it)
}
static __attribute__((noinline)) uint8_t PsFilter(uint64_t o, uint64_t pl) {  // called from the stub on the KIDSTS stage-update thread(s): 1 = do not queue this placeable now
    if (!g_ps.on) return 0;
    __try {
        uint64_t s = Grva(0x45B9E58) ? *(volatile uint64_t*)(B + Grva(0x45B9E58)) : 0; if (!s || !o) return 0;  // #194914: 0 = not on this build
        uint8_t w = *(volatile uint8_t*)(s + 0x500);
        uint64_t e = *(volatile uint64_t*)o; if (!e) return 0;
        uint32_t id = *(volatile uint32_t*)e >> 4;
        int old = w == g_ps.w0, skip = old;
        if (!old && w == g_ps.target && g_ps_far) {
            float d = PsDist(pl); skip = d > (float)g_cfg_far_radius;
            InterlockedIncrement(skip ? &g_ps_farn : &g_ps_near);
            if (InterlockedIncrement(skip ? &g_ps_flog : &g_ps_nlog) <= 6) { const float* p = (const float*)(pl + 0x80);
                Log("PSKIP %s +%lu ms: FAR %s cell %u placeable %llX at %.0f %.0f %.0f, %.0f from the player/boss spawn (radius %d)", g_ps.tag, GetTickCount() - g_ps.t0, skip ? "held" : "kept (near)", id, (unsigned long long)pl, p[0], p[1], p[2], d, g_cfg_far_radius); }
            if (!skip) return 0;
            InterlockedIncrement(&g_ps_new); return 1;
        }
        if (!old && w == g_ps.target && g_ps.nwl) { skip = 1; for (int i = 0; i < g_ps.nwl; ++i) if (g_ps.wl[i] == id) { skip = 0; break; } }
        if (!skip) { InterlockedIncrement(&g_ps_allow); return 0; }
        InterlockedIncrement(old ? &g_ps_old : &g_ps_new);
        if (InterlockedIncrement(&g_ps_logged) <= 8) Log("PSKIP %s +%lu ms: %s-world cell %u (world 0x%02X) placeable %llX not queued (tid %lu)", g_ps.tag, GetTickCount() - g_ps.t0, old ? "old" : "new", id, w, (unsigned long long)pl, GetCurrentThreadId());
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int PsHook(void) {  // installs the D90C0 retarget once (only when CrossWorldPlaceableSkip = 1)
    static const uint8_t pre_v[16] = {0x41, 0x0F, 0xB6, 0x85, 0x0D, 0x01, 0x00, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0x34, 0x01, 0x00, 0x00};
    static const uint8_t pre_d[16] = {0x41, 0x0F, 0xB6, 0x87, 0x0D, 0x01, 0x00, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0x34, 0x01, 0x00, 0x00};
    static const uint8_t ld3a_v[8] = {0x41, 0xC6, 0x87, 0x0D, 0x01, 0x00, 0x00, 0x03};
    static const uint8_t ld3a_d[9] = {0x41, 0xC6, 0x84, 0x24, 0x0D, 0x01, 0x00, 0x00, 0x03};
    static const uint8_t ld3b_v[8] = {0x41, 0xC6, 0x85, 0x0D, 0x01, 0x00, 0x00, 0x03};
    static const uint8_t ld3b_d[8] = {0x41, 0xC6, 0x87, 0x0D, 0x01, 0x00, 0x00, 0x03};
    static const uint8_t tgt_v[7]  = {0x49, 0x8B, 0x85, 0xB8, 0x00, 0x00, 0x00};
    static const uint8_t tgt_d[7]  = {0x49, 0x8B, 0x87, 0xB8, 0x00, 0x00, 0x00};
    uint8_t* site = (uint8_t*)(B + Grva(0xD90B6));
    int use_r15 = 0;
    __try {
        const int v_ok = Grva(0xD90B6) && !memcmp(site, pre_v, 16) && !memcmp((void*)(B + Grva(0xD97E0)), ld3a_v, 8) && !memcmp((void*)(B + Grva(0xD9EBF)), ld3b_v, 8) && !memcmp((void*)(B + Grva(0xD91FA)), tgt_v, 7) && !memcmp((void*)(B + Grva(0xD9EF2)), tgt_v, 7);
        const int d_ok = Grva(0xD90B6) && !memcmp(site, pre_d, 16) && !memcmp((void*)(B + Grva(0xD97E0)), ld3a_d, 9) && !memcmp((void*)(B + Grva(0xD9EBF)), ld3b_d, 8) && !memcmp((void*)(B + Grva(0xD91FA)), tgt_d, 7) && !memcmp((void*)(B + Grva(0xD9EF2)), tgt_d, 7);
        if (!v_ok && !d_ok) {
            Log("PSKIP: bytes at D90B6/D97E0/D9EBF/D91FA/D9EF2 differ (game version or another patch), CrossWorldPlaceableSkip disabled"); PSkip_Off("Training", "PSKIP D90B6", g_cfg_pskip ? "CrossWorldPlaceableSkip" : "NearArenaOnly");  /* #163749 */ return 0; }
        use_r15 = d_ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PSKIP: site not readable, disabled"); return 0; }
    uint8_t* st = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site + 0x70000000 && !st; a += 0x10000)
        st = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!st) { Log("PSKIP: no near stub, disabled"); return 0; }
    // entered with al == 0 (placeable state 0), rsp 16-aligned (D8E00/4F510 body: 7 pushes + sub 240h), this = [rsp+40h] (v2.02) / [rsp+50h] (DLC2); r10 and volatiles preserved
    static const uint8_t c0_save[] = {
        0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,           // push rcx rdx r8 r9 r10 r11 (30h)
        0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00,                             // sub rsp,80h (20h shadow + 6 xmm), rsp stays 16-aligned
        0x0F, 0x11, 0x44, 0x24, 0x20, 0x0F, 0x11, 0x4C, 0x24, 0x30, 0x0F, 0x11, 0x54, 0x24, 0x40,
        0x0F, 0x11, 0x5C, 0x24, 0x50, 0x0F, 0x11, 0x64, 0x24, 0x60, 0x0F, 0x11, 0x6C, 0x24, 0x70 };  // movups [rsp+20h..70h], xmm0..xmm5
    static const uint8_t c0_args_v[] = {
        0x48, 0x8B, 0x8C, 0x24, 0xF0, 0x00, 0x00, 0x00,                       // mov rcx,[rsp+0F0h] (= D8E00's [rsp+40h] = o)
        0x4C, 0x89, 0xEA,                                                     // mov rdx,r13 (placeable)
        0x48, 0xB8 };                                                         // mov rax, imm64 (PsFilter)
    static const uint8_t c0_args_d[] = {
        0x48, 0x8B, 0x8C, 0x24, 0x00, 0x01, 0x00, 0x00,                       // mov rcx,[rsp+100h] (= 4F510's [rsp+50h] = o)
        0x4C, 0x89, 0xFA,                                                     // mov rdx,r15 (placeable)
        0x48, 0xB8 };                                                         // mov rax, imm64 (PsFilter)
    static const uint8_t c1[] = {
        0xFF, 0xD0,                                                           // call rax
        0x84, 0xC0,                                                           // test al,al (flags survive the restores below)
        0x0F, 0x10, 0x44, 0x24, 0x20, 0x0F, 0x10, 0x4C, 0x24, 0x30, 0x0F, 0x10, 0x54, 0x24, 0x40,
        0x0F, 0x10, 0x5C, 0x24, 0x50, 0x0F, 0x10, 0x64, 0x24, 0x60, 0x0F, 0x10, 0x6C, 0x24, 0x70,  // movups xmm0..xmm5
        0x48, 0x8D, 0xA4, 0x24, 0x80, 0x00, 0x00, 0x00,                       // lea rsp,[rsp+80h]
        0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59,           // pop r11 r10 r9 r8 rdx rcx
        0x75, 0x0E,                                                           // jnz skip
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };                                 // jmp [rip] -> D91FA (load block), then skip: jmp [rip] -> D9EF2
    int k = 0;
    memcpy(st + k, c0_save, sizeof c0_save); k += sizeof c0_save;
    memcpy(st + k, use_r15 ? c0_args_d : c0_args_v, sizeof c0_args_v); k += sizeof c0_args_v;
    *(uint64_t*)(st + k) = (uint64_t)PsFilter; k += 8;
    memcpy(st + k, c1, sizeof c1); k += sizeof c1; *(uint64_t*)(st + k) = B + Grva(0xD91FA); k += 8;
    st[k++] = 0xFF; st[k++] = 0x25; *(uint32_t*)(st + k) = 0; k += 4; *(uint64_t*)(st + k) = B + Grva(0xD9EF2); k += 8;
    FlushInstructionCache(GetCurrentProcess(), st, k);
    int32_t rel = (int32_t)((intptr_t)st - (intptr_t)(site + 16));  // je rel32 at D90C0: next ip = D90C6
    DWORD old; if (!VirtualProtect(site + 12, 4, PAGE_EXECUTE_READWRITE, &old)) { Log("PSKIP: VirtualProtect failed, disabled"); return 0; }
    InterlockedExchange((volatile LONG*)(site + 12), rel);  // only the rel32 of the je changes (D90C2, 4 bytes inside one cache line)
    VirtualProtect(site + 12, 4, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 16);
    g_ps_hooked = 1; Log("PSKIP: state-0 entry D90C0 retargeted to stub %p (%d bytes), CrossWorldPlaceableSkip on, max window %d ms", st, k, g_cfg_pskip_max);
    return 1;
}
#endif
#if defined(N3_DR_TICKREG)
// Same try/except bodies the pump used to inline. Slot XS runs before LeaveTick. Slot XW runs after GateTick,
// XwTick then PsFarTick. Common calls them; this file does not install 56529C.
static void DrTickXs(void) {
    __try { XsTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("XSTREAM tick exception %08lX", GetExceptionCode()); if (g_xs.patched) CellCapSet(4); if (g_xs.lgs) LoaderGatePatch(0); g_xs.lgs = 0; g_xs.on = 0; g_xs.patched = 0; }
}
static void DrTickXw(void) {
    __try { XwTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("XWORLD tick exception %08lX", GetExceptionCode()); g_xw.active = 0; g_xw_busy = 0; InterlockedExchange(&g_xw_skip, 0); }
}
static void DrTickFar(void) {
    __try { PsFarTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PSKIP far tick exception %08lX", GetExceptionCode()); PsClose("exception"); }  // host edit: the tool's own PsFarTick (was the host's pointer)
}
// host edit: the N3TickRegister constructor (Training-side build only) is gone: Training registers the ticks through DrHost.TickRegister.
#endif
#if defined(N3_DR_INI)
// Worker phase: [ArenaSwap] preload + cross-world streaming settings and their hooks (split verbatim, #160394)
static void WkCrossWorldIni(char* ini) {
    g_cfg_xworld = GetPrivateProfileIntA("ArenaSwap", "CrossWorld", 1, ini); g_cfg_xabbm = GetPrivateProfileIntA("ArenaSwap", "CrossWorldAbortEndBossMode", 1, ini); g_cfg_xearly = GetPrivateProfileIntA("ArenaSwap", "CrossWorldEarlySwap", 1, ini); Log("CrossWorldEarlySwap %d", g_cfg_xearly); g_cfg_xsettle = GetPrivateProfileIntA("ArenaSwap", "CrossWorldSettleMs", 700, ini); g_cfg_xprewarm = GetPrivateProfileIntA("ArenaSwap", "CrossWorldPrewarm", 0, ini); g_cfg_xprewarm_mission = (uint32_t)GetPrivateProfileIntA("ArenaSwap", "CrossWorldPrewarmMission", 0, ini); g_cfg_xhold = GetPrivateProfileIntA("ArenaSwap", "CrossWorldPrewarmHoldMs", 30000, ini); Log("bridge 6375: CrossWorldSettleMs %d, CrossWorldPrewarm %d, PrewarmMission 0x%X", g_cfg_xsettle, g_cfg_xprewarm, g_cfg_xprewarm_mission); g_cfg_xpre = GetPrivateProfileIntA("ArenaSwap", "CrossWorldPreload", 1, ini); Log("cross-world Fight now (bridge 5276): CrossWorld %d, CrossWorldPreload %d", g_cfg_xworld, g_cfg_xpre);
    g_cfg_xaoskip = GetPrivateProfileIntA("ArenaSwap", "CrossWorldAreaObjSkipMs", 0, ini); Log("cross-world (bridge 6047c): CrossWorldAreaObjSkipMs %d", g_cfg_xaoskip);
    g_cfg_xforce = GetPrivateProfileIntA("ArenaSwap", "CrossWorldForceCells", 0, ini); Log("cross-world (#8236): CrossWorldForceCells %d", g_cfg_xforce);
    g_cfg_xaoold = GetPrivateProfileIntA("ArenaSwap", "CrossWorldOldAreaObjSkipMs", 0, ini);
    g_cfg_xpre_after = GetPrivateProfileIntA("ArenaSwap", "CrossWorldPreloadAfterSwitch", 0, ini); Log("cross-world (bridge 6047b): CrossWorldPreloadAfterSwitch %d", g_cfg_xpre_after);
    g_cfg_xcells = GetPrivateProfileIntA("ArenaSwap", "CrossWorldCellLoads", 0, ini); g_cfg_xblock = GetPrivateProfileIntA("ArenaSwap", "CrossWorldBlockCells", 0, ini); Log("cross-world streaming (bridge 6047): CrossWorldCellLoads %d (%s)", g_cfg_xcells, g_cfg_xcells > 4 ? "cell load cap raised during world switches" : "native cap 4, timeline log only");
    g_cfg_cellskip = GetPrivateProfileIntA("ArenaSwap", "CrossWorldCellSkip", 0, ini); g_cfg_xlgs = GetPrivateProfileIntA("ArenaSwap", "CrossWorldLoaderGateSkip", 0, ini); Log("cross-world (pc2 #6801): CrossWorldLoaderGateSkip %d", g_cfg_xlgs);
    g_cfg_pskip = GetPrivateProfileIntA("ArenaSwap", "CrossWorldPlaceableSkip", 0, ini); g_cfg_pskip_max = GetPrivateProfileIntA("ArenaSwap", "CrossWorldPlaceableSkipMaxMs", 20000, ini); Log("cross-world (pc2 placeable-skip): CrossWorldPlaceableSkip %d, MaxMs %d", g_cfg_pskip, g_cfg_pskip_max);
    g_cfg_far = GetPrivateProfileIntA("ArenaSwap", "NearArenaOnly", 0, ini); g_cfg_far_radius = GetPrivateProfileIntA("ArenaSwap", "NearArenaRadius", 15000, ini); g_cfg_far_max = GetPrivateProfileIntA("ArenaSwap", "NearArenaMaxMs", 40000, ini);
    if (g_cfg_far_radius < 0) g_cfg_far_radius = 0;
    Log("cross-world (pc #8552): NearArenaOnly %d, NearArenaRadius %d, NearArenaMaxMs %d", g_cfg_far, g_cfg_far_radius, g_cfg_far_max);
    if (g_cfg_pskip || g_cfg_far) PsHook();
    if (g_cfg_cellskip) {  // 3A0534 prologue: mov [rsp+8],rbx; mov [rsp+10h],rsi; mov [rsp+18h],rdi (15 bytes, no rip-relative)
        static const uint8_t csp[15] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18};
        if (HOOK_IF(o_cellreq, 0x3A0534, csp, 15, 15, h_cellreq)) { Log("hook stage cell request 3A0534 ok: CrossWorldCellSkip %d (%s)", g_cfg_cellskip, g_cfg_cellskip >= 2 ? "skip non-arena cells during cross-world Fight now" : "log only"); }
        else { Log("hook stage cell request 3A0534: prologue mismatch, CrossWorldCellSkip disabled"); PSkip_Off("Training", "hook stage cell request 3A0534", "CrossWorldCellSkip"); }  /* #163749 */
    }
}
#endif
#if defined(N3_DR_AOR)
// Worker phase: bridge 6047c StageAreasObjectsReady hook (split verbatim, #160394)
static void WkAreaObjHook(void) {
    N3AorRegister(DrAorCb);  // fixed order: DarkRealm is the only 3B3A28 callback. Common installs the entry hook.
    if (g_cfg_xaoskip > 0 || g_cfg_xforce) {  // bridge 6047c
        static const uint8_t aorp[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18};
        if (N3AorInstall(aorp, sizeof aorp, 15)) { Log("hook StageAreasObjectsReady 3B3A28 ok (CrossWorldAreaObjSkipMs %d)", g_cfg_xaoskip); }
        else { g_cfg_xaoskip = 0; g_cfg_xforce = 0; Log("hook StageAreasObjectsReady 3B3A28: prologue mismatch, CrossWorldAreaObjSkipMs + CrossWorldForceCells off"); PSkip_Off("Training", "hook StageAreasObjectsReady 3B3A28", "CrossWorldAreaObjSkipMs");  /* #163749 */ }
    }
}
#endif
#if defined(N3_DR_CMD)
// Step 4b (TASK #195655). Training's Exec forwards a command it does not know.
// Same log lines as the old branches in training_commands.h. There is no separate
// "xs" or "xw" command in this tree: xcancel is the cancel command (XwCancel),
// and xtimeout is the cross-world timer test aid. Included once from
// training_crossworld.h, after XwPrewarm, so those calls stay direct.
static __attribute__((noinline)) int DrCommand(const char* op, const long long* a, int n) {
    (void)n;
    if (!op) return 0;
    if (!strcmp(op, "xpre")) { Log("CMD xpre mission 0x%llX", a[0]); XwPrewarm((uint32_t)a[0], "CMD xpre"); return 1; }
    if (!strcmp(op, "xcancel")) { XwCancel("CMD xcancel"); return 1; }
    if (!strcmp(op, "xtimeout")) { g_xw.t0 -= 50000; if (g_xw.tClaim) g_xw.tClaim -= 50000; Log("CMD xtimeout: pretending the running world request is 50 s old (test aid, bridge 6541)"); return 1; }
    return 0;
}
#endif
