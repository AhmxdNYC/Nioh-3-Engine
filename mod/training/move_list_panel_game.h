// user 2026-12-23 boss move list panel ("a keyboard shortcut to see this new move list and stuff per boss").
// [Practice] MoveListPanel (default 0 = off: no key is read, nothing drawn, no file loaded). ON:
//   Shift + M      (KeyMoveList, VK 77)          panel on / off for the boss you are fighting (the boss the action log saw act last;
//                                                 a boss gone from sight keeps its list, marked 'not in sight'). No boss: a 'No boss' line.
//   Shift + Home   (KeyMoveListState, VK 36)      next state page (Regular -> Dark Realm -> Low HP, pages with moves only)
//   Shift + PgUp / Shift + PgDn (KeyMoveListUp 33 / KeyMoveListDown 34)  scroll the page
//   A paging key stops the panel following the boss; Shift + M twice follows again.
// What it shows: boss name, the boss's state now (Regular / Dark Realm / Low HP), the state pages with move counts, then the moves of the
// page (mod/shared/move_list_panel.h: names + script column from Nioh3Training_boss_moves.tsv, hits / RED / AI weight / recast /
// distance from Nioh3Training_boss_plans.tsv), the move the boss is doing now highlighted. Picking a move to repeat stays in the mod
// menu (Boss > Boss moves); the hint line says so.
// Reads only: the action log's current action (g_alw, ActLogTick), DrIsOn and the boss HP (as move_states_game.h). The keys are read the
// same way as the other Shift shortcuts (GetAsyncKeyState on the key thread, never blocked: the game still gets them).
// Drawn in a click-through topmost window (own window only, not the game frame layers the other panels share).
// user 2026-12-23 v2 ("doesn't pause the fight ... nor let me move to the options using the keyboard"): with Boss Rematch's
// Nioh3BossRematch_OpenMoveList export, Shift + M opens the MOD MENU on its 'Move list' page instead of the overlay above. The page is the
// mod menu's own page, so it gets the menu's own keyboard / pad navigation (EngineFix swallows its nav keys from the game exactly as on every
// other page) and the existing menu pause (training_debug.h MenuPauseThread: stop counter while the menu is open, a live boss is present and
// nothing time-driven runs; released the moment the menu closes, a load / swap / summon starts or the boss is gone). Up / Down pick a move,
// Left / Right change the state page, Enter repeats it (Boss moves path: the boss is put in the move's state first), Esc or Shift + M closes.
// Training only feeds the page: MlmSnap (shared/move_list_menu.h) built here on the game thread, copied by Nioh3Training_MoveListSnap.
// Without that export (older Boss Rematch) Shift + M still shows the read-only overlay.
#include "../shared/move_list_panel.h"
#include "../shared/move_list_menu.h"
static int g_cfg_mlp;
static MlpPlans g_mlp_plans;
static volatile LONG g_mlp_show;  // panel on (Shift + M)
static MlpView g_mlp_view;  // game thread only
static uint32_t g_mlp_chr;  // the boss shown (kept while it is out of sight)
static DWORD g_mlp_last;  // last snapshot (0 = rebuild now)
enum { MLP_ROWS_MAX = 16 };
typedef struct {
    int valid, inSight, state, page, n, top, rows, cur;
    int counts[MS_N];
    char title[96], sub[96];
    struct { char name[MS_NAME], facts[96]; uint8_t cur, red, page; } r[MLP_ROWS_MAX];
} MlpSnap;
static MlpSnap g_mlp_snap; static SRWLOCK g_mlp_lock = SRWLOCK_INIT; static volatile LONG g_mlp_ver, g_mlp_thread;
static DWORD WINAPI MlpThread(LPVOID p);
static volatile LONG g_mlp_menu;  // the mod menu's Move list page was opened with Shift + M (cleared once the mod menu is closed)
static DWORD g_mlp_menu_t;        // when (the menu takes a moment to open)
static MlmSnap g_mlm;             // menu page snapshot, under g_mlp_lock
// move_hooks.h Nioh3Training_GetMoveBoss: while the Move list page is open its boss is the 'move boss' (the Boss moves repeat path checks it)
static uint32_t MlpMenuChr(void) { return g_cfg_mlp && g_mlp_menu ? g_mlp_chr : 0; }
static volatile LONG64 g_mlp_actor;  // that boss's actor when last seen acting (MlpTick); the menu pause thread checks it is still alive
static uint64_t MlpMenuActor(void) { return g_cfg_mlp && g_mlp_menu ? (uint64_t)g_mlp_actor : 0; }
N3T_API int Nioh3Training_MoveListSnap(void* out, int size) {
    if (!out || size < (int)sizeof(MlmSnap) || !g_cfg_mlp) return 0;
    AcquireSRWLockShared(&g_mlp_lock); memcpy(out, &g_mlm, sizeof(MlmSnap)); ReleaseSRWLockShared(&g_mlp_lock);
    return ((MlmSnap*)out)->chr ? 1 : 0;
}
static void* MlpRematchFn(const char* name) { HMODULE m = N3ModA("Nioh3BossRematch"); return m ? (void*)GetProcAddress(m, name) : 0; }
static void MlpPlansPath(char* p, size_t n) { snprintf(p, n, "%s/Nioh3Training_boss_plans.tsv", g_dir); }
static void MlpLoadIni(const char* ini) {
    g_cfg_mlp = GetPrivateProfileIntA("Practice", "MoveListPanel", 0, ini) != 0;
    int rows = 0;
    if (g_cfg_mlp) {
        char p[MAX_PATH]; MlpPlansPath(p, sizeof p);
        FILE* f = fopen(p, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET);
            if (L > 0 && L < 4 * 1024 * 1024) { char* t = (char*)malloc((size_t)L + 1); if (t) { const size_t got = fread(t, 1, (size_t)L, f); t[got] = 0; rows = MlpLoadText(&g_mlp_plans, t); free(t); } }
            fclose(f);
        }
    }
    Log("MOVE LIST PANEL: [Practice] MoveListPanel %d, %d plan rows (%d bosses) from Nioh3Training_boss_plans.tsv, %d move rows (Shift + M, read only)", g_cfg_mlp, rows, g_mlp_plans.nb, g_mst.n);
}
// the boss to show: the action-log slot whose boss acted most recently (seen in the last 3 s); out *slot, *cur action, *actor
static uint32_t MlpPickBoss(int* slot, uint32_t* cur, uint64_t* actor) {
    const DWORD now = GetTickCount(); int best = -1; DWORD bestSeen = 0;
    for (int s = 0; s < KB_MAX; ++s) {
        if (!g_alw[s].valid || !g_alw[s].a || !g_alw[s].chr || now - g_alw[s].seen > 3000) continue;
        const int known = MsHasScript(&g_mst, g_alw[s].chr) || MlpBossName(&g_mlp_plans, g_alw[s].chr) || MsFind(&g_mst, g_alw[s].chr, g_alw[s].id) >= 0;
        if (!known) continue;
        if (best < 0 || (int)(g_alw[s].seen - bestSeen) > 0) { best = s; bestSeen = g_alw[s].seen; }
    }
    if (best < 0) return 0;
    *slot = best; *cur = g_alw[best].id; *actor = g_alw[best].a;
    return g_alw[best].chr;
}
static void MlpBossTitle(uint32_t chr, char* b, size_t n) {
    char nm[48] = "";
    const char* pn = MlpBossName(&g_mlp_plans, chr);
    if (pn) snprintf(nm, sizeof nm, "%s", pn); else if (!Nioh3Training_BossName(chr, nm, (int)sizeof nm) || !nm[0]) snprintf(nm, sizeof nm, "Boss %u", chr);
    snprintf(b, n, "%s", nm);
}
// game thread (BhkTick, every 50 ms): rebuild the snapshot 5 times a second while the panel is on
static void MlpTick(void) {
    if (!g_cfg_mlp || (!g_mlp_show && !g_mlp_menu)) return;
    const DWORD now = GetTickCount();
    if (g_mlp_menu && !GateMenuOpen() && now - g_mlp_menu_t > 2500) { InterlockedExchange(&g_mlp_menu, 0); Log("MOVE LIST PANEL: menu page closed"); if (!g_mlp_show) return; }
    if (g_mlp_last && now - g_mlp_last < 200) return;
    g_mlp_last = now | 1;
    int slot = -1; uint32_t cur = 0xFFFFFFFFu; uint64_t a = 0;
    const uint32_t chr = MlpPickBoss(&slot, &cur, &a);
    if (chr && chr != g_mlp_chr) { g_mlp_chr = chr; g_mlp_view.top = 0; g_mlp_view.follow = 1; }
    if (chr && chr == g_mlp_chr && a) InterlockedExchange64(&g_mlp_actor, (LONG64)a);
    MlpSnap sn; memset(&sn, 0, sizeof sn); sn.cur = -1; sn.state = -1;
    if (g_mlp_chr) {
        sn.valid = 1; sn.inSight = chr == g_mlp_chr;
        if (sn.inSight) {
            int dark = 0; __try { dark = DrIsOn(a); } __except (EXCEPTION_EXECUTE_HANDLER) { dark = 0; }
            const int ph = slot >= 0 && g_ms_st[slot].a == a ? g_ms_st[slot].phase : 0;
            sn.state = MsState(dark, MsLowNow(chr, ph, MsBossHpPct(a)));
        }
        for (int k = 0; k < MS_N; ++k) sn.counts[k] = MlpCount(&g_mst, &g_mlp_plans, g_mlp_chr, k);
        if (g_mlp_view.follow) {  // follow: the page of the move he is doing now, else the page of his state
            static MlpItem all[MLP_ITEMS];
            const int na = MlpBuild(&g_mst, &g_mlp_plans, g_mlp_chr, -1, all, MLP_ITEMS);
            const int ci = sn.inSight ? MlpFind(all, na, cur) : -1;
            if (ci >= 0) g_mlp_view.page = all[ci].state;
            else if (sn.state >= 0 && sn.counts[sn.state] > 0) g_mlp_view.page = sn.state;
        }
        if (g_mlp_view.page < 0 || g_mlp_view.page >= MS_N || !sn.counts[g_mlp_view.page]) g_mlp_view.page = MlpNextPage(sn.counts, g_mlp_view.page < 0 || g_mlp_view.page >= MS_N ? MS_REG : g_mlp_view.page);
        static MlpItem it[MLP_ITEMS];
        const int n = MlpBuild(&g_mst, &g_mlp_plans, g_mlp_chr, g_mlp_view.page, it, MLP_ITEMS);
        const int ci = sn.inSight ? MlpFind(it, n, cur) : -1;
        MlpClamp(&g_mlp_view, n, MLP_ROWS_MAX, ci);
        sn.page = g_mlp_view.page; sn.n = n; sn.top = g_mlp_view.top; sn.cur = ci;
        char nm[48]; MlpBossTitle(g_mlp_chr, nm, sizeof nm);
        snprintf(sn.title, sizeof sn.title, "%s%s", nm, sn.inSight ? "" : "  (not in sight)");
        if (sn.inSight) snprintf(sn.sub, sizeof sn.sub, "State now: %s", MsStateName(sn.state));
        else snprintf(sn.sub, sizeof sn.sub, "State now: -");
        for (int i = 0; i < MLP_ROWS_MAX && sn.top + i < n; ++i) {
            const MlpItem* m = &it[sn.top + i];
            MlpName(m, sn.r[i].name, sizeof sn.r[i].name);
            MlpFacts(m, sn.r[i].facts, sizeof sn.r[i].facts);
            sn.r[i].cur = sn.top + i == ci; sn.r[i].red = m->pl && m->pl->red; ++sn.rows;
        }
    }
    static MlmSnap mm;
    if (g_mlp_menu) {  // the menu page: every page, every row (the page scrolls itself)
        memset(&mm, 0, sizeof mm); mm.size = sizeof mm; mm.version = MLM_VERSION; mm.cur = 0xFFFFFFFFu; mm.state = -1; mm.page = MS_REG;
        if (g_mlp_chr) {
            mm.chr = g_mlp_chr; mm.inSight = sn.inSight; mm.state = sn.state; mm.cur = sn.inSight ? cur : 0xFFFFFFFFu;
            MlpBossTitle(g_mlp_chr, mm.boss, sizeof mm.boss);
            static MlpItem pg[MLP_ITEMS];
            int curPage = -1;
            for (int k = 0; k < MS_N && k < MLM_PAGES; ++k) {
                const int n = MlpBuild(&g_mst, &g_mlp_plans, g_mlp_chr, k, pg, MLP_ITEMS);
                for (int i = 0; i < n && mm.n[k] < MLM_ROWS; ++i) {
                    MlmRow* r = &mm.r[k][mm.n[k]++];
                    r->id = pg[i].id; r->red = pg[i].pl && pg[i].pl->red; r->cur = sn.inSight && pg[i].id == cur;
                    if (r->cur && curPage < 0) curPage = k;
                    MlpName(&pg[i], r->name, sizeof r->name);
                    MlpFacts(&pg[i], r->facts, sizeof r->facts);
                }
            }
            mm.page = curPage >= 0 ? curPage : sn.state >= 0 && sn.state < MLM_PAGES && mm.n[sn.state] ? sn.state : MlmStep(&mm, MS_N - 1, 1);
        }
    }
    AcquireSRWLockExclusive(&g_mlp_lock); g_mlp_snap = sn; if (g_mlp_menu) g_mlm = mm; ReleaseSRWLockExclusive(&g_mlp_lock);
    InterlockedIncrement(&g_mlp_ver);
}
// BhkTick (game thread): the panel keys. Returns the request bits it did not handle.
static LONG MlpKey(LONG rq, LONG bitToggle, LONG bitState, LONG bitUp, LONG bitDown) {
    if (!(rq & (bitToggle | bitState | bitUp | bitDown))) return rq;
    if ((rq & bitToggle) && GateMenuOpen()) {  // v2: Shift + M with the mod menu open closes it when it shows the Move list page
        int (*shown)(void) = (int (*)(void))MlpRematchFn("Nioh3BossRematch_MoveListShown");
        if (g_mlp_menu && shown && shown()) {
            int (*mc)(const char*) = (int (*)(const char*))GateEf("Nioh3EngineFix_MenuClose");
            if (mc) mc("Shift + M (move list)");
            Log("MOVE LIST PANEL: Shift + M -> close the mod menu (%s)", mc ? "asked" : "no close export");
        }
        rq &= ~bitToggle;
    }
    int (*openMenu)(int) = (rq & bitToggle) && !g_mlp_show ? (int (*)(int))MlpRematchFn("Nioh3BossRematch_OpenMoveList") : 0;
    if (openMenu) {  // v2: the mod menu's Move list page (menu keys + menu pause)
        int slot = -1; uint32_t cur = 0; uint64_t a = 0;
        const uint32_t chr = MlpPickBoss(&slot, &cur, &a);
        if (!chr && !g_mlp_chr) BhkSay("Move list: no boss nearby (let him act first)");
        else {
            if (chr) { g_mlp_chr = chr; InterlockedExchange64(&g_mlp_actor, (LONG64)a); }
            g_mlp_menu_t = GetTickCount(); InterlockedExchange(&g_mlp_menu, 1);
            g_mlp_last = 0; MlpTick();  // snapshot now, so the page opens filled
            int page; AcquireSRWLockShared(&g_mlp_lock); page = g_mlm.page; ReleaseSRWLockShared(&g_mlp_lock);
            const int ok = openMenu(page);
            char nm[48]; MlpBossTitle(g_mlp_chr, nm, sizeof nm);
            Log("MOVE LIST PANEL: Shift + M -> mod menu Move list page, boss %s (chr %u), page %s -> %d", nm, g_mlp_chr, MsStateName(page), ok);
            if (!ok) { InterlockedExchange(&g_mlp_menu, 0); BhkSay("Move list: the mod menu is not available right now"); }
        }
        rq &= ~bitToggle;
    }
    if (rq & bitToggle) {
        if (g_mlp_show) { InterlockedExchange(&g_mlp_show, 0); Log("MOVE LIST PANEL: off (Shift + M)"); }
        else {
            int slot = -1; uint32_t cur = 0; uint64_t a = 0;
            const uint32_t chr = MlpPickBoss(&slot, &cur, &a);
            if (!chr && !g_mlp_chr) BhkSay("Move list: no boss nearby (let him act first)");
            else {
                if (chr) g_mlp_chr = chr;
                g_mlp_view.follow = 1; g_mlp_view.top = 0;
                InterlockedExchange(&g_mlp_show, 1);
                if (!g_mlp_thread && InterlockedExchange(&g_mlp_thread, 1) == 0) { HANDLE th = CreateThread(0, 0, MlpThread, 0, 0, 0); if (th) CloseHandle(th); else Log("MOVE LIST PANEL: draw thread failed (%lu)", GetLastError()); }
                char nm[48]; MlpBossTitle(g_mlp_chr, nm, sizeof nm);
                Log("MOVE LIST PANEL: on, boss %s (chr %u), %d moves", nm, g_mlp_chr, MlpCount(&g_mst, &g_mlp_plans, g_mlp_chr, -1));
            }
        }
    }
    if (g_mlp_show && g_mlp_chr) {
        int counts[MS_N]; for (int k = 0; k < MS_N; ++k) counts[k] = MlpCount(&g_mst, &g_mlp_plans, g_mlp_chr, k);
        if (rq & bitState) { g_mlp_view.follow = 0; g_mlp_view.page = MlpNextPage(counts, g_mlp_view.page); g_mlp_view.top = 0; }
        const int n = g_mlp_view.page >= 0 && g_mlp_view.page < MS_N ? counts[g_mlp_view.page] : 0;
        if (rq & bitUp) MlpScroll(&g_mlp_view, n, MLP_ROWS_MAX, -1);
        if (rq & bitDown) MlpScroll(&g_mlp_view, n, MLP_ROWS_MAX, 1);
    }
    g_mlp_last = 0;  // the next MlpTick rebuilds the snapshot at once
    return rq & ~(bitToggle | bitState | bitUp | bitDown);
}
// ---- drawing (own click-through window, whole-window alpha; GDI text)
static HWND g_mlp_wnd, g_mlp_game;
static BOOL CALLBACK MlpFindGame(HWND h, LPARAM lp) { (void)lp;
    DWORD pid; GetWindowThreadProcessId(h, &pid); if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || h == g_mlp_wnd || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]; if (GetClassNameW(h, cls, 64) && !wcsncmp(cls, L"Nioh3Training", 13)) return TRUE;
    RECT r; GetClientRect(h, &r); if (r.right < 400 || r.bottom < 300) return TRUE;
    g_mlp_game = h; return FALSE;
}
static LRESULT CALLBACK MlpProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, msg, wp, lp);
}
// panel geometry from the game client size: left side of the 16:9 picture, text px = picture height / 46 (23 px at 1080p)
typedef struct { int x, y, w, h, px, pitch, pad; } MlpGeo;
static MlpGeo MlpGeom(int W, int H) {
    MlpGeo g; int pw = W, ph = (int)((int64_t)W * 9 / 16); if (ph > H) { ph = H; pw = (int)((int64_t)H * 16 / 9); }
    const int px0 = (W - pw) / 2, py0 = (H - ph) / 2;
    g.px = ph / 46 > 11 ? ph / 46 : 11; g.pitch = g.px * 5 / 4; g.pad = g.px / 2;
    g.w = pw * 46 / 100; g.h = 2 * g.pad + g.pitch * (MLP_ROWS_MAX + 4);
    if (g.h > ph * 9 / 10) g.h = ph * 9 / 10;
    g.x = px0 + pw * 2 / 100; g.y = py0 + ph * 16 / 100;
    if (g.y + g.h > py0 + ph) g.y = py0 + ph - g.h;
    if (g.y < py0) g.y = py0;
    return g;
}
static void MlpPaint(HDC dc, const MlpGeo* g, const MlpSnap* s) {
    RECT all = {0, 0, g->w, g->h}; HBRUSH bg = CreateSolidBrush(RGB(14, 12, 16)); FillRect(dc, &all, bg); DeleteObject(bg);
    { HBRUSH edge = CreateSolidBrush(RGB(150, 120, 60)); RECT e = {0, 0, g->w, 2}; FillRect(dc, &e, edge); DeleteObject(edge); }
    HFONT fT = CreateFontW(-(g->px * 6 / 5), 0, 0, 0, FW_BOLD, TRUE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Georgia");
    HFONT fR = CreateFontW(-g->px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HFONT fB = CreateFontW(-g->px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ of = SelectObject(dc, fT); SetBkMode(dc, TRANSPARENT);
    int y = g->pad; const int x = g->pad, factsX = g->w * 50 / 100;
    SetTextColor(dc, RGB(236, 210, 140)); TextOutA(dc, x, y, s->title, (int)strlen(s->title)); y += g->pitch + g->pitch / 5;
    SelectObject(dc, fR);
    { // state now + page tabs: "State now: Dark Realm     [Regular 31]  Dark Realm 2  Low HP 14"
        const COLORREF sc = s->state == MS_DARK ? RGB(200, 120, 255) : s->state == MS_LOW ? RGB(110, 180, 255) : RGB(220, 220, 220);
        SetTextColor(dc, sc); TextOutA(dc, x, y, s->sub, (int)strlen(s->sub));
        int tx = factsX;
        for (int k = 0; k < MS_N; ++k) {
            char t[40]; snprintf(t, sizeof t, k == s->page ? "[%s %d]" : "%s %d", MsStateName(k), s->counts[k]);
            SelectObject(dc, k == s->page ? fB : fR);
            SetTextColor(dc, k == s->page ? RGB(245, 235, 200) : s->counts[k] ? RGB(150, 150, 150) : RGB(80, 80, 80));
            TextOutA(dc, tx, y, t, (int)strlen(t)); SIZE z = {0, 0}; GetTextExtentPoint32A(dc, t, (int)strlen(t), &z); tx += z.cx + g->px;
        }
        y += g->pitch + g->pitch / 4;
    }
    if (!s->n) { SelectObject(dc, fR); SetTextColor(dc, RGB(160, 160, 160)); const char* m = "No moves on this page"; TextOutA(dc, x, y, m, (int)strlen(m)); }
    for (int i = 0; i < s->rows; ++i) {
        const int ry = y + i * g->pitch;
        if (s->r[i].cur) { HBRUSH hb = CreateSolidBrush(RGB(90, 70, 20)); RECT r = {x / 2, ry, g->w - x / 2, ry + g->pitch}; FillRect(dc, &r, hb); DeleteObject(hb); }
        SelectObject(dc, s->r[i].cur ? fB : fR);
        SetTextColor(dc, s->r[i].cur ? RGB(255, 235, 150) : s->r[i].red ? RGB(255, 110, 100) : RGB(225, 222, 214));
        RECT nr = {x, ry, factsX - g->px / 2, ry + g->pitch};
        DrawTextA(dc, s->r[i].name, -1, &nr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, fR); SetTextColor(dc, s->r[i].cur ? RGB(255, 235, 150) : RGB(160, 158, 150));
        RECT fr = {factsX, ry, g->w - x, ry + g->pitch};
        DrawTextA(dc, s->r[i].facts, -1, &fr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    {
        char h[160];
        snprintf(h, sizeof h, "%d-%d of %d   Shift+PgUp/PgDn scroll   Shift+Home page   Shift+M close   Pick a move: mod menu > Boss moves",
                 s->n ? s->top + 1 : 0, s->top + s->rows, s->n);
        SelectObject(dc, fR); SetTextColor(dc, RGB(130, 128, 120));
        RECT hr = {x, g->h - g->pad - g->pitch, g->w - x, g->h - g->pad};
        DrawTextA(dc, h, -1, &hr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    SelectObject(dc, of); DeleteObject(fT); DeleteObject(fR); DeleteObject(fB);
}
static DWORD WINAPI MlpThread(LPVOID p) {
    (void)p;
    WNDCLASSEXW wc = {sizeof wc}; wc.lpfnWndProc = MlpProc; wc.hInstance = GetModuleHandleW(0); wc.lpszClassName = L"Nioh3TrainingMoveList";
    RegisterClassExW(&wc);
    g_mlp_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 100, 10, 0, 0, wc.hInstance, 0);
    if (!g_mlp_wnd) { Log("MOVE LIST PANEL: window failed (%lu), panel not drawn", GetLastError()); return 0; }
    SetLayeredWindowAttributes(g_mlp_wnd, 0, 225, LWA_ALPHA);
    int shown = 0; LONG lastVer = -1; RECT last = {0};
    for (;;) {
        Sleep(30);
        MSG msg; while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!g_mlp_game || !IsWindow(g_mlp_game)) { g_mlp_game = 0; EnumWindows(MlpFindGame, 0); }
        const uint8_t* gs = GameState();
        const int want = g_mlp_show && PlayerChar() && !(gs && gs[2]) && g_mlp_game && !IsIconic(g_mlp_game) && GetForegroundWindow() == g_mlp_game && !GateMenuOpen();
        if (!want) { if (shown) { ShowWindow(g_mlp_wnd, SW_HIDE); shown = 0; } continue; }
        RECT cr; GetClientRect(g_mlp_game, &cr); POINT o = {0, 0}; ClientToScreen(g_mlp_game, &o);
        const MlpGeo g = MlpGeom(cr.right, cr.bottom);
        RECT want_r = {o.x + g.x, o.y + g.y, o.x + g.x + g.w, o.y + g.y + g.h};
        if (!shown || memcmp(&want_r, &last, sizeof last)) {
            SetWindowPos(g_mlp_wnd, HWND_TOPMOST, want_r.left, want_r.top, g.w, g.h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            last = want_r; shown = 1; lastVer = -1;
        }
        const LONG v = g_mlp_ver;
        if (v == lastVer) continue;
        lastVer = v;
        MlpSnap s; AcquireSRWLockShared(&g_mlp_lock); s = g_mlp_snap; ReleaseSRWLockShared(&g_mlp_lock);
        HDC wdc = GetDC(g_mlp_wnd), dc = CreateCompatibleDC(wdc); HBITMAP bm = CreateCompatibleBitmap(wdc, g.w, g.h);
        if (dc && bm) {
            HGDIOBJ ob = SelectObject(dc, bm);
            __try { MlpPaint(dc, &g, &s); } __except (EXCEPTION_EXECUTE_HANDLER) { }
            BitBlt(wdc, 0, 0, g.w, g.h, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
        }
        if (bm) DeleteObject(bm);
        if (dc) DeleteDC(dc);
        ReleaseDC(g_mlp_wnd, wdc);
    }
}
