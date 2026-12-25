// input_row.h - one row of the Input Display's list: its colours, sizes, the number on the left and the direction (an arrow, or N). Shared by the Input Display
// (overlay/inputhist_draw.h) and the strip of Combo Trials, so both lists look the same. Drawing only; needs button_shapes.h before it.
#pragma once

namespace input_row {
constexpr uint32_t kPanel = 0xD6131516, kText = 0xFFDEE9EF, kCap = 0xF8222528, kCapText = 0xFFEBECF0, kStickRim = 0xF0404044, kAlt = 0x0CFFFFFF;  // 0xAABBGGRR; as in menu_style.h
struct Geo { float row, pad, icon; };
inline Geo GeoOf(float sc) { Geo g; g.row = std::floor(22.0f * sc); g.pad = std::floor(6.0f * sc); g.icon = std::floor(g.row * 0.8f); return g; }
inline void Number(const char* t, float x, float ry, float row, float gh, uint32_t c) { hint_shapes::GlyphStr(t, x, ry + std::floor((row - gh) * 0.5f), gh, false, c); }
inline float NumberW(int digits, float gh) { return hint_shapes::GlyphsW(digits, gh * 0.58f, gh * 0.25f); }
inline void Dir(int dir, float ax, float ay, float icon, uint32_t c) {  // 0 = neutral, 1 up, then clockwise
    if (dir) { hint_shapes::Arrow(dir, ax, ay, icon, c); return; }
    const float gh = std::floor(icon * 0.6f);
    hint_shapes::GlyphAt('N', std::floor(ax + (icon - gh * 0.78f) * 0.5f), std::floor(ay + (icon - gh) * 0.5f), gh * 0.78f, gh, std::max(1.5f, icon * 0.1f), c);
}
}  // namespace input_row
