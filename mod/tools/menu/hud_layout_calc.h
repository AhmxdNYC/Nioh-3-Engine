// hud_layout_calc.h - the HUD layout: the parts of all mods (shared/abi/hudparts_abi.h) as one code, and what a pasted one changes. Pure: tests/hud_layout_test.cpp.
// CODES ARE OUT THERE: another order or size in LayoutWalk makes the old ones unreadable. Then the kind's version goes up and the walk still reads version 1.
// A code says of every part how many values it has, so one with parts or values this version does not know is read all the same: they are skipped and named.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../shared/abi/hudparts_abi.h"
#include "../../shared/abi/codes_abi.h"

namespace hudlay {
constexpr int kParts = 24;
struct Part { int number = 0, n = 0; int32_t v[N3HUD_FIELDS] = {}; bool usual[N3HUD_FIELDS] = {}; };  // usual: the mod's own value without a setting; v counts only without it
struct Layout { int n = 0; Part p[kParts]; };
static const N3CodeKind kKind = {(uint32_t)sizeof(N3CodeKind), 1, "HU", "HUD layout", "HUD & Meters > HUD layout", nullptr, nullptr};

inline const char* NameOf(int number) {  // of a part whose mod is not here
    static const char* const k[] = {"Style Meter", "DPS Meter", "Frame Meter", "Attack names", "FPS counter", "Controller display", "Input display", "Boss Rush HUD", "Roguelike HUD", "Boss run HUD", "Combo Trials", "Weapon slots"};
    return number >= 1 && number <= (int)(sizeof k / sizeof *k) ? k[number - 1] : "a part your version does not know";
}
inline bool Fits(const N3HudPart& p) {
    if (p.size < sizeof(N3HudPart) || p.number < 1 || p.number > 63 || !p.name || !p.field || p.fields < 1 || p.fields > N3HUD_FIELDS || (!(p.get && p.set) && !(p.ini && p.section))) return false;
    for (int i = 0; i < p.fields; ++i) { const N3HudField& f = p.field[i]; if (!f.label || f.lo >= f.hi || f.def < f.lo || f.def > f.hi || f.hi - f.lo > 65535 || (!p.get && !f.key) || (f.kind == N3HUD_CHOICE && !f.names)) return false; }
    return true;
}
inline int32_t LayoutWalk(N3Coder* c, void* data) {
    Layout& l = *static_cast<Layout*>(data);
    if (c->reading) l = Layout();
    l.n = c->num(c, 1, l.n, 5, 0, 0);
    if (l.n < 1 || l.n > kParts) return 0;
    for (int i = 0; i < l.n; ++i) {
        Part& p = l.p[i];
        p.number = c->num(c, 2, p.number, 6, i ? (uint32_t)l.p[i - 1].number : 0, 0);
        p.n = c->num(c, 3, p.n, 4, (uint32_t)p.number, 0);
        if (c->bad || p.number < 1 || p.n < 1 || p.n > N3HUD_FIELDS) return 0;
        for (int k = 0; k < i; ++k) if (l.p[k].number == p.number) return 0;
        for (int k = 0; k < p.n; ++k) {
            p.usual[k] = c->num(c, 4, p.usual[k], 1, (uint32_t)(p.number * 16 + k), 0) != 0;
            if (p.usual[k]) { p.v[k] = 0; continue; }
            p.v[k] = (int32_t)c->word(c, 10, (uint32_t)p.v[k], 0, 0);  // above the field's lowest value, so never negative
        }
    }
    return !c->bad;
}
inline int32_t Value(const N3HudField& f, const Part& p, int k) {  // kept inside what the mod allows, so inside the screen
    const int32_t v = p.usual[k] ? f.def : f.lo + p.v[k];
    return v > f.hi ? f.hi : v;
}
inline Part Pack(const N3HudPart& d, const int32_t* v) {
    Part p; p.number = d.number; p.n = d.fields;
    for (int k = 0; k < p.n; ++k) { const N3HudField& f = d.field[k]; const int32_t x = v[k] < f.lo || v[k] > f.hi ? f.def : v[k]; p.usual[k] = x == f.def; p.v[k] = p.usual[k] ? 0 : x - f.lo; }
    return p;
}
inline const char* Text(const N3HudField& f, int32_t v, char* b, size_t n) {
    switch (f.kind) {
        case N3HUD_ONOFF: snprintf(b, n, "%s", v ? "on" : "off"); break;
        case N3HUD_PLACE: snprintf(b, n, "%s%d.%d %%", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10); break;
        case N3HUD_PERCENT: snprintf(b, n, "%d %%", v); break;
        case N3HUD_AUTO: if (v < 0) snprintf(b, n, "automatic"); else snprintf(b, n, "%d %%", v); break;
        case N3HUD_CHOICE: { const char* s = f.names; for (int32_t i = f.lo; i < v && *s; ++i) s += strlen(s) + 1; snprintf(b, n, "%s", s); break; }
        default: snprintf(b, n, "%d", v); break;
    }
    return b;
}
// a part in one line: on or off, then only what is not as the mod has it by itself
inline const char* Short(const N3HudPart& p, const int32_t* v, char* b, size_t n) {
    char a[48]; size_t k = 0; int moved = 0; b[0] = 0;
    for (int f = 0; f < p.fields && k + 1 < n; ++f) {
        const N3HudField& d = p.field[f]; const bool state = !f && d.kind == N3HUD_ONOFF; int w;
        if (!state && v[f] == d.def) continue;
        if (state) w = snprintf(b + k, n - k, "%s", v[f] ? "on" : "off");
        else w = snprintf(b + k, n - k, "%s%c%s %s", k ? ", " : "", k && d.label[0] >= 'A' && d.label[0] <= 'Z' ? d.label[0] + 32 : d.label[0], d.label + 1, Text(d, v[f], a, sizeof a)), ++moved;
        k += (size_t)w; if (k >= n) k = n - 1;
    }
    if (!moved) snprintf(b + k, n - k, "%susual place and size", k ? ", " : "");
    return b;
}
}  // namespace hudlay
