// menu_style.h - one palette and a few drawing helpers shared by every in-game mod menu panel drawn through the OSD
// (EngineFix menu, the hosted Boss Rematch / Practice / Training side panel, corner notes). Drawing only: no state, no input.
// Colours are 0xAABBGGRR like osd::DrawRect / DrawText. Every helper takes a fade factor (0..1) for the short open fade-in.
#pragma once
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../../overlay/osd.h"
#include "../../perf/hint_shapes.h"

namespace menu_style {

// ---- palette: Warm Dark Graphite matching Nioh 3 Mod Forge (unslop by @heydamir) -----------------------------------------
constexpr uint32_t kPanelBg     = 0xE6131516;  // #161513 Warm Dark Graphite canvas (~90% opacity)
constexpr uint32_t kPanelBgSide = 0xD6131516;  // #161513 side panel: slightly lighter so the arena shows through
constexpr uint32_t kTitleBg     = 0xF50F1112;  // #12110F header band
constexpr uint32_t kFooterBg    = 0xF20F1112;  // #12110F footer band (hint line)
constexpr uint32_t kBorder      = 0xF02B3034;  // #34302B 1 px warm graphite outline
constexpr uint32_t kAccent      = 0xFF53A5D4;  // #D4A553 forged amber: active tab underline, selected marker, slider fill
constexpr uint32_t kAccentSoft  = 0xEE222528;  // #282522 raised warm graphite selection surface
constexpr uint32_t kRowBorder   = 0xE6383F44;  // #443F38 crisp 1 px selected row border
constexpr uint32_t kHoverBg     = 0xC41D2022;  // #22201D quiet mouse hover surface
constexpr uint32_t kDivider     = 0xD8272B2E;  // #2E2B27 subtle warm hairline
constexpr uint32_t kTitleText   = 0xFFDEE9EF;  // #EFE9DE primary warm off-white title
constexpr uint32_t kText        = 0xFFDEE9EF, kTextDim = 0xFF7E888E, kTextMuted = 0xFF98A3AA;
constexpr uint32_t kOnBg  = 0xF51E281B, kOnBorder  = 0xFF4C613A, kOnText  = 0xFFB8E294;  // #1B281E / #3A614C / #94E2B8 crisp sage [ON]
constexpr uint32_t kOffBg = 0xEE1A1C1E, kOffBorder = 0xEC32363A, kOffText = 0xFF828C92;  // #1E1C1A / #3A3632 / #928C82 quiet [OFF]
constexpr uint32_t kRptBg = 0xF5161E26, kRptBorder = 0xFF2E4D66, kRptText = 0xFF6EC0F0;  // #261E16 / #664D2E / #F0C06E warm amber [REPEAT]
constexpr uint32_t kUnkBg = 0xD81A1C1E, kUnkBorder = 0xD832363A, kUnkText = 0xFF7E888E;  // unknown / unavailable
constexpr uint32_t kChipBg = 0xF8222528, kChipBorder = 0xFF3C4348, kChipText = 0xFFDEE9EF; // #282522 / #48433C physical keycaps
constexpr uint32_t kTrack = 0xE0272B2E;                          // #2E2B27 slider track

inline uint32_t Fade(uint32_t c, float a) {
    if (a >= 1.0f) return c;
    if (a <= 0.0f) return c & 0x00FFFFFFu;
    return (c & 0x00FFFFFFu) | ((uint32_t)((float)(c >> 24) * a) << 24);
}

// fade factor for the panel: 0 -> 1 over 140 ms after the panel was (re)opened (a gap of > 120 ms without a draw = reopened)
inline float OpenFade(uint64_t nowMs) {
    static uint64_t last = 0, openedAt = 0;
    if (!last || nowMs - last > 120) openedAt = nowMs;
    last = nowMs;
    const float t = (float)(nowMs - openedAt) / 140.0f;
    return t >= 1.0f ? 1.0f : t < 0.0f ? 0.0f : 0.35f + 0.65f * t;
}

// panel body with a clean 1 px warm graphite outline; rounded corners, radius osd::PanelRadius(s) (#38505)
inline float PanelR(float s) { return osd::PanelRadius(s); }
inline void Panel(float x, float y, float w, float h, float s, uint32_t bg, float a, bool accentLine = false, bool border = true) {
    (void)accentLine;
    const float px = s < 1.0f ? 1.0f : (float)(int)(s * 0.75f + 0.5f), r = PanelR(s);
    osd::DrawRoundRect(x, y, w, h, r, Fade(bg, a));
    if (border) osd::DrawRoundFrame(x, y, w, h, r, px, Fade(kBorder, a));
}
// a band (title bar / footer) of rows [row0, row0 + rows) inside a Panel(x, y, w, h, s), inset `side` px, clipped to its corners
inline void PanelBand(float x, float y, float w, float h, float s, float row0, float rows, float side, uint32_t c) {
    osd::DrawRoundBand(x, y, w, h, PanelR(s), row0, rows, c, side);
}

// selected row: raised warm graphite surface, subtle 1 px top/bottom hairline, and a crisp 2 px forged-amber left marker
inline void SelectBar(float x, float y, float w, float h, float s, float a) {
    const float px = s < 2.0f ? 1.0f : (float)(int)(s / 2);
    const float ind = s < 1.5f ? 2.0f : (float)(int)(s * 1.5f + 0.5f);
    osd::DrawRect(x, y, w, h, Fade(kAccentSoft, a));
    osd::DrawRect(x, y, w, px, Fade(kRowBorder, a));
    osd::DrawRect(x, y + h - px, w, px, Fade(kRowBorder, a));
    osd::DrawRect(x, y + px, ind, h - 2.0f * px, Fade(kAccent, a));
}

inline void Divider(float x, float y, float w, float s, float a) {
    osd::DrawRect(x, y, w, s < 2.0f ? 1.0f : (float)(int)(s / 2), Fade(kDivider, a));
}

// rounded bordered pill around a short value (ON / OFF / REPEAT ...) matching Mod Forge toggle pills
inline void Pill(float tx, float y, const char* t, uint32_t bg, uint32_t fg, float cw, float lh, float s, float a) {
    char clean[32];
    const size_t n = strlen(t);
    if (n >= 3 && n < sizeof(clean) && t[0] == '[' && t[n - 1] == ']') {
        memcpy(clean, t + 1, n - 2);
        clean[n - 2] = 0;
        t = clean;
    }
    const float w = (float)strlen(t) * cw;
    const float rx = std::floor(tx - cw * 0.5f + 0.5f);
    const float ry = std::floor(y - s + 0.5f);
    const float rw = std::floor(w + cw + 0.5f);
    const float rh = std::floor(lh - s + 0.5f);
    const float r = std::fmax(2.0f, std::floor(2.5f * s + 0.5f));
    const float px = s < 2.0f ? 1.0f : (float)(int)(s * 0.5f + 0.5f);
    uint32_t bd = bg == kOnBg ? kOnBorder : bg == kRptBg ? kRptBorder : bg == kUnkBg ? kUnkBorder : kOffBorder;
    osd::DrawRoundRect(rx, ry, rw, rh, r, Fade(bg, a));
    osd::DrawRoundFrame(rx, ry, rw, rh, r, px, Fade(bd, a));
    osd::DrawText(tx, y, t, Fade(fg, a), s);
}

// tactile mono keycap matching Mod Forge (F10, Esc x3, Start x3, etc.)
inline void Keycap(float tx, float y, const char* t, bool warn, float cw, float lh, float s, float a) {
    const float w = (float)strlen(t) * cw;
    const float rx = std::floor(tx - cw * 0.5f + 0.5f);
    const float ry = std::floor(y - s + 0.5f);
    const float rw = std::floor(w + cw + 0.5f);
    const float rh = std::floor(lh - s + 0.5f);
    const float r = std::fmax(2.0f, std::floor(2.5f * s + 0.5f));
    const float px = s < 2.0f ? 1.0f : (float)(int)(s * 0.5f + 0.5f);
    osd::DrawRoundRect(rx, ry, rw, rh, r, Fade(warn ? kRptBg : kChipBg, a));
    osd::DrawRoundFrame(rx, ry, rw, rh, r, px, Fade(warn ? kRptBorder : kChipBorder, a));
    osd::DrawText(tx, y, t, Fade(warn ? kRptText : kChipText, a), s);
}

// pill colours for a value token; false = not a pill value
// human #44361: ON / OFF are shown as the text markers [ON] / [OFF] (the state reads without colour); other values unchanged
inline const char* PillText(const char* v) {
    return !strcmp(v, "ON") ? "[ON]" : !strcmp(v, "OFF") || !strcmp(v, "off") ? "[OFF]" : v;
}
inline bool PillColors(const char* v, uint32_t& bg, uint32_t& fg) {
    if (!strcmp(v, "[ON]")) { bg = kOnBg; fg = kOnText; return true; }
    if (!strcmp(v, "[OFF]")) { bg = kOffBg; fg = kOffText; return true; }
    if (!strcmp(v, "[REPEAT]")) { bg = kRptBg; fg = kRptText; return true; }
    if (!strcmp(v, "[?]")) { bg = kUnkBg; fg = kUnkText; return true; }
    if (!strcmp(v, "ON") || !strcmp(v, "IDLE") || !strcmp(v, "Stand still (idle)") || !strcmp(v, "Stand still + drill")) { bg = kOnBg; fg = kOnText; return true; }
    if (!strcmp(v, "OFF") || !strcmp(v, "off") || !strcmp(v, "CPU") || !strcmp(v, "Fight normally")) { bg = kOffBg; fg = kOffText; return true; }
    if (!strcmp(v, "RPT") || !strcmp(v, "REPEAT") || !strcmp(v, "IDLE (waiting)") || !strcmp(v, "Stand still (getting ready)")) { bg = kRptBg; fg = kRptText; return true; }
    if (!strcmp(v, "?") || !strcmp(v, "CPU (idle failed)") || !strcmp(v, "Fight normally (stand still failed)")) { bg = kUnkBg; fg = kUnkText; return true; }
    return false;
}

// horizontal slider: track + filled part + a small knob; frac 0..1
inline void Slider(float x, float y, float w, float lh, float frac, float s, float a) {
    frac = frac < 0 ? 0 : frac > 1 ? 1 : frac;
    const float th = s < 1.0f ? 2.0f : 3.0f * s * 0.75f, ty = y + (lh - th) * 0.5f - s;
    osd::DrawRect(x, ty, w, th, Fade(kTrack, a));
    if (frac > 0) osd::DrawRect(x, ty, w * frac, th, Fade(kAccent, a));
    const float kw = 3.0f * s, kh = lh * 0.6f;
    osd::DrawRect(x + w * frac - kw * 0.5f, y + (lh - kh) * 0.5f - s, kw, kh, Fade(kText, a));
}

// ---- button prompts (#13537). Every prompt is one or more badges of the same height, centred on the text line, then a muted
// label. Badges: face buttons A / B / X / Y = round badge in the controller colour with a white (Y: dark) letter; the D-pad pairs
// "LR" / "UD" = a light key cap with two drawn shaft-and-head arrows (no '<' '>' characters); anything else (LB, RB, Start, Enter, Esc, PgUp ...)
// = a light rounded key cap with dark text. Keys in one prompt are separated by spaces: Hint(x, y, "LB RB", "Page", ...).
// All edges are snapped to whole pixels and the rounded shapes are built from non-overlapping rows, so they stay crisp and the open
// fade does not show seams. y is the text top of the line (as for osd::DrawText); s = text scale, cw = glyph width (kGlyphW * s).
constexpr uint32_t kBtnA = 0xFF4AA868, kBtnB = 0xFF4A4AD0, kBtnX = 0xFFD47638, kBtnY = 0xFF40B4E0;  // refined Xbox face button hues
constexpr uint32_t kCapBg = 0xF51F2224, kCapText = 0xFF12110F, kHintLabel = 0xFF98A3AA;
constexpr uint32_t kBumperBg = 0xF8222528, kBumperBorder = 0xFF3C4348, kBumperText = 0xFFDEE9EF;

inline float Snap(float v) { return (float)(int)(v + 0.5f); }

// filled rounded rectangle; corner rows are separate 1 px slices (no overlap). Same shared helper as the panels (osd.h).
inline void RoundRect(float x, float y, float w, float h, float r, uint32_t c) { osd::DrawRoundRect(x, y, w, h, r, c); }

inline float BadgeH(float s) { return Snap((float)osd::kGlyphH * s); }
// shoulder button (LB / RB / LT / RT): dark bumper, strongly rounded top, flat-ish bottom, light text (#13537)
// PlayStation symbol in the round badge box (x, top, d = diameter), built from 1 px rects like the rest of this file
inline void PsSymbol(float x, float top, float d, char k, uint32_t c) {
    x = Snap(x); top = Snap(top); d = Snap(d);
    const float m = Snap(d * 0.28f), sz = d - 2.0f * m, t = sz < 9.0f ? 1.0f : 2.0f;  // symbol box, stroke
    const float bx = x + m, by = top + m;
    if (k == 'A') {  // Cross: two diagonals
        for (int i = 0; i < (int)sz; ++i) {
            osd::DrawRect(bx + (float)i, by + (float)i, t, 1.0f, c);
            osd::DrawRect(bx + sz - t - (float)i, by + (float)i, t, 1.0f, c);
        }
    } else if (k == 'B') {  // Circle: ring from rows
        const float r = sz * 0.5f;
        for (int i = 0; i < (int)sz; ++i) {
            const float dy = r - ((float)i + 0.5f), o = r - std::sqrt(std::fmax(0.0f, r * r - dy * dy));
            const float ri = r - t, in = std::fabs(dy) < ri ? r - std::sqrt(std::fmax(0.0f, ri * ri - dy * dy)) : r;
            if (in > o + 0.5f) {  // row crosses the hole: two end strokes
                osd::DrawRect(bx + Snap(o), by + (float)i, std::fmax(1.0f, Snap(in - o)), 1.0f, c);
                osd::DrawRect(bx + sz - Snap(in), by + (float)i, std::fmax(1.0f, Snap(in - o)), 1.0f, c);
            } else osd::DrawRect(bx + Snap(o), by + (float)i, sz - 2.0f * Snap(o), 1.0f, c);
        }
    } else if (k == 'X') {  // Square outline
        osd::DrawRect(bx, by, sz, t, c); osd::DrawRect(bx, by + sz - t, sz, t, c);
        osd::DrawRect(bx, by + t, t, sz - 2.0f * t, c); osd::DrawRect(bx + sz - t, by + t, t, sz - 2.0f * t, c);
    } else {  // Triangle outline: two slanted sides and the base
        const float h = sz, half = sz * 0.5f;
        for (int i = 0; i < (int)h; ++i) {
            const float e = half * ((float)i + 0.5f) / h;
            osd::DrawRect(bx + half - e, by + (float)i, t, 1.0f, c);
            osd::DrawRect(bx + half + e - t, by + (float)i, t, 1.0f, c);
        }
        osd::DrawRect(bx, by + h - t, sz, t, c);
    }
}
// glyph set (pad_family.h): 0 = Xbox letters, 1 = PlayStation symbols (A = Cross, B = Circle, X = Square, Y = Triangle),
// 2 = Nintendo letters by position (bottom A shows B, right B shows A, left X shows Y, top Y shows X). [Menu] ButtonStyle Auto
// (UO #10) sets it from the connected pad; Xbox / PlayStation / Nintendo there is an override. Set by the menu.
inline volatile int g_btnStyle = 0;
// letter a Nintendo pad prints on the face button at the Xbox position k (A bottom, B right, X left, Y top)
inline char NintendoFace(char k) { return k == 'A' ? 'B' : k == 'B' ? 'A' : k == 'X' ? 'Y' : k == 'Y' ? 'X' : k; }
// inline row text that names a button (A: open, B): PlayStation names under the PlayStation style, Nintendo's when given
inline const char* PadWord(const char* xbox, const char* ps, const char* nin = nullptr) {
    return g_btnStyle == 1 ? ps : g_btnStyle == 2 && nin ? nin : xbox;
}
inline bool IsBumper(const char* k, size_t n) { return n == 2 && (k[0] == 'L' || k[0] == 'R') && (k[1] == 'B' || k[1] == 'T'); }
inline void Bumper(float x, float y, const char* k, float cw, float s, float a) {
    (void)cw;
    const float h = BadgeH(s);
    const int b = (k[0] == 'R' ? 1 : 0) + (k[1] == 'T' ? 2 : 0);
    hint_shapes::ShoulderCap(g_btnStyle, b, Snap(x), Snap(y) + h * 0.5f, h,
                            Fade(kBumperBg, a), Fade(kBumperText, a));
}
// width of one badge for key k (n chars)
inline float BadgeW(const char* k, size_t n, float cw, float s) {
    if (n == 1 && strchr("ABXY", k[0])) return BadgeH(s);                                        // round face button
    if (n == 2 && (!strncmp(k, "LR", 2) || !strncmp(k, "UD", 2))) return Snap(cw * 2.5f);     // D-pad pair
    if (IsBumper(k, n)) return Snap(3.0f * cw);                                                  // shoulder button
    return Snap((float)n * cw + cw);                                                            // key cap
}
inline void Badge(float x, float y, const char* k, size_t n, float cw, float s, float a) {
    const float h = BadgeH(s), top = Snap(y), w = BadgeW(k, n, cw, s);
    if (n == 1 && strchr("ABXY", k[0])) {
        if (g_btnStyle == 2) {  // UO #10 Nintendo: grey round badge, white letter of that position (no per-button colours)
            RoundRect(x, top, w, h, h * 0.5f, Fade(0xF0484848, a));
            const char t[2] = {NintendoFace(k[0]), 0};
            osd::DrawText(Snap(x + (w - cw) * 0.5f), Snap(top + (h - (float)osd::kGlyphH * s) * 0.5f + 0.5f * s), t, Fade(0xFFFFFFFFu, a), s);
            return;
        }
        if (g_btnStyle == 1) {  // PlayStation: dark round badge, coloured symbol (Cross blue, Circle red, Square pink, Triangle green)
            RoundRect(x, top, w, h, h * 0.5f, Fade(0xF0382E28, a));
            PsSymbol(x, top, h, k[0], Fade(k[0] == 'A' ? 0xFFF0A050 : k[0] == 'B' ? 0xFF5050F0 : k[0] == 'X' ? 0xFFC888F0 : 0xFF80D060, a));
            return;
        }
        const uint32_t bg = k[0] == 'A' ? kBtnA : k[0] == 'B' ? kBtnB : k[0] == 'X' ? kBtnX : kBtnY;
        RoundRect(x, top, w, h, h * 0.5f, Fade(bg, a));
        const char t[2] = {k[0], 0};
        osd::DrawText(Snap(x + (w - cw) * 0.5f), Snap(top + (h - (float)osd::kGlyphH * s) * 0.5f + 0.5f * s), t,  // caps sit on font rows 3..11
                      Fade(k[0] == 'Y' ? kCapText : 0xFFFFFFFFu, a), s);
        return;
    }
    if (IsBumper(k, n)) { Bumper(x, y, k, cw, s, a); return; }
    const float r = std::fmax(2.0f, Snap(h * 0.25f));
    const float px = s < 2.0f ? 1.0f : (float)(int)(s * 0.5f + 0.5f);
    RoundRect(x, top, w, h, r, Fade(kBumperBg, a));
    osd::DrawRoundFrame(x, top, w, h, r, px, Fade(kBumperBorder, a));
    if (n == 2 && (!strncmp(k, "LR", 2) || !strncmp(k, "UD", 2))) {
        // Same shaft + chevron as input history, two square glyphs within the existing badge width.
        const float gap = Snap(cw * 0.15f), size = std::floor((w - gap) * 0.5f);
        const float x0 = x + (w - 2.0f * size - gap) * 0.5f, cy = top + (h - size) * 0.5f;
        hint_shapes::Arrow(k[0] == 'L' ? 7 : 1, x0, cy, size, Fade(kBumperText, a));
        hint_shapes::Arrow(k[0] == 'L' ? 3 : 5, x0 + size + gap, cy, size, Fade(kBumperText, a));
        return;
    }
    char t[16];
    snprintf(t, sizeof t, "%.*s", (int)(n < 15 ? n : 15), k);
    osd::DrawText(Snap(x + cw * 0.5f), top, t, Fade(kBumperText, a), s);
}

// width of a whole prompt incl. its trailing gap
inline float HintW(const char* keys, const char* label, float cw, float s) {
    float w = 0;
    for (const char* p = keys; *p;) {
        while (*p == ' ') ++p;
        const char* e = p;
        while (*e && *e != ' ') ++e;
        if (e > p) w += BadgeW(p, (size_t)(e - p), cw, s) + Snap(cw * 0.25f);
        p = e;
    }
    return w + Snap(cw * 0.35f) + (float)strlen(label) * cw + Snap(cw * 2.0f);
}
// one prompt: badges + label; returns the x after it (with the gap to the next prompt)
inline float Hint(float x, float y, const char* keys, const char* label, float cw, float lh, float s, float a) {
    (void)lh;
    x = Snap(x);
    for (const char* p = keys; *p;) {
        while (*p == ' ') ++p;
        const char* e = p;
        while (*e && *e != ' ') ++e;
        if (e > p) { Badge(x, y, p, (size_t)(e - p), cw, s, a); x += BadgeW(p, (size_t)(e - p), cw, s) + Snap(cw * 0.25f); }
        p = e;
    }
    x += Snap(cw * 0.35f);
    osd::DrawText(x, Snap(y), label, Fade(kHintLabel, a), s);
    return x + (float)strlen(label) * cw + Snap(cw * 2.0f);
}
// draws prompts left to right from x while they fit before `right`; stops at the first that does not
struct HintItem { const char* keys; const char* label; };
inline void HintRow(float x, float y, float right, const HintItem* items, int n, float cw, float lh, float s, float a) {
    for (int i = 0; i < n; ++i) {
        if (x + HintW(items[i].keys, items[i].label, cw, s) - Snap(cw * 2.0f) > right) break;
        x = Hint(x, y, items[i].keys, items[i].label, cw, lh, s, a);
    }
}
// UO open #9: the footer prompts follow menu::InputModality() (0 pad, 1 keyboard), no toggle. Under the keyboard the pad
// badges go and these key caps take their two rows (the row count stays, so the panel does not jump on a switch):
// row 0 = Arrows / Enter / Esc, row 1 = PgUp PgDn + the menu key (skipped when it is unset, "None"). Returns the item count.
inline int KeyPrompts(int row, const char* toggleKey, HintItem* out) {
    if (row == 0) {
        out[0] = {"Arrows", "Move"}; out[1] = {"Enter", "Select"}; out[2] = {"Esc", "Back"};
        return 3;
    }
    out[0] = {"PgUp PgDn", "Page"};
    if (!toggleKey || !toggleKey[0] || !strcmp(toggleKey, "None")) return 1;
    out[1] = {toggleKey, "Close"};
    return 2;
}

// #105956: keyboard cap for a row hint that names a pad face button ("A: open", "B", "Y: close"), same source as the footer
// KeyPrompts: A = Enter, B = Esc, Y (close the menu) = the menu key, or Esc when none is bound (Esc backs out to closed).
// X has no keyboard key in the menu (only the Report box key grid reads it, and that box has its own Keys row): nullptr = no cap,
// the caller draws the hint text alone rather than a pad letter.
inline const char* RowKeyCap(char pad, const char* toggleKey) {
    switch (pad) {
        case 'A': return "Enter";
        case 'B': return "Esc";
        case 'Y': return toggleKey && toggleKey[0] && strcmp(toggleKey, "None") ? toggleKey : "Esc";
        default: return nullptr;
    }
}

// #106005: help text written by an add-on page (Boss Rematch / Training rows, footer, toast) names pad buttons ("A: close the mod
// menu", "A start, B back", "LB/RB switches tab"). Under the keyboard the host rewrites it with the same caps as RowKeyCap: a lone
// A / B / Y used as a button (followed by ':' '/' ',' ')' end, or by a button verb like "opens" / "start" / "back") becomes its key;
// an "LB/RB ..." clause is dropped up to its '.' (the keyboard has no tab switch). Article "A" ("A boss ...") is left alone.
inline bool KeyTextVerb(const char* p) {
    static const char* const kVerbs[] = {"open", "opens", "start", "starts", "back", "refill", "refills", "close", "closes", "select",
                                         "selects", "train", "confirm", "confirms", "toggle", "toggles", "pick", "picks", "fight",
                                         "leave", "return", "retry", "cancel", "skip", "to", "or", "and", "again", "on"};
    for (const char* v : kVerbs) {
        const size_t k = strlen(v);
        if (!strncmp(p, v, k) && !((p[k] >= 'a' && p[k] <= 'z') || (p[k] >= 'A' && p[k] <= 'Z'))) return true;
    }
    return false;
}
// writes the keyboard form of `in` to `out` (always terminated); returns true when anything changed
inline bool KeyText(const char* in, char* out, size_t n, const char* toggleKey) {
    if (!n) return false;
    size_t o = 0;
    bool changed = false;
    auto put = [&](const char* s, size_t k) { while (k-- && *s && o + 1 < n) out[o++] = *s++; };
    for (const char* p = in; p && *p;) {
        const char prev = p == in ? ' ' : p[-1];
        const bool wordStart = prev == ' ' || prev == '(' || prev == ',' || prev == '/' || prev == '\t';
        if (wordStart && p[0] == 'L' && p[1] == 'B' && (!strncmp(p, "LB/RB", 5) || !strncmp(p, "LB / RB", 7) || !strncmp(p, "LB RB", 5))) {
            const char* dot = strchr(p, '.');
            p = dot ? dot + 1 : p + strlen(p);
            while (*p == ' ') ++p;
            while (o && out[o - 1] == ' ') --o;     // no double space where the clause was
            if (o && *p && o + 1 < n) out[o++] = ' ';
            changed = true;
            continue;
        }
        if (wordStart && (p[0] == 'A' || p[0] == 'B' || p[0] == 'Y')) {
            const char nx = p[1];
            const bool button = nx == ':' || nx == '/' || nx == ',' || nx == ')' || nx == 0 ||
                                (nx == ' ' && (p[2] == '/' || KeyTextVerb(p + 2)));
            if (button) {
                const char* cap = RowKeyCap(p[0], toggleKey);
                put(cap, strlen(cap));
                ++p;
                changed = true;
                continue;
            }
        }
        if (o + 1 >= n) break;
        out[o++] = *p++;
    }
    out[o] = 0;
    return changed;
}

}  // namespace menu_style
