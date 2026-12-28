// rl_moves_hud.h - Roguelike: the moves on the screen in a fight: which buttons do what with the weapon in hand. The worker, after RlHudTick; a layer of its own in the
// overlay (an older Menu tool has none: then nothing is shown). Included inside the mod's namespace after rl_hud.h.
#pragma once
struct { std::vector<uint32_t> px; rl::MvPic p; bool up = false; int W = 0, H = 0, scale = 0, look = 0, w = 0, h = 0; } g_mvShown;
void RlMovesHide() { if (g_mvShown.up && g_overlay && g_overlay->layer_hide) g_overlay->layer_hide(N3OV_LAYER_ROGUE_MOVES); g_mvShown.up = false; }
void RlMovesShow(const rl::MvPic& p, const RlCfg& c) {  // movesX: the left edge, movesY: the lower one, so that it grows upwards, away from the game's d-pad
    const HWND game = GetForegroundWindow(); RECT r; auto& s = g_mvShown;
    if (!game || !GetClientRect(game, &r) || r.right < 640 || r.bottom < 360) return;
    const int H = (r.bottom * 16 > r.right * 9 ? r.right * 9 / 16 : r.bottom) * c.movesScale / 100;
    const bool draw = !s.up || s.W != r.right || s.H != r.bottom || s.scale != c.movesScale || s.look != c.movesLook || memcmp(&p, &s.p, sizeof p);
    static uint64_t refused = 0; if (refused && GetTickCount64() - refused < 3000) return;  // an older overlay has no such layer
    if (draw) {
        int w, h; if (!MvSize(p, c.movesLook, H, &w, &h)) { RlMovesHide(); return; }
        s.px.assign((size_t)w * h, 0);
        if (!MvDraw(s.px.data(), w, h, p, c.movesLook, H)) { RlMovesHide(); return; }
        s.p = p; s.w = w; s.h = h;
    }
    int x = N3PlaceAnchor(r.right, c.movesX, 0), y = N3PlaceAnchor(r.bottom, c.movesY, 0) - s.h;
    x = x > r.right - s.w ? r.right - s.w : x; x = x < 0 ? 0 : x; y = y > r.bottom - s.h ? r.bottom - s.h : y; y = y < 0 ? 0 : y;
    s.up = g_overlay->layer_set(N3OV_LAYER_ROGUE_MOVES, x, y, s.w, s.h, r.right, r.bottom, draw ? s.px.data() : nullptr, s.w * 4, 1.f) != 0;
    refused = s.up ? 0 : GetTickCount64();
    s.W = r.right; s.H = r.bottom; s.scale = c.movesScale; s.look = c.movesLook;
}
void RlMovesTick(uint64_t now) {
    const RlCfg c = RlCfgGet(); static RlMoves m; static rl::MvPic p; static uint64_t last = 0; rl::LearnQ& learn = g_rl.learn;
    const int ms = last && now > last && now - last < 1000 ? (int)(now - last) : 0; last = now;
    const bool want = c.moves && g_rl.state == kRlFight && !g_pkUp && RlCanDraw() && g_ports.kit.moves;
    if (want && g_ports.kit.movesFind) { static bool looked; if (!looked) { looked = true; g_ports.kit.movesFind(); } }
    InterlockedExchange(&g_rlMovesWant, want);
    N3World w; if (want) N3WorldRead(&w);
    if (!want || !w.player || w.loading || w.paused || (N3_SVC_HAS(g_menuState, N3MenuStateApi, overlay_hide) && g_menuState->overlay_hide && g_menuState->overlay_hide())) { RlMovesHide(); return; }  // our own menu may stand beside it: there he sets its place
    AcquireSRWLockExclusive(&g_rlMovesLock);
    m = g_rlMoves; m.n.flow = g_rlDoing.flow; m.n.doing = g_rlDoing.doing;
    for (int i = 0; i < g_rlDoing.n; ++i) rl::LearnUsed(learn, g_rlDoing.ev[i].art, g_rlDoing.ev[i].hit);
    g_rlDoing.n = 0;
    ReleaseSRWLockExclusive(&g_rlMovesLock);
    if (!m.ok || now - m.at > 1000) { RlMovesHide(); return; }  // the game thread stands still: a loading screen
    rl::MvCompose(m.n, &p);
    rl::LearnLine(learn, m.n, rl::LearnStep(learn, m.n, ms), &p);
    if (!p.n && !p.big.n) { RlMovesHide(); return; }
    RlMovesShow(p, c);
}
