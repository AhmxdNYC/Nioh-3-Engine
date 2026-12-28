// rl_combo_calc.h - Roguelike: the button combo of a Martial Art, as words. The game gives every art one command of its own (a number in its skill table) and the
// stances it works in; the command's meaning stands in the game's own command table, whose texts are these ("~HEAVY_ATTACK~ after a Quick Attack"). Which button that
// is for this player comes from the game's settings (rl_kit_keys.h), so a changed layout, a keyboard or another pad shows its own. Anything unknown = no combo at all.
// Pure; tests: tests/rl_combo_test.cpp.
#pragma once
#include <cstdio>
#include "rl_classes_calc.h"

namespace rl {

enum KeyAct : int { kKaStrong = 0, kKaQuick, kKaDodge, kKaGuard, kKaArt1, kKaArt2, kKaStance, kKeyActs };
enum KeyShow : int { kKsNone = 0, kKsPlayStation, kKsXbox, kKsKeyboard, kKsNintendo };  // 1..3 = what the game itself answers
constexpr uint32_t kNoKey = 0xFFFFFFFFu;
struct Keys { char of[kKeyActs][40] = {}; };  // "" = not known
struct ArtSpot { uint16_t button = 0; uint8_t page[4] = {}; uint16_t over = 0; };  // where the kit puts it or has put it; page: High, Mid, Low, Ninja; over: another art that stands there now

// ---- the game's own numbers for the buttons (its two lists that turn them into a controller's and the mouse's) ----
inline const char* PadName(uint32_t code, int show) {
    static const struct { uint32_t code; const char* ps; const char* xbox; const char* nin; } k[] = {
        {0x7A, "Square", "X", "Y"}, {0x30, "Triangle", "Y", "X"}, {0x32, "Cross", "A", "B"}, {0x21, "Circle", "B", "A"}, {0x58, "L1", "LB", "L"}, {0x02, "R1", "RB", "R"}, {0x1A, "L2", "LT", "ZL"},
        {0x64, "R2", "RT", "ZR"}, {0x71, "L3", "L3", "L3"}, {0x22, "R3", "R3", "R3"}, {0x2F, "D-pad Up", "D-pad Up", "D-pad Up"}, {0x3A, "D-pad Down", "D-pad Down", "D-pad Down"},
        {0x54, "D-pad Left", "D-pad Left", "D-pad Left"}, {0x1D, "D-pad Right", "D-pad Right", "D-pad Right"}, {0x46, "Forward", "Forward", "Forward"}, {0x1B, "Back", "Back", "Back"}};
    for (const auto& i : k) if (i.code == code) return show == kKsPlayStation ? i.ps : show == kKsNintendo ? i.nin : i.xbox;
    return "";
}
inline const char* MouseName(uint32_t code) {
    static const struct { uint32_t code; const char* name; } k[] = {{0xB5, "Left Click"}, {0x0B, "Right Click"}, {0x12B, "Middle Click"}, {0x1AB, "Mouse 4"}, {0x44, "Mouse 5"}, {0x51, "Wheel Up"}, {0x3B, "Wheel Down"}};
    for (const auto& i : k) if (i.code == code) return i.name;
    return "";
}
inline const char* ScanName(uint32_t scan) {  // DirectInput's numbers; the keys that write a character are not here: what stands on them depends on the keyboard
    static const struct { uint32_t scan; const char* name; } k[] = {
        {0x01, "Esc"}, {0x0E, "Backspace"}, {0x0F, "Tab"}, {0x1C, "Enter"}, {0x1D, "Left Ctrl"}, {0x2A, "Left Shift"}, {0x36, "Right Shift"}, {0x38, "Left Alt"}, {0x39, "Space"}, {0x3A, "Caps Lock"},
        {0x3B, "F1"}, {0x3C, "F2"}, {0x3D, "F3"}, {0x3E, "F4"}, {0x3F, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"}, {0x57, "F11"}, {0x58, "F12"}, {0x9D, "Right Ctrl"}, {0xB8, "Right Alt"},
        {0xC7, "Home"}, {0xC8, "Up"}, {0xC9, "Page Up"}, {0xCB, "Left"}, {0xCD, "Right"}, {0xCF, "End"}, {0xD0, "Down"}, {0xD1, "Page Down"}, {0xD2, "Insert"}, {0xD3, "Delete"}, {0x37, "Num *"}, {0xB5, "Num /"}, {0x4A, "Num -"},
        {0x4E, "Num +"}, {0x9C, "Num Enter"}, {0x53, "Num ."}, {0x47, "Num 7"}, {0x48, "Num 8"}, {0x49, "Num 9"}, {0x4B, "Num 4"}, {0x4C, "Num 5"}, {0x4D, "Num 6"}, {0x4F, "Num 1"}, {0x50, "Num 2"}, {0x51, "Num 3"}, {0x52, "Num 0"}};
    for (const auto& i : k) if (i.scan == scan) return i.name;
    return "";
}
inline void PairName(const char* shift, bool hasShift, const char* key, char out[40]) {  // one of the two unknown = the whole is unknown
    out[0] = 0;
    if (!key[0] || (hasShift && !shift[0])) return;
    snprintf(out, 40, "%s%s%s", hasShift ? shift : "", hasShift ? " + " : "", key);
}

// ---- the combo ----
inline bool ComboText(const ArtSpot& a, const Keys& k, char* out, int cap) {
    const char* const s = k.of[kKaStrong]; const char* const q = k.of[kKaQuick]; const char* one = ""; const char* two = nullptr; const char* f = nullptr;
    const char* const g = k.of[kKaGuard]; const char* const d = k.of[kKaDodge]; bool put = true;  // put: the stances come behind it
    switch (a.button) {  // the same commands as MvCommand (rl_moves_calc.h), which draws them
        case 1: case 2: case 23: f = a.button == 1 ? "After an attack: switch to High Stance" : a.button == 2 ? "After an attack: switch to Mid Stance" : "After an attack: switch to Low Stance"; one = nullptr; put = false; break;
        case 7: f = "After an attack: forward + %s"; one = d; break;
        case 9: f = "On stagger: %s"; one = g; break;
        case 15: f = "Enemy out of Ki: %s"; one = s; break;
        case 16: f = "Enemy out of Ki: %s"; one = q; break;
        case 17: f = "Hold the button that sheathes your weapon"; one = nullptr; break;
        case 18: f = "Comes with a Ki Pulse"; one = nullptr; break;
        case 21: f = "If your hit is guarded: %s"; one = s; break;
        case 22: f = "Right before a hit: %s"; one = g; break;
        case 26: f = "When down: %s"; one = s; break;
        case 27: f = "Running: hold %s"; one = q; break;
        case 44: f = "Side + %s"; one = s; break;
        case 45: f = "Right before a hit: forward + %s"; one = g; break;
        case 46: case 47: case 48: f = a.button == 46 ? "Ki Pulse by switching to High Stance" : a.button == 47 ? "Ki Pulse by switching to Mid Stance" : "Ki Pulse by switching to Low Stance"; one = nullptr; put = false; break;
        case 50: f = "Deflect, then %s"; one = q; break;
        case 52: f = "In the air: side + %s"; one = s; break;
        case 61: f = "After an attack: forward + %s"; one = k.of[kKaStance]; break;
        case 3: f = "Hold %s"; one = s; break;
        case 5: f = "%s, then %s"; one = q; two = s; break;
        case 6: f = "%s, then %s"; one = s; two = q; break;
        case 14: f = "%s and hold %s"; one = g; two = d; break;      // hold ~DODGE~ while guarding
        case 24: f = "%s, then %s"; one = d; two = s; break;                       // ~HEAVY_ATTACK~ while dodging
        case 29: f = "In the air: hold %s"; one = s; break;
        case 35: f = "%s, then %s"; one = q; two = k.of[kKaArt1]; break;
        case 36: f = "%s, then %s"; one = q; two = k.of[kKaArt2]; break;
        case 40: f = "%s"; one = k.of[kKaArt1]; break;
        case 49: f = "%s"; one = k.of[kKaArt2]; break;
        case 53: f = "In the air: %s"; one = k.of[kKaArt1]; break;
        case 54: f = "In the air: %s"; one = k.of[kKaArt2]; break;
        case 60: f = "%s after an attack"; one = k.of[kKaStance]; break;
        default: break;
    }
    out[0] = 0;
    if (!f || (one && !one[0]) || (two && !two[0])) return false;
    int n = one ? snprintf(out, (size_t)cap, f, one, two ? two : "") : snprintf(out, (size_t)cap, "%s", f);
    static const char* const st[3] = {"High", "Mid", "Low"}; int on = 0; for (int i = 0; i < 3; ++i) on += a.page[i] != 0;
    if (!put || !on || on == 3 || a.page[3]) return n < cap;
    for (int i = 0, m = 0; i < 3; ++i) if (a.page[i] && n < cap) n += snprintf(out + n, (size_t)(cap - n), "%s%s", m++ ? " or " : " (", st[i]);
    if (n < cap) n += snprintf(out + n, (size_t)(cap - n), " Stance)");
    if (n >= cap) out[0] = 0;
    return out[0] != 0;
}

// ---- all arts of the mode at once: what the game thread hands to the run loop ----
constexpr int kArtsAll = kWeapons * kArtsEach;
struct Combos { char t[kArtsAll][96] = {}; uint16_t over[kArtsAll] = {}; Keys key; };  // key: the buttons themselves, for every other art
inline int ArtNo(uint16_t skill) { for (int i = 0; skill && i < kArtsAll; ++i) if (ArtAt(i / kArtsEach, i % kArtsEach).skill == skill) return i; return -1; }
inline const char* ComboOf(const Combos& c, uint16_t skill) { const int i = ArtNo(skill); return i < 0 ? "" : c.t[i]; }
inline const char* OverOf(const Combos& c, uint16_t skill) {  // the art of the mode that loses its button to this one, "" = none
    const int i = ArtNo(skill), o = i < 0 ? -1 : ArtNo(c.over[i]);
    return o < 0 ? "" : ArtAt(o / kArtsEach, o % kArtsEach).name;
}
inline void CombosFill(const ArtSpot spot[kArtsAll], const Keys& k, Combos* c) { c->key = k; for (int i = 0; i < kArtsAll; ++i) { ComboText(spot[i], k, c->t[i], sizeof c->t[i]); c->over[i] = spot[i].over; } }
// how any Martial Art of the list is done, by the command and the stances it has in rl_arts_gen.h. "" = a button of it is not known
inline void MoveKeys(const Combos& c, const FullArt& a, char* out, int cap) {
    ArtSpot s; s.button = a.command; for (int p = 0; p < 4; ++p) s.page[p] = (uint8_t)(a.pages >> p & 1);
    if (!ComboText(s, c.key, out, cap)) out[0] = 0;
}

}  // namespace rl
