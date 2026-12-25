// colorrow.h - a colour row in the menu: the swatch, and its three sliders (hue, saturation, brightness) in place under it. Left / Right picks from the
// list, A / Enter opens and closes the sliders. A slider that moves picks "My own colour". Rows: [Row] Type=color of a mod's manifest
// (shared/n3manifest.h) and the menu's own ones (catalog.json: a choice that offers "My own colour", with <key>Hue, <key>Saturation, <key>Brightness).
// The colours: common/color_calc.h. Included by items.h after modtabs.h.
#pragma once
#include "../../../common/color_calc.h"

namespace colorrow {
enum { kNone = -1 };  // Swatch: no colour of its own to show
constexpr const char* kSub[3] = {"Hue", "Saturation", "Brightness"};
int g_open = -1, g_openTab = -1;  // whose sliders are shown: one row at a time

struct Own { int pick = -1, sub[3] = {-1, -1, -1}; };  // indexes of kConfigSettings
inline const std::vector<Own>& Owns() {
    static const std::vector<Own> all = [] {
        std::vector<Own> v;
        const char* mine = k_color[ColorOwnPick(0)].name;
        for (int i = 0; i < kConfigN; ++i) {
            const auto& d = kConfigSettings[i];
            if (d.kind != setting_ui::Kind::Choice) continue;
            bool color = false;
            for (const std::string& c : setting_ui::Choices(d.choices)) color |= c == mine;
            if (!color) continue;
            Own o;
            o.pick = i;
            for (int k = 0; k < 3; ++k)
                for (int j = 0; j < kConfigN; ++j)
                    if (!strcmp(kConfigSettings[j].section, d.section) && kConfigSettings[j].key == std::string(d.key) + kSub[k]) o.sub[k] = j;
            if (o.sub[0] >= 0 && o.sub[1] >= 0 && o.sub[2] >= 0) v.push_back(o);
        }
        return v;
    }();
    return all;
}
inline const Own* OwnOf(int index, bool* slider = nullptr) {  // the colour a setting of the menu belongs to
    if (index >= 0)
        for (const Own& o : Owns()) {
            const bool sub = index == o.sub[0] || index == o.sub[1] || index == o.sub[2];
            if (slider) *slider = sub;
            if (sub || index == o.pick) return &o;
        }
    return nullptr;
}
inline const n3m::Row* Manifest(int id) {
    if (id < kModItemFirst || id >= kModItemFirst + kModItemMax || g_modTab < 0 || g_modTab >= (int)modtabs::g_tabs.size()) return nullptr;
    const auto& t = modtabs::g_tabs[g_modTab];
    const int r = id - kModItemFirst;
    return t.autoTab || t.chartTab || r >= (int)t.m.rows.size() ? nullptr : &t.m.rows[r];
}
inline bool IsColor(int id) {
    if (const n3m::Row* r = Manifest(id)) return r->type == n3m::kColor;
    bool slider = false;
    return OwnOf(ConfigIndex(id), &slider) && !slider;
}
inline bool IsSlider(int id) {
    if (const n3m::Row* r = Manifest(id)) return r->parent >= 0;
    bool slider = false;
    return OwnOf(ConfigIndex(id), &slider) && slider;
}
inline bool Open(int id) { return id == g_open && (!Manifest(id) || g_openTab == g_modTab); }
inline bool Listed(int id) {  // a slider only under its open colour
    if (const n3m::Row* r = Manifest(id)) return r->parent < 0 || Open(kModItemFirst + r->parent);
    bool slider = false;
    const Own* o = OwnOf(ConfigIndex(id), &slider);
    return !o || !slider || (g_open >= 0 && ConfigIndex(g_open) == o->pick);
}
inline bool Press(int id) {  // A / Enter on a colour
    if (!IsColor(id)) return false;
    const bool open = Open(id);
    g_open = open ? -1 : id;
    g_openTab = g_modTab;
    return true;
}
inline int Swatch(int id) {  // 0x00RRGGBB or kNone (RGB has none: it is every colour)
    if (const n3m::Row* r = Manifest(id)) {
        const size_t k = (size_t)(id - kModItemFirst);
        if (r->type != n3m::kColor || k + 3 >= modtabs::g_vals.size()) return kNone;
        const int* v = &modtabs::g_vals[k];
        const uint32_t w = ColorWord(r->front, v[0], v[1], v[2], v[3]);
        return w & COLOR_ON && !ColorIsTurn(w) ? (int)(ColorRgb(w, 0) & 0xFFFFFF) : kNone;
    }
    if (!IsColor(id)) return kNone;
    return (int)padviz::g_pressRGB;  // the menu's one colour: the controller display
}
inline uint32_t TextColor(int id, uint32_t usual) {  // the classic look: the value is written in its colour, never too dark to read
    const int s = Swatch(id);
    if (s < 0) return usual;
    int c[3] = {s & 255, s >> 8 & 255, s >> 16 & 255};
    for (int& x : c) x = std::max(x, 70);
    return 0xFF000000u | (uint32_t)(c[0] << 16 | c[1] << 8 | c[2]);
}
}  // namespace colorrow
