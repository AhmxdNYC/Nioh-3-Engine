// input_calc.h - the rules of the Input tool (input.cpp): when a pad reading is shared, what a shortcut's text means, what counts as a
// press. No Windows calls; tests/input_calc_test.cpp runs it anywhere (gcc, zig).
#pragma once
#include <atomic>
#include <stdint.h>
#include <string>
#include "../../shared/key_names.h"

namespace n3input {

// ---- pads ----
constexpr uint64_t kShareUs = 4000;   // one reading serves every caller this long: less than a frame, more than one frame's mods need
constexpr uint64_t kBusyUs = 20000;   // while another thread reads, a reading this old is still handed out instead of waiting
// 1 = hand out the reading that is there. busy: another thread is reading right now
inline bool UseLast(bool now, bool have, uint64_t ageUs, bool busy) { return !now && have && ageUs < (busy ? kBusyUs : kShareUs); }

// ---- shortcuts ----
struct KeyCombo {
    int vk = 0;  // 0 = off
    bool ctrl = false, shift = false, alt = false;
    bool operator==(const KeyCombo& o) const { return vk == o.vk && ctrl == o.ctrl && shift == o.shift && alt == o.alt; }
};
// "F7", "120", "Ctrl+F10", "" / "0" / "None" = off (the texts the menu's Hotkeys page understands). false = no such key: off
inline bool ParseKeyCombo(const std::string& raw, bool needShift, KeyCombo& out) {
    out = KeyCombo{};
    KeyCombo c;
    c.shift = needShift;
    size_t at = 0;
    for (;;) {
        const size_t plus = raw.find('+', at);
        const std::string part = raw.substr(at, plus == std::string::npos ? plus : plus - at);
        std::string low;
        for (char ch : part) if (ch != ' ' && ch != '\t') low += ch >= 'A' && ch <= 'Z' ? (char)(ch + 32) : ch;
        if (low == "ctrl" || low == "control") c.ctrl = true;
        else if (low == "shift") c.shift = true;
        else if (low == "alt") c.alt = true;
        else {
            c.vk = n3key::FromName(part.c_str());
            if (c.vk == n3key::kUnknown) return false;
        }
        if (plus == std::string::npos) break;
        at = plus + 1;
    }
    if (c.vk) out = c;
    return true;
}
// When= / Shift= of a [Hotkey]: the setting counts as on unless it is 0 (absent = on), as on the Hotkeys page
inline bool SettingOn(const std::string& v) { return v != "0"; }

// One key of the keyboard, for every shortcut that uses it. Windows answers two things: "down now" and "was pressed since anybody last
// asked". The second one is the tap that began and ended between two looks (a slow frame, a macro); whoever asks first gets it, so it is
// counted here, once for all shortcuts on this key.
constexpr uint64_t kFreshMs = 1000;  // an older look says nothing about the moment before this one: "was pressed" may be minutes old
constexpr uint64_t kModMs = 100;     // Ctrl / Shift / Alt belong to a tap this long after they were let go
struct Key {
    bool known = false, down = false;
    uint64_t at = 0, downAt = 0;
    uint32_t presses = 0;
};
inline void Look(Key& k, uint64_t now, bool down, bool since) {
    if (k.known && now - k.at < kFreshMs && !k.down && (down || since)) ++k.presses;
    k.known = true;
    k.down = down;
    k.at = now;
    if (down) k.downAt = now;
}
inline bool Lately(const Key& k, uint64_t now) { return k.down || (k.downAt && now - k.downAt <= kModMs); }

struct Press { bool was = false, seen = false; uint32_t count = 0, keyPresses = 0; uint64_t at = 0; };
// One look at a shortcut. front: the game is in front (else the key was not looked at). down: the key and its Ctrl / Shift / Alt are held.
// lately: those were held a moment ago (for a tap that is over). keyPresses: Key::presses, so a press only another shortcut saw counts too.
// A mod that did not ask for a while (kFreshMs) starts afresh, as with the first look
inline void Step(Press& p, uint64_t now, bool front, bool down, bool lately = false, uint32_t keyPresses = 0) {
    if (now - p.at >= kFreshMs) p.seen = false;
    p.at = now;
    if (!front) { p.seen = false; return; }
    if (p.seen && ((down && !p.was) || (lately && keyPresses != p.keyPresses))) ++p.count;
    p.was = down;
    p.keyPresses = keyPresses;
    p.seen = true;
}
// One key press works both shortcuts (F2 and Shift+F2 too: Shift+F2 is also F2)
inline bool Together(const KeyCombo& a, const KeyCombo& b) {
    const auto in = [](const KeyCombo& x, const KeyCombo& y) { return (!x.ctrl || y.ctrl) && (!x.shift || y.shift) && (!x.alt || y.alt); };
    return a.vk && a.vk == b.vk && (in(a, b) || in(b, a));
}

// ---- a key that one of our Shift shortcuts takes, kept from the game ----
// The game reads the whole keyboard at once (DirectInput, 256 scan codes); the menu's hook there asks which keys to take out. Shift+1 for
// a mod is then not also the game's 1. Decided once, when the key goes down: Shift is held and a mod looks at that shortcut at this time.
// It stays hidden until it is let go, also when Shift goes first (a late 1 would be a press). A key that the game already has stays.
// Never without Shift, and never for a shortcut nobody asks for: outside Practice Shift+1 is the game's.
constexpr int kTakes = 64;
struct Takes { std::atomic<uint64_t> v[kTakes] = {}; };  // one per shortcut: last look (ms) << 16 | what is needed << 8 | scan code; 0 = none
inline uint64_t Take(const KeyCombo& c, int dik, uint64_t now) {
    return c.vk && c.shift && dik > 0 && dik < 256 ? now << 16 | (uint64_t)((c.ctrl ? 1 : 0) | (c.alt ? 2 : 0)) << 8 | (uint64_t)dik : 0;
}
struct Hidden { bool was[256] = {}, hid[256] = {}; };
inline bool TakenNow(const Takes& t, int dik, bool ctrl, bool alt, uint64_t now) {
    for (const auto& a : t.v) {
        const uint64_t v = a.load(std::memory_order_acquire);
        if (v && (int)(v & 255) == dik && now < (v >> 16) + kFreshMs && (!(v & 0x100) || ctrl) && (!(v & 0x200) || alt)) return true;
    }
    return false;
}
// keys: 256 bytes, 0x80 = down. Takes the hidden ones out; the answer is how many were newly hidden.
inline int HideTaken(const Takes& t, Hidden& h, uint8_t* keys, uint64_t now) {
    const bool shift = ((keys[0x2A] | keys[0x36]) & 0x80) != 0, ctrl = ((keys[0x1D] | keys[0x9D]) & 0x80) != 0, alt = ((keys[0x38] | keys[0xB8]) & 0x80) != 0;
    int n = 0;
    for (int i = 0; i < 256; ++i) {
        if (!(keys[i] & 0x80)) { h.was[i] = h.hid[i] = false; continue; }
        if (!h.was[i] && shift && TakenNow(t, i, ctrl, alt, now)) { h.hid[i] = true; ++n; }
        h.was[i] = true;
        if (h.hid[i]) keys[i] = 0;
    }
    return n;
}
}  // namespace n3input
