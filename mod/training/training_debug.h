static __attribute__((noinline)) int DbgBossLine(char* o, int cap) {
    int len = 0, nb = 0; DWORD now = GetTickCount(); o[0] = 0;
    for (int i = 0; i < KB_MAX; ++i) {
        uint64_t a = g_kb[i].a; if (!a || now - g_kb[i].seen > 5000) continue;
        uint64_t st = 0, ai = 0, ctrl = 0, hc = 0, hm = 0; float kc = 0, km = 0; int dead = 0, s23 = -1, s35 = -1; uint64_t w0 = 0, wA8 = 0;
        if (!Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) continue;
        ActorHp(a, &hc, &hm);
        __try { kc = *(float*)(st + 0xAC); km = *(float*)(st + 0xB0); dead = *(int32_t*)(st + 0x48) == 1; w0 = *(volatile uint64_t*)(ctrl + 0x1060); wA8 = *(volatile uint64_t*)(ctrl + 0xA8); s23 = KbState(ai, 0x23); s35 = KbState(ai, 0x35); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        uint32_t act = ActIdOf(ctrl), mid = 0; DWORD mage = 0; MotOf(a, &mid, &mage);
        int ns = -1; for (int k = 0; k < NF_N; ++k) if (g_nf[k].a == a) ns = k;
        int n = snprintf(o + len, cap - len, "%sboss %p: action 0x%X, last motion 0x%X %lu ms ago, HP %llu/%llu%s, Ki %.1f/%.1f, 23=%d 35=%d dead %d, AI %d, bits1060 %016llX A8 %016llX%s, Ki breaks %d, NOFIN win %d broken %d",
            nb ? " | " : "", (void*)a, act, mid, mage, hc, hm, ns >= 0 && g_nf_off[ns] > 0 ? " (real, incl. hidden reserve)" : "", kc, km, s23, s35, dead, BhAiOn(a), w0, wA8,
            (w0 & (1ull << 0x3A)) && !(w0 & ((1ull << 62) | (1ull << 45) | (1ull << 33))) ? " BARE" : "", g_kb[i].nBreaks, ns >= 0 ? g_nf[ns].win : -1, ns >= 0 ? g_nf[ns].broken : -1);
        if (n > 0 && len + n < cap) len += n; nb++;
    }
    if (!nb) len += snprintf(o + len, cap - len, "no boss watched");
    float pp[4]; if (PlayerPos(pp) && len < cap) snprintf(o + len, cap - len, "; player %.0f %.0f %.0f", pp[0], pp[1], pp[2]);
    return nb;
}
typedef struct { UINT32 ver; void* cb; BOOL noThread, noCodecs; } DbgGpIn;
static int DbgShot(const char* tag, char* out, int cap) {
    out[0] = 0; HWND w = GetForegroundWindow(); RECT r; DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid);
    if (!w || pid != GetCurrentProcessId() || !GetWindowRect(w, &r) || r.right - r.left < 64) { r.left = 0; r.top = 0; r.right = GetSystemMetrics(SM_CXSCREEN); r.bottom = GetSystemMetrics(SM_CYSCREEN); }
    else { POINT p0 = {0, 0}; RECT c; if (GetClientRect(w, &c) && ClientToScreen(w, &p0) && c.right > 64) { r.left = p0.x; r.top = p0.y; r.right = p0.x + c.right; r.bottom = p0.y + c.bottom; } }
    int W = r.right - r.left, H = r.bottom - r.top; if (W <= 0 || H <= 0) return 0;
    HDC sdc = GetDC(0), mdc = CreateCompatibleDC(sdc); HBITMAP bm = CreateCompatibleBitmap(sdc, W, H); HGDIOBJ old = SelectObject(mdc, bm);
    BitBlt(mdc, 0, 0, W, H, sdc, r.left, r.top, SRCCOPY | CAPTUREBLT); SelectObject(mdc, old);
    CreateDirectoryA(g_dbg_dir, 0);
    SYSTEMTIME t; GetLocalTime(&t); char base[MAX_PATH + 64]; snprintf(base, sizeof base, "%s\\mark_%02d%02d%02d_%03d_%s", g_dbg_dir, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, tag);
    int ok = 0;
    {   static HMODULE gp; static ULONG_PTR tok; static int (WINAPI *gStart)(ULONG_PTR*, const DbgGpIn*, void*); static int (WINAPI *gFromH)(HBITMAP, HPALETTE, void**);
        static int (WINAPI *gSave)(void*, const WCHAR*, const GUID*, const void*); static int (WINAPI *gDisp)(void*); static int inited;
        if (!inited) { inited = 1; gp = LoadLibraryA("gdiplus.dll");
            if (gp) { *(FARPROC*)&gStart = GetProcAddress(gp, "GdiplusStartup"); *(FARPROC*)&gFromH = GetProcAddress(gp, "GdipCreateBitmapFromHBITMAP"); *(FARPROC*)&gSave = GetProcAddress(gp, "GdipSaveImageToFile"); *(FARPROC*)&gDisp = GetProcAddress(gp, "GdipDisposeImage");
                DbgGpIn in = {1, 0, FALSE, FALSE}; if (!gStart || !gFromH || !gSave || !gDisp || gStart(&tok, &in, 0) != 0) gp = 0; } }
        if (gp) { static const GUID jpg = {0x557CF401, 0x1A04, 0x11D3, {0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E}}; void* img = 0; WCHAR wp[MAX_PATH + 80];
            snprintf(out, cap, "%s.jpg", base); MultiByteToWideChar(CP_ACP, 0, out, -1, wp, MAX_PATH + 80);
            if (gFromH(bm, 0, &img) == 0 && img) { ok = gSave(img, wp, &jpg, 0) == 0; gDisp(img); } }
    }
    if (!ok) {  // 24-bit bmp fallback
        snprintf(out, cap, "%s.bmp", base); BITMAPINFOHEADER bi; memset(&bi, 0, sizeof bi); bi.biSize = sizeof bi; bi.biWidth = W; bi.biHeight = H; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
        DWORD row = ((DWORD)W * 3 + 3) & ~3u, sz = row * (DWORD)H; uint8_t* px = (uint8_t*)VirtualAlloc(0, sz, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (px && GetDIBits(mdc, bm, 0, (UINT)H, px, (BITMAPINFO*)&bi, DIB_RGB_COLORS)) {
            BITMAPFILEHEADER fh; memset(&fh, 0, sizeof fh); fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof bi; fh.bfSize = fh.bfOffBits + sz;
            HANDLE f = CreateFileA(out, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (f != INVALID_HANDLE_VALUE) { DWORD wr; WriteFile(f, &fh, sizeof fh, &wr, 0); WriteFile(f, &bi, sizeof bi, &wr, 0); WriteFile(f, px, sz, &wr, 0); CloseHandle(f); ok = 1; } }
        if (px) VirtualFree(px, 0, MEM_RELEASE);
    }
    DeleteObject(bm); DeleteDC(mdc); ReleaseDC(0, sdc);
    if (!ok) snprintf(out, cap, "(screenshot failed)");
    return ok;
}
static volatile LONG* DbgStopCounter(void) { uint64_t g = 0; if (!GrRd64(Grva(0x4759910), &g) || !g) return 0; return (volatile LONG*)(g + (TrIsDlc2() ? 0x598u : 0x590u) + 4 * 3); }
static __attribute__((noinline)) float DbgTimeScale(void) { uint64_t g = 0; float v = -1.0f; if (GrRd64(Grva(0x4759910), &g) && g) { __try { v = *(volatile float*)(g + (TrIsDlc2() ? 0x62Cu : 0x624u)); } __except (EXCEPTION_EXECUTE_HANDLER) { } } return v; }
static __attribute__((noinline)) void DbgFreeze(int on) {
    volatile LONG* c = DbgStopCounter(); if (!c) { Log("DBG FREEZE: no frame manager"); return; }
    __try {
        if (on) { InterlockedIncrement(c); InterlockedExchange(&g_dbg_frozen, 1); }
        else { LONG v; do { v = *c; if (v <= 0) break; } while (InterlockedCompareExchange(c, v - 1, v) != v); InterlockedExchange(&g_dbg_frozen, 0); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DBG FREEZE: stop counter write faulted"); }
}
static DWORD WINAPI DbgThread(LPVOID p) {
    (void)p; int fWas = 1, bWas = 1;  // ignore keys already held at start
    Log("DBG hotkeys (#9658): freeze VK 0x%X, BUG HERE VK 0x%X, shots -> %s", g_dbg_freeze_vk, g_dbg_bug_vk, g_dbg_dir);
    for (;;) {
        Sleep(30);
        HWND w = GetForegroundWindow(); DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid);
        int fg = pid == GetCurrentProcessId();
        int f = fg && g_dbg_freeze_vk && (GetAsyncKeyState(g_dbg_freeze_vk) & 0x8000), b = fg && g_dbg_bug_vk && (GetAsyncKeyState(g_dbg_bug_vk) & 0x8000);
        if (f && g_pst_live && !g_dbg_frozen && g_dbg_freeze_vk == g_fz_vk_freeze) f = 0;  // user #22589: in Practice this key drives the Practice freeze (FzKeyThread)
        if (f && !fWas) {
            int on = !g_dbg_frozen; LONG n = InterlockedIncrement(&g_dbg_n); char line[1400], shot[MAX_PATH + 96];
            if (on) { DbgFreeze(1); DbgBossLine(line, sizeof line); Sleep(120); DbgShot("freeze", shot, sizeof shot);
                Log("DBG FREEZE ON #%ld (F9; time scale now %.3f, 0 = frozen): %s; screenshot %s", n, DbgTimeScale(), line, shot); }
            else { DbgBossLine(line, sizeof line); DbgFreeze(0); Log("DBG FREEZE OFF #%ld (F9): %s", n, line); }
        }
        if (b && !bWas) {
            LONG n = InterlockedIncrement(&g_dbg_n); char line[1400], shot[MAX_PATH + 96];
            DbgBossLine(line, sizeof line); Log("BUG HERE #%ld (F8)%s: %s", n, g_dbg_frozen ? " (frozen)" : "", line);
            DbgShot("bug", shot, sizeof shot); Log("BUG HERE #%ld screenshot %s", n, shot);
        }
        fWas = f; bWas = b;
    }
    return 0;
}

// user #13274: our mod menus pause the game during Boss Matches and Practice. Same stop counter as the F9 freeze above (the game's own pause:
// time scale 0, logic and render keep running), held by its own flag so it never releases an F9 freeze or the native pause.
// Held only while (1) the EngineFix mod menu is open (Nioh3EngineFix_MenuOpen, polled every 30 ms on this thread), (2) a Training / Boss Match
// boss actor is alive in the scene, and (3) nothing time-driven is running: no load, arena swap / prewarm, return trip, fade, arena settle,
// summon or queued summon request. Released the moment any of these ends (closing the menu releases within 30 ms), and before a Return.
// [Training] MenuPause = 0 turns it off. See TECH_DEBT.md (live acceptance pending).
static int g_cfg_menupause = 1;
static __attribute__((noinline)) void MenuFreeze(int on, const char* why) {
    volatile LONG* c = DbgStopCounter(); if (!c) return;
    __try {
        if (on) { if (InterlockedCompareExchange(&g_menu_frozen, 1, 0) == 0) InterlockedIncrement(c); else return; }
        else { if (InterlockedCompareExchange(&g_menu_frozen, 0, 1) != 1) return; LONG v; do { v = *c; if (v <= 0) break; } while (InterlockedCompareExchange(c, v - 1, v) != v); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("MENU PAUSE: stop counter write faulted"); return; }
    Log("MENU PAUSE %s (%s; time scale now %.3f)", on ? "ON" : "OFF", why, DbgTimeScale());
}
static int MenuPauseBusy(void) {
    const uint8_t* gs = GameState();
    return (gs && gs[2]) || g_rh.active || g_xw.active || g_xr.active || g_fd.pend || g_fd.phase == 2 || (g_ar.active && !g_ar.released) || g_sp.active || g_rq_op;
}
// Pause requires a living actor, not merely an arena/session flag after a kill.
static int MenuPauseActorPresent(uint64_t a) {
    int dead = 0; uint64_t hp = 0, max = 0;
    return a && ActorInTable(a) && !ActorDeadNow(a, &dead, &hp, &max) && max && hp;
}
static uint64_t MlpMenuActor(void);  // move_list_panel_game.h: the Shift + M Move list page's boss actor while that page is open, else 0
static int MenuPauseBossPresent(void) {
    { const uint64_t ma = MlpMenuActor(); if (ma && MenuPauseActorPresent(ma)) return 1; }  // user 2026-12-23 a field boss without a HUD bar yet
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (SlotAlive(s) && MenuPauseActorPresent(g_slot_act[s])) return 1;
    uint64_t actors[8]; const int n = KbCollect(actors, 8, 0);
    for (int i = 0; i < n; ++i) if (MenuPauseActorPresent(actors[i])) return 1;
    return 0;
}
static volatile LONG g_menu_pause_allowed;
static volatile DWORD g_menu_pause_checked;
N3T_API int Nioh3Training_MenuPauseAllowed(void) {
    const DWORD checked = g_menu_pause_checked;
    return checked && (DWORD)(GetTickCount() - checked) < 250 && g_menu_pause_allowed;
}
static DWORD WINAPI MenuPauseThread(LPVOID p) {
    (void)p; Log("MENU PAUSE (#13274): on while the mod menu is open in a Boss Match / Practice session");
    for (;;) {
        Sleep(30);
        const int open = GateMenuOpen(), busy = open ? MenuPauseBusy() : 0;
        const int live = open && !busy && MenuPauseBossPresent();
        InterlockedExchange(&g_menu_pause_allowed, live);
        g_menu_pause_checked = GetTickCount();
        const int want = g_cfg_menupause && open && live && !busy;
        if (want && !g_menu_frozen) MenuFreeze(1, "mod menu opened");
        else if (!want && g_menu_frozen) MenuFreeze(0, !open ? "mod menu closed" : !live ? "session ended" : "a load / swap / summon started");
    }
    return 0;
}

#include "../boss_vitals/boss_vitals_game.h"  // user #14320/#14323/#14324: per-boss HP / Ki controls (Boss A / B pages)
#include "repeat_probe_game.h"  // human 2026-12-10 [Debug] RepeatProbe: boss repeat timeline (log only)
#include "ap_info_game.h"  // human 2026-12-07 Arts Proficiency tracking (always, read-only) + info panel ([ArtsProficiency] Info, default 0)
#include "../practice/practice_stats_game.h"  // user #22389: player infinite Ki, damage multipliers, boss Ki drain
#include "rush_speed_game.h"  // Boss Rush modifiers: speed events, health / damage, move cancelling (after practice_stats_game.h: its hooks)
#include "dps_access.h"  // human 2026-12-08 DPS meter lives in Nioh3DpsMeter.dll (TASK #197455); after practice_stats_game.h (Ki hook)
#include "fm_access.h"  // frame probe, frame meter and negative Ki meter live in Nioh3FrameMeter.dll (TASK #196146)
#include "sm_access.h"  // #126502 style meter lives in Nioh3StyleMeter.dll. Training calls the table (TASK #196044).
#include "cc_access.h"  // human 2026-12-10 crouch cancel trainer ([CrouchCancel] On, default 0): Nioh3SoulCores.dll (TASK #197465); after the style meter table (g_tmc ids)
#include "beyond_inf_game.h"  // human 2026-12-15 Beyond Infinity timing overlay ([BeyondInfinity] On, default 0)
#include "ki_pulse_game.h"  // human 2026-12-15 Ki Pulse timing trainer ([KiPulseTrainer] On, default 0)
#include "attack_overlay_game.h"  // human 2026-12-20: Attack names overlay ([AttackOverlay] On, default 0)
#include "stone_penance_game.h"  // human 2026-12-17 Stone of Penance +value pick ([StoneOfPenance], default -1 = off)
#include "metadata_actors_game.h"
#include "autobind/autobind_game.h"  // pc2 #23565: automatic boss action-file binding ([Debug] AutoBind, default 1, log only)
#include "moves/auto_moves_game.h"  // pc2 #23907: runtime boss move list from the loaded action file ([Debug] AutoMoves, default 1)
