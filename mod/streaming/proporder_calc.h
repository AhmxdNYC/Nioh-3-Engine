// proporder_calc.h - the order in which houses, props and other placed objects are loaded. No Windows, no game code
// (tests/proporder_test.cpp).
//
// The game (3.00.01 / 3.00.02): when a map cell becomes active, the object update (4F510) asks for EVERY object of it that is not
// hidden, with no distance test, in the order of the cell's object table. The requests wait in one list of the resource loader. That
// list is sorted by the int at request +50h, smallest first, equal ones first come first served (9D9EC, sort 13DCB90), and at most 10
// are worked on at a time. Placed objects get 4 or 5 whatever their distance, so the house in front of the player waits behind all the
// far ones that were asked for before it.
// Nearest first: the same number plus one for every 5 m, plus one for every second of the session, so that a far object asked for
// long ago is not passed over for ever. Every request of another kind keeps its number and with it its place in front.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace proporder {

constexpr int kPlacedLow = 4, kPlacedHigh = 5;  // the game's two numbers for placed objects
constexpr float kStep = 500.0f;                 // 5 m, game units are cm
constexpr int kMaxSteps = 400;                  // 2 km
constexpr float kNear = 3000.0f;                // "near" in the log line: 30 m

// Distance from the view to an object as the game's own distance test has it (9FEC0): centre distance minus half the scaled extent
inline float Distance(const float eye[3], const float pos[3], const float scale[3], const float extent[3]) {
    const float x = pos[0] - eye[0], y = pos[1] - eye[1], z = pos[2] - eye[2];
    const float a = extent[0] * scale[0], b = extent[1] * scale[1], c = extent[2] * scale[2];
    const float d = std::sqrt(x * x + y * y + z * z) - 0.5f * std::sqrt(a * a + b * b + c * c);
    return d > 0.0f ? d : 0.0f;  // also for a value that is no number
}
inline int Priority(int stock, float dist, uint32_t seconds) {
    if (stock != kPlacedLow && stock != kPlacedHigh) return stock;
    const float s = dist / kStep;
    const int steps = s >= (float)kMaxSteps ? kMaxSteps : s > 0.0f ? (int)s : 0;
    return stock + steps + (int)(seconds & 0x3FFFFFFF);
}

// Time from the request to the loaded object, near and far apart
struct Waits {
    uint32_t n = 0, maxMs = 0;
    uint64_t sumMs = 0;
    void Add(uint32_t ms) {
        ++n;
        sumMs += ms;
        if (ms > maxMs) maxMs = ms;
    }
    double AvgS() const { return n ? (double)sumMs / n / 1000.0 : 0.0; }
};
// What became of a request, from the object's state byte (+10Dh: 3 = asked for, 5 = loaded, 0 = none). The state is set just after our
// code ran, so a 0 only counts once the request is a little older.
enum class Fate { kPending, kLoaded, kGone };
inline Fate FateOf(bool readable, bool sameObject, uint8_t state, uint32_t ageMs) {
    if (!readable || !sameObject || ageMs > 120000) return Fate::kGone;
    if (state == 5) return Fate::kLoaded;
    return state == 3 || ageMs < 250 ? Fate::kPending : Fate::kGone;
}

// ---- the two places that write the number ---------------------------------------------------------------------------------------
// Both are followed by a call, so every volatile register but rcx (the list's lock, set again below) is free there.
//   own object      50496: mov [rcx+50h],eax / lea rcx,[rsi+98h]     rcx request, r15 object, rsi loader
//   shared resource 4FBD8: lea rcx,[r14+98h] / mov [r15+50h],eax     r15 request, r12 object that owns it, [rsp+48h] object, r14 loader
// [rsp+58h] in both: the update's input, +10h the view position.
constexpr uint8_t kOwnSite[10] = {0x89, 0x41, 0x50, 0x48, 0x8D, 0x8E, 0x98, 0, 0, 0};
constexpr uint8_t kSharedSite[11] = {0x49, 0x8D, 0x8E, 0x98, 0, 0, 0, 0x41, 0x89, 0x47, 0x50};
struct Shared {  // within rel32 reach of the code
    volatile uint64_t fn;      // void(request, object, input, stock number, object whose state changes)
    volatile uint64_t loader;  // the resource loader, for the log
};
// Writes the code for address `at` that goes back to `back`; its length, 0 when something is out of reach.
inline size_t EmitHook(uint8_t* out, size_t cap, bool shared, uint64_t at, uint64_t s, uint64_t back) {
    if (cap < 80) return 0;
    size_t n = 0;
    bool reach = true;
    const auto put = [&](std::initializer_list<int> b) {
        for (const int v : b) out[n++] = (uint8_t)v;
    };
    const auto rel = [&](uint64_t to) {
        const int64_t d = (int64_t)to - (int64_t)(at + n + 4);
        if (d < INT32_MIN || d > INT32_MAX) reach = false;
        const int32_t d32 = (int32_t)d;
        memcpy(out + n, &d32, 4);
        n += 4;
    };
    if (shared) {
        put({0x4C, 0x89, 0x35}); rel(s + offsetof(Shared, loader));  // mov [loader],r14
        put({0x49, 0x8B, 0xCF});                                     // mov rcx,r15
        put({0x48, 0x8B, 0x54, 0x24, 0x48});                         // mov rdx,[rsp+48h]
        put({0x4C, 0x89, 0x64, 0x24, 0x20});                         // mov [rsp+20h],r12
    } else {
        put({0x48, 0x89, 0x35}); rel(s + offsetof(Shared, loader));  // mov [loader],rsi
        put({0x49, 0x8B, 0xD7});                                     // mov rdx,r15
        put({0x4C, 0x89, 0x7C, 0x24, 0x20});                         // mov [rsp+20h],r15
    }
    put({0x4C, 0x8B, 0x44, 0x24, 0x58});                             // mov r8,[rsp+58h]
    put({0x44, 0x8B, 0xC8});                                         // mov r9d,eax
    put({0xFF, 0x15}); rel(s + offsetof(Shared, fn));                // call [fn]
    if (shared) put({0x49, 0x8D, 0x8E, 0x98, 0, 0, 0});              // lea rcx,[r14+98h]
    else put({0x48, 0x8D, 0x8E, 0x98, 0, 0, 0});                     // lea rcx,[rsi+98h]
    put({0xE9}); rel(back);
    return reach ? n : 0;
}

}  // namespace proporder
