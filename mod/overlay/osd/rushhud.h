// ---- Boss Rush HUD (rushhud_calc.h): Nioh3BossRematch sends an N3RushHud snapshot through Nioh3EngineFix_RushHud (osd.cpp, any
// thread); BuildOverlay draws it as its own quad group (its own text scale) after the controller / input display, before the mod menu.
// Hidden while a game menu or the mod menu is open, and when the snapshot was not refreshed for N3RUSHHUD_STALE_MS.
static_assert(rushhud::kGlyphW == kGlyphW && rushhud::kGlyphH == kGlyphH, "Boss Rush HUD font cell");
SRWLOCK g_rushHudLock = SRWLOCK_INIT;
N3RushHud g_rushHud = {};
uint64_t g_rushHudStamp = 0;
int g_nRush = 0;         // quads [g_nPad, g_nRush) are the Boss Rush HUD, drawn with g_rushScale
float g_rushScale = 0;

int RushHudSet(const N3RushHud* h) {
    if (h && (h->size < sizeof(N3RushHud) || h->version < 1)) return 0;
    AcquireSRWLockExclusive(&g_rushHudLock);
    if (h && h->mode != N3HUD_HIDE) { g_rushHud = *h; g_rushHudStamp = GetTickCount64(); }
    else { g_rushHud.mode = N3HUD_HIDE; g_rushHudStamp = 0; }
    ReleaseSRWLockExclusive(&g_rushHudLock);
    return 1;
}
// a copy of the live snapshot; false = nothing to draw (none, hidden, stale, or the writer holds the lock this frame)
bool RushHudSnapshot(N3RushHud& out) {
    if (!TryAcquireSRWLockShared(&g_rushHudLock)) return false;
    const bool live = g_rushHud.mode != N3HUD_HIDE && g_rushHudStamp && GetTickCount64() - g_rushHudStamp < N3RUSHHUD_STALE_MS;
    if (live) out = g_rushHud;
    ReleaseSRWLockShared(&g_rushHudLock);
    return live;
}
// draws the panel; returns its text scale (0 = nothing drawn)
float RushHudDraw(UINT W, UINT H) {
    static N3RushHud h;  // Present-hook thread only (5 KB: not on the stack)
    if (!RushHudSnapshot(h)) return 0;
    const int pos = h.pos >= 0 && h.pos < N3HUD_POS_COUNT ? h.pos : N3HUD_POS_LEFT;
    rushhud::Row rows[rushhud::kMaxRows];
    const int n = rushhud::BuildRows(h, rows, rushhud::Capacity(W, H, pos));
    if (n <= 0) return 0;
    const rushhud::Layout L = rushhud::Place(W, H, pos, n, rushhud::Cols(rows, n));
    const float s = L.scale, r = PanelRadius(s), edge = s < 1.0f ? 1.0f : (float)(int)(s * 0.75f + 0.5f);
    DrawRoundRect(L.x, L.y, L.w, L.h, r, 0xE0131516u);                      // the overlay panel (DrawBlock's colours)
    DrawRoundFrame(L.x, L.y, L.w, L.h, r, edge, h.mode == N3HUD_SUMMARY ? 0xE85FB9E0u : 0xE82B3034u);  // summary card: gold edge
    char clip[rushhud::kMaxCols + 1];
    for (int i = 0; i < L.rows; ++i) {
        const float y = L.y + L.pad + (float)i * L.lineH;
        const int k = rushhud::ClipLeft(rows[i], L.cols);
        snprintf(clip, sizeof clip, "%.*s", k, rows[i].l);
        AddText(L.x + L.pad, y, clip, rows[i].lc, s);
        if (rows[i].r[0]) AddText(L.x + L.w - L.pad - (float)strlen(rows[i].r) * kGlyphW * s, y, rows[i].r, rows[i].rc, s);
    }
    return s;
}
