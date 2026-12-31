// ---- Boss Rush HUD (rushhud_calc.h: texts + places; the user's pick: mid-run V2, end screen Design B). Nioh3BossRematch sends an
// N3RushHud snapshot through overlay card (osd.cpp, its UI worker thread). On that thread, only when the texts or the back
// buffer size changed, the HUD is drawn with GDI in the Style Meter's own text look (../common/style_text.h: pop-up font, black
// +2,+2 shadow, the Ethereal gradient, the premultiplied mask composite) into one bitmap and handed to external layer kRushLayer
// (osd/layers.h): one textured quad in the game's frame, under the fade, the FPS counter and the mod menu. No box / panel / backing.
// Every refresh keeps the layer alive; hidden while a game menu or the mod menu is open (BuildOverlay -> g_rushLayerHide), when the
// snapshot says HIDE, or when it was not refreshed for N3RUSHHUD_STALE_MS (the layer's own stale rule, kLayerStaleMs).
constexpr int kRushLayer = 4;
static_assert(kRushLayer < kLayers, "Boss Rush HUD layer slot");
SRWLOCK g_rushHudLock = SRWLOCK_INIT;
N3RushHud g_rushHud = {};
uint64_t g_rushHudStamp = 0;
int g_nRush = 0;         // the old text-panel quad group: always empty now (draw_ctx.h still bounds it)
float g_rushScale = 0;
volatile LONG g_rushW = 0, g_rushH = 0;   // back buffer size (Present thread, BuildOverlay)
volatile bool g_rushLayerHide = false;    // a game menu / the mod menu is open (Present thread)
volatile bool g_rushAboveFade = false;    // 2.0.16-test6: the end-of-run card draws over the fade (draw_ctx.h), the run HUD under it

// a text rendered white-on-black into its own coverage mask (R channel), with a margin for italic overhang, outline and blur
struct RushMask {
    uint32_t* px = nullptr;
    int w = 0, h = 0;      // mask size
    int mx = 0, my = 0;    // where the text cell starts inside it
    int adv = 0, cellH = 0, asc = 0;
    ~RushMask() { free(px); }
};
int RushWide(const char* utf8, wchar_t* out, int n) {
    const int k = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, n);
    if (k <= 0) { out[0] = 0; return 0; }
    return k - 1;
}
// width of s with `track` px between letters
int RushAdvance(HDC dc, const wchar_t* s, int len, int track) {
    if (len <= 0) return 0;
    if (!track) { SIZE z{}; GetTextExtentPoint32W(dc, s, len, &z); return z.cx; }
    int w = 0;
    for (int i = 0; i < len; ++i) { SIZE z{}; GetTextExtentPoint32W(dc, s + i, 1, &z); w += z.cx; }
    return w + track * (len - 1);
}
bool RushRender(HDC dc, HFONT f, const wchar_t* s, int len, int track, int extra, RushMask& m) {
    free(m.px); m = RushMask{};
    if (!dc || !f || len <= 0) return false;
    HGDIOBJ of = SelectObject(dc, f);
    TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
    m.adv = RushAdvance(dc, s, len, track); m.cellH = tm.tmHeight; m.asc = tm.tmAscent;
    m.mx = tm.tmHeight / 3 + extra; m.my = extra;
    m.w = m.adv + 2 * m.mx; m.h = m.cellH + 2 * m.my;
    bool ok = false;
    void* bits = nullptr;
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = m.w; bi.bmiHeader.biHeight = -m.h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    HBITMAP bmp = m.w > 0 && m.h > 0 && m.w <= 8192 && m.h <= 4096 ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (bmp && bits) {
        HGDIOBJ ob = SelectObject(dc, bmp);
        memset(bits, 0, (size_t)m.w * m.h * 4);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        if (!track) TextOutW(dc, m.mx, m.my, s, len);
        else for (int i = 0, x = m.mx; i < len; ++i) { TextOutW(dc, x, m.my, s + i, 1); SIZE z{}; GetTextExtentPoint32W(dc, s + i, 1, &z); x += z.cx + track; }
        GdiFlush();
        m.px = (uint32_t*)malloc((size_t)m.w * m.h * 4);
        if (m.px) { memcpy(m.px, bits, (size_t)m.w * m.h * 4); ok = true; }
        SelectObject(dc, ob);
    }
    if (bmp) DeleteObject(bmp);
    SelectObject(dc, of);
    return ok;
}
HFONT RushFont(int px, int weight, bool italic, const wchar_t* face) {
    return CreateFontW(-px, 0, 0, 0, weight, italic ? TRUE : FALSE, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, face);
}
// grows the mask's ink by r pixels (a round outline), into out (same size)
void RushDilate(const RushMask& m, int r, std::vector<uint8_t>& out) {
    out.assign((size_t)m.w * m.h, 0);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            const uint8_t c = (uint8_t)(m.px[y * m.w + x] & 0xFF);
            if (!c) continue;
            for (int dy = -r; dy <= r; ++dy) {
                const int yy = y + dy; if (yy < 0 || yy >= m.h) continue;
                for (int dx = -r; dx <= r; ++dx) {
                    if (dx * dx + dy * dy > r * r + r) continue;
                    const int xx = x + dx; if (xx < 0 || xx >= m.w) continue;
                    uint8_t& o = out[(size_t)yy * m.w + xx]; if (c > o) o = c;
                }
            }
        }
}
// two box-blur passes (radius r) of a coverage plane
void RushBlur(std::vector<uint8_t>& a, int w, int h, int r) {
    if (r <= 0 || w <= 0 || h <= 0) return;
    std::vector<uint8_t> t((size_t)w * h);
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < h; ++y) {
            int sum = 0; const uint8_t* row = &a[(size_t)y * w];
            for (int x = -r; x <= r; ++x) sum += row[x < 0 ? 0 : x >= w ? w - 1 : x];
            for (int x = 0; x < w; ++x) {
                t[(size_t)y * w + x] = (uint8_t)(sum / (2 * r + 1));
                const int xo = x - r, xi = x + r + 1;
                sum += row[xi >= w ? w - 1 : xi] - row[xo < 0 ? 0 : xo];
            }
        }
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int y = -r; y <= r; ++y) sum += t[(size_t)(y < 0 ? 0 : y >= h ? h - 1 : y) * w + x];
            for (int y = 0; y < h; ++y) {
                a[(size_t)y * w + x] = (uint8_t)(sum / (2 * r + 1));
                const int yo = y - r, yi = y + r + 1;
                sum += t[(size_t)(yi >= h ? h - 1 : yi) * w + x] - t[(size_t)(yo < 0 ? 0 : yo) * w + x];
            }
        }
    }
}
void RushPlaneOver(uint32_t* px, int W, int H, const std::vector<uint8_t>& a, int aw, int ah, int ox, int oy, uint32_t col, float k) {
    const unsigned cr = (col >> 16) & 255, cg = (col >> 8) & 255, cb = col & 255;
    for (int y = 0; y < ah; ++y) {
        const int yy = oy + y; if (yy < 0 || yy >= H) continue;
        for (int x = 0; x < aw; ++x) {
            const unsigned c = a[(size_t)y * aw + x]; if (!c) continue;
            const int xx = ox + x; if (xx < 0 || xx >= W) continue;
            SmPxOver(&px[yy * W + xx], cr, cg, cb, (unsigned)(c * k + 0.5f));
        }
    }
}
void RushRect(uint32_t* px, int W, int H, int x0, int y0, int w, int h, uint32_t col, unsigned a) {
    for (int y = y0 < 0 ? 0 : y0; y < y0 + h && y < H; ++y)
        for (int x = x0 < 0 ? 0 : x0; x < x0 + w && x < W; ++x) SmPxOver(&px[y * W + x], (col >> 16) & 255, (col >> 8) & 255, col & 255, a);
}

struct RushDrawn { uint64_t key = 0; int x = 0, y = 0, w = 0, h = 0, refW = 0, refH = 0; bool on = false; };
RushDrawn g_rushDrawn;  // caller thread (Boss Rematch's UI worker) only
std::vector<uint32_t> g_rushPx;

bool RushDrawRun(const N3RushHud& hd, unsigned W, unsigned H) {
    rushhud::RunText t;
    if (!rushhud::BuildRunText(hd, t)) return false;
    const rushhud::RunPlace pl = rushhud::PlaceOf(hd);  // test11: the player's place / size (Style Meter's rule)
    const float u = rushhud::RunUnit(H, pl);
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    HFONT fTag = RushFont(rushhud::FontPx(rushhud::kTagPx, u), FW_BOLD, false, L"Georgia");
    HFONT fName = SmPopFont(rushhud::FontPx(rushhud::kNamePx, u));      // the Style Meter's pop-up font (style_text.h)
    HFONT fNum = SmPopFont(rushhud::FontPx(rushhud::kNumPx, u));
    HFONT fLabel = SmPopFont(rushhud::FontPx(rushhud::kLabelPx, u));
    RushMask mk[rushhud::kRunElems];
    wchar_t ws[128];
    int n = RushWide(t.tag, ws, 128); RushRender(dc, fTag, ws, n, rushhud::Px((float)rushhud::kTagTrack, u), 0, mk[rushhud::kTag]);
    n = RushWide(t.num, ws, 128); if (n) RushRender(dc, fNum, ws, n, 0, 0, mk[rushhud::kNum]);
    n = RushWide(t.label, ws, 128); if (n) RushRender(dc, fLabel, ws, n, 0, 0, mk[rushhud::kLabelE]);
    n = RushWide(t.name, ws, 128);
    if (n) {  // a name wider than its room loses letters at the end ("...")
        const int maxW = rushhud::NameMaxW(W, H, mk[rushhud::kNum].adv, pl);
        HGDIOBJ of = SelectObject(dc, fName);
        if (RushAdvance(dc, ws, n, 0) > maxW) {
            wchar_t tmp[136] = L"";
            for (int k = n - 1; k >= 1; --k) {
                swprintf(tmp, 136, L"%.*ls...", k, ws);
                if (RushAdvance(dc, tmp, (int)wcslen(tmp), 0) <= maxW) break;
            }
            wcscpy_s(ws, tmp);
            n = (int)wcslen(ws);
        }
        SelectObject(dc, of);
        RushRender(dc, fName, ws, n, 0, 0, mk[rushhud::kName]);
    }
    rushhud::Meas m[rushhud::kRunElems];
    for (int i = 0; i < rushhud::kRunElems; ++i) if (mk[i].px) m[i] = {mk[i].adv, mk[i].cellH, mk[i].asc};
    rushhud::RunLayout L = rushhud::PlaceRun(W, H, m, pl);
    const rushhud::PickText pk = rushhud::BuildPickText(hd);  // the run's cards under it (version 5)
    RushMask pm[rushhud::kPickLines];
    rushhud::Meas pz[rushhud::kPickLines];
    rushhud::Elem pe[rushhud::kPickLines];
    if (pk.n) {
        HFONT fPick = SmPopFont(rushhud::FontPx(rushhud::kPickPx, u));
        for (int i = 0; i < pk.n; ++i) if ((n = RushWide(pk.s[i], ws, 128)) != 0 && RushRender(dc, fPick, ws, n, 0, 0, pm[i])) pz[i] = {pm[i].adv, pm[i].cellH, pm[i].asc};
        DeleteObject(fPick);
        rushhud::PlacePicks(L, W, H, pz, pk.n, pe, pl);
    }
    bool ok = L.bw > 0 && L.bh > 0;
    if (ok) {
        g_rushPx.assign((size_t)L.bw * L.bh, 0);
        uint32_t* px = g_rushPx.data();
        const uint32_t col[rushhud::kRunElems] = {rushhud::kGold, rushhud::kGoldPop, rushhud::kSilver, rushhud::kLabel};
        for (int i = 0; i < rushhud::kRunElems; ++i) {
            const rushhud::Elem& e = L.e[i];
            if (!e.on || !mk[i].px) continue;
            SmPopOver(px, L.bw, L.bh, mk[i].px, mk[i].w, mk[i].h, e.x - L.bx - mk[i].mx, e.y - L.by - mk[i].my, L.shadow, col[i],
                      i == rushhud::kNum && t.ramp ? sm_ramp_ethereal : nullptr, 1.0f);
        }
        for (int i = 0; i < pk.n; ++i)
            if (pe[i].on) SmPopOver(px, L.bw, L.bh, pm[i].px, pm[i].w, pm[i].h, pe[i].x - L.bx - pm[i].mx, pe[i].y - L.by - pm[i].my, L.shadow, i ? rushhud::kSilver : rushhud::kGoldPop, nullptr, 1.0f);
        g_rushDrawn = {0, L.bx, L.by, L.bw, L.bh, (int)W, (int)H, true};
    }
    DeleteObject(fTag); DeleteObject(fName); DeleteObject(fNum); DeleteObject(fLabel);
    DeleteDC(dc);
    return ok;
}

bool RushDrawEnd(const N3RushHud& hd, unsigned W, unsigned H) {
    rushhud::EndText t;
    if (!rushhud::BuildEndText(hd, t)) return false;
    const float u = rushhud::Unit(H);
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    const int stroke = rushhud::Px((float)rushhud::kTitleStroke, u) < 1 ? 1 : rushhud::Px((float)rushhud::kTitleStroke, u);
    const int blur = rushhud::Px((float)rushhud::kTitleBlur, u) < 1 ? 1 : rushhud::Px((float)rushhud::kTitleBlur, u);
    HFONT fTag = RushFont(rushhud::FontPx(rushhud::kEndTagPx, u), FW_BOLD, false, L"Georgia");
    HFONT fStats = RushFont(rushhud::FontPx(rushhud::kEndStatsPx, u), FW_NORMAL, true, L"Georgia");
    HFONT fNote = t.note[0] ? RushFont(rushhud::FontPx(rushhud::kEndNotePx, u), FW_NORMAL, true, L"Georgia") : nullptr;
    HFONT fStyle = t.style[0] ? RushFont(rushhud::FontPx(rushhud::kEndStylePx, u), FW_NORMAL, true, L"Georgia") : nullptr;  // 2.0.28 the Style line
    int titlePx = rushhud::FontPx(rushhud::kEndTitlePx, u);
    HFONT fTitle = RushFont(titlePx, FW_BOLD, true, L"Palatino Linotype");
    RushMask mk[rushhud::kEndElems];
    wchar_t ws[160];
    int n = RushWide(t.tag, ws, 160); RushRender(dc, fTag, ws, n, rushhud::Px((float)rushhud::kEndTagTrack, u), 0, mk[rushhud::kETag]);
    n = RushWide(t.stats, ws, 160); RushRender(dc, fStats, ws, n, 0, 0, mk[rushhud::kEStats]);
    if (fNote) { n = RushWide(t.note, ws, 160); RushRender(dc, fNote, ws, n, 0, 0, mk[rushhud::kENote]); }
    if (fStyle) { n = RushWide(t.style, ws, 160); RushRender(dc, fStyle, ws, n, 0, 0, mk[rushhud::kEStyle]); }
    n = RushWide(t.title, ws, 160);
    {
        HGDIOBJ of = SelectObject(dc, fTitle);
        const int fit = rushhud::FitPx(titlePx, RushAdvance(dc, ws, n, 0), W);
        SelectObject(dc, of);
        if (fit != titlePx) { DeleteObject(fTitle); titlePx = fit; fTitle = RushFont(titlePx, FW_BOLD, true, L"Palatino Linotype"); }
    }
    RushRender(dc, fTitle, ws, n, 0, stroke + 2 * blur, mk[rushhud::kETitle]);
    rushhud::Meas m[rushhud::kEndElems];
    for (int i = 0; i < rushhud::kEndElems; ++i) if (mk[i].px) m[i] = {mk[i].adv, mk[i].cellH, mk[i].asc};
    const rushhud::EndLayout L = rushhud::PlaceEnd(W, H, m);
    bool ok = L.bw > 0 && L.bh > 0;
    if (ok) {
        g_rushPx.assign((size_t)L.bw * L.bh, 0);
        uint32_t* px = g_rushPx.data();
        for (int y = 0; y < L.bh; ++y) {  // the soft dark band (transparent at the screen edges, 150 / 255 in the middle)
            const int sy = L.by + y; if (sy < L.bandY0 || sy >= L.bandY1) continue;
            for (int x = 0; x < L.bw; ++x) SmPxOver(&px[y * L.bw + x], 0, 0, 0, rushhud::BandAlpha(L.bx + x, W));
        }
        if (const RushMask& k = mk[rushhud::kETag]; k.px && L.e[rushhud::kETag].on)
            SmPopOver(px, L.bw, L.bh, k.px, k.w, k.h, L.e[rushhud::kETag].x - L.bx - k.mx, L.e[rushhud::kETag].y - L.by - k.my, L.shadow, rushhud::kGold, nullptr, 1.0f);
        if (const RushMask& k = mk[rushhud::kETitle]; k.px && L.e[rushhud::kETitle].on) {
            // rank-letter look (mock_sm.py grad_text): soft shadow, solid black outline, Ethereal ramp gold (top) -> red (bottom)
            const int ox = L.e[rushhud::kETitle].x - L.bx - k.mx, oy = L.e[rushhud::kETitle].y - L.by - k.my;
            std::vector<uint8_t> ring; RushDilate(k, stroke, ring);
            std::vector<uint8_t> soft = ring; RushBlur(soft, k.w, k.h, blur);
            RushPlaneOver(px, L.bw, L.bh, soft, k.w, k.h, ox, oy, 0x000000u, 0.8f);
            RushPlaneOver(px, L.bw, L.bh, ring, k.w, k.h, ox, oy, 0x050404u, 1.0f);
            static const uint32_t ramp[3] = {sm_ramp_ethereal[2], sm_ramp_ethereal[1], sm_ramp_ethereal[0]};
            int y0, y1; SmMaskInkRows(k.px, k.w, k.h, &y0, &y1);
            SmMaskOverRamp(px, L.bw, L.bh, k.px, k.w, k.h, ox, oy, ramp, y0, y1, 1.0f);
        }
        if (const RushMask& k = mk[rushhud::kEStats]; k.px && L.e[rushhud::kEStats].on)
            SmPopOver(px, L.bw, L.bh, k.px, k.w, k.h, L.e[rushhud::kEStats].x - L.bx - k.mx, L.e[rushhud::kEStats].y - L.by - k.my, L.shadow, rushhud::kValue, nullptr, 1.0f);
        if (const RushMask& k = mk[rushhud::kEStyle]; k.px && L.e[rushhud::kEStyle].on)  // the run's style rank (Style Meter's fight results), the stats look
            SmPopOver(px, L.bw, L.bh, k.px, k.w, k.h, L.e[rushhud::kEStyle].x - L.bx - k.mx, L.e[rushhud::kEStyle].y - L.by - k.my, L.shadow, rushhud::kValue, nullptr, 1.0f);
        if (const RushMask& k = mk[rushhud::kENote]; k.px && L.e[rushhud::kENote].on)  // "New best!" (Boss Rush records)
            SmPopOver(px, L.bw, L.bh, k.px, k.w, k.h, L.e[rushhud::kENote].x - L.bx - k.mx, L.e[rushhud::kENote].y - L.by - k.my, L.shadow, rushhud::kGoldPop, nullptr, 1.0f);
        if (t.segs > 0) {  // the segmented bar: one segment per boss, cleared gold, died red, the rest a dark track
            const int bx = L.barX - L.bx, by = L.barY - L.by, one = L.barW / t.segs > 1 ? 1 : 0;
            RushRect(px, L.bw, L.bh, bx - 1, by - 1, L.barW + 2, L.barH + 2, 0x0A0606u, 235);
            for (int i = 0; i < t.segs; ++i) {
                const int s0 = bx + L.barW * i / t.segs, s1 = bx + L.barW * (i + 1) / t.segs;
                if (t.seg[i] == rushhud::kSegCleared) {
                    RushRect(px, L.bw, L.bh, s0, by, s1 - s0, L.barH, rushhud::kRim, 250);
                    RushRect(px, L.bw, L.bh, s0, by, s1 - s0, L.barH / 4 > 0 ? L.barH / 4 : 1, rushhud::kRimHi, 250);
                } else if (t.seg[i] == rushhud::kSegDied) RushRect(px, L.bw, L.bh, s0, by, s1 - s0, L.barH, rushhud::kDied, 250);
                else RushRect(px, L.bw, L.bh, s0, by, s1 - s0, L.barH, 0x161212u, 150);
                if (i && one) RushRect(px, L.bw, L.bh, s0, by, 1, L.barH, 0x281E16u, 220);
            }
        }
        g_rushDrawn = {0, L.bx, L.by, L.bw, L.bh, (int)W, (int)H, true};
    }
    DeleteObject(fTag); DeleteObject(fStats); DeleteObject(fTitle); if (fNote) DeleteObject(fNote); if (fStyle) DeleteObject(fStyle);
    DeleteDC(dc);
    return ok;
}

// caller thread: (re)draw when the texts or the back buffer changed, else only keep the layer alive
void RushHudPublish(const N3RushHud* h) {
    const unsigned W = (unsigned)g_rushW, H = (unsigned)g_rushH;
    if (!h || h->mode == N3HUD_HIDE || !W || !H) {
        if (g_rushDrawn.on) { LayerHideImpl(kRushLayer); g_rushDrawn = RushDrawn{}; }
        return;
    }
    const uint64_t key = rushhud::Key(*h, W, H);
    if (g_rushDrawn.on && key == g_rushDrawn.key) {
        LayerSetImpl(kRushLayer, g_rushDrawn.x, g_rushDrawn.y, g_rushDrawn.w, g_rushDrawn.h, g_rushDrawn.refW, g_rushDrawn.refH, nullptr, 0, rushhud::LayerAlpha(*h));
        return;
    }
    const bool ok = h->mode == N3HUD_RUN ? RushDrawRun(*h, W, H) : RushDrawEnd(*h, W, H);
    if (!ok) { if (g_rushDrawn.on) LayerHideImpl(kRushLayer); g_rushDrawn = RushDrawn{}; return; }
    g_rushDrawn.key = key;
    LayerSetImpl(kRushLayer, g_rushDrawn.x, g_rushDrawn.y, g_rushDrawn.w, g_rushDrawn.h, g_rushDrawn.refW, g_rushDrawn.refH, g_rushPx.data(), g_rushDrawn.w * 4, rushhud::LayerAlpha(*h));  // test11: the end card's fade
}

int RushHudSet(const N3RushHud* h) {
    if (h && (h->size < N3RUSHHUD_V1_SIZE || h->version < 1)) return 0;
    static N3RushHud full;  // an older sender's snapshot, its newer fields zero (one publisher thread)
    if (h && h->size < sizeof(N3RushHud)) {
        memset(&full, 0, sizeof full);
        memcpy(&full, h, h->size);
        full.size = sizeof full;
        h = &full;
    }
    AcquireSRWLockExclusive(&g_rushHudLock);
    if (h && h->mode != N3HUD_HIDE) { g_rushHud = *h; g_rushHudStamp = GetTickCount64(); }
    else { g_rushHud.mode = N3HUD_HIDE; g_rushHudStamp = 0; }
    g_rushAboveFade = h && h->mode == N3HUD_SUMMARY;
    ReleaseSRWLockExclusive(&g_rushHudLock);
    static SRWLOCK drawLock = SRWLOCK_INIT;  // one drawer at a time (the publisher is one thread; this keeps g_rushDrawn / g_rushPx safe)
    AcquireSRWLockExclusive(&drawLock);
    RushHudPublish(h);
    ReleaseSRWLockExclusive(&drawLock);
    return 1;
}
// Present thread (BuildOverlay): the back buffer size for the drawer, and whether the HUD hides this frame
void RushHudFrame(UINT W, UINT H, bool hide) {
    InterlockedExchange(&g_rushW, (LONG)W);
    InterlockedExchange(&g_rushH, (LONG)H);
    g_rushLayerHide = hide;
}
