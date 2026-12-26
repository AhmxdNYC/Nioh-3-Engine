// startskip_calc.h - the game bytes SkipStartLogos relies on and what it does to the logo screen's list (pure, tests/startskip_test.cpp).
#pragma once
#include <cstdint>
#include <cstring>

namespace startskip {

// ---- "the logo screen's pictures are loaded" (v2.02 27DBF38, 3.00.02 2A32EFC): calls the function that fills the list
constexpr int kFillCall = 0x26;                 // E8 rel32: void fill(screen)
constexpr uint8_t kAfterFill[7] = {0xC6, 0x83, 0x11, 0x04, 0x00, 0x00, 0x00};  // mov byte [rbx+411h], 0
constexpr int kFillMark = 0x19;                 // in fill: mov byte [rcx+408h], 1
constexpr uint8_t kFillMarkBytes[7] = {0xC6, 0x81, 0x08, 0x04, 0x00, 0x00, 0x01};

// ---- the logo screen's tick (v2.02 27DC36A, 3.00.02 2A3332E), from its list test on:
// cmp [rbx+3E0h], r14 (0); jne next picture; mov rax, [rbx]; xor edx, edx; mov rcx, rbx; call [rax+38h] (close)
constexpr uint8_t kTick[7] = {0x4C, 0x39, 0xB3, 0xE0, 0x03, 0x00, 0x00};
constexpr uint8_t kTickClose[11] = {0x48, 0x8B, 0x03, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x38};
constexpr int kTickCloseAt = 9;
constexpr int kTickLast = 0x10B;                // the last picture taken: mov [rbx+3D8h], r14
constexpr uint8_t kTickLastBytes[7] = {0x4C, 0x89, 0xB3, 0xD8, 0x03, 0x00, 0x00};
constexpr uintptr_t kListFirst = 0x3D8, kListCount = 0x3E0;  // 8 bytes each
constexpr uint64_t kMaxPictures = 16;

// The shader screen that follows is left alone. Closing it with "at once" (dl = 1 at 3.00.02 1E5978A) hangs the start: the step that closes it
// refreshes its numbers in the same frame [1E597A5 -> 1E5523C], and that opens a closed screen again [2A2F434]. The next step waits for it
// to be closed [1E59747], and nothing closes it a second time. With the game's own fade it still counts as open in that frame.

inline bool Same(const uint8_t* at, const void* want, size_t n) { return std::memcmp(at, want, n) == 0; }

inline bool LogoReadyOk(const uint8_t* ready) { return ready[kFillCall] == 0xE8 && Same(ready + kFillCall + 5, kAfterFill, sizeof kAfterFill); }
inline const uint8_t* FillOf(const uint8_t* ready) {
    int32_t rel;
    std::memcpy(&rel, ready + kFillCall + 1, 4);
    return ready + kFillCall + 5 + rel;
}
inline bool FillOk(const uint8_t* fill) { return Same(fill + kFillMark, kFillMarkBytes, sizeof kFillMarkBytes); }
inline bool TickOk(const uint8_t* tick) {
    return Same(tick, kTick, sizeof kTick) && tick[7] == 0x75 && Same(tick + kTickCloseAt, kTickClose, sizeof kTickClose) &&
           Same(tick + kTickLast, kTickLastBytes, sizeof kTickLastBytes);
}

// The list as the game's own tick leaves it after the last picture: count 0, first 0. Its memory stays with the game. Returns the pictures dropped,
// -1 = the count is not one this screen can have (nothing changed).
inline int EmptyList(uint8_t* screen) {
    uint64_t n;
    std::memcpy(&n, screen + kListCount, 8);
    if (n > kMaxPictures) return -1;
    std::memset(screen + kListCount, 0, 8);
    std::memset(screen + kListFirst, 0, 8);
    return (int)n;
}

// ---- the safety net: the logo step of the start waits until this screen is closed [3.00.02 1E5A05C]. A screen that is still there kGiveUpMs after
// its list was emptied gets the list back: its tick then shows the pictures and closes it, as without us.
constexpr uintptr_t kState = 0x2C;  // u32: 0 closed, 1 opening, 2 shown, 3 closing
constexpr uint64_t kGiveUpMs = 5000;
struct Dropped { uint64_t vtable = 0, first = 0, count = 0; };
struct Now { uint64_t vtable = 0, count = 0; uint32_t state = 0; };
enum Next { kWait, kGone, kPutBack };

// Before EmptyList: what PutBack needs.
inline Dropped Remember(const uint8_t* screen) {
    Dropped d;
    std::memcpy(&d.vtable, screen, 8);
    std::memcpy(&d.first, screen + kListFirst, 8);
    std::memcpy(&d.count, screen + kListCount, 8);
    return d;
}
inline Now Read(const uint8_t* screen) {
    Now n;
    std::memcpy(&n.vtable, screen, 8);
    std::memcpy(&n.count, screen + kListCount, 8);
    std::memcpy(&n.state, screen + kState, 4);
    return n;
}
// readable = false: the screen's memory is gone. Another vtable or a filled list: it is not the screen we emptied any more.
inline Next Look(const Dropped& d, bool readable, const Now& n, uint64_t ageMs) {
    if (!readable || n.vtable != d.vtable || n.count || !n.state) return kGone;
    return ageMs < kGiveUpMs ? kWait : kPutBack;
}
// The count last: the game's thread takes no picture before it.
inline void PutBack(uint8_t* screen, const Dropped& d) {
    *reinterpret_cast<volatile uint64_t*>(screen + kListFirst) = d.first;
    *reinterpret_cast<volatile uint64_t*>(screen + kListCount) = d.count;
}

}  // namespace startskip
