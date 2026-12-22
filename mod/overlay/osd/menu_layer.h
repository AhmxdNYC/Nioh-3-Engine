// menu_layer.h - the mod menu's own picture (layer kMenuLayer): painted by the menu's worker thread (menu/look/view_worker.h), drawn over
// everything else the overlay shows, right under the menu's own quads (mouse pointer). No other mod can set this slot.
#pragma once

// Paint thread: hands over a finished premultiplied BGRA picture (rows packed). The buffers are swapped, so the lock is held for a
// few instructions only; `px` comes back with the previous buffer for reuse. Lines [y0, y1) changed since the last call: only those are
// uploaded. w = 0: the menu closed, the picture's buffer goes back to the caller.
bool MenuPictureSwapImpl(std::vector<uint8_t>& px, int w, int h, int y0, int y1) {
    static std::vector<uint8_t> shown;  // guarded by g_layerLock; L.px points into it
    if (!w) {
        AcquireSRWLockExclusive(&g_layerLock);
        shown.swap(px);
        g_layer[kMenuLayer].px = nullptr;
        g_layer[kMenuLayer].on = false;
        ReleaseSRWLockExclusive(&g_layerLock);
        return true;
    }
    if (w <= 0 || h <= 0 || w > kLayerMax || h > kLayerMax || px.size() < (size_t)w * (size_t)h * 4) return false;
    AcquireSRWLockExclusive(&g_layerLock);
    shown.swap(px);
    ExtLayer& L = g_layer[kMenuLayer];
    const bool same = L.px && L.w == w && L.h == h && y0 >= 0 && y1 <= h && y0 < y1;
    if (!same) { L.dirtyBase = L.gen + 1; L.dirty0 = 0; L.dirty1 = h; }       // nothing older can be patched
    else if (L.dirtySeen == L.gen) { L.dirtyBase = L.gen; L.dirty0 = y0; L.dirty1 = y1; }  // the GPU has the last one
    else { L.dirty0 = std::min(L.dirty0, y0); L.dirty1 = std::max(L.dirty1, y1); }
    L.px = shown.data();
    L.w = w;
    L.h = h;
    ++L.gen;
    ReleaseSRWLockExclusive(&g_layerLock);
    return true;
}
// Present thread, every frame the menu is open. Never waits: a busy lock keeps last frame's place.
void MenuPictureShowImpl(int x, int y, unsigned W, unsigned H, float alpha) {
    if (!TryAcquireSRWLockExclusive(&g_layerLock)) return;
    ExtLayer& L = g_layer[kMenuLayer];
    L.x = x;
    L.y = y;
    L.refW = (int)W;
    L.refH = (int)H;
    L.alpha = std::clamp(alpha, 0.0f, 1.0f);
    L.stampMs = GetTickCount64();
    L.on = L.px != nullptr;
    ReleaseSRWLockExclusive(&g_layerLock);
}
bool MenuPictureHideImpl() {  // Present thread; false = busy, ask again next frame
    if (!TryAcquireSRWLockExclusive(&g_layerLock)) return false;
    g_layer[kMenuLayer].on = false;
    ReleaseSRWLockExclusive(&g_layerLock);
    return true;
}
bool MenuPictureWorksImpl() { return !LayerFailed(kMenuLayer); }
