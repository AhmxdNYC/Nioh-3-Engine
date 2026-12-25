// weapon_hand_calc.h - the byte patterns behind "which weapon is in hand" and "which stance", and the offsets read out of their matches. Pure, no game access.
// Combo Trials and Boss Rush each use it (one copy per DLL). The reads: weapon_hand.h. Tests: mod/combotrials/tests/ct_calc_test.cpp, ct_patterns_test.py (the dumps).
#ifndef N3_WEAPON_HAND_CALC_H
#define N3_WEAPON_HAND_CALC_H
#include <stdint.h>
#include <string.h>
// "Take this stance": a write of the number to two places.
static const char kCtStancePat[] = "48 8B 41 08 89 90 ?? ?? 00 00 48 8B 01 4C 8B 80 ?? ?? 00 00 4D 85 C0 74 11 41 83 78 ?? 00 75 0A 48 8B 41 08 89 90 ?? ?? 00 00 C3";
#define CT_STANCE_NINJA 8   // the live number in the Ninja style; 0..2 = the three stances (which is which: CtVotes)
static inline uint32_t CtAt(const uint8_t* m, int i) { uint32_t v; memcpy(&v, m + i, 4); return v; }
// The match -> where the live stance is in the character's controller. 0 = no struct has that.
static inline uint32_t CtStanceOff(const uint8_t* m) {
    const uint32_t last = CtAt(m, 6), live = CtAt(m, 38);
    return live != last && live < 0x4000 && last < 0x4000 && !(live & 3) ? live : 0;
}
// ---- the weapon in hand ----
#define CT_HAND_SET 15   // the set of the first weapon of the first style; + 1 = the other style, + 2 = the second weapon (the game's own numbers, in kCtHandPat's code)
static const char kCtHandPat[] = "83 F8 0F 75 ?? 49 8B 8A ?? ?? 00 00 48 85 C9 74 ?? 48 63 81 ?? ?? 00 00 48 69 D0 ?? ?? 00 00 44 38 8C 0A ?? ?? 00 00 41 0F 94 C1 49 8B CA E8";
static const char kCtSetPat[] = "4C 8B 14 D8 4D 85 D2 74 ?? 45 8B 8A ?? ?? 00 00 45 33 C0 45 85 C9 74 ?? 4D 8B 92 ?? ?? 00 00 0F 1F 00 4B 8B 14 C2 48 85 D2 74 ?? 80 7A ?? 00";
static const char kCtSetsPat[] = "48 8D 8E ?? ?? 00 00 8B D0 44 8D 4B FF 4C 8D 44 24 24 E8";
typedef struct { uint32_t status, style, stride, second, now, count, list, valid, sets; } CtHandOffs;
// h = kCtHandPat's match, st = the function it calls ("mov rax,[character + status]; ..; mov eax,[rax + style]"). 1 = good.
static inline int CtHandOffsOf(const uint8_t* h, const uint8_t* st, const uint8_t* set, const uint8_t* sets, CtHandOffs* o) {
    memset(o, 0, sizeof *o);
    if (!h || !st || !set || !sets || memcmp(st, "\x48\x8B\x81", 3) || memcmp(st + 7, "\x48\x85\xC0\x74", 4) || memcmp(st + 12, "\x8B\x40", 2)) return 0;
    o->status = CtAt(h, 8); o->style = CtAt(h, 20); o->stride = CtAt(h, 27); o->second = CtAt(h, 35); o->now = st[14];
    o->count = CtAt(set, 12); o->list = CtAt(set, 27); o->valid = set[45]; o->sets = CtAt(sets, 3);
    return o->status == CtAt(st, 3) && o->status < 0x4000 && o->style < 0x8000 && o->stride < 0x8000 && o->second < 0x8000 && o->count < 0x4000 && o->list < 0x4000 && o->sets < 0x4000;
}
#endif
