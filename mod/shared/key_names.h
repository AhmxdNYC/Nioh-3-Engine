// key_names.h - keyboard key names in ini files -> Windows virtual-key codes. The same names the mod menu's Hotkeys page understands
// (menu/hotkeys.h ParseVkString), so a key that page shows is a key the mod reads. Upper / lower case and outer spaces do not matter.
// Header only, C++; no Windows calls, no other mod's files. Tests: mod/Nioh3BossRematch/tests/hotkey_test.cpp.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace n3key {

enum { kOff = 0, kUnknown = -1 };
struct Name { const char* name; int vk; };  // lower case; the first name of a key is the one Label() shows
inline const Name* Names(int* n) {
    static const Name k[] = {
        {"insert", 0x2D}, {"ins", 0x2D}, {"delete", 0x2E}, {"del", 0x2E}, {"home", 0x24}, {"end", 0x23},
        {"pageup", 0x21}, {"page up", 0x21}, {"pgup", 0x21}, {"prior", 0x21},
        {"pagedown", 0x22}, {"page down", 0x22}, {"pgdn", 0x22}, {"next", 0x22},
        {"pause", 0x13}, {"break", 0x13}, {"scrolllock", 0x91}, {"scroll lock", 0x91}, {"scroll", 0x91}, {"scrlk", 0x91},
        {"printscreen", 0x2C}, {"prtsc", 0x2C}, {"snapshot", 0x2C}, {"escape", 0x1B}, {"esc", 0x1B}, {"tab", 0x09},
        {"space", 0x20}, {"spacebar", 0x20}, {"backspace", 0x08}, {"back", 0x08}, {"enter", 0x0D}, {"return", 0x0D},
        {"tilde", 0xC0}, {"grave", 0xC0}, {"`", 0xC0}, {"~", 0xC0},
        {"lalt", 0xA4}, {"leftalt", 0xA4}, {"lmenu", 0xA4}, {"ralt", 0xA5}, {"rightalt", 0xA5}, {"rmenu", 0xA5},
        {"lctrl", 0xA2}, {"leftctrl", 0xA2}, {"lcontrol", 0xA2}, {"rctrl", 0xA3}, {"rightctrl", 0xA3}, {"rcontrol", 0xA3},
        {"lshift", 0xA0}, {"leftshift", 0xA0}, {"rshift", 0xA1}, {"rightshift", 0xA1},
        {"mouse4", 0x05}, {"m4", 0x05}, {"xbutton1", 0x05}, {"mb4", 0x05}, {"mouse5", 0x06}, {"m5", 0x06}, {"xbutton2", 0x06}, {"mb5", 0x06}};
    *n = (int)(sizeof k / sizeof k[0]);
    return k;
}

// "None" / "Off" / "0" / empty ... = kOff; a key name, a letter, F1..F24, Num 0..9, or a code (0x2D, 45) = its code; else kUnknown.
inline int FromName(const char* raw) {
    char l[24] = {};
    size_t n = 0;
    if (!raw) return kOff;
    while (*raw && (unsigned char)*raw <= ' ') ++raw;
    for (; raw[n]; ++n) {
        if (n + 1 >= sizeof l) return kUnknown;
        l[n] = raw[n] >= 'A' && raw[n] <= 'Z' ? (char)(raw[n] + 32) : raw[n];
    }
    while (n && (unsigned char)l[n - 1] <= ' ') l[--n] = 0;
    if (!n) return kOff;
    for (const char* off : {"0", "none", "off", "false", "disabled", "unbound"})
        if (!strcmp(l, off)) return kOff;
    auto number = [](const char* s, int base, int lo, int hi) {
        char* end = nullptr;
        const long v = strtol(s, &end, base);
        return *s >= '0' && end != s && !*end && v >= lo && v <= hi ? (int)v : (int)kUnknown;
    };
    if (l[0] == '0' && l[1] == 'x') return l[2] ? number(l, 16, 1, 255) : (int)kUnknown;
    if (l[0] >= '0' && l[0] <= '9') return number(l, 10, 1, 255);
    if (n == 1 && l[0] >= 'a' && l[0] <= 'z') return l[0] - 32;
    if (l[0] == 'f' && l[1] >= '1' && l[1] <= '9') {
        const int f = number(l + 1, 10, 1, 24);
        return f < 0 ? (int)kUnknown : 0x6F + f;
    }
    if (!strncmp(l, "num", 3)) {
        const char* d = l + (!strncmp(l, "numpad", 6) ? 6 : 3);
        if (*d == ' ') ++d;
        const int v = d[0] && !d[1] ? number(d, 10, 0, 9) : (int)kUnknown;
        return v < 0 ? (int)kUnknown : 0x60 + v;
    }
    int cnt = 0;
    const Name* k = Names(&cnt);
    for (int i = 0; i < cnt; ++i)
        if (!strcmp(l, k[i].name)) return k[i].vk;
    return kUnknown;
}

// Text for a code ("F7", "Insert", "None"). FromName(Label(vk)) == vk for every code 0..255.
inline const char* Label(int vk, char* out, size_t cap) {
    if (vk <= 0) { snprintf(out, cap, "None"); return out; }
    if (vk >= 0x70 && vk <= 0x87) { snprintf(out, cap, "F%d", vk - 0x6F); return out; }
    if (vk >= 'A' && vk <= 'Z') { snprintf(out, cap, "%c", vk); return out; }
    if (vk >= 0x60 && vk <= 0x69) { snprintf(out, cap, "Num %d", vk - 0x60); return out; }
    int cnt = 0;
    const Name* k = Names(&cnt);
    for (int i = 0; i < cnt; ++i)
        if (k[i].vk == vk) {
            snprintf(out, cap, "%s", k[i].name);
            if (out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 32);
            return out;
        }
    snprintf(out, cap, "0x%02X", vk);
    return out;
}

}  // namespace n3key
