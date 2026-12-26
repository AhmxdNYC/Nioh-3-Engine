// player_style_calc.h - the player's style (Samurai / Ninja) and ninjutsu uses: what the game's own script functions say about where things are. Each function
// is found by its NAME in the game's table of script functions (player_style.h), then the one place in it that matters by the bytes below; every ?? is a field
// offset or a call, read out of the match. No game address. Pure: mod/common/tests/player_style_test.cpp, on the dumps player_style_patterns_test.py.
#ifndef N3_PLAYER_STYLE_CALC_H
#define N3_PLAYER_STYLE_CALC_H
#include <stdint.h>
#include <string.h>
enum { N3PS_IS = 0, N3PS_REQUEST = 1, N3PS_SEAL = 2, N3PS_NINJUTSU = 3, N3PS_N = 4 };
typedef struct { const char* name; const char* pat; } N3ScriptFn;
static const N3ScriptFn kN3PsFn[N3PS_N] = {
    {"Player::IsStyleSamurai", "48 8B 80 ?? ?? ?? ?? 41 0F B6 C8 44 39 40 ??"},
    {"Player::RequestStyleChange", "48 8B 88 ?? ?? ?? ?? 48 85 C9 74 ?? 48 83 79 ?? 00 74 ?? B2 01 E8 ?? ?? ?? ?? BA ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B 8B ?? ?? ?? ?? 33 D2 E8 ?? ?? ?? ??"},
    {"Player::SetSealStyleChange", "48 8B 88 ?? ?? ?? ?? 48 85 C9 74 ?? 48 8B 49 ?? 48 85 C9 74 ?? 44 88 81 ?? ?? ?? ??"},
    {"Player::FullNinjutsuGauge", "4C 8D 88 ?? ?? ?? ?? 41 8A D0 49 8B C9 E8 ?? ?? ?? ?? 41 FF C0 8B 48 ?? 89 48 ?? 41 83 F8 ??"},
};
#define N3PS_LOOK 0xE0  // the place is this near the function's start
static inline int N3PsNib(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static inline int N3PsMatch(const uint8_t* p, const uint8_t* end, const char* pat) {
    for (; *pat; pat += pat[2] ? 3 : 2, ++p) {
        if (p >= end) return 0;
        if (pat[0] != '?' && *p != (uint8_t)(N3PsNib(pat[0]) << 4 | N3PsNib(pat[1]))) return 0;
    }
    return 1;
}
// the place inside a function of the table, 0 = not this one (a name can be in more than one table), or more than one place
static inline const uint8_t* N3PsPlace(const uint8_t* fn, int size, const char* pat) {
    const uint8_t* at = 0;
    for (int i = 0; i < size; ++i) if (N3PsMatch(fn + i, fn + size, pat)) { if (at) return 0; at = fn + i; }
    return at;
}
typedef struct {
    uint32_t status, style;               // [character + status], dword [+ style]: 0 = Samurai, 1 = Ninja
    uint32_t comp, ctrl, seal;            // [[character + comp] + ctrl], byte [+ seal]: the player cannot change style
    const uint8_t *allow, *act; uint32_t change;  // allow(comp, 1); act(character, change); allow(comp, 0): what the request does
    uint32_t nin, ninMax, ninCur; int ninN; const uint8_t* ninAt;  // ninAt(status + nin, k) -> a slot: uses left = most uses
} N3PsOffs;
static inline uint32_t N3PsU32(const uint8_t* m, int i) { uint32_t v; memcpy(&v, m + i, 4); return v; }
static inline const uint8_t* N3PsCall(const uint8_t* m, int rel) { return m + rel + 4 + (int32_t)N3PsU32(m, rel); }
// m = the four places (0 = not found). Returns: bit 0 = the style can be read, changed and locked, bit 1 = the ninjutsu can be filled.
static inline int N3PsDecode(const uint8_t* const m[N3PS_N], N3PsOffs* o) {
    int can = 0;
    memset(o, 0, sizeof *o);
    if (!m[N3PS_IS]) return 0;
    o->status = N3PsU32(m[N3PS_IS], 3); o->style = m[N3PS_IS][14];
    if (o->status >= 0x4000 || o->status & 7 || o->style & 3) return 0;
    if (m[N3PS_REQUEST] && m[N3PS_SEAL]) {
        const uint8_t *r = m[N3PS_REQUEST], *s = m[N3PS_SEAL];
        o->comp = N3PsU32(r, 3); o->ctrl = r[15]; o->change = N3PsU32(r, 27); o->seal = N3PsU32(s, 24);
        o->allow = N3PsCall(r, 22); o->act = N3PsCall(r, 35);
        if (N3PsU32(r, 42) == o->comp && N3PsU32(s, 3) == o->comp && s[15] == o->ctrl && N3PsCall(r, 49) == o->allow && o->allow != o->act &&
            o->comp < 0x4000 && !(o->comp & 7) && !(o->ctrl & 7) && o->seal < 0x4000 && o->change < 0x1000) can |= 1;
    }
    if (m[N3PS_NINJUTSU]) {
        const uint8_t* n = m[N3PS_NINJUTSU];
        o->nin = N3PsU32(n, 3); o->ninAt = N3PsCall(n, 14); o->ninMax = n[23]; o->ninCur = n[26]; o->ninN = n[30];
        if (o->nin < 0x8000 && !(o->nin & 7) && !((o->ninMax | o->ninCur) & 3) && o->ninMax != o->ninCur && o->ninMax < 0x80 && o->ninCur < 0x80 && o->ninN >= 1 && o->ninN <= 16) can |= 2;
    }
    return can;
}
#endif
