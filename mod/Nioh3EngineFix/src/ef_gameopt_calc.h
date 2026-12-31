// ef_gameopt_calc.h - the game's own display options as the menu switches them (ef_gameopt.h), the pure part: which addresses the
// code of the game's option functions holds, and when a press may reach the game. Tests: tests/ef_gameopt_test.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace gameopt {

enum Opt : int { kFrameGen = 0, kMulti = 1, kVsync = 2, kFpsCap = 3, kOptN };
// Values as the game stores them: FRAME_GENERATION 0 OFF, 1 DLSS, 2 FSR, 3 XeSS; DLSS_FRAME_GEN_MULI 0 = 2X .. 2 = 4X; VSYNC 0 / 1;
// REN_FPS 0 = 30, 1 = 60, 2 = 120.
constexpr int kValueN[kOptN] = {4, 3, 2, 3};
constexpr bool kRebuilds[kOptN] = {true, true, true, false};  // the game builds its picture chain again

inline const char* Name(int opt, int v) {
    static const char* const k[kOptN][4] = {{"Off", "DLSS", "FSR", "XeSS"}, {"2X", "3X", "4X", nullptr}, {"Off", "On", nullptr, nullptr}, {"30", "60", "120", nullptr}};
    return opt >= 0 && opt < kOptN && v >= 0 && v < kValueN[opt] ? k[opt][v] : nullptr;
}

// ---- addresses (all from the start of the exe), read from the instructions of the four functions of the game
struct Sites {
    uint32_t setFrameGen = 0, setMulti = 0, setFps = 0;  // void(int value)
    uint32_t canFrameGen = 0, canMulti = 0;              // bool(int value): what this PC can do
    uint32_t saveConfig = 0;                             // void(): writes the game's config
    uint32_t slot[kOptN] = {};                           // int each
    uint32_t dirty = 0;                                  // byte: the options were changed
};
namespace detail {
inline uint32_t Rel(const uint8_t* img, uint32_t at, uint32_t end) {  // target of the rel32 at `at`, counted from `end`
    int32_t d;
    std::memcpy(&d, img + at, 4);
    return end + (uint32_t)d;
}
inline bool Is(const uint8_t* img, uint32_t at, const char* bytes, size_t n) { return !std::memcmp(img + at, bytes, n); }
}  // namespace detail
// The four functions are found by pattern; false = one of them does not look as expected, or their addresses do not fit together.
inline bool Derive(const uint8_t* img, uint32_t size, uint32_t setFg, uint32_t setMulti, uint32_t setFps, uint32_t save, Sites& s) {
    using namespace detail;
    for (uint32_t f : {setFg, setMulti, setFps, save})
        if (!f || f > size || size - f < 0x60) return false;
    if (!Is(img, setFg + 8, "\xE8", 1) || !Is(img, setFg + 0x13, "\x89\x1D", 2) || !Is(img, setFg + 0x49, "\x89\x0D", 2)) return false;
    if (!Is(img, setMulti + 8, "\xE8", 1) || !Is(img, setMulti + 0x13, "\x89\x15", 2)) return false;
    if (!Is(img, setFps + 0x2B, "\x44\x89\x0D", 3)) return false;
    if (!Is(img, save + 4, "\x80\x3D", 2) || !Is(img, save + 0x22, "\xE8", 1) || !Is(img, save + 0x27, "\xC6\x05", 2)) return false;
    s.setFrameGen = setFg;
    s.setMulti = setMulti;
    s.setFps = setFps;
    s.canFrameGen = Rel(img, setFg + 9, setFg + 0xD);
    s.canMulti = Rel(img, setMulti + 9, setMulti + 0xD);
    s.saveConfig = Rel(img, save + 0x23, save + 0x27);
    s.slot[kFrameGen] = Rel(img, setFg + 0x15, setFg + 0x19);
    s.slot[kVsync] = Rel(img, setFg + 0x4B, setFg + 0x4F);  // the DLSS branch turns VSync off
    s.slot[kMulti] = Rel(img, setMulti + 0x15, setMulti + 0x19);
    s.slot[kFpsCap] = Rel(img, setFps + 0x2E, setFps + 0x32);
    s.dirty = Rel(img, save + 6, save + 0xB);
    if (s.dirty != Rel(img, save + 0x29, save + 0x2E)) return false;
    // one table of int values: VSYNC 3, REN_FPS 9, FRAME_GENERATION 54, DLSS_FRAME_GEN_MULI 55
    const uint32_t fg = s.slot[kFrameGen];
    if (s.slot[kMulti] != fg + 4 || s.slot[kFpsCap] != fg - 45 * 4 || s.slot[kVsync] != fg - 51 * 4) return false;
    for (uint32_t a : {s.canFrameGen, s.canMulti, s.saveConfig, fg, s.dirty})
        if (a >= size) return false;
    return true;
}

// ---- when a press reaches the game
constexpr uint64_t kSettleMs = 700;     // the row may still move on: only the value it rests on counts
constexpr uint64_t kRebuildMs = 2500;   // from one rebuild of the picture chain to the next
constexpr uint64_t kSaveMs = 10000;     // the game's config is written once the change has held this long

inline bool Due(bool rebuilds, uint64_t now, uint64_t pressedAt, uint64_t rebuiltAt) {
    return now - pressedAt >= kSettleMs && (!rebuilds || !rebuiltAt || now - rebuiltAt >= kRebuildMs);
}
// The save after a change: later while something is still on its way or a rebuild failed since; never once the game's device is lost.
enum class Save { Wait, Later, Now, Never };
inline Save SaveStep(uint64_t now, uint64_t changedAt, bool pending, bool framesRun, bool failedSince, bool lost) {
    if (!changedAt) return Save::Wait;
    if (lost) return Save::Never;
    if (failedSince || !framesRun) return Save::Later;
    return pending || now - changedAt < kSaveMs ? Save::Wait : Save::Now;
}

// The next value this PC can use: Left / Right stop at the ends, A goes round. order = how the row lists them.
inline int Next(const int* order, int n, unsigned can, int cur, int dir) {
    int at = 0;
    while (at < n && order[at] != cur) ++at;
    if (at == n) at = 0;
    for (int i = 1; i <= n; ++i) {
        int k = dir < 0 ? at - i : at + i;
        if (dir && (k < 0 || k >= n)) return cur;
        k %= n;
        if (can & (1u << order[k])) return order[k];
    }
    return cur;
}

}  // namespace gameopt
