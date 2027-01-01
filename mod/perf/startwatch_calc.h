// startwatch_calc.h - where the game's start gives up, found in its code (no game, no Windows: startwatch_test.cpp).
// "Failed to initialize." (GH #373) is one box for every reason: the start runs its steps in a row ("call; test al,al; jz out")
// and the box comes when one returned false. The graphics step is one long function whose checks all jump to one exit.
//   exit   mov rcx,r15; mov edx,eax; call <report>; xor al,al; mov rcx,[rbp+x]; xor rcx,rsp; call <cookie>   (once in all four builds looked at)
//   chain  three steps in a row with the same way out, six or more in all, and the way out is `xor dil,dil`
// Only conditional jumps are changed, to a stub that notes the place and the result code and goes on to the same target: nothing runs
// while the start goes well, and no call gets another frame. The chain's stubs also count the steps that passed.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace startwatch {

constexpr int kMaxExits = 40, kMaxSteps = 16;

struct Exit { uint32_t at, target; };           // a `0F 8x rel32`, and where it goes
struct Step { uint32_t at, target; uint8_t follow; };  // a `test al,al; jz rel8`, and the length of the instruction after it
struct Sites {
    Exit exit[kMaxExits];
    Step step[kMaxSteps];
    int exits, steps;          // steps that can be watched (the last one is followed by a call: see stepsAll)
    int stepsAll;
    int exitHits, chainHits;   // how often each pattern was there: anything but 1 = not used
};

inline uint32_t Rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

inline bool IsExit(const uint8_t* p) {  // p = the `xor al,al` in it; needs 10 bytes before and 15 after
    return Rd32(p) == 0x8B48C032u && p[4] == 0x8D && p[7] == 0 && p[8] == 0 && p[9] == 0x48 && p[10] == 0x33 && p[11] == 0xCC && p[12] == 0xE8 &&
           p[-10] == 0x49 && p[-9] == 0x8B && p[-8] == 0xCF && p[-7] == 0x8B && p[-6] == 0xD0 && p[-5] == 0xE8;
}
inline bool IsTest(const uint8_t* p) { return p[0] == 0x84 && p[1] == 0xC0 && p[2] == 0x74; }
inline bool IsChain(const uint8_t* p) {  // needs 28 bytes
    for (int i = 0; i < 3; ++i)
        if (!IsTest(p + 12 * i) || (i < 2 && (Rd32(p + 12 * i + 4) != 0xE8CB8B48u))) return false;
    return p[3] == (uint8_t)(p[15] + 12) && p[3] == (uint8_t)(p[27] + 24);
}
inline uint8_t FollowLen(const uint8_t* p) {  // the instruction after a step's jump, if it may be moved: mov rcx,rbx / mov rdx,[rbx+x]
    if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0xCB) return 3;
    if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0x93) return 7;
    return 0;
}

// Looks through [lo, hi) of the image at `base`. False when neither part is usable.
inline bool Find(const uint8_t* base, uint32_t lo, uint32_t hi, Sites& s) {
    memset(&s, 0, sizeof s);
    if (hi < lo + 0x400) return false;
    uint32_t ex = 0, chOut = 0, ch = 0;
    for (uint32_t a = lo + 0x110; a < hi - 0x110; ++a) {
        const uint32_t v = Rd32(base + a);
        if (v == 0x8B48C032u) {
            if (IsExit(base + a)) { ++s.exitHits; ex = a; }
        } else if ((v & 0xFFFFFFu) == 0x74C084u && IsChain(base + a)) {
            const uint32_t out = a + 4 + (uint32_t)(int32_t)(int8_t)base[a + 3];
            if (out <= a || base[out] != 0x40 || base[out + 1] != 0x32 || base[out + 2] != 0xFF) continue;
            if (out != chOut) { ++s.chainHits; chOut = out; ch = a; }
        }
    }
    if (s.exitHits == 1) {
        const uint32_t from = ex > lo + 0x1800 ? ex - 0x1800 : lo, to = ex + 0x1800 < hi - 6 ? ex + 0x1800 : hi - 6;
        for (uint32_t a = from; a < to; ++a) {
            if (base[a] != 0x0F || (base[a + 1] & 0xF0) != 0x80) continue;
            const uint32_t t = a + 6 + Rd32(base + a + 2);
            if (t != ex && t != ex - 7 && t != ex - 10) continue;
            if (s.exits == kMaxExits) { s.exits = 0; break; }  // not the function we know
            s.exit[s.exits++] = {a, t};
        }
    }
    if (s.chainHits == 1) {
        for (uint32_t a = ch > lo + 0x80 ? ch - 0x80 : lo; a < chOut; ++a) {
            if (!IsTest(base + a) || a + 4 + (uint32_t)(int32_t)(int8_t)base[a + 3] != chOut) continue;
            ++s.stepsAll;
            const uint8_t f = FollowLen(base + a + 4);
            if (f && s.steps < kMaxSteps) s.step[s.steps++] = {a, chOut, f};
        }
        if (s.stepsAll < 6) s.steps = s.stepsAll = 0;
    }
    return s.exits > 0 || s.steps > 0;
}

// What the stubs write. Offsets in the data block.
struct Notes { volatile uint32_t exitAt, exitCode, stepFailed, stepsPassed; };

struct Writer {
    uint8_t* p;
    void B(uint8_t v) { *p++ = v; }
    void D(uint32_t v) { memcpy(p, &v, 4); p += 4; }
    void Rel(const void* to, int after = 0) { D((uint32_t)((intptr_t)to - (intptr_t)(p + 4 + after))); }
    void Note(const volatile uint32_t* at, uint32_t v) { B(0xC7); B(0x05); Rel((const void*)at, 4); D(v); }
    void Jmp(const void* to) { B(0xE9); Rel(to); }
};
constexpr size_t kExitStub = 21, kStepStubMax = 48;

// mov [code],eax; mov dword [at],rva; jmp target  (no flag and no register changes)
inline uint8_t* ExitStub(uint8_t* at, Notes* n, uint8_t* base, const Exit& e) {
    Writer w{at};
    w.B(0x89); w.B(0x05); w.Rel((const void*)&n->exitCode);
    w.Note(&n->exitAt, e.at);
    w.Jmp(base + e.target);
    return w.p;
}
// test al,al; jz fail; mov dword [passed],i; <the moved instruction>; jmp back; fail: mov dword [failed],i; jmp out
inline uint8_t* StepStub(uint8_t* at, Notes* n, uint8_t* base, const Step& s, uint32_t index) {
    Writer w{at};
    w.B(0x84); w.B(0xC0);
    w.B(0x0F); w.B(0x84);
    uint8_t* const hole = w.p;
    w.D(0);
    w.Note(&n->stepsPassed, index);
    memcpy(w.p, base + s.at + 4, s.follow);
    w.p += s.follow;
    w.Jmp(base + s.at + 4 + s.follow);
    const uint32_t rel = (uint32_t)(w.p - (hole + 4));
    memcpy(hole, &rel, 4);
    w.Note(&n->stepFailed, index);
    w.Jmp(base + s.target);
    return w.p;
}

}  // namespace startwatch
