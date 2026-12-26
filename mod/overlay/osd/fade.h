// ---- screen fade (bridge 6519/6536): overlay fade(on, ms) ramps a full-screen black quad (alpha 0..255) ----------------------
// Used by Nioh3Training's arena switch: black out, swap behind it, fade in once the new arena has streamed. Drawn first, so the
// counter / menu stay on top. Any thread may call the export; the Present hook reads the ramp.
struct FadeState { float from = 0, to = 0; int64_t t0 = 0; float ms = 1; };
FadeState g_fade;
SRWLOCK g_fadeLock = SRWLOCK_INIT;
volatile LONG g_fadeActive = 0;  // 1 while alpha may be non-zero (fast out for the hook)
float FadeAlphaAt(int64_t now) {  // 0..255
    AcquireSRWLockShared(&g_fadeLock);
    const FadeState f = g_fade;
    ReleaseSRWLockShared(&g_fadeLock);
    const double k = f.ms <= 0 ? 1.0 : std::clamp(Secs(now - f.t0) * 1000.0 / (double)f.ms, 0.0, 1.0);
    return f.from + (f.to - f.from) * (float)k;
}

// BuildOverlay pieces (cx-pc2 #161620 split)
// FPS counter line
static void CounterLine(Line& counter) {
    if (!g_st.haveRates) {
        counter.add(kWhite, "FPS: --");
    } else if (!g_st.haveReal) {
        counter.add(kWhite, "FPS: %.0f", g_st.presentFps);  // unknown build: presented frames only
    } else {
        // FPS = frames the game rendered and presented; FG FPS = frames shown incl. generated ones; "game N Hz" =
        // engine update ticks, shown only when they differ from the rendered rate (ticks without a Present)
        char tick[32] = "";
        if (g_st.tickFps > 0 && std::fabs(g_st.tickFps - g_st.realFps) > std::max(2.0, 0.1 * g_st.realFps))
            snprintf(tick, sizeof(tick), " (game %.0f Hz)", g_st.tickFps);
        counter.add(kWhite, "FPS: %.0f", g_st.realFps);
        if (g_st.fgActive) counter.add(kCyan, " -> %.0f (FG)", g_st.presentFps);
        if (tick[0]) counter.add(kGray, "%s", tick);
        if (g_cfg.frameTime && g_st.frameMs > 0) counter.add(kWhite, " | %.1f ms", g_st.frameMs);
        if (g_cfg.speed && g_st.speed > 0) {
            const bool ok = g_st.speed > 0.97 && g_st.speed < 1.03;
            counter.add(ok ? kGreen : kYellow, " | %.2fx", g_st.speed);
        }
    }
}

// startup popup lines (the first g_cfg.popupSeconds after the first draw). What Engine Fix did is said only when it published it.
static void PopupLines(Line* pop, int& np, float& popAlpha, int64_t now) {
    const double t = Secs(now - g_firstDraw) - g_cfg.popupDelay;
    if (t >= 0 && t < g_cfg.popupSeconds) {
        popAlpha = (float)std::min({1.0, t / 0.3, (g_cfg.popupSeconds - t) / 1.5});
        const N3EfStatus* ef = EfStatus();
        if (ef && ef->skipped) {
            Line& h = pop[np++];
            h.add(kYellow, "Nioh 3 Engine Fix v%s - %d/%d fixes active", ef->mod_version, ef->applied, ef->applied + ef->skipped);
            if (ef->skipped_names[0]) h.add(kYellow, " (skipped: %s)", ef->skipped_names);
        } else if (ef) {
            pop[np++].add(kGreen, "Nioh 3 Engine Fix v%s - Active", ef->mod_version);
        }
        if (!g_info.known) pop[np++].add(kYellow, "This game version: engine readouts off (addresses not found)");
        const fgstate::Status fs = FrameGen();
        const int renIdx = ReadCfg(kRvaRenFps);
        static const int kTiers[3] = {30, 60, 120};
        const int cap = renIdx >= 0 && renIdx <= 2 ? kTiers[renIdx] : 0;
        Line& v = pop[np];
        if (ef) {
            v.add(kWhite, "VRR: ");
            v.add(ef->vrr ? kGreen : kGray, ef->vrr ? "On" : "Off");
            if (cap) v.add(kGray, " (%d fps)", cap);
        }
        const char* const sep = v.n ? "  |  " : "";
        if (fs.active) {
            v.add(kCyan, "%sFG: %s (%.0f -> %.0f fps)", sep, FgActiveName(), fs.realFps, fs.presentFps);
        } else if (fs.setting > 0) {
            if (fs.measured) v.add(kYellow, "%sFG: %s (not running)", sep, fgstate::TypeName(fs.setting));
            else v.add(kGray, "%sFG: %s (measuring...)", sep, fgstate::TypeName(fs.setting));
        }
        if (v.n) ++np;
        if (const char* why = FgReason(fs)) pop[np++].add(kOrange, "%s", why);
        if (ReadCfg(kRvaDynamicFps) == 1)
            pop[np++].add(kOrange, "WARNING: 'FPS dynamic adjustment' is ON - set it OFF");
        if (g_menu->enabled()) pop[np++].add(kGray, "Mod menu: %s", g_menu->open_hint());
    }
}

// notice lines (overlay notice_show): waits for the popup, then shows g_noticeSecs
static void NoticeLines(Line* note, int& nn, float& noteAlpha, int64_t now) {
const LONG nst = g_noticeState;
if (nst == 1 && g_firstDraw && !g_menu->is_open()) {
    const bool popupBusy = g_cfg.popup && Secs(now - g_firstDraw) < (double)g_cfg.popupDelay + g_cfg.popupSeconds;
    if (!popupBusy) {
        g_noticeStart = now;
        InterlockedExchange(&g_noticeState, 2);
    }
} else if (nst == 2) {
    const double t = Secs(now - g_noticeStart);
    if (g_menu->is_open() || t >= g_noticeSecs) {
        InterlockedExchange(&g_noticeState, 3);
    } else {
        noteAlpha = (float)std::min({1.0, t / 0.3, ((double)g_noticeSecs - t) / 1.5});
        for (int i = 0; i < g_noticeLines && nn < 4; ++i)
            note[nn++].add(i == 0 ? kOrange : i == 1 ? kWhite : kGray, "%s", g_noticeText[i].c_str());
    }
}
}

// controller display quad group (padviz.h)
static void PlacePadViz(UINT W, UINT H, float k1080, float margin, float offX, float offY, float sc) {
    const bool tl = g_cfg.pos == 0;
    float px = 16.0f * k1080, py = kCornerPx + (float)DefaultOffsetY(0) * k1080;  // #38199: moved up with the FPS overlay (was 160 px down)
    if (tl) {
        px = margin + offX;
        if (g_cfg.fpsCounter) py = std::max(py, kCornerPx + offY + (osdfont::kH + 2) * sc + 8 * sc);
    }
    const int skin = padviz::Style();
    {   // user position (% of the free space): 0/0 = the default top-left spot
        const float ps = padviz::Scale(H, skin), pw = padviz::SkinFor(skin).canvasW * ps, ph = padviz::SkinFor(skin).canvasH * ps;
        px += std::max(0.0f, (float)W - px - pw) * (float)padviz::g_posX / 100.0f;
        py += std::max(0.0f, (float)H - py - ph) * (float)padviz::g_posY / 100.0f;
    }
    if (PadAtlasReady(skin) && padviz::Draw(px, py, H, (uint64_t)GetTickCount64(), skin)) {
        g_padScale = 1.0f;  // sprites only (no text in this group)
        PanelDrawn(1, px, py, padviz::SkinFor(skin).canvasW * padviz::Scale(H, skin), padviz::SkinFor(skin).canvasH * padviz::Scale(H, skin), W, H);
        g_padSkin = skin;
    } else {
        g_n = g_nMain;
    }
}

// input history in the controller display quad group (inputhist_draw.h)
float InputHistEmit(const inputhist_draw::Layout& L, int skin);  // #189943 cache replay (defined below)
static void PlaceInputHist(UINT W, UINT H, float k1080, float margin, float offX, float offY, float sc) {
    const int skin = padviz::Style();
    const uint64_t nowMs = (uint64_t)GetTickCount64();
    if (PadAtlasReady(skin) && padviz::Live(nowMs)) {
        const bool rightSide = inputhist::g_side != 0;
        float ix = rightSide ? (float)W - kCornerPx : margin + offX;
        float iy = kCornerPx + (float)DefaultOffsetY(0) * k1080;
        if (!rightSide) {
            if (g_cfg.fpsCounter && g_cfg.pos == 0) iy = std::max(iy, margin + offY + (osdfont::kH + 2) * sc + 8 * sc);
            if (padviz::g_on && padviz::g_posX <= 0 && padviz::g_posY <= 0)
                    iy += padviz::SkinFor(skin).canvasH * padviz::Scale(H, skin) + 8.0f * k1080;
            }
            const int before = g_n;
            inputhist_draw::Layout L;
            inputhist_draw::Prepare(L, W, H, ix, iy, rightSide, nowMs, skin);
            const float ts = InputHistEmit(L, skin);
            if (ts > 0) {
                g_padScale = ts;
                PanelDrawn(0, L.x, L.y, L.w, L.h, W, H);
                g_padSkin = skin;
        } else {
            g_n = before;
        }
    }
}

// #189943 InputHistCache: the input history panel is ~thousands of 1 px AA quads, rebuilt every frame. Its quads depend only on
// the Layout key (inputhist_draw.h), so while the key is unchanged the last frame's quads are copied instead of re-rasterized.
// Same quads, same order, same group; the cap (g_cap) is honoured exactly as AddQuad would. [Perf] InputHistCache = 0: always rebuild.
struct IhCache {
    uint64_t key = 0;
    bool valid = false;
    float ts = 0;
    int n = 0;
    Inst q[kMaxInst];
};
IhCache g_ihCache;
uint64_t g_ihHits = 0, g_ihMisses = 0;  // this 30 s: frames the panel was replayed / rebuilt
void InputHistStats() {
    static ULONGLONG since = 0;
    const ULONGLONG now = GetTickCount64();
    if (!since) since = now;
    if (now - since < 30000) return;
    since = now;
    if (g_log)
        g_log("stats IHC: per 30 s input history panel replayed %llu, rebuilt %llu (%.0f%% replayed)", (unsigned long long)g_ihHits,
              (unsigned long long)g_ihMisses, 100.0 * (double)g_ihHits / (double)(g_ihHits + g_ihMisses));
    g_ihHits = g_ihMisses = 0;
}
float InputHistEmit(const inputhist_draw::Layout& L, int skin) {
    IhCache& c = g_ihCache;
    if (inputhist::g_cache && c.valid && c.key == L.key) {
        const int room = g_cap - g_n, k = c.n < room ? c.n : (room > 0 ? room : 0);
        std::memcpy(&g_inst[g_n], c.q, (size_t)k * sizeof(Inst));
        g_n += k;
        ++g_ihHits;
        InputHistStats();
        return c.ts;
    }
    const int before = g_n;
    const float ts = inputhist_draw::Emit(L, skin);
    c.n = g_n - before;
    std::memcpy(c.q, &g_inst[before], (size_t)c.n * sizeof(Inst));
    c.ts = ts;
    c.key = L.key;
    c.valid = g_n < g_cap;  // a capped (truncated) build is not cached: the next frame may have more room
    ++g_ihMisses;
    InputHistStats();
    return ts;
}

void BuildOverlay(UINT W, UINT H, int64_t now) {
    g_n = 0;
    g_cap = kMaxInst - kMenuReserve;
    if (g_fadeActive) {
        const float fa = FadeAlphaAt(now);
        if (fa >= 0.5f) AddQuad(0, 0, (float)W, (float)H, kSolid, (uint32_t)std::min(255.0f, fa + 0.5f) << 24);
        else if (g_fade.to <= 0) InterlockedExchange(&g_fadeActive, 0);
    }
    g_nMain = 0;
    g_menuScale = 0;
    g_nPad = 0;
    g_padScale = 0;
    g_padSkin = -1;
    g_nRush = 0;
    g_rushScale = 0;
    const float sc = CounterScaleImpl(W, H);
    const float k1080 = (float)H / 1080.0f;
    const float margin = kCornerPx;  // #corners: flush with the screen corner (was 8 * sc)
    const float offX = (float)OffsetX() * k1080, offY = (float)OffsetY() * k1080;
    const bool right = g_cfg.pos == 1 || g_cfg.pos == 3;  // TopRight / BottomRight anchor to the right edge
    const bool bottom = g_cfg.pos >= 2;

    // human #156704: the FPS counter, controller and input display hide while a game menu or the mod menu is open (the menu's rule:
    // tools/menu/menu/overlay_rule.h); notices, the startup popup and the mod menu still draw
    const bool ovHide = g_menu->hide_overlays();
    Line counter;
    if (g_cfg.fpsCounter && !ovHide) CounterLine(counter);

    Line pop[10];
    int np = 0;
    float popAlpha = 0;
    if (g_cfg.popup && g_firstDraw && !g_menu->is_open()) PopupLines(pop, np, popAlpha, now);

    Line note[4];
    int nn = 0;
    float noteAlpha = 0;
    NoticeLines(note, nn, noteAlpha, now);

    // stack: counter first, popup next to it (below for top positions, above for bottom positions)
    const float x = right ? (float)W - margin - offX : margin + offX;
    const float gap = 4 * sc, lineH = (osdfont::kH + 2) * sc, pad = 4 * sc;
    float y = bottom ? (float)H - margin - offY : kCornerPx + offY;  // top: flush with the corner
    auto place = [&](const Line* l, int n, float a) {
        if (n <= 0) return;
        const float h = n * lineH + 2 * pad - 4 * sc;
        if (bottom) {
            y -= h;
            DrawBlock(l, n, x, y, right, sc, a);
            y -= gap;
        } else {
            DrawBlock(l, n, x, y, right, sc, a);
            y += h + gap;
        }
    };
    if (counter.n) place(&counter, 1, 1.0f);
    if (np && popAlpha > 0) place(pop, np, popAlpha);
    if (nn && noteAlpha > 0) place(note, nn, noteAlpha);
    g_nMain = g_n;
    // controller display (padviz.h): top-left below the game's HUD bars (DefaultOffsetY) and below the counter when that sits there;
    // its own quad group: textured sprites from the skin's atlas (bound for this group only)
    if (padviz::g_on && !ovHide) PlacePadViz(W, H, k1080, margin, offX, offY, sc);
    // input history (inputhist_draw.h): same quad group (its face-button glyphs are the controller display's atlas sprites; its
    // numbers are text, so this group then carries the text scale). Left: below the FPS counter and, when the controller picture sits
    // top-left, below that; right: the top-right corner.
    if (inputhist::g_on && !ovHide) PlaceInputHist(W, H, k1080, margin, offX, offY, sc);
    g_nPad = g_n;
    // Boss Rush HUD (osd/rushhud.h): an external layer drawn by its publisher's thread; this frame gives it the back buffer size and
    // hides it by the same rule as every layer. The end card stays hidden while the mod menu is open, on Boss Rush's own page too. Its old text-panel quad group stays empty.
    RushHudFrame(W, H, g_menu->hide_layer(kRushLayer) || (g_rushAboveFade && g_menu->is_open()));
    g_nRush = g_n;
    g_cap = kMaxInst;  // the menu may use the reserve
    g_menuScale = g_menu->draw(W, H);  // mod menu / pause hint / hold indicator, drawn at its own scale
    if (g_menuScale <= 0) g_n = g_nRush;
}
