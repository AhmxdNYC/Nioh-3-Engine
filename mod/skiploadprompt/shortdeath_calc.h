// shortdeath_calc.h - ShortDeath without the game: the bytes, the limit and the time for the log. See shortdeath.cpp.
#pragma once
#include <cstdint>
#include <cstring>

namespace shortdeath {

constexpr float kStock = 120.0f, kShort = 30.0f;  // the game's timer units, 60 = 1 s. The fade-in takes the first 30.
constexpr int kCompareAt = 10, kCompareLen = 7;   // comiss xmm0,[rip+disp32]

// movss xmm0,[rdx+18h]; addss xmm0,[rbx+t]; comiss xmm0,[limit]; movss [rbx+t],xmm0; jb. t: 18h on v2.02, 1Ch on 3.00.x
inline bool BytesOk(const uint8_t* p) {
    static const uint8_t head[9] = {0xF3, 0x0F, 0x10, 0x42, 0x18, 0xF3, 0x0F, 0x58, 0x43};
    static const uint8_t cmp[3] = {0x0F, 0x2F, 0x05}, put[4] = {0xF3, 0x0F, 0x11, 0x43}, jb[2] = {0x0F, 0x82};
    return !std::memcmp(p, head, 9) && !std::memcmp(p + 10, cmp, 3) && !std::memcmp(p + 17, put, 4) && p[21] == p[9] && !std::memcmp(p + 22, jb, 2);
}
inline const uint8_t* LimitAt(const uint8_t* p) {
    int32_t d;
    std::memcpy(&d, p + kCompareAt + 3, 4);
    return p + kCompareAt + kCompareLen + d;
}

enum class Why { Short, Off, Online, NotThePlayer };
inline Why Decide(bool on, bool online, bool playerDefeated) {
    return !on ? Why::Off : online ? Why::Online : !playerDefeated ? Why::NotThePlayer : Why::Short;
}
inline float Limit(Why w) { return w == Why::Short ? kShort : kStock; }
inline const char* Text(Why w) {
    switch (w) {
        case Why::Short: return "short";
        case Why::Off: return "the game's own wait, the mod is switched off";
        case Why::Online: return "the game's own wait, online";
        default: return "the game's own wait, not your own defeat";
    }
}

// One wait from its first frame to the frame it ends.
struct Wait {
    bool running = false;
    float last = 0;
    uint64_t t0 = 0;
    // elapsed: the game's timer with this frame. true = the wait ends with this frame, `seconds` = its real length
    bool Add(float elapsed, float limit, uint64_t nowUs, double* seconds) {
        if (!running || elapsed < last) running = true, t0 = nowUs - (uint64_t)(elapsed / 60.0f * 1e6f);
        last = elapsed;
        if (elapsed < limit) return false;
        *seconds = (double)(nowUs - t0) / 1e6;
        running = false;
        return true;
    }
};

}  // namespace shortdeath
