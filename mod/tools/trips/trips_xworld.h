// trips_xworld.h - the cross-world trip path (C2): the world switch for a trip into another world (XwStart / XwTick, WarpOtherWorld + the
// in-place swap on landing), its prewarm / cancel, the put-back after a cross-world return (XrTick), the stream window (XsStart / XsTick /
// XsEnd: cell cap, blocked cells, loader gate, placeable skip). MOVED from training/training_crossworld.h's Nioh3DarkRealm.dll half (the
// N3_DARKREALM_DLL blocks; lines cited are the pre-move file), its glue from darkrealm/darkrealm.c, PsFarTick from training_entry_cover.h and
// LoadGates from training_native_entry.h. The DarkRealm ABI (shared/abi/darkrealm_abi.h) is unchanged: Training binds it from this tool
// (N3TripsHostApi) and still hands its DrHost pieces (ticks, F9 freeze, Fight now's roster flags) when it is loaded; with Training off
// every name below reads the tool's own object or a default (rule 13: Boss Rush's cross-world travel never needs Training or DarkRealm).
#pragma once
// ---- darkrealm/darkrealm.c:19-48 (the DLL's host-table names). C2 host edit: the tool's own objects (Warp, BossModeEnd, CharMgr, EntryLs,
// FadeWant, FightNowEntry, FindRow, StageLog, AreaObjPending, HomeCapture, rows, the return g_rh, cfg_enable) replace the host's; Training's
// pieces keep the DrHost table (N3TripsHostApi.xw_attach) with defaults for Training off.
static DrHost g_host;  // zero until Training attaches (xw_attach)
static volatile LONG g_tx_host_ticks;  // 1 = Training's pump runs the stream / switch ticks (it registered them)
static float DbgTimeScale(void) { return g_host.DbgTimeScale ? g_host.DbgTimeScale() : 1.0f; }  // Training off: no F9 freeze
static volatile LONG g_tx_frozen0;
#define g_dbg_frozen (*(g_host.dbg_frozen ? g_host.dbg_frozen : &g_tx_frozen0))
static int g_tx_fn_summon0, g_tx_native_roster0; static ArenaRow* g_tx_pick0;
#define g_cfg_fn_summon (*(g_host.cfg_fn_summon ? g_host.cfg_fn_summon : &g_tx_fn_summon0))
#define g_native_roster (*(g_host.native_roster ? g_host.native_roster : &g_tx_native_roster0))
#define g_pick (*(g_host.pick ? g_host.pick : &g_tx_pick0))
// Training's NativeMissionRow (training_native_entry.h): with Training off the same rule without its roster flag
static int NativeMissionRow(const ArenaRow* r) { return g_host.NativeMissionRow ? g_host.NativeMissionRow(r) : (r && r->mission && r->id[0] != 'S'); }
static void PsClose(const char* why);
// ---- training_native_entry.h:507-537 (LoadGates: the stream window's timeline log reads it; Training does not use it any more)
// stage cell streaming after a world switch. Per-cell update 31DFB8 (called for every cell of the set stage+0x500+0x40 by 31D480,
// from the per-frame stage update 39FBF4 -> 31D28C) only STARTS a cell load (type 0 cells, record +0xD5 == 0) while
//   (A) 1FBFA30(stage) + loading areas of list stage+0x19C0 < 4   (31E0B2: 83 F8 04 = cmp eax,4; 1FBFA30 = type-0 ids in stage+0x1A90 + release queue stage+0x1AA8)
//   (B) map size [stage+0x1B48] < 4                              (31E0BB: 48 83 BB 48 1B 00 00 04)
// so at most 4 cells load at once, and after a world switch the old world's releases count against the same 4 slots.
// [ArenaSwap] CrossWorldCellLoads = N (5..64) raises both imm8 to N from the world request until the new world's cells are all loaded (or 60 s), then restores 4.
// g_cfg_xcells, g_cfg_xblock, and g_xs live in Nioh3DarkRealm.dll (step 4c).
// (states: 1 223BDB0, 2 223B3A8, 3 223B3F8, 4 223B8F0 world switch, 5 MissionLoadStep): mission load sequencer (handlers via 5A29F0, state mirrored in u32 B+0x45BA21C): 5 MissionLoadStep 223AF50 waits 1FC6674(stage+0x500) AND LoadIsLoadEnd
// 3B3424 BEFORE it consumes the request (the world switch); 8 223C4A8 waits LoadIsLoadEnd again; 0xB 223BE08 UiLoadingScreenEnd; 0xF 223C308 fixed 30/100 dt60 timer, then
// StopFlagSet(2,0) = GAMESTATE[2] cleared. LoadIsLoadEnd gate G5 = ObjectListAnyNotReady([45B9E60]) = any character resource entry with +0x2C8 == 0, i.e. the
// boss resources requested by CrossWorldPreload hold state 1 (the world switch) until the boss model is loaded (Ally: switch at +6.5 s vs +0.1 s without).
// SeqState lives in common/game_readers.h (gap 2).
static __attribute__((noinline)) int LoadGates(void) {  // bit set = that LoadIsLoadEnd gate currently blocks (read-only predicates, game thread): 1 G2 area list, 2 G3 request queue, 4 G5 resource list, 8 G7 blocker list, 16 G8 area objects
    uint64_t s = StageMgr(), rm = 0; int g = 0; if (!s) return -1;
    __try {
        if (((uint8_t (*)(uint64_t))GrFn(0x8B3868))(s + 0x540)) g |= 1;
        if (((uint8_t (*)(uint64_t))GrFn(0x3B3974))(s + 0x450)) g |= 2;
        if (GrRd64(Grva(0x45B9E60), &rm) && rm && ((uint8_t (*)(uint64_t))GrFn(0x13335C))(rm)) g |= 4;
        uint32_t a = 0, b = 0; if (!((uint8_t (*)(uint32_t*, uint32_t*))GrFn(0x2BE284))(&a, &b)) g |= 8;
        if (!((uint8_t (*)(uint64_t, uint8_t, int32_t))GrFn(0x3B3A28))(s, 0, -1)) g |= 16;
        // extra predicates of 3B3424 / 223AF50 (read-only): 32 G1 3B35B4 not ready, 64 G4 UI pair 3B3934, 128 G6 D3958(stage+0x540,[stage+0x504]) null, 256 G9 3B2970, 512 1FC6674 (state 5 own gate)
        if (*(volatile uint8_t*)(B + Grva(0x45C6F2C)) && !((uint8_t (*)(void))GrFn(0x3B3934))()) g |= 64;
        if (*(volatile int32_t*)(s + 0x504) != -1 && !((uint64_t (*)(uint64_t, uint32_t))GrFn(0xD3958))(s + 0x540, *(volatile uint32_t*)(s + 0x504))) g |= 128;
        if (((int (*)(void))GrFn(0x46518))() && ((uint8_t (*)(void))GrFn(0x3B2970))()) g |= 256;
        if (!((uint8_t (*)(uint64_t))GrFn(0x1FC6674))(s + 0x500)) g |= 512;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    return g;
}
// ---- training_crossworld.h:4-85
static void PsClose(const char* why) {
    if (!InterlockedExchange(&g_ps.on, 0)) return;
    Log("PSKIP %s: window closed (%s) +%lu ms; skip decisions (per frame, a placeable counts again every frame it waits): old world %ld, new world %ld; allowed %ld%s",
        g_ps.tag, why, GetTickCount() - g_ps.t0, g_ps_old, g_ps_new, g_ps_allow, g_ps_far ? " (NearArenaOnly radius rule)" : "");
    if (g_ps_far) Log("PSKIP %s: NearArenaOnly new-world decisions: kept (near) %ld, held (far) %ld (per frame)", g_ps.tag, g_ps_near, g_ps_farn);
}
static void PsOpen(const char* tag, int target, uint8_t w0) {
    if ((!g_cfg_pskip && !g_cfg_far) || !g_ps_hooked) return;
    PsClose("reopened");
    const ArenaRow* r = g_ps_row; g_ps.nwl = 0; g_ps_far = 0;
    if (g_cfg_far && r && r->world == (uint8_t)target) { g_ps_c[0] = r->p[0]; g_ps_c[1] = r->p[1]; g_ps_c[2] = r->p[2]; memcpy(g_ps_c2, r->b, sizeof g_ps_c2); if (!g_ps_c2[0] && !g_ps_c2[1] && !g_ps_c2[2]) memcpy(g_ps_c2, g_ps_c, sizeof g_ps_c2); g_ps_far = 1; }
    g_ps_near = g_ps_farn = g_ps_nlog = g_ps_flog = 0;
    if (r && r->world == (uint8_t)target && !g_ps_far) {
        for (int i = 0; i < r->nwcells && g_ps.nwl < 32; ++i) g_ps.wl[g_ps.nwl++] = r->wcells[i];
    }
    if (target < 0 || (uint8_t)target == w0) return;
    g_ps.w0 = w0; g_ps.target = (uint8_t)target; g_ps.t0 = GetTickCount(); snprintf(g_ps.tag, sizeof g_ps.tag, "%s", tag);
    g_ps_old = g_ps_new = g_ps_allow = g_ps_logged = 0;
    InterlockedExchange(&g_ps.on, 1);
    if (g_ps_far) Log("PSKIP %s: window open, world 0x%02X -> 0x%02X, NearArenaOnly: new-world placeables farther than %d from the player spawn %.0f %.0f %.0f and the boss spawn %.0f %.0f %.0f held until control + fade-in (max %d ms)", tag, w0, (uint8_t)target, g_cfg_far_radius, g_ps_c[0], g_ps_c[1], g_ps_c[2], g_ps_c2[0], g_ps_c2[1], g_ps_c2[2], g_cfg_far_max);
    else Log("PSKIP %s: window open, world 0x%02X -> 0x%02X, new-world whitelist %d cells%s", tag, w0, (uint8_t)target, g_ps.nwl, g_ps.nwl ? "" : " (none: only old-world placeables are held back)");
}
static void PsTick(void) {
    if (!g_ps.on) return;
    DWORD now = GetTickCount();
    if (g_ps_far) { if (now - g_ps.t0 > (DWORD)g_cfg_far_max) PsClose("NearArenaMaxMs"); return; }  // closed by PsFarTick (control + fade-in)
    if (now - g_ps.t0 > (DWORD)g_cfg_pskip_max) { PsClose("CrossWorldPlaceableSkipMaxMs"); return; }
    uint64_t s = StageMgr(); const uint8_t* gs = GameState(); uint32_t q = SeqState(); if (!s || !gs) return;
    if (*(volatile uint8_t*)(s + 0x500) == g_ps.target && StageState() == 5 && !gs[2] && q != 4 && q != 5 && q != 8) PsClose("new world landed, load flag clear");
}
static __attribute__((noinline)) void XsStart(const char* tag, int target) {  // called right before a WarpOtherWorld request
    memset(&g_xs, 0, sizeof g_xs); snprintf(g_xs.tag, sizeof g_xs.tag, "%s", tag); g_xs.target = target;
    uint64_t s = StageMgr(); g_xs.w0 = s ? *(uint8_t*)(s + 0x500) : 0xFF; g_xs.t0 = GetTickCount(); g_xs.tSeq = g_xs.t0; g_xs.lastSt = StageState(); g_xs.on = 1; g_xs.lastSeq = -9; g_xs.last58A = 0xEE; g_xs.lastG = -9;
    g_xs.patched = g_cfg_xcells > 4 && CellCapSet(g_cfg_xcells);
    g_xs.lgs = g_cfg_xlgs && LoaderGatePatch(1);
    if (g_cfg_xblock && s) { __try { g_xs.blkOld = *(volatile uint8_t*)(s + 0x11F1); *(volatile uint8_t*)(s + 0x11F1) = 0; g_xs.blk = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { g_xs.blk = 0; } }
    Log("XSTREAM %s: CrossWorldBlockCells %d (stage +0x11F1 %s)", tag, g_cfg_xblock, g_xs.blk ? "cleared until state 5" : "not changed");
    Log("XSTREAM %s: start, world 0x%02X state %d, cell load cap %d (CrossWorldCellLoads %d)", tag, g_xs.w0, g_xs.lastSt, g_xs.patched ? g_cfg_xcells : 4, g_cfg_xcells);
    PsOpen(tag, target, g_xs.w0);
}
static __attribute__((noinline)) void XsBlkRestore(const char* why) {
    uint64_t s = StageMgr(); if (!g_xs.blk || !s) { g_xs.blk = 0; return; }
    __try { *(volatile uint8_t*)(s + 0x11F1) = g_xs.blkOld; } __except (EXCEPTION_EXECUTE_HANDLER) { }
    g_xs.blk = 0; Log("XSTREAM %s: stage +0x11F1 restored to %u (%s)", g_xs.tag, g_xs.blkOld, why);
}
static void XsEnd(const char* why) {
    if (g_xs.patched) CellCapSet(4);
    if (g_xs.lgs) { LoaderGatePatch(0); g_xs.lgs = 0; }
    XsBlkRestore(why);
    PsClose(why);
    Log("XSTREAM %s: %s; state 5 at %s%lu ms, all cells loaded at %s%lu ms (cap %d)", g_xs.tag, why, g_xs.t5 ? "+" : "never/", g_xs.t5 ? g_xs.t5 - g_xs.t0 : 0, g_xs.tAll ? "+" : "never/", g_xs.tAll ? g_xs.tAll - g_xs.t0 : 0, g_xs.patched ? g_cfg_xcells : 4);
    g_xs.on = 0; g_xs.patched = 0;
}
static int g_cfg_xpre_after = 0;
static void XsTick(void) {
    PsTick();
    if (!g_xs.on) return;
    DWORD now = GetTickCount(), dt = now - g_xs.t0; uint64_t s = StageMgr(); if (!s) return;
    int st = StageState(); uint8_t w = *(uint8_t*)(s + 0x500);
    uint64_t n, r, f, q, m; int ok = CellStats(&n, &r, &f, &q, &m);
    if (st != 5 || w != g_xs.w0) g_xs.sawReset = 1;
    { const uint8_t* gs = GameState(); uint8_t f = gs ? gs[2] : 0xFF; uint32_t q = SeqState(); int g = LoadGates();
      if (f != g_xs.last58A || (int)q != g_xs.lastSeq || g != g_xs.lastG || dt == 0) {
          Log("XSTREAM %s +%lu ms: GAMESTATE[2] %u, mission seq state %d (was %d, %lu ms), LoadIsLoadEnd gates 0x%X (1 areas 2 stage req 4 res list 8 blockers 16 area objs 32 G1 64 G4 128 G6 256 G9 512 seq5) world 0x%02X stage %d",
              g_xs.tag, dt, f, (int)q, g_xs.lastSeq, now - g_xs.tSeq, g, w, st);
          if ((int)q != g_xs.lastSeq) g_xs.tSeq = now;
          if (g & 16) { int b, p; if (AreaObjPending(&b, &p)) Log("XSTREAM %s +%lu ms: area objects: %d cells blocking, %d placeable loads in flight", g_xs.tag, dt, b, p); }
          g_xs.last58A = f; g_xs.lastSeq = (int)q; g_xs.lastG = g; } }
    int chg = st != g_xs.lastSt || (ok && (n != g_xs.lastN || f != g_xs.lastF || (r != g_xs.lastR && now - g_xs.lastLog >= 250)));
    if (chg || now - g_xs.lastLog >= 1000) {
        Log("XSTREAM %s +%lu ms: world 0x%02X state %d cells %llu loaded %llu | loading areas %llu release queue %llu map 1B48 %llu", g_xs.tag, dt, w, st, n, r, f, q, m);
        g_xs.lastLog = now; g_xs.lastN = n; g_xs.lastR = r; g_xs.lastF = f;
    }
    if (st == 5 && g_xs.sawReset && !g_xs.t5) { g_xs.t5 = now; Log("XSTREAM %s: stage state 5 at +%lu ms, %llu/%llu cells loaded", g_xs.tag, dt, r, n); if (g_xs.blk && g_cfg_xblock < 2) XsBlkRestore("state 5"); }
    g_xs.lastSt = st;
    if (g_xs.t5 && now - g_xs.t5 >= 500 && ok && n && r == n && g_xs.last58A == 0) { g_xs.tAll = now; XsEnd("new world streamed"); return; }
    if (dt > (g_xs.maxMs ? g_xs.maxMs : 60000)) XsEnd("window timeout");
}
// boss in ANOTHER world, no mission load. Only a world switch brings the other world's arena: World::WarpOtherWorld request (22399B8, mission 0, target world, start point)
// switches in ~1 s and the stage is ready (state 5) ~5-11 s later; then the normal in-place arena swap (warp + live spawn) runs. ~10 s to a fightable boss vs ~29 s native. Any failure -> native MissionRequestById.
// CrossWorldSettleMs = wait after 'stage ready' before the swap (was fixed 700). CrossWorldPrewarm = 1: Nioh3Training_Preload()/PreloadFor(mission) (menu opened) starts the world request for the
// likely target (ini CrossWorldPrewarmMission, else the last cross-world boss) before the player picks; Fight now for a boss of that world then just claims the running request (or is a plain same-world swap once landed).
// ---- training_crossworld.h:108-213
// CrossWorldForceCells: arena cells per row = tsv column 16 (Takeda Shingen R15FF, Otoroshi R2EE9: cells that arrived only at stage 4->5 / after the swap, pc 10:33 OFF logs)
static __attribute__((noinline)) void XwCentre(ArenaRow* r, int stream) {  // stream centre -> the arena's player point (as Warp(full) does); stream = also run the native centre update 3A083C
    uint64_t s = StageMgr(); if (!s) return;
    __try {
        float* c = (float*)(s + 0x10B0); c[0] = r->p[0]; c[1] = r->p[1]; c[2] = r->p[2]; c[3] = 1.0f; *(uint8_t*)(s + 0x10C0) = 1;
        if (stream) ((void (*)(uint64_t, uint64_t))GrFn(0x3A083C))(s + 0x500, s + 0x10B0);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("XFORCE centre: exception %08lX", GetExceptionCode()); }
}
static int InStageSet(uint64_t sub, uint32_t id) {
    uint64_t n = *(uint64_t*)(sub + 0x60);
    for (uint64_t i = 0; i < n && i < 256; ++i) { uint64_t e = ((uint64_t (*)(uint64_t, uint64_t))GrFn(0xD3B9C))(sub + 0x40, i); if (e && (*(uint32_t*)e >> 4) == id) return 1; }
    return 0;
}
static __attribute__((noinline)) void XwForceCells(ArenaRow* r, DWORD now) {  // the stage holds the target world now (any init state): centre + direct admission of the arena cells
    uint64_t s = StageMgr(); if (!s) return;
    uint64_t sub = s + 0x500; uint32_t ids[32]; int n = 0;
    for (int i = 0; i < r->ncells && n < 32; ++i) ids[n++] = r->cells[i];
    XwCentre(r, 1);
    char buf[400]; int k = 0, ok = 0;
    __try {
        for (int i = 0; i < n; ++i) {
            if (InStageSet(sub, ids[i])) { k += snprintf(buf + k, sizeof buf - k, "%u:in ", ids[i]); continue; }
            uint64_t rec = ((uint64_t (*)(uint64_t, uint32_t))GrFn(0xDD570))(*(uint64_t*)(*(uint64_t*)(B + Grva(0x45B9E30)) + 0xE0), ids[i]);
            if (!rec) { k += snprintf(buf + k, sizeof buf - k, "%u:norec ", ids[i]); continue; }
            uint8_t w = *(uint8_t*)(rec + 0xD4);
            uint8_t res = ((uint8_t (*)(uint64_t, uint32_t, uint8_t, void*, uint8_t))GrFn(0x3A0534))(sub, ids[i], 1, NULL, w);
            ok += res; k += snprintf(buf + k, sizeof buf - k, "%u:w%02X->%u ", ids[i], w, res);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("XFORCE %s: exception %08lX", r->id, GetExceptionCode()); }
    buf[k] = 0;
    Log("XFORCE %s +%lu ms: world 0x%02X stage %d seq %d: centre -> %.0f %.0f %.0f, %d/%d arena cells admitted [%s]", r->id, now - g_xw.t0, CurWorld(), StageState(), (int)SeqState(), r->p[0], r->p[1], r->p[2], ok, n, buf);
    StageLog("XFORCE stage");
}
static void XwPreload(ArenaRow* r, const char* when) {
    if (!r->chr) return;  // an arena without a boss (trips_run_move.h)
    uint64_t e = ResEntry(r->chr);
    if (!e || !*(uint8_t*)(e + 0x2c8)) { ResRequest(r->chr); PoolAdd(r->chr); Log("XWORLD %s: boss resources (char %u) requested %s", r->id, r->chr, when); }
}
// task 5116b: [ArenaSwap] CrossWorldCellSkip. 0 = off (no hook installed, exact old behaviour); 1 = log-only probe of every stage-cell request during a cross-world
// Fight now; 2 = also skip requests whose cell id is not in the arena whitelist. Hook = 3A0534(sub=[45B9E58]+0x500, cellId, deferByte, void* p16, flagByte) -> al:
// the only entry to the cell streamers 1FB460C/1FB4738 (sub+0x40; 1 caller each = 3A0534) and to the pending list sub+0x390 (state byte sub+0x389 != 5).
// Static facts (rdump 3A0534/223B8F0, pc2): the WarpOtherWorld scheduler 223B8F0 asks for ONE centre cell (3A1700) via 1FC4208/1FCEE1C/1FCECE4 (1FCEE1C ->
// 1FCE6F4(sub,...), not dumped); whether the ring cells go through 3A0534 is NOT known statically -> the probe logs the caller RVA of every request.
// Skipped requests return 1 (= the 'already queued' path of 3A0534). The window (g_xw_skip) is open only between XwStart and the swap / abort / 40 s timeout.
typedef uint8_t (*CellReqFn)(uint64_t, uint32_t, uint8_t, void*, uint8_t);
static CellReqFn o_cellreq; static int g_cfg_cellskip;
static volatile LONG g_xw_skip, g_cs_allow, g_cs_skip, g_cs_other;
static uint32_t g_cs_wl[32]; static int g_cs_nwl; static uint8_t g_cs_world;
static volatile LONG64 g_cs_ret[8]; static volatile LONG g_cs_retn[8];
static __attribute__((noinline)) uint8_t h_cellreq(uint64_t sub, uint32_t id, uint8_t defer, void* p, uint8_t flag) {
    uintptr_t ret = (uintptr_t)__builtin_return_address(0) - B;
    if (g_xw_skip) {
        uint8_t w = 0xFF; __try { w = *(volatile uint8_t*)sub; } __except (EXCEPTION_EXECUTE_HANDLER) { }
        int inwl = 0; for (int i = 0; i < g_cs_nwl; ++i) if (g_cs_wl[i] == id) { inwl = 1; break; }
        int k; for (k = 0; k < 8; ++k) { LONG64 v = g_cs_ret[k]; if (!v) v = InterlockedCompareExchange64(&g_cs_ret[k], (LONG64)ret, 0); if (!v || v == (LONG64)ret) break; }
        if (k < 8) InterlockedIncrement(&g_cs_retn[k]);
        int skip = g_cfg_cellskip >= 2 && g_cs_nwl && w == g_cs_world && !inwl;
        LONG n = skip ? InterlockedIncrement(&g_cs_skip) : w == g_cs_world ? InterlockedIncrement(&g_cs_allow) : InterlockedIncrement(&g_cs_other);
        if (n <= 64) Log("CELLREQ %s cell %u world 0x%02X (target 0x%02X) defer %u flag %u state %u wl %d caller %llX tid %lu", skip ? "SKIP" : "allow", id, w, g_cs_world, defer, flag,
                         (unsigned)*(volatile uint8_t*)(sub + 0x389), inwl, (unsigned long long)ret, GetCurrentThreadId());
        if (skip) return 1;
    }
    return o_cellreq(sub, id, defer, p, flag);
}
static void CellSkipOpen(const ArenaRow* r) {
    if (!o_cellreq) return;
    g_cs_nwl = 0;
    for (int i = 0; i < r->nwcells && g_cs_nwl < 32; ++i) g_cs_wl[g_cs_nwl++] = r->wcells[i];
    g_cs_world = r->world; g_cs_allow = g_cs_skip = g_cs_other = 0;
    for (int k = 0; k < 8; ++k) { g_cs_ret[k] = 0; g_cs_retn[k] = 0; }
    Log("CELLSKIP %s: window open, mode %d (%s), world 0x%02X whitelist %d cells%s", r->id, g_cfg_cellskip, g_cfg_cellskip >= 2 ? "skip" : "log only", r->world, g_cs_nwl, g_cs_nwl ? "" : " (unknown world: nothing skipped)");
    InterlockedExchange(&g_xw_skip, 1);
}
static void CellSkipClose(const char* why) {
    if (!InterlockedExchange(&g_xw_skip, 0)) return;
    char buf[400]; int k = 0;
    for (int i = 0; i < 8 && g_cs_ret[i]; ++i) k += snprintf(buf + k, sizeof buf - k, "%llX x%ld ", (unsigned long long)g_cs_ret[i], g_cs_retn[i]);
    buf[k] = 0;
    Log("CELLSKIP window closed (%s) +%lu ms: allowed %ld, skipped %ld, other-world %ld; callers [%s]", why, GetTickCount() - g_xw.t0, g_cs_allow, g_cs_skip, g_cs_other, buf);
    StageLog("CELLSKIP close");
}
static void XwNative(const char* why) {
    ArenaRow* r = g_xw.row; g_xw.active = 0; if (g_xs.on) XsEnd("native fallback"); if (!r) return;
    Log("XWORLD %s: %s; stopped without an unguarded native request", r->id, why);
    FadeWant(0, "cross-world refused"); EntryLs(0, "cross-world refused");
}
static int XwStart(ArenaRow* r, int claimed) {
    const uint8_t* st = GameState();
    if (!st || st[2] || !PlayerChar() || StageState() != 5) return 0;
    { const char* gear = TpWorldRefusal(r); if (gear) { Log("XWORLD %s refused: %s", r->id, gear); return 0; } }  // every switch comes through here: Training's Fight now, travel, prewarm
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0;
    __attribute__((aligned(16))) uint8_t prm[32] = {0};
    ((void (*)(void*))GrFn(0x1BF7D68))(prm);
    prm[7] = 0; prm[0xA] = 0; prm[0xE] = 1;  // WarpOtherWorld, mission 0 = stay in the running mission
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3B28FC))(2, 0, 0);
    uint8_t journey = *(uint8_t*)(ms + 0x10); uint32_t mode = *(uint32_t*)(ms + 0x24);
    uint8_t oW = (uint8_t)CurWorld(); uint32_t oS = *(uint32_t*)(B + Grva(0x45BC42C)); float oP[4] = {0}; PlayerPos(oP);
    if (!g_rh.active) HomeCapture(oW, oP, claimed ? "cross-world Fight now" : "prewarm");  // #6779
    memset(&g_xw, 0, sizeof g_xw); g_xw.oWorld = oW; g_xw.oJourney = journey; g_xw.oStart = oS; g_xw.oMode = mode; memcpy(g_xw.oPos, oP, sizeof oP); g_xw.row = r; g_xw.t0 = GetTickCount(); g_xw.active = 1; g_xw.claimed = claimed; g_xw.tClaim = claimed ? g_xw.t0 : 0; g_xw_last_mission = (int)r->mission;
    CellSkipOpen(r);  // before the request: it may already ask for cells synchronously
    Log("XWORLD %s (%s)%s: world 0x%02X -> 0x%02X, WarpOtherWorld start %u journey %u mode %u requested", r->id, r->name, claimed ? "" : " PREWARM (menu opened, not claimed yet)", CurWorld(), r->world, r->start, journey, mode);
    g_ps_row = r; XsStart(r->id, r->world); g_ps_row = 0;
    HsAsked(r->start);  // the game makes it his start point: the way home puts his own back
    ((void (*)(uint8_t, uint8_t, uint32_t, uint32_t, void*))GrFn(0x22399B8))(r->world, journey, r->start, mode, prm);
    if (g_cfg_xforce && claimed) { XwCentre(r, 0); Log("XFORCE %s: stream centre -> arena point %.0f %.0f %.0f at the click (old world 0x%02X not waited on)", r->id, r->p[0], r->p[1], r->p[2], oW); }
    if (g_cfg_xpre && g_cfg_xpre_after) { g_xw.preDeferred = 1; Log("XWORLD %s: boss resource request deferred until the world has switched (CrossWorldPreloadAfterSwitch)", r->id); }
    else if (g_cfg_xpre) XwPreload(r, "with the world request");  // (this holds MissionLoadStep's LoadIsLoadEnd, i.e. the switch itself, until the model is loaded)
    return 1;
}
// ---- training_crossworld.h:222-347
// a prewarm (menu opened) issues a REAL WarpOtherWorld: the mission sequencer switches the world even if the menu is closed without Fight now. Cancel = wait until
// the request landed, then WarpOtherWorld back to the world/start it began in and put the player back on the spot (XrTick). A claimed request is never cancelled.
static void XwAbort(const char* why) { g_xw.active = 0; g_xw.cancel = 0; CellSkipClose(why); if (g_xs.on) XsEnd(why); XsBlkRestore(why); }
static void XwCancel(const char* why) {
    if (!g_xw.active || g_xw.claimed || g_xw.cancel) return;
    g_xw.cancel = 1; g_xw.tCancel = GetTickCount(); Log("XWORLD prewarm cancel requested (%s): will return to world 0x%02X start %u when the request landed", why, g_xw.oWorld, g_xw.oStart);
}
// the Return was picked while the F9 debug freeze was on (stop counter G+0x590+12, time scale 0 since 02:58:21).
// The WarpOtherWorld request only ran once the freeze was released (03:04:24, LoadStats #3 03:04:25-03:04:52), but this put-back gave up after 60 s of
// wall-clock time (03:03:22), so the player was left at the world's start point (next Fight now stored 139622 24414 207550, not 153478 21792 201895).
// Now: (1) the clock only runs while game time runs (time scale > 0); (2) after XrFixMs (60 s) of running time it does not give up but WATCHES for up to
// XrWatchMs (10 min, game running): as soon as the player is in the home world, the world is loaded and he is > 500 u from the stored spot, he is put
// back; within 500 u = already there, done; (3) a new Fight now / training session cancels the watch; (4) the frozen/paused time is logged.
static DWORD XrRunMs(DWORD now) {
    float ts = DbgTimeScale(); DWORD dt = g_xr.tLast ? now - g_xr.tLast : 0; g_xr.tLast = now; if (dt > 1000) dt = 1000;
    if (ts == 0.0f || g_dbg_frozen) { g_xr.paused += dt; if (!g_xr.pauseLogged) { g_xr.pauseLogged = 1; Log("XWORLD return: game time stopped (time scale %.3f, F9 freeze %ld): the return clock waits", ts, g_dbg_frozen); } }
    else { g_xr.run += dt; if (g_xr.pauseLogged) { g_xr.pauseLogged = 0; Log("XWORLD return: game time runs again (%lu ms stopped so far)", g_xr.paused); } }
    return g_xr.run;
}
// xworld-return-1790 (ally): the event-scene manager [45CE800] has 9 slots (+0x40, stride 0x308, scene id at +0x4C). Mission-sequencer state 9 (223C684) waits
// until 282B5C(0) finds no slot whose scene is flagged load-blocking. Scenes the arena left running (Yamagata: 0x21D1, 0xB20B, state 6) never end after the
// world trip, so a cross-world Return sat in state 9 with no player/HUD/control for 3-6 min. Proven live (#59906): zeroing those two ids let
// state 9 pass at once (9 -> 20, player + HUD + control back). EvSnap stores the ids before the WarpOtherWorld; XrTick clears only those ids, only while
// the sequencer has sat in state 9 for 1 s in the target world. New scenes of the home world (other ids) are never touched.
static __attribute__((noinline)) int EvSnap(uint32_t* ids) {
    uint64_t o = 0; int n = 0; memset(ids, 0, 9 * sizeof *ids);
    if (!GrRd64(Grva(0x45CE800), &o) || !o) return 0;
    __try { for (int i = 0; i < 9; ++i) if ((ids[i] = *(volatile uint32_t*)(o + 0x40 + i * 0x308 + 0x4C))) ++n; } __except (EXCEPTION_EXECUTE_HANDLER) { memset(ids, 0, 9 * sizeof *ids); return 0; }
    return n;
}
static __attribute__((noinline)) int EvClearStale(uint32_t* ids, const char* tag) {
    uint64_t o = 0; int n = 0;
    if (!GrRd64(Grva(0x45CE800), &o) || !o) return 0;
    __try {
        for (int i = 0; i < 9; ++i) {
            volatile uint32_t* p = (volatile uint32_t*)(o + 0x40 + i * 0x308 + 0x4C); uint32_t id = *p; if (!id) continue;
            for (int k = 0; k < 9; ++k) if (ids[k] == id) { Log("%s: event scene 0x%X (slot %d, state %u) left over from before the world trip holds the load (sequencer state 9): cleared", tag, id, i, *(volatile uint32_t*)(o + 0x40 + i * 0x308)); *p = 0; ids[k] = 0; ++n; break; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return n; }
    return n;
}
// Scenes that start after the request (the arena's scenes began during the fade in ally run #4) are added to the same list (union, max 9) every tick while still in another world.
static __attribute__((noinline)) uint32_t EvAccum(uint32_t* ids) {
    uint64_t o = 0; uint32_t added = 0; if (!GrRd64(Grva(0x45CE800), &o) || !o) return 0;
    __try { for (int i = 0; i < 9; ++i) { uint32_t id = *(volatile uint32_t*)(o + 0x40 + i * 0x308 + 0x4C); if (!id) continue; int k, free_ = -1; for (k = 0; k < 9; ++k) { if (ids[k] == id) break; if (!ids[k] && free_ < 0) free_ = k; } if (k == 9 && free_ >= 0) { ids[free_] = id; added = id; } } } __except (EXCEPTION_EXECUTE_HANDLER) { }
    return added;
}
static void XrTick(void) {
    if (!g_xr.active) return;
    DWORD now = GetTickCount(); const uint8_t* st = GameState(); if (!st) return;
    DWORD run = XrRunMs(now);
    if (CurWorld() != g_xr.world) { uint32_t ea = EvAccum(g_xr.ev); if (ea) Log("XWORLD return: event scene 0x%X started after the Return request, tracked too", ea); }
    if (CurWorld() == g_xr.world && SeqState() == 9) { if (!g_xr.tSeq9) g_xr.tSeq9 = now; else if (now - g_xr.tSeq9 >= 1000) { EvClearStale(g_xr.ev, "XWORLD return"); g_xr.tSeq9 = now; } }  // xworld-return-1790
    else g_xr.tSeq9 = 0;
    if (g_xr.watch && (Session(N3TRIPS_SESSION_ACTIVE) || (g_xw.active && g_xw.claimed))) { Log("XWORLD return watch: cancelled (a new Fight now / session started)"); g_xr.active = 0; return; }  // host edit: g_tr.active
    if (!g_xr.watch && run > 60000) {
        g_xr.watch = 1; g_xr.tSeen = 0;
        Log("XWORLD return: position fix not applied within 60 s of game time (+%lu ms wall, %lu ms stopped; world now 0x%02X, home 0x%02X, stage %d, load %d): watching up to 10 min, the player is put back once the home world is loaded",
            now - g_xr.t0, g_xr.paused, CurWorld(), g_xr.world, StageState(), st[2]);
    }
    if (g_xr.watch && run > 660000) { Log("XWORLD return watch: gave up after 10 min of game time (world 0x%02X, home 0x%02X)", CurWorld(), g_xr.world); g_xr.active = 0; return; }
    if (CurWorld() != g_xr.world || !PlayerChar() || StageState() != 5 || st[2]) { g_xr.tSeen = 0; return; }
    if (!g_xr.tSeen) { g_xr.tSeen = now; HsPutBack(1, "home world loaded"); Log("XWORLD return: home world 0x%02X reached (+%lu ms wall, %lu ms game time, %lu ms stopped)%s", g_xr.world, now - g_xr.t0, run, g_xr.paused, g_xr.watch ? " [watch]" : ""); }
    if (now - g_xr.tSeen < 700) return;
    { uint64_t n, r, f, q, m; if (CellStats(&n, &r, &f, &q, &m) && n && r < n && now - g_xr.tSeen < 25000) { if (r != g_xr.lastR || !g_xr.tCell) { g_xr.lastR = r; g_xr.tCell = now; } if (now - g_xr.tCell < 4000) return; Log("XWORLD return: %llu/%llu cells loaded, no progress for 4 s: putting the player back now", (unsigned long long)r, (unsigned long long)n); } }  // xworld-return-1790: the far cells stalled (7/11 for minutes), the spot's cells are in  // put the player back only once the old world's cells (collision) are loaded, not into a half-loaded world
    if (g_xr.watch) {
        float p[4]; if (PlayerPos(p)) { float dx = p[0] - g_xr.pos[0], dz = p[2] - g_xr.pos[2]; if (dx * dx + dz * dz < 500.0f * 500.0f) { Log("XWORLD return watch: player already at the spot (%.0f %.0f %.0f), done", p[0], p[1], p[2]); g_xr.active = 0; return; } }
    }
    g_xr.tSeen = 0; g_xr.active = 0;
    int w = PcWarp(g_xr.pos[0], g_xr.pos[1], g_xr.pos[2], g_xr.pos[3]);
    Log("XWORLD return: back in world 0x%02X +%lu ms (game time %lu ms, stopped %lu ms%s), player put back at %.0f %.0f %.0f -> %d", g_xr.world, now - g_xr.t0, run, g_xr.paused, g_xr.watch ? ", late fix from the watch" : "", g_xr.pos[0], g_xr.pos[1], g_xr.pos[2], w);
}
// the start point the origin world is re-entered at. The old read of the 'current start' global was 0 (an undefined spot: the player fell to death while the old world loaded), so use the table row of that world whose arena is nearest to where the player stood
static uint32_t XwReturnStart(uint8_t world, const float* pos, uint32_t fallback) {
    uint32_t best = fallback; float bd = 1e30f;
    for (int i = 0; i < g_nrows; ++i) { ArenaRow* q = &g_rows[i]; if (q->world != world || !q->start) continue; float dx = q->p[0] - pos[0], dz = q->p[2] - pos[2], d = dx * dx + dz * dz; if (d < bd) { bd = d; best = q->start; } }
    return best;
}
static void XwCancelTick(DWORD now) {
    ArenaRow* r = g_xw.row; const uint8_t* st = GameState(); if (!st) return;
    if (now - g_xw.tCancel > 60000) { Log("XWORLD cancel: prewarm never landed in 60 s, dropped"); XwAbort("cancel timeout"); return; }
    if (CurWorld() != r->world || !PlayerChar() || StageState() != 5 || (st[2] && now - g_xw.tCancel < 20000)) { return; }  // still switching: the return can only be requested once the request is through (after 20 s try anyway, a stalled load flag must not strand the player)
    { uint64_t cm = CharMgr(), c0 = 0; if (g_cfg_xabbm && cm && Rd64(cm, &c0) && c0 && *(uint8_t*)(c0 + (TrIsDlc2() ? 0x26C2u : 0x26AAu))) BossModeEnd("xworld abort: native boss mode in the wrong world (bridge 6541)"); }
    if (CurWorld() == g_xw.oWorld) { XwAbort("cancel: never left the world"); return; }
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return;
    __attribute__((aligned(16))) uint8_t prm[32] = {0};
    ((void (*)(void*))GrFn(0x1BF7D68))(prm); prm[7] = 0; prm[0xA] = 0; prm[0xE] = 1;
    ((void (*)(uint32_t, uint32_t, uint32_t))GrFn(0x3B28FC))(2, 0, 0);
    memset(&g_xr, 0, sizeof g_xr); g_xr.world = g_xw.oWorld; g_xr.start = XwReturnStart(g_xw.oWorld, g_xw.oPos, g_xw.oStart); g_xr.t0 = now; memcpy(g_xr.pos, g_xw.oPos, sizeof g_xr.pos); g_xr.active = 1; { int ne = EvSnap(g_xr.ev); if (ne) Log("XWORLD cancel: %d event scene(s) running before the world trip (cleared if they hold the load)", ne); }
    Log("XWORLD cancel: prewarm landed in 0x%02X, returning to world 0x%02X start %u (WarpOtherWorld)", CurWorld(), g_xw.oWorld, g_xr.start);
    XwAbort("prewarm cancelled");
    g_ps_row = 0; XsStart("XCANCEL", g_xr.world); g_xs.maxMs = 180000;  // xworld-return-1790
    HsAsked(g_xr.start);
    ((void (*)(uint8_t, uint8_t, uint32_t, uint32_t, void*))GrFn(0x22399B8))(g_xr.world, g_xw.oJourney, g_xr.start, g_xw.oMode, prm);
}
static ArenaRow g_rm_row; static void RmLanded(void);  // trips_run_move.h
static void XwTick(void) {
    XrTick();
    if (!g_xw.active) return;
    if (g_xw.cancel) { XwCancelTick(GetTickCount()); return; }
    DWORD now = GetTickCount(); ArenaRow* r = g_xw.row; const uint8_t* st = GameState(); if (!st) return;
    static DWORD lastLog; if (now - lastLog >= 2000) { lastLog = now; StageLog("XWORLD wait"); Log("XWORLD wait: GAMESTATE[2]=%u PlayerChar=%llX world 0x%02X (target 0x%02X) stage %d", st[2], (unsigned long long)PlayerChar(), CurWorld(), r->world, StageState()); }  // stage state 4->5 vs cell loading split
    if (g_cfg_xforce && g_xw.claimed && CurWorld() == r->world && g_xw.forced < 2) {
        int ss = StageState();
        if (!g_xw.forced) { g_xw.forced = 1; XwCentre(r, 0); Log("XFORCE %s +%lu ms: stage holds world 0x%02X (stage %d, seq %d), centre re-set", r->id, now - g_xw.t0, r->world, ss, (int)SeqState()); }
        if (ss >= 4) { g_xw.forced = 2; XwForceCells(r, now); }
    }
    if (g_xw.preDeferred && CurWorld() == r->world) { g_xw.preDeferred = 0; XwPreload(r, "after the world switch"); Log("XWORLD %s: world switched to 0x%02X at +%lu ms (mission seq state %d, GAMESTATE[2] %u)", r->id, r->world, now - g_xw.t0, (int)SeqState(), st[2]); }
    if (!g_xw.claimed && g_xw.tReady && now - g_xw.tReady > (DWORD)g_cfg_xhold) { XwCancel("nobody claimed it in time"); return; }
    if (!g_xw.claimed && now - g_xw.t0 > 120000) { XwAbort("prewarm 120 s"); return; }
    if (g_xw.claimed && now - (g_xw.tClaim > g_xw.t0 + 20000 ? g_xw.tClaim : g_xw.t0) > 60000) {  // no native fallback, but never leave the player stranded in the half-loaded target world / in a native boss mode
        Log("XWORLD %s: stage not ready 60 s after the world request (world 0x%02X target 0x%02X, PlayerChar %llX, stage %d, GAMESTATE[2] %u, EarlySwap %d), swap aborted, returning to world 0x%02X (bridge 6541)", r->id, CurWorld(), r->world, (unsigned long long)PlayerChar(), StageState(), st[2], g_cfg_xearly, g_xw.oWorld);
        g_xw.claimed = 0; XwCancel("claimed swap timed out"); return;
    }
    if (CurWorld() == r->world && PlayerChar() && StageState() == 5 && st[2] && !g_cfg_xearly) XsBlkRestore("stage 5, waiting for the load flag: cells must load (bridge 6541, CrossWorldBlockCells 2 deadlock)");
    if (CurWorld() != r->world || !PlayerChar() || StageState() != 5 || (st[2] && !g_cfg_xearly)) { g_xw.tReady = 0; return; }
    if (!g_xw.tReady) { g_xw.tReady = now; Log("XWORLD %s: landed in world 0x%02X, stage ready +%lu ms after the request%s", r->id, r->world, now - g_xw.t0, g_xw.claimed ? "" : " (prewarm, not claimed)"); }
    if (!g_xw.claimed) return;  // prewarm landed: keep the state (GAMESTATE[2] may stay 1 on Ally) until Fight now claims it; dropped by the timeout below
    if (now - g_xw.tReady < (DWORD)g_cfg_xsettle) return;
    g_xw.active = 0; CellSkipClose("arena swap");
    if (r == &g_rm_row) { XsBlkRestore("a run's next map"); RmLanded(); return; }  // no fight of this tool: the run puts him on his spot itself
    int sf = g_cfg_fn_summon; g_cfg_fn_summon = 0; g_xw_busy = 1;
    g_native_roster = 1; // only explicit roster/field trips still use the cross-world swap
    g_pick = r; int ok = FightNowEntry(r->mission); g_native_roster = 0;  // #23451: this exact row (an S<chr> row shares its mission id)
    g_xw_busy = 0; g_cfg_fn_summon = sf;
    Log("XWORLD %s: arena swap in the new world -> %d (+%lu ms after the request, +%lu ms after Fight now claimed it)", r->id, ok, now - g_xw.t0, now - g_xw.tClaim);
    XsBlkRestore("arena swap fired");
    if (!ok) { g_xw.active = 1; XwNative("arena swap refused"); }
}
// ---- training_crossworld.h:355-383
// Section 3.5 step 3. Prewarm stays next to XwStart so its XwPreload / XwStart calls remain direct.
// Training callers outside this file and trips_xstream.h go through g_dr_api only.
static int XwPrewarm(uint32_t mission, const char* tag) {
    if (!g_cfg_enable || !g_cfg_xworld || !g_cfg_xprewarm || g_xw_busy || g_xw.active) return 0;
    if (!mission) mission = g_cfg_xprewarm_mission ? g_cfg_xprewarm_mission : (uint32_t)g_xw_last_mission;
    if (mission && TrDlcBlockMission(mission)) return 0;  // host edit: g_host.DlcBlockMission
    ArenaRow* xr = mission ? FindRow(mission) : 0;
    if (!xr || CurWorld() < 0 || CurWorld() == xr->world) { Log("XWORLD prewarm (%s): nothing to do (mission 0x%X row %p world 0x%02X)", tag, mission, (void*)xr, CurWorld()); return 0; }
    if (NativeMissionRow(xr) || g_cfg_xprewarm < 2) { XwPreload(xr, "(menu opened, resources only: CrossWorldPrewarm 1 never switches the world, bridge 6550)"); return 0; }
    int ok = XwStart(xr, 0); Log("XWORLD prewarm (%s) %s -> %d", tag, xr->id, ok); return ok;
}
static int DrEnabled(void) { return g_cfg_xworld; }
static int DrPending(void) { return g_xw.active && !g_xw.claimed; }
#define N3_DR_CMD
#include "trips_xstream.h"
#undef N3_DR_CMD
__attribute__((constructor)) static void DrBind(void) {
    g_dr_api.Start = XwStart;
    g_dr_api.Cancel = XwCancel;
    g_dr_api.Prewarm = XwPrewarm;
    g_dr_api.ReturnStart = XwReturnStart;
    g_dr_api.Enabled = DrEnabled;
    g_dr_api.StreamWindowClose = PsClose;
    g_dr_api.Pending = DrPending;
    g_dr_api.HomeCapture = HomeCapture;  // host edit: the return spot is the tool's own (trips_return.h); was Training's, filled at attach
    g_dr_api.StreamStart = XsStart;
    g_dr_api.EvSnap = EvSnap;
    g_dr_api.Command = DrCommand;
}
// ---- training_entry_cover.h:160-167
// NearArenaOnly window end: the swap has fired, the player is released and the fade-in is not pending any more (then the held placeables stream normally)
static void PsFarTick(void) {
    static DWORD tOk;
    if (!g_ps.on || !g_ps_far) { tOk = 0; return; }
    if (g_xw.active || (g_ar.active && !g_ar.released) || g_fd.phase == 2 || g_fd.pend) { tOk = 0; return; }
    DWORD now = GetTickCount(); if (!tOk) tOk = now;
    if (now - tOk >= 250) { tOk = 0; PsClose("player has control and the fade-in is done"); }  // host edit: DrStreamClose (Training's forwarder to PsClose)
}
