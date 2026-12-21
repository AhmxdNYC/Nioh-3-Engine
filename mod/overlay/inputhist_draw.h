// inputhist_draw.h - draws the SF6-style input history panel (data: inputhist.h). Called from osd.cpp BuildOverlay inside the pad quad
// group (padviz.h controller display): that group binds the current ButtonStyle skin's sprite atlas, so the face-button glyphs are the
// controller display's own resting sprites drawn through padviz::Layer (same code path, same atlas, same Xbox / PlayStation skin, same
// pressed-colour setting) - not a copy. Newest row on top; per row: frames held (left, 60 Hz frames, 99 max), direction arrow
// (8-way, "N" = neutral), buttons held (right). Panel look and text scale follow the mod menu side panel (menu_style.h, menu_geom
// glyph metrics). The panel height is fixed by the row count, so nothing shifts while inputs change. Drawing only.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "inputhist.h"
#include "padviz.h"
#include "../Nioh3EngineFix/src/menu_style.h"
#include "../perf/hint_shapes.h"

#include "inputhist_dpad.h"

namespace inputhist_draw {

constexpr int kSlots = 6;  // button glyphs per row

using hint_shapes::Arrow;
using hint_shapes::ArrowSd;  // existing geometry-check callers

// a face-button glyph: the controller display's lit sprite for that button, fitted into a size x size box (padviz::Layer: same call
// the controller picture uses; the resting sprite in its own colours, never tinted by the pressed-colour setting, so it matches the
// controller display's resting look)
inline void FaceGlyph(int skinStyle, int spriteId, float bx, float by, float size) {
    const padviz::Skin& k = padviz::SkinFor(skinStyle);
    const padviz::SpriteRect& r = k.s[spriteId];
    if (!r.w) return;
    const float s = size / (float)std::max(r.w, r.h);
    const float ox = bx + (size - (float)r.w * s) * 0.5f - r.cx * s, oy = by + (size - (float)r.h * s) * 0.5f - r.cy * s;
    padviz::Layer(k, spriteId, ox, oy, s, 0.97f, 0, 0, 1, 1, 1, false);  // #38919: resting (unlit) sprite, no pressed tint
    // #39159: no grey ring - the dark button fill is extended over the sprite's ring (annulus 0.82R..R repainted in the disc colour)
    const float R = (float)std::max(r.w, r.h) * s * 0.5f, cx = bx + size * 0.5f, cy = by + size * 0.5f, ri = R * 0.82f;
    const int n = (int)std::ceil(R) + 1;
    for (int y = -n; y <= n; ++y) {
        int runStart = 0, runQ = 0;
        for (int x = -n; x <= n + 1; ++x) {
            int q = 0;
            if (x <= n) {
                const float d = std::sqrt(((float)x + 0.5f) * ((float)x + 0.5f) + ((float)y + 0.5f) * ((float)y + 0.5f));
                const float cov = std::min(1.0f, std::max(0.0f, R + 0.5f - d)) * std::min(1.0f, std::max(0.0f, d - ri + 0.5f));
                q = (int)std::lround(cov * 8.0f);
            }
            if (q != runQ || x == n + 1) {
                if (runQ > 0) osd::DrawRect(cx + (float)runStart, cy + (float)y, (float)(x - runStart), 1.0f, ((0xF8u * (uint32_t)runQ / 8u) << 24) | 0x001C1D22u);
                runStart = x; runQ = q;
            }
        }
    }
}

// Same approved shapes as the menu hints; keep history scale and colours unchanged.
using hint_shapes::GlyphAt;
using hint_shapes::GlyphStr;
inline void ShoulderCap(int style, int b, float bx, float cy, float icon) {
    hint_shapes::ShoulderCap(style, b, bx, cy, icon, menu_style::kBumperBg, 0xFFEBECF0u, 0.72f);  // trigger only slightly taller than the 0.62-icon bumper
}

constexpr float kBottomFrac = 0.63f;  // #38945: stop above the 3 triangle markers (~0.665) and the consumables (~0.78)

// #189943 InputHistCache: the panel is drawn from Layout only (screen size, position, side, skin, rows and each row's state +
// frames-held number), so two frames with the same Layout key emit the same quads. osd.cpp keeps the last frame's quads and
// replays them while the key is unchanged (idle stick / held buttons past the 99-frame cap), instead of re-rasterizing
// thousands of 1 px AA runs each frame.
struct Layout {
    float x = 0, y = 0, sc = 0, cw = 0, th = 0, rowH = 0, pad = 0, icon = 0, numW = 0, slotW = 0, w = 0, h = 0;
    int n = 0;
    inputhist::Entry e[inputhist::kMaxRows];
    int frames[inputhist::kMaxRows] = {};
    uint64_t key = 0;
};
inline uint64_t KeyMix(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; ++i) { h ^= (v >> (8 * i)) & 0xFF; h *= 1099511628211ull; }
    return h;
}
inline uint64_t FBits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
inline void Prepare(Layout& L, unsigned W, unsigned H, float x, float y, bool right, uint64_t nowMs, int style) {
    using namespace inputhist;
    L.sc = std::max(0.5f, std::floor((float)H / 1080.0f * 1.5f * 8.0f) / 8.0f);
    L.cw = (float)osd::kGlyphW * L.sc;
    L.th = (float)osd::kGlyphH * L.sc;
    L.rowH = std::floor(22.0f * L.sc);
    L.pad = std::floor(6.0f * L.sc);
    L.icon = std::floor(L.rowH * 0.8f);
    const int fit = (int)std::floor(((float)H * kBottomFrac - y - 2.0f * L.pad) / L.rowH);
    const int rows = std::clamp(std::min((int)g_rows, fit), kMinRows, kMaxRows);
    const float chipW = 2.0f * L.cw + L.pad;
    L.numW = 2.0f * L.cw;
    L.slotW = std::max(std::max(L.icon, chipW), std::ceil(1.5f * L.icon)) + std::floor(L.pad * 0.5f);
    L.w = L.pad + L.numW + std::floor(L.pad * 1.5f) + L.icon + L.pad + (float)kSlots * L.slotW + L.pad;
    L.h = (float)rows * L.rowH + 2.0f * L.pad;
    L.x = right ? x - L.w : x;
    L.y = y;
    L.n = Snapshot(L.e, rows);
    for (int i = 0; i < L.n; ++i) L.frames[i] = Frames(L.e[i].t0, i == 0 ? nowMs : L.e[i - 1].t0);
    uint64_t k = 14695981039346656037ull;
    k = KeyMix(k, ((uint64_t)W << 32) | H);
    k = KeyMix(k, (FBits(L.x) << 32) | FBits(L.y));
    k = KeyMix(k, ((uint64_t)(uint32_t)style << 32) | ((uint64_t)(uint32_t)rows << 8) | (right ? 1u : 0u));
    k = KeyMix(k, ((uint64_t)padviz::g_pressRGB << 32) | (uint32_t)L.n);
    for (int i = 0; i < L.n; ++i)
        k = KeyMix(k, ((uint64_t)L.e[i].dir << 56) | ((uint64_t)L.e[i].dpad << 48) | ((uint64_t)L.e[i].btn << 16) | (uint64_t)(uint32_t)L.frames[i]);
    L.key = k;
}
// draws the prepared panel. Returns the text scale used (the caller sets the quad group's shader scale to it), 0 = nothing drawn.
inline float Emit(const Layout& L, int style) {
    using namespace inputhist;
    const float x = L.x, y = L.y, sc = L.sc, cw = L.cw, th = L.th, rowH = L.rowH, pad = L.pad, icon = L.icon, numW = L.numW,
                slotW = L.slotW, w = L.w, h = L.h;
    (void)th;
    menu_style::Panel(x, y, w, h, sc, menu_style::kPanelBgSide, 1.0f, false, false);  // #38452: no gold top line, #38501: no outline

    const inputhist::Entry* e = L.e;
    const int n = L.n;
    static const int kFace[4] = {padviz::S_A, padviz::S_B, padviz::S_X, padviz::S_Y};
    static const int kShoulder[4] = {padviz::S_LB, padviz::S_RB, padviz::S_LT, padviz::S_RT};  // inputhist::btn bits 4..7 (LB RB LT RT / L1 R1 L2 R2)
    (void)kShoulder;
    const float top = y + pad;
    for (int i = 0; i < n; ++i) {
        const float ry = top + (float)i * rowH;
        if (i & 1) osd::DrawRect(x + 2.0f, ry, w - 4.0f, rowH, 0x0CFFFFFFu);  // #38452: alternating row only slightly lighter
        char buf[8];
        snprintf(buf, sizeof buf, "%d", L.frames[i]);
        { const float gh = std::floor(th * 0.62f); GlyphStr(buf, x + pad + (float)(2 - (int)strlen(buf)) * cw * 1.0f + 0.0f, ry + std::floor((rowH - gh) * 0.5f), gh, false, menu_style::kText); }
        const float cy = ry + rowH * 0.5f;
        const float ax = x + pad + numW + std::floor(pad * 1.5f), ay = cy - icon * 0.5f;
        if (e[i].dir == N) { const float gh = std::floor(icon * 0.6f); GlyphAt('N', std::floor(ax + (icon - gh * 0.78f) * 0.5f), std::floor(ay + (icon - gh) * 0.5f), gh * 0.78f, gh, std::max(1.5f, icon * 0.1f), menu_style::kText); }
        else Arrow(e[i].dir, ax, ay, icon, menu_style::kText);
        float bx = ax + icon + pad;
        int used = 0;
        if(e[i].dpad) { inputhist_dpad::Draw(style,e[i].dpad,bx+(slotW-icon)*0.5f,cy-icon*0.5f,icon);bx+=slotW;++used; }
        for (int b = 0; b < 4 && used < kSlots; ++b)
            if (e[i].btn & (1 << b)) {
                FaceGlyph(style, kFace[b], bx + (slotW - icon) * 0.5f, cy - icon * 0.5f, icon);
                bx += slotW;
                ++used;
            }
        for (int b = 0; b < 4 && used < kSlots; ++b)
            if (e[i].btn & (16 << b)) {
                ShoulderCap(style, b, bx + (slotW - hint_shapes::Snap(1.5f * icon)) * 0.5f, cy, icon);
                bx += slotW;
                ++used;
            }
        for (int b = 0; b < 2 && used < kSlots; ++b)
            if (e[i].btn & (bL3 << b)) {  // #173208: stick clicks
                hint_shapes::StickCap(style, b, bx + (slotW - icon) * 0.5f, cy, icon, menu_style::kBumperBg, 0xF0404044u, 0xFFEBECF0u);
                bx += slotW;
                ++used;
            }
    }
    return sc;
}

// draws the panel with its top-left corner at (x, y) (right = false) or its top-right corner at (x, y) (right = true).
// the panel may grow down to kBottomFrac of the screen height: below that sit the game's own bottom HUD widgets (items / ninjutsu
// shortcuts, boss HP bar), so a long history never covers them. Depends only on the screen size and the panel's top, so the panel
// height stays fixed while inputs change.
inline float Draw(unsigned W, unsigned H, float x, float y, bool right, uint64_t nowMs, int style) {
    Layout L;
    Prepare(L, W, H, x, y, right, nowMs, style);
    return Emit(L, style);
}

// panel height in pixels for the current row count (osd.cpp uses it to stack below / above other overlays)
inline float PanelHeight(unsigned H) {
    const float sc = std::max(0.5f, std::floor((float)H / 1080.0f * 1.5f * 8.0f) / 8.0f);
    const float rowH = std::floor(22.0f * sc), pad = std::floor(6.0f * sc);
    return (float)std::clamp((int)inputhist::g_rows, inputhist::kMinRows, inputhist::kMaxRows) * rowH + 2.0f * pad;
}

}  // namespace inputhist_draw
