// amrita_keep_calc.h - dying in a Boss Rush fight costs no Amrita. Pure rules: is the place in the game's death code the one we know, and whose death is it.
// The game's death code (2.02 E49870, 3.00.x F06850, 3.01.01 F06A30) first asks "does a death here take the Amrita?" (2.02 E45010, 3.00.x F02B40, 3.01.01
// F02D20). Some missions of the game say no; it then jumps over the whole part that empties the player's Amrita, makes a grave of it or destroys the grave
// from before. Boss Rush gives that same no for a death in its own fight: nothing is taken, so nothing has to be given back, and there is no new grave.
// Tests: tests/amrita_keep_test.cpp (the rules), tests/amrita_keep_dumps.py (the place on every game version).
#pragma once
#include <cstdint>
#include <cstring>

namespace amritakeep {
// The place, from its first byte: mov byte [rcx+?], 1 / call question / test al, al / je past the penalty / mov r13, [player data]
constexpr uint32_t kCallAt = 7, kPlace = 27, kQuestionLen = 0x600, kPenaltyMin = 0x800, kPenaltyMax = 0x1800;
inline uint32_t Rel(const uint8_t* p, uint32_t next) { int32_t r; memcpy(&r, p, 4); return next + (uint32_t)r; }  // next: RVA behind the 4 bytes
struct Place { uint32_t question = 0, past = 0; };  // RVAs
// c: kPlace bytes at RVA at
inline const char* ReadPlace(const uint8_t* c, uint32_t at, Place& o) {
    if (c[0] != 0xC6 || c[1] != 0x81 || c[6] != 1 || c[12] != 0x84 || c[13] != 0xC0 || c[14] != 0x0F || c[15] != 0x84 || c[20] != 0x4C || c[21] != 0x8B || c[22] != 0x2D) return "other code there";
    if (c[7] != 0xE8) return "another mod has changed it";
    o.question = Rel(c + 8, at + 12);
    o.past = Rel(c + 16, at + 20);
    if (o.past < at + kPenaltyMin || o.past > at + kPenaltyMax) return "the part it skips has another size";
    return nullptr;
}
// The question: starts with mov [rsp+8], rbx and ends with the mission's own "no penalty" flag: test dword [rax+40h], 8000h / jne no / mov al, 1 / jmp out / no: xor al, al
inline bool IsQuestion(const uint8_t* f, uint32_t n) {
    static const uint8_t k[15] = {0xF7, 0x40, 0x40, 0x00, 0x80, 0x00, 0x00, 0x75, 0x04, 0xB0, 0x01, 0xEB, 0x02, 0x32, 0xC0};
    int hits = 0;
    for (uint32_t i = 0; i + sizeof k <= n; ++i) hits += !memcmp(f + i, k, sizeof k);
    return hits == 1 && !memcmp(f, "\x48\x89\x5C\x24\x08", 5);
}
// The way past ends the function: mov rcx, [rbp+?] / xor rcx, rsp / call
inline bool IsWayOut(const uint8_t* f) { return f[0] == 0x48 && f[1] == 0x8B && f[2] == 0x8D && f[7] == 0x48 && f[8] == 0x33 && f[9] == 0xCC && f[10] == 0xE8; }
// The game's "set the player's Amrita" (20 bytes)
inline bool IsSetAmrita(const uint8_t* f) {
    static const uint8_t a[6] = {0x48, 0x8B, 0x01, 0x48, 0x89, 0x50}, b[13] = {0x48, 0x8B, 0x11, 0x48, 0xB9, 0xFF, 0x9F, 0x72, 0x4E, 0x18, 0x09, 0x00, 0x00};
    return !memcmp(f, a, 6) && !memcmp(f + 7, b, 13);
}
// Everything together. read(rva, out, n) = false: cannot be read. nullptr = this is the place, and all three ways the Amrita is taken lie in the skipped part
template <class Read> const char* Check(uint32_t at, Read read, Place& o) {
    static uint8_t b[kPenaltyMax];
    uint8_t c[kPlace], f[20];
    if (!at || !read(at, c, kPlace)) return "not found";
    if (const char* why = ReadPlace(c, at, o)) return why;
    if (!read(o.question, b, kQuestionLen) || !IsQuestion(b, kQuestionLen)) return "the game asks something else there";
    if (!read(o.past, f, 11) || !IsWayOut(f)) return "the way past the penalty is another one";
    const uint32_t from = at + 20, n = o.past - from;
    if (!read(from, b, n)) return "the penalty cannot be read";
    int sets = 0;
    for (uint32_t i = 0; i + 5 <= n; ++i)
        if (b[i] == 0xE8 && read(Rel(b + i + 1, from + i + 5), f, 20) && IsSetAmrita(f)) ++sets;
    return sets == 3 ? nullptr : "the Amrita is not taken there";
}

// ---- whose death ----
// A trip of ours whose saves the Trips tool holds (a run, a boss without a mission): ours from the first look at which both are true until the hold is over
// (he is home), also while the end card is up and on the way back. on: the run or the trip goes on
inline bool TripHeld(bool& mine, bool held, bool on) { return mine = held && (mine || on); }
// He dies, and seconds later the game takes the Amrita: it counts where he was when he died.
constexpr uint64_t kOursMs = 1000, kDyingMs = 60000;
struct Death { uint64_t ours = 0, at = 0; uint32_t seen = 0; bool have = false, mine = false; };
inline void Watch(Death& d, bool oursNow, uint32_t deaths, uint64_t t) {  // each frame. deaths: the Bosses tool's counter
    if (oursNow) d.ours = t;
    if (d.have && deaths > d.seen) { d.mine = d.ours && t - d.ours <= kOursMs; d.at = t; }
    d.seen = deaths; d.have = true;
}
inline bool Ours(Death& d, bool oursNow, uint64_t t) {  // the game asks now; a death is asked about once
    const bool r = oursNow || (d.mine && t - d.at < kDyingMs);
    d.mine = false;
    return r;
}
}  // namespace amritakeep
