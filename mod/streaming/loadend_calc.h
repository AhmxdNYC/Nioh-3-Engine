// loadend_calc.h - the game bytes ShortLoadEnd relies on and its decision (pure, tests/loadend_test.cpp).
// v2.02 223C32F, 3.00.02 24BE82B, in the last step (0Fh) of the mission / world load sequence:
//   call LongWait ; test al, al ; je +0Ah ; movss xmm0, [100.0] ; jmp +8 ; movss xmm0, [30.0]      (60 units = 1 s)
#pragma once
#include <cstdint>
#include <cstring>

namespace loadend {

constexpr int kLongAt = 9, kShortAt = 19;  // the two movss xmm0, [rip+disp32]
constexpr float kLong = 100.0f, kShort = 30.0f;

inline const uint8_t* Operand(const uint8_t* movss) {
    int32_t d;
    std::memcpy(&d, movss + 4, 4);
    return movss + 8 + d;
}
inline bool BytesOk(const uint8_t* p) {
    constexpr uint8_t kTest[4] = {0x84, 0xC0, 0x74, 0x0A}, kLoad[4] = {0xF3, 0x0F, 0x10, 0x05};
    return p[0] == 0xE8 && !std::memcmp(p + 5, kTest, 4) && !std::memcmp(p + kLongAt, kLoad, 4) && p[17] == 0xEB && p[18] == 0x08 &&
           !std::memcmp(p + kShortAt, kLoad, 4);
}
inline bool TimesOk(const uint8_t* longAt, const uint8_t* shortAt) {  // the operands: readable memory of the game
    float l, s;
    std::memcpy(&l, longAt, 4);
    std::memcpy(&s, shortAt, 4);
    return l == kLong && s == kShort;
}
// Online the game's own answer always stands.
inline bool LongWait(bool games, bool online) { return games && online; }

}  // namespace loadend
