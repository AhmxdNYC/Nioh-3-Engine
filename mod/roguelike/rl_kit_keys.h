// rl_kit_keys.h - Roguelike kit: which buttons the player has for what now, from the game's own settings, and whether the game shows a controller or a keyboard now.
// Found by bytes: the game's little function that asks "is anything bound to this" for the device in use (kKeyAsk) has the settings and the two readers in it, the
// function that picks the button pictures (kKeyShow) says which device is shown. No game address, no version; a place that is not there once = no buttons, no combos.
// Included by rl_kit_game.h. Reads only.
#pragma once
#include "rl_kit_calc.h"
#include "rl_combo_calc.h"

namespace rl {
namespace kit {

static const char kKeyAsk[] = "48 8B 05 ?? ?? ?? ?? 8B 88 ?? ?? ?? ?? 85 C9 74 ?? 83 E9 01 74 ?? 83 E9 01 74 ?? 83 F9 01 75 ?? 48 8B 0D ?? ?? ?? ?? 4C 8D 4D 18 41 83 CB FF 4C 8D 45 10 44 89 5D 10 44 89 5D 18 41 8D 53 ?? E8 ?? ?? ?? ??";
static const char kKeyPad[] = "48 8B 0D ?? ?? ?? ?? 4C 8D 4D 18 41 83 CB FF 4C 8D 45 10 44 89 5D 10 44 89 5D 18 41 8D 53 ?? E8 ?? ?? ?? ??";
static const char kKeyShow[] = "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 41 B9 03 00 00 00 48 8B 15 ?? ?? ?? ?? 8B 88 ?? ?? ?? ?? 45 8D 41 FF 8A 82";
static const char kKeyRead[] = "4C 8B D1 81 FA 80 00 00 00 0F 83 ?? ?? ?? ?? 48 63 C2 48 8D 0C C0 41 8B 84 8A ?? ?? ?? ?? 41 89 00 41 8B 84 8A ?? ?? ?? ?? 41 89 01 B0 01 C3";
constexpr uint32_t kKeyStep = 36;  // lea rcx, [rax + rax * 8] and * 4, both in kKeyRead
// the game's names of the actions, in the order of KeyAct: +0x58 of its action table (Strong Attack, Quick Attack, Dodge, Guard, the two "Combination Input Martial Art", Restore Stance)
static const uint32_t kKeyId[kKeyActs] = {0x0F, 0x5B, 0x3B, 0x4E, 0x5E, 0x73, 0x72};
struct KeyOffs { const uint8_t *settings, *show; uint32_t pad, kb; const uint32_t* scans; int nScan; };  // pad, kb: first button of action 0; scans: pairs of the game's number and DirectInput's

inline bool KeyFind(const Image& im, KeyOffs* o) {
    std::memset(o, 0, sizeof *o);
    Span sp[32]; const int ns = Spans(im, sp, 32); const uint8_t *ask = nullptr, *show = nullptr; int na = 0, nw = 0;
    const uint8_t* const lo = im.at + 0x1000; const uint8_t* const hi = im.at + im.size - 0x1000;
    for (int s = 0; s < ns; ++s) {
        if (!sp[s].code) continue;
        const uint8_t *a = im.at + sp[s].lo, *e = im.at + sp[s].hi;
        while (a < e && (a = (const uint8_t*)std::memchr(a, 0x48, (size_t)(e - a))) != nullptr) {
            if (e - a > 4 && a[1] == 0x8B && a[2] == 0x05 && N3PsMatch(a, e, kKeyAsk)) { ask = a; ++na; }
            if (e - a > 4 && a[1] == 0x83 && a[2] == 0xEC && a[3] == 0x28 && N3PsMatch(a, e, kKeyShow)) { show = a; ++nw; }
            ++a;
        }
    }
    if (na != 1 || nw != 1) return false;
    const uint8_t* pad = ask + 22 + (int8_t)ask[21]; const uint8_t* const set = N3PsCall(ask, 35);
    if (pad < lo || pad >= hi || !N3PsMatch(pad, hi, kKeyPad) || N3PsCall(pad, 3) != set || N3PsCall(show, 20) != set || set < lo || set >= hi) return false;
    const uint8_t *kr = N3PsCall(ask, 64), *pr = N3PsCall(pad, 32);
    if (kr < lo || kr >= hi || pr < lo || pr >= hi || !N3PsMatch(kr, hi, kKeyRead) || !N3PsMatch(pr, hi, kKeyRead)) return false;
    o->pad = N3PsU32(pr, 26); o->kb = N3PsU32(kr, 26);
    if (o->pad == o->kb || o->pad > 0x40000 || o->kb > 0x40000 || (o->pad & 3) || (o->kb & 3) || N3PsU32(pr, 37) != o->pad + 4 || N3PsU32(kr, 37) != o->kb + 4) return false;
    static const uint32_t er[4] = {0x99, 0x12, 0x69, 0x13}; int n = 0;  // E and R, next to each other in the game's list
    for (int s = 0; s < ns; ++s) {
        if (sp[s].code) continue;
        for (uint32_t a = (sp[s].lo + 3) & ~3u; a + 16 <= sp[s].hi; a += 4) if (im.at[a] == 0x99 && !std::memcmp(im.at + a, er, 16)) { o->scans = (const uint32_t*)(im.at + a); ++n; }
    }
    if (n != 1) return false;
    const auto good = [](const uint32_t* p) { return p[0] && p[0] < 0x400 && p[1] && p[1] < 0x100; };
    while (good(o->scans - 2) && o->nScan < 64) { o->scans -= 2; ++o->nScan; }
    for (o->nScan = 0; o->nScan < 160 && good(o->scans + 2 * o->nScan);) ++o->nScan;
    o->settings = set; o->show = show;
    return true;
}
// what stands on a key that writes a character, on this player's keyboard
typedef int (*KeyCharFn)(uint32_t scan);
inline void KeyName(const KeyOffs& o, int show, uint32_t code, KeyCharFn chr, char out[24]) {
    out[0] = 0;
    if (show != kKsKeyboard) { snprintf(out, 24, "%s", PadName(code, show)); return; }
    snprintf(out, 24, "%s", MouseName(code));
    for (int i = 0; !out[0] && i < o.nScan; ++i) {
        if (o.scans[2 * i] != code) continue;
        const uint32_t s = o.scans[2 * i + 1]; snprintf(out, 24, "%s", ScanName(s));
        const int c = out[0] ? 0 : chr(s);
        if (c > 32 && c < 127) snprintf(out, 24, "%c", c);
    }
}
inline void KeysRead(const KeyOffs& o, uint64_t settings, int show, KeyCharFn chr, Keys* k) {
    *k = Keys{};
    if (show < kKsPlayStation || show > kKsNintendo) return;
    for (int i = 0; i < kKeyActs; ++i) {
        const volatile uint32_t* p = (const volatile uint32_t*)(settings + (show == kKsKeyboard ? o.kb : o.pad) + (uint64_t)kKeyId[i] * kKeyStep);
        const uint32_t shift = p[0], key = p[1]; char a[24] = "", b[24];
        if (shift != kNoKey) KeyName(o, show, shift, chr, a);
        KeyName(o, show, key, chr, b);
        PairName(a, shift != kNoKey, b, k->of[i]);
    }
}

}  // namespace kit
}  // namespace rl
