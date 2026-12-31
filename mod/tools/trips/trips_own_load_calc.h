// trips_own_load_calc.h - the way out of a run without the title screen: where the game keeps what is needed for it, read out of its code. Pure C, nothing
// runs, no address, no version: the same questions for every build, and whatever has another shape is "not there" (then the run ends over the title).
//   title    void(void): the last step of "go to the title". It makes the title's mode and asks for "drop every mode, then this one".
//   alloc    the game's allocator, for a mode of our own (the game frees it).      request  void(entry*): the queue of mode changes
//   ingame   void(void): replaces the mode on top by "in the game", as the title does after Continue; the world starts from the save in memory
//   save     void(mgr, type, reason, flag): the save manager's request; *mgr + 0x10 is 0 while one runs, 1 = it went well
//   load     the type the title uses for "load the character's save". The numbers differ from version to version, and a wrong one would be the autosave's:
//            it is read from the title's own steps, and it must not be the type the autosave uses.
// The three modes are told apart by the names the game itself gives them. Test: tests/trips_own_load_test.c, on every dump.
#pragma once
#include "../../common/player_refill_calc.h"  // N3PsMatch, N3PsCall, N3PsU32, N3RfIn
typedef struct { const uint8_t *title, *alloc, *request, *ingame, *save, *mgr; uint32_t load, autosave; } OlCalls;
static const char kOlTitle[] = "48 83 EC 78 C7 44 24 30 04 00 00 00 E8 ?? ?? ?? ?? 4C 8D 44 24 20 BA ?? ?? ?? ?? 48 8B 08 C7 44 24 20 35 00 00 00 4C 8B 49 28 33 C9 48 89 4C 24 28 48 8B C8 41 FF D1 48 8B C8 "
                               "E8 ?? ?? ?? ?? BA 07 00 00 00 48 89 44 24 38 48 8D 4C 24 40 E8 ?? ?? ?? ?? 48 8D 4C 24 30 E8 ?? ?? ?? ?? 48 83 C4 78 C3";
enum { OL_TITLE_ALLOC = 13, OL_TITLE_MAKE = 59, OL_TITLE_REQ = 89, OL_HEAD = 12 };
static const char kOlIngame[] = "33 DB C7 45 17 02 00 00 00 89 5D E7 E8 ?? ?? ?? ?? 4C 8D 45 D7 8D 53 20 48 8B 08 C7 45 D7 35 00 00 00 48 89 5D DF 4C 8B 49 28 48 8B C8 41 FF D1 0F 10 45 E7 48 8D 0D ?? ?? ?? ?? "
                                "0F 10 4D F7 48 89 48 08 48 8D 0D ?? ?? ?? ?? 48 89 08 48 8D 4D 17 48 89 58 10 48 89 58 18 0F 29 45 27 0F 10 45 07 48 89 45 1F 0F 29 4D 37 0F 29 45 47 E8 ?? ?? ?? ?? 48 8B 9C 24 B0 00 00 00 "
                                "48 81 C4 A0 00 00 00 5D C3";
enum { OL_IN_ALLOC = 13, OL_IN_NAME = 55, OL_IN_REQ = 110 };
static const char kOlIngameHead[] = "48 89 5C 24 08 55 48 8D 6C 24 A9 48 81 EC A0 00 00 00";  // directly before it, with one or two calls between
static const char kOlAuto[] = "48 8B 0D ?? ?? ?? ?? BA ?? 00 00 00 41 B1 01 44 8D 42 ?? E8 ?? ?? ?? ??";  // inside the autosave: manager, type, reason, the request
static const char kOlStep[] = "C7 ?? 14 09 00 00 00";  // the title's next step once the character's load was asked for, directly behind the request
static const char kOlScanned[] = "BE 01 00 00 00 39 71 10";  // before it: the search for saves went well (and si is 1)
enum { OL_REASON = 0x31, OL_BACK = 40 };

// the name of a mode: the object's class pointer leads to {the text, ...}. base: where the image lay when its pointers were written
static inline int OlNamed(const uint8_t* cls, const char* mode, const uint8_t* img, const uint8_t* hi, uint64_t base) {
    uint64_t at; char want[64]; const size_t n = strlen(mode) + 1;
    if (!N3RfIn(cls, img, hi - 8) || n + 1 > sizeof want) return 0;
    memcpy(&at, cls, 8); if (at < base || at - base >= (uint64_t)(hi - img) - 160) return 0;
    memcpy(want, mode, n - 1); want[n - 1] = '>'; want[n] = 0;  // "...core_typeid_<class Game::Mode::X>::name(...)"
    const char* const t = (const char*)(img + (at - base)); size_t len = 0;
    while (len < 159 && t[len]) ++len;
    for (size_t i = 0; i + n <= len; ++i) if (!memcmp(t + i, want, n)) return 1;
    return 0;
}
// the one place of a pattern in [lo, hi). 0 = none or more than one. key: 4 bytes in it that are rare, at the offset `off`
static inline const uint8_t* OlOnly(const uint8_t* lo, const uint8_t* hi, const char* pat, const char* key, int off) {
    const uint8_t* hit = 0; uint32_t k; memcpy(&k, key, 4);
    for (const uint8_t* p = lo + off; p + 200 < hi; ++p) {
        uint32_t v; memcpy(&v, p, 4);
        if (v != k || !N3PsMatch(p - off, hi, pat)) continue;
        if (hit) return 0;
        hit = p - off;
    }
    return hit;
}
static inline uint32_t OlType(const uint8_t* call) {  // the type in front of the title's request. 0 = another shape
    const uint8_t* const from = call - OL_BACK; int one = 0; uint32_t t = 0, r = 0;
    for (int i = 0; i + 8 <= OL_BACK; ++i) if (N3PsMatch(from + i, call, kOlScanned)) one = i + 8;
    if (!one) return 0;
    for (int i = one; i + 3 <= OL_BACK; ++i) {
        const uint8_t* const p = from + i;
        if (i + 5 <= OL_BACK && p[0] == 0xBA && !p[2] && !p[3] && !p[4]) { if (t) return 0; t = p[1]; i += 4; }      // mov edx, type
        else if (p[0] == 0x8D && p[1] == 0x56) { if (t) return 0; t = 1u + p[2]; i += 2; }                             // lea edx, [rsi + n]
        else if (i + 4 <= OL_BACK && p[0] == 0x44 && p[1] == 0x8D && (p[2] == 0x42 || p[2] == 0x46)) { r = (p[2] == 0x46 ? 1u : t) + p[3]; i += 3; }  // lea r8d, [rdx / rsi + n]
    }
    return t && t < 16 && r == OL_REASON ? t : 0;
}
// 0 = everything is there, else what is missing. [lo, hi): the game's code; autosave: its autosave function
static inline const char* OlFind(const uint8_t* img, const uint8_t* end, const uint8_t* lo, const uint8_t* hi, uint64_t base, const uint8_t* autosave, OlCalls* o) {
    memset(o, 0, sizeof *o);
    const uint8_t* const t = OlOnly(lo, hi, kOlTitle, "\x30\x04\x00\x00", 7);
    if (!t) return "the way to the title";
    const uint8_t *const make = N3PsCall(t, OL_TITLE_MAKE); int title = 0;
    if (!N3RfIn(make, lo, hi - 64)) return "the title's mode";
    for (int i = 0; i < 0x20; ++i) if (make[i] == 0x48 && make[i + 1] == 0x8D && make[i + 2] == 0x05) title |= OlNamed(N3PsCall(make + i, 3), "Game::Mode::TitleMode", img, end, base);
    if (!title) return "the title's mode";
    const uint8_t* const in = OlOnly(lo, hi, kOlIngame, "\x17\x02\x00\x00", 4);
    if (!in) return "the way into the game";
    const int head = N3PsMatch(in - 27, in, kOlIngameHead) ? 27 : N3PsMatch(in - 32, in, kOlIngameHead) && in[-14] == 0xE8 ? 32 : 0;
    if (!head || in[-9] != 0x48 || in[-8] != 0x8D || in[-7] != 0x4D || in[-6] != 0xE7 || in[-5] != 0xE8) return "the start of the way into the game";
    if (!OlNamed(N3PsCall(in, OL_IN_NAME), "Game::Mode::IngameMode", img, end, base)) return "the game's own mode";
    const uint8_t *const alloc = N3PsCall(t, OL_TITLE_ALLOC), *const req = N3PsCall(t, OL_TITLE_REQ);
    if (N3PsCall(in, OL_IN_ALLOC) != alloc || N3PsCall(in, OL_IN_REQ) != req || !N3RfIn(alloc, lo, hi) || !N3RfIn(req, lo, hi)) return "the queue of modes";
    const uint8_t* a = 0;
    if (autosave && N3RfIn(autosave, lo, hi - 0x80)) for (int i = 0; i < 0x40 && !a; ++i) if (N3PsMatch(autosave + i, hi, kOlAuto)) a = autosave + i;
    if (!a || a[8] + a[18] != OL_REASON) return "the autosave";
    const uint8_t *const save = N3PsCall(a, 20), *const mgr = N3PsCall(a, 3); uint32_t load = 0; int places = 0;
    if (!N3RfIn(save, lo, hi) || !N3RfIn(mgr, img, end - 8)) return "the save manager";
    for (const uint8_t* p = lo + OL_BACK + 5; p + 8 < hi; ++p) if (p[0] == 0xC7 && p[2] == 0x14 && p[3] == 0x09 && N3PsMatch(p, hi, kOlStep) && p[-5] == 0xE8 && N3PsCall(p - 5, 1) == save) { ++places; load = OlType(p - 5); }
    if (places != 1 || !load) return "the title's load of a save";
    if (load == a[8]) return "a load that is no save";
    o->title = t; o->alloc = alloc; o->request = req; o->ingame = in - head; o->save = save; o->mgr = mgr; o->load = load; o->autosave = a[8];
    return 0;
}
