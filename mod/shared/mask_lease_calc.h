// mask_lease_calc.h - pad buttons hidden from the game, one lease per caller (menustate mask_buttons_as). mask_buttons has one nameless
// slot, so the caller that wrote last would end another one's lease; here every name has its own and the game misses all of them together.
// Pure: no Windows, no clock. tools/menu/tests/mask_lease_test.cpp.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

namespace masklease {
constexpr int kMax = 8, kName = 24;
struct Leases {
    std::atomic<uint64_t> v[kMax] = {};  // end time in ms << 16 | buttons: one value, so a reader never sees half a change
    char who[kMax][kName] = {};          // written once per name, under the caller's lock; Active() does not read it
};
// Starts, renews or ends (mask or ms 0) the lease of `who`. One caller at a time (the menu holds a lock). false = no name, or no slot free:
// a name keeps its slot for the session.
inline bool Set(Leases& l, const char* who, int mask, int ms, uint64_t now) {
    if (!who || !*who) return false;
    for (int i = 0; i < kMax; ++i) {
        if (!l.who[i][0]) memcpy(l.who[i], who, strnlen(who, kName - 1));
        else if (strncmp(l.who[i], who, kName - 1)) continue;
        l.v[i].store(ms > 0 && (mask & 0xFFFF) ? (now + (uint64_t)ms) << 16 | (uint64_t)(mask & 0xFFFF) : 0);
        return true;
    }
    return false;
}
// All buttons that are leased now. Any thread, never blocks.
inline uint16_t Active(const Leases& l, uint64_t now) {
    uint16_t m = 0;
    for (const auto& a : l.v) {
        const uint64_t v = a.load(std::memory_order_acquire);
        if (now < v >> 16) m |= (uint16_t)v;
    }
    return m;
}
// What the game does not get of `buttons` on this read. held = this pad's hidden buttons that are still down (#9909): they stay hidden
// until they are let go, also when their lease ends while another one runs. A button that shows up while held would be a fresh press.
inline uint16_t Hide(uint16_t active, uint16_t buttons, uint16_t& held) {
    held = (uint16_t)(buttons & (active | held));
    return held;
}
}  // namespace masklease
