// human 2026-12-20: "Attack names" overlay, game side (pure logic + names: attack_overlay.h, attack_overlay_names_gen.h).
// OFF by default: [AttackOverlay] On = 0 (mod menu Player > Player Training Tools > "Attack names"). Read only: nothing is written to the
// game and no input is touched.
//  - AoFeed (FpTick through the Ki Pulse slot of the frame-meter host, game thread, FpLock held): the player's action id, its start and its
//    hit-window count from the FRAMEPROBE player entry (g_fp[FP_PL], the same reads the style meter / crouch cancel trainer use). At the
//    start of each move: its action row R = [[ctrl+0xE8]+0x20] (only when [[ctrl+0xE8]] == the act): skill word u32 R+0xDC (SmSkillWord),
//    row id u16 R+0x0C. The weapon: the move table around R (rows of 0x150 bytes, Bonhomme's row signature) and the hash at +0xF0 of its
//    first low-stance idle row (anim u16 +0x20 0xFA0, Ninja 0x7D0). Cached per table, so the scan runs once per table.
//  - The frame-meter host has no slot of its own for this overlay (adding one = a new Nioh3FrameMeter.dll + host version): Training hands
//    the host a combined gate g_fm_kpt_gate = Ki Pulse trainer ON or this overlay ON, and a feed that runs both (FmKptGateFeed); each
//    feed still checks its own switch. Nioh3FrameMeter.dll is unchanged.
//  - Panel: drawn into the game's frames through Nioh3EngineFix like the Beyond Infinity / Ki Pulse panels (OBS Game Capture records it),
//    on layer 2 when Beyond Infinity timing is off, else layer 3 when Ki Pulse timing is off, else a click-through topmost window.
//    [AttackOverlay] X / Y = top-left of the usual text column in 1/1000 of the 16:9 picture; v5: the panel is pulled left to stay inside the picture (AoPlace) (default 790 / 200: the right side), Lines (1..12, default 4: human 2026-12-20 "4 at most"),
//    LifeMs (2000..30000, default 8000: game time, so a pause keeps the list).
#include "attack_overlay.h"
#include "attack_overlay_draw.h"
#include "../common/gdi_dib.h"
static AoList g_ao; static AoCtx g_ao_ctx; static SRWLOCK g_ao_lock = SRWLOCK_INIT;  // g_ao_ctx: game thread only (AoFeed), reset with the list
static volatile LONG g_ao_ver, g_ao_thread;  // g_ao_on / g_fm_kpt_gate: fm_access.h (the frame-meter host reads the gate)
static int g_cfg_ao_x = 790, g_cfg_ao_y = 200, g_cfg_ao_lines = AO_LINES_DEF, g_cfg_ao_life = 8000;
static char g_ao_ini[MAX_PATH];
static HWND g_ao_wnd, g_ao_game;
static int g_ao_W, g_ao_H;
static DWORD WINAPI AoThread(LPVOID p);
static void AoGateSync(void) { InterlockedExchange(&g_fm_kpt_gate, (g_kpt_on || g_ao_on) ? 1 : 0); }
static void AoLoadIni(const char* ini) {
    snprintf(g_ao_ini, sizeof g_ao_ini, "%s", ini);
    AcquireSRWLockExclusive(&g_ao_lock); AoReset(&g_ao); AoCtxReset(&g_ao_ctx); ReleaseSRWLockExclusive(&g_ao_lock);
    InterlockedExchange(&g_ao_on, GetPrivateProfileIntA("AttackOverlay", "On", 0, ini) ? 1 : 0);
    g_cfg_ao_x = (int)GetPrivateProfileIntA("AttackOverlay", "X", 790, ini); if (g_cfg_ao_x < 0 || g_cfg_ao_x > 950) g_cfg_ao_x = 790;
    g_cfg_ao_y = (int)GetPrivateProfileIntA("AttackOverlay", "Y", 200, ini); if (g_cfg_ao_y < 0 || g_cfg_ao_y > 950) g_cfg_ao_y = 200;
    g_cfg_ao_lines = (int)GetPrivateProfileIntA("AttackOverlay", "Lines", AO_LINES_DEF, ini); if (g_cfg_ao_lines < 1 || g_cfg_ao_lines > AO_MAX) g_cfg_ao_lines = AO_LINES_DEF;
    g_cfg_ao_life = (int)GetPrivateProfileIntA("AttackOverlay", "LifeMs", 8000, ini); if (g_cfg_ao_life < 2000 || g_cfg_ao_life > 30000) g_cfg_ao_life = 8000;
    InterlockedExchange(&g_ao_size, AoSizeClamp((int)GetPrivateProfileIntA("AttackOverlay", "Size", AO_SIZE_DEF, ini)));  // v7
    AoGateSync();
    Log("ATTACK OVERLAY: [AttackOverlay] On %d (panel at %d / %d of 1000, %d lines, %d ms, size %d px at 1080p), %d skill names, %d weapon tables (read-only)",
        (int)g_ao_on, g_cfg_ao_x, g_cfg_ao_y, g_cfg_ao_lines, g_cfg_ao_life, (int)g_ao_size, AO_SKILLS_N, AO_WEAPONS_N);
}
// Move-table row test: >= 80 % of the signature bytes match (Bonhomme's N3.isRow). Caller holds __try.
static int AoIsRowRaw(uint64_t r) {
    int hit = 0; const volatile uint8_t* b = (const volatile uint8_t*)r;
    for (int i = 0; i < AO_SIG_N; ++i) if (b[k_ao_sig[i].off] == k_ao_sig[i].v) ++hit;
    return hit * 5 >= AO_SIG_N * 4;
}
#define AO_ROW 0x150
#define AO_TCACHE 8
typedef struct { uint64_t s, e; int w; } AoTable;
static AoTable g_ao_tab[AO_TCACHE]; static int g_ao_tabNext, g_ao_lastW = -1;
// The weapon of the table holding row r (-1 = a shared table / unknown); *inTable = r is in that weapon's own table.
static __attribute__((noinline)) int AoWeaponOfRow(uint64_t r, int* inTable) {
    *inTable = 0;
    if (r < 0x10000) return g_ao_lastW;
    for (int i = 0; i < AO_TCACHE; ++i) {
        const AoTable* t = &g_ao_tab[i];
        if (t->s && r >= t->s && r <= t->e && (r - t->s) % AO_ROW == 0) { if (t->w >= 0) { *inTable = 1; g_ao_lastW = t->w; return t->w; } return g_ao_lastW; }
    }
    uint64_t s = r, e = r; int w = -1; uint32_t h7 = 0; int have7 = 0, ok = 0;
    __try {
        if (AoIsRowRaw(r)) {
            for (int k = 0; k < 4000 && AoIsRowRaw(s - AO_ROW); ++k) s -= AO_ROW;
            for (int k = 0; k < 4000 && AoIsRowRaw(e + AO_ROW); ++k) e += AO_ROW;
            for (uint64_t x = s; x <= e; x += AO_ROW) {
                const uint16_t an = *(volatile uint16_t*)(x + 0x20);
                if (an == 0xFA0) { w = AoWeaponOfHash(*(volatile uint32_t*)(x + 0xF0)); break; }
                if (an == 0x7D0 && !have7) { h7 = *(volatile uint32_t*)(x + 0xF0); have7 = 1; }
            }
            if (w < 0 && have7) w = AoWeaponOfHash(h7);
            ok = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) return g_ao_lastW;
    AoTable* t = &g_ao_tab[g_ao_tabNext]; g_ao_tabNext = (g_ao_tabNext + 1) % AO_TCACHE;
    t->s = s; t->e = e; t->w = w;
    static int nl;
    if (nl++ < 200) Log("ATTACK OVERLAY: move table %p..%p (%llu rows) = %s", (void*)s, (void*)e, (unsigned long long)((e - s) / AO_ROW + 1), w >= 0 ? k_ao_weapons[w].name : "shared table / unknown weapon");
    if (w >= 0) { *inTable = 1; g_ao_lastW = w; return w; }
    return g_ao_lastW;
}
// The current move's action row (only when [P] == act): skill word R+0xDC, row id R+0x0C, row address. 0 = not readable this tick.
static __attribute__((noinline)) int AoReadRow(uint64_t ctrl, uint32_t act, uint32_t* word, uint32_t* rowId, uint64_t* row) {
    uint64_t p = 0, r = 0;
    if (!ctrl || !Rd64(ctrl + 0xE8, &p) || p < 0x10000) return 0;
    __try {
        if (*(volatile uint32_t*)p != act) return 0;
        r = *(volatile uint64_t*)(p + 0x20); if (r < 0x10000) return 0;
        *word = *(volatile uint32_t*)(r + 0xDC);
        *rowId = *(volatile uint16_t*)(r + 0x0C);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    *row = r; return 1;
}
static void AoFeed(void) {  // FpTick, FpLock held
    if (!g_ao_on) return;
    const int pl = g_fp[FP_PL].valid;
    const uint32_t act = pl ? g_fp[FP_PL].run.act : AO_ACT_NONE;
    if (!pl || act == AO_ACT_NONE) return;
    static uint32_t rAct = AO_ACT_NONE, rWord = AO_ACT_NONE, rRow = AO_ACT_NONE; static double rT0 = -2.0; static uint64_t rRowP; static int rRead, rTries;
    const double t0 = g_fp[FP_PL].run.t0;
    if (act != rAct || t0 != rT0) { rAct = act; rT0 = t0; rWord = rRow = AO_ACT_NONE; rRowP = 0; rRead = 0; rTries = 0; }
    static int rW = -1, rIn, rWDone;
    if (!rRead && rTries < 3) { ++rTries; rRead = AoReadRow(g_fp[FP_PL].ctrl, act, &rWord, &rRow, &rRowP); rWDone = 0; }
    if (rRead && !rWDone) { rWDone = 1; rW = AoWeaponOfRow(rRowP, &rIn); }  // every run (cached per table): the lead-in rows need their weapon too
    AoRunNote(&g_ao_ctx, act, t0, rRead ? rRow : AO_ACT_NONE, rRead ? rW : -1, rRead ? rIn : 0, g_fp[FP_PL].run.hits);
    AcquireSRWLockExclusive(&g_ao_lock);
    const int go = AoStep(&g_ao, act, t0, g_fp[FP_PL].run.hits, AoSkill(rWord) != 0);
    ReleaseSRWLockExclusive(&g_ao_lock);
    if (!go) return;
    int inTable = rIn; const int w = rRead ? rW : AoWeaponOfRow(rRowP, &inTable);
    char name[AO_NAME], tag[AO_TAG];
    const uint32_t rowUse = rRead ? rRow : AO_ACT_NONE;
    int kind = AoNameMoveCtx(&g_ao_ctx, act, rWord, rowUse, w, inTable, t0, name, sizeof name, tag, sizeof tag);
    if (AoDodgeWindow(kind, g_fp[FP_PL].run.hits, g_fp[FP_PL].run.hits > 0 ? g_fp[FP_PL].run.hit[0] : -1.0)) {  // window at frame 0 = a dodge
        snprintf(name, sizeof name, "Dodge (window at %.0f ms)", g_fp[FP_PL].run.hit[0]); kind = AO_L_SKILL;
    }
    if (AoHiddenMove(kind, name)) kind = AO_L_SKILL;  // dodge attack / bare id: not listed (attack_overlay.h AoHiddenMove)
    AoNoteListed(&g_ao_ctx, kind, act, rowUse != AO_ACT_NONE ? rowUse : act, w, t0, name);
    if (!AoListed(kind)) {  // universal skill: not shown (the style meter names those)
        static int ns; if (ns++ < 2000) Log("ATTACK OVERLAY: act 0x%X skill 0x%X %s -> %s [universal, not listed]", act, rWord, w >= 0 ? k_ao_weapons[w].name : "?", name);
        return;
    }
    AcquireSRWLockExclusive(&g_ao_lock);
    if (kind == AO_L_MERGE) AoPushMerge(&g_ao, g_fp_gms, act); else AoPush(&g_ao, name, tag, kind, g_fp_gms, act);
    ReleaseSRWLockExclusive(&g_ao_lock);
    InterlockedIncrement(&g_ao_ver);
    static int nl;
    if (nl++ < 20000) Log("ATTACK OVERLAY: act 0x%X row 0x%X skill 0x%X %s -> %s [%s]%s (before: 0x%X, %d windows)", act, rRead ? rRow : 0xFFFFu, rWord, w >= 0 ? k_ao_weapons[w].name : "?",
                          name, kind == AO_L_MA ? "MA" : kind == AO_L_TA ? "TA" : kind == AO_L_SKILL ? "skill" : kind == AO_L_BASIC ? "basic" : kind == AO_L_MERGE ? "same move" : "unnamed",
                          inTable ? "" : " (shared table)", g_ao_ctx.prev.act, g_ao_ctx.prev.hits);
    if (!g_ao_thread && InterlockedExchange(&g_ao_thread, 1) == 0) { HANDLE th = CreateThread(0, 0, AoThread, 0, 0, 0); if (th) CloseHandle(th); else Log("ATTACK OVERLAY: draw thread failed (%lu)", GetLastError()); }
}
// user 2026-12-22 [Summon] FreshRound: a round reset clears the list (game thread, like AoFeed).
static void AoRoundReset(void) { AcquireSRWLockExclusive(&g_ao_lock); AoReset(&g_ao); AoCtxReset(&g_ao_ctx); ReleaseSRWLockExclusive(&g_ao_lock); InterlockedIncrement(&g_ao_ver); }
static void FmKptGateFeed(void) { KptFeed(); AoFeed(); }  // the frame-meter host's Ki Pulse slot: both trainers (each checks its own switch)
N3T_API int Nioh3Training_AoGet(void) { return (int)g_ao_on; }
N3T_API int Nioh3Training_AoSet(int on) {
    const LONG was = InterlockedExchange(&g_ao_on, on ? 1 : 0);
    if (on && !was) { AcquireSRWLockExclusive(&g_ao_lock); AoReset(&g_ao); AoCtxReset(&g_ao_ctx); ReleaseSRWLockExclusive(&g_ao_lock); InterlockedIncrement(&g_ao_ver); }
    AoGateSync();
    if (g_ao_ini[0]) WritePrivateProfileStringA("AttackOverlay", "On", on ? "1" : "0", g_ao_ini);
    Log("ATTACK OVERLAY: %s (mod menu)", on ? "on" : "off");
    return (int)g_ao_on;
}
// the panel's premultiplied pixels (Style Meter text look, attack_overlay_draw.h AoRender)
// v7: [AttackOverlay] Size from the mod menu (Left / Right = one step); live, the draw thread re-measures every loop. Returns the new size.
N3T_API int Nioh3Training_AoSizeGet(void) { return (int)g_ao_size; }
N3T_API int Nioh3Training_AoSizeStep(int dir) {
    const int v = AoSizeClamp((int)g_ao_size + (dir > 0 ? AO_SIZE_STEP : dir < 0 ? -AO_SIZE_STEP : 0));
    InterlockedExchange(&g_ao_size, v); InterlockedIncrement(&g_ao_ver);
    if (g_ao_ini[0]) { char b[16]; snprintf(b, sizeof b, "%d", v); WritePrivateProfileStringA("AttackOverlay", "Size", b, g_ao_ini); }
    Log("ATTACK OVERLAY: size %d px at 1080p (mod menu)", v);
    return v;
}
static void AoPaintPx(uint32_t* px, int w, int h) {
    AoList a; AcquireSRWLockShared(&g_ao_lock); a = g_ao; ReleaseSRWLockShared(&g_ao_lock);
    const BnGeo g = BnGeom(g_ao_W, g_ao_H, g_cfg_ao_x, g_cfg_ao_y);
    AoRender(px, w, h, &a, g_fp_gms, g_cfg_ao_lines, g_cfg_ao_life, g.fontPx);
}
static int AoAnimNow(void) { AcquireSRWLockShared(&g_ao_lock); const int an = AoAnimating(&g_ao, g_fp_gms); ReleaseSRWLockShared(&g_ao_lock); return an; }
static int AoAliveNow(void) {
    AcquireSRWLockShared(&g_ao_lock);
    int alive = 0; for (int i = 0; i < g_ao.n && i < g_cfg_ao_lines; ++i) if (AoFade(g_fp_gms - g_ao.l[i].t, g_cfg_ao_life)) ++alive;
    ReleaseSRWLockShared(&g_ao_lock);
    return alive;
}
static BOOL CALLBACK AoFind(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_ao_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_ao_game = h; return FALSE;
}
static LRESULT CALLBACK AoProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }  // drawn with UpdateLayeredWindow (AoWindowDraw)
    return DefWindowProcW(h, msg, wp, lp);
}
static int AoLayerDraw(int layer, int x, int y, int w, int h, int refW, int refH) {
    uint32_t* px = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, (size_t)w * h * 4); int ok = 0;
    if (!px) return 0;
    __try { AoPaintPx(px, w, h); ok = p_bifLayerSet(layer, x, y, w, h, refW, refH, px, w * 4, 1.f); } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    HeapFree(GetProcessHeap(), 0, px);
    return ok;
}
// own-window fallback: the same pixels through UpdateLayeredWindow (per-pixel alpha, so the fades and the shadow look the same)
static void AoWindowDraw(HWND wnd, int w, int h) {
    HDC scr = GetDC(0), dc = CreateCompatibleDC(scr); void* bits = 0;
    HBITMAP bm = dc ? N3Dib32(dc, w, h, &bits) : 0;
    if (bm && bits) {
        HGDIOBJ old = SelectObject(dc, bm);
        __try { AoPaintPx((uint32_t*)bits, w, h); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(bits, 0, (size_t)w * h * 4); }
        GdiFlush();
        POINT origin = {0, 0}; SIZE size = {w, h}; BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(wnd, scr, NULL, &size, dc, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
    }
    if (bm) DeleteObject(bm);
    if (dc) DeleteDC(dc);
    ReleaseDC(0, scr);
}
static DWORD WINAPI AoThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = AoProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingAttacks";
    RegisterClassExW(&wc);
    g_ao_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_ao_wnd) { Log("ATTACK OVERLAY: overlay window failed (%lu), panel not drawn", GetLastError()); return 0; }
    int shown = 0, layShown = -1, layBad = 0, saidLay = -1; LONG lastVer = -1; RECT last = {0}; DWORD lastAge = 0;
    for (;;) {
        Sleep(15);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_ao_game || !IsWindow(g_ao_game)) { g_ao_game = 0; EnumWindows(AoFind, 0); }
        const uint8_t* gs = GameState();
        const int want = g_ao_on && PlayerChar() && !(gs && gs[2]) && g_ao_game && !IsIconic(g_ao_game) && GetForegroundWindow() == g_ao_game && !GateMenuOpen() && AoAliveNow() > 0;
        const int layer = layBad ? -1 : !g_bif_on ? 2 : !g_kpt_on ? 3 : -1;  // the Beyond Infinity / Ki Pulse layers while those panels are off
        const int lay = layer >= 0 && BifLayerOk();
        if (!want || lay) { if (shown) { ShowWindow(g_ao_wnd, SW_HIDE); shown = 0; } }
        if (layShown >= 0 && (!want || !lay || layShown != layer)) { if (!(layShown == 2 && g_bif_on) && !(layShown == 3 && g_kpt_on)) BifLayerHide(layShown); layShown = -1; }
        if (!want) continue;
        RECT cr; GetClientRect(g_ao_game, &cr); POINT o = {0, 0}; ClientToScreen(g_ao_game, &o);
        g_ao_W = cr.right; g_ao_H = cr.bottom;
        const BnGeo g = BnGeom(cr.right, cr.bottom, g_cfg_ao_x, g_cfg_ao_y);
        const AoLook lk = AoLookFor(g.fontPx, g_cfg_ao_lines); const int ww = lk.w, wh = lk.h;
        int sx = 0, sy = 0; AoPlace(cr.right, cr.bottom, g_cfg_ao_x, g_cfg_ao_y, g.fontPx, g_cfg_ao_lines, &sx, &sy);  // v5: kept inside the picture
        const LONG v = g_ao_ver; const DWORD tick = GetTickCount();
        const int age = tick - lastAge >= (AoAnimNow() ? 15u : 250u);  // a line arriving: every loop; else the fade, 4 times a second
        if (lay) {
            if (v == lastVer && layShown == layer && !age) { p_bifLayerSet(layer, sx, sy, ww, wh, cr.right, cr.bottom, 0, 0, 1.f); continue; }  // keep alive
            const int ok = AoLayerDraw(layer, sx, sy, ww, wh, cr.right, cr.bottom);
            if (ok != saidLay) { saidLay = ok; Log(ok ? "ATTACK OVERLAY: drawing into the game's frames through Nioh3EngineFix (layer %d; OBS Game Capture records it)"
                                                    : "ATTACK OVERLAY: Nioh3EngineFix refused layer %d - own window", layer); }
            if (!ok) { layBad = 1; continue; }
            layShown = layer; lastVer = v; lastAge = tick; continue;
        }
        RECT want_r = {o.x + sx, o.y + sy, o.x + sx + ww, o.y + sy + wh};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_ao_wnd, HWND_TOPMOST, want_r.left, want_r.top, ww, wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        if (v != lastVer || age) { lastVer = v; lastAge = tick; AoWindowDraw(g_ao_wnd, ww, wh); }
    }
}
