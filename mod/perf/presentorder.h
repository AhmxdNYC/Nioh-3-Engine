// presentorder.h - DPW: who goes first at the start of a frame, the wait for the last Present or the frame's first token.
// E6A50 (2.02: 7D9B6C) does: 1. wait until the Present thread has returned from the last Present, 2. PagePoolFrameUpdate, which writes the first
// token of the frame (0x95) and hands it to the command thread, 3. GetCurrentBackBufferIndex, 4. the rest. Only step 3 needs step 1. DPW does
// 2 before 1: the same tokens in the same order, but the command thread, idle during that wait, starts on the first one earlier.
#pragma once
#include <windows.h>
#include <cstdint>

namespace presentorder {

constexpr uintptr_t kHasThread = 0x3F80, kInPresent = 0x7728;  // device: a Present thread exists; it is inside Present

struct Order {
    void (*wait)(uint8_t* dev) = nullptr;                 // the game's two functions
    void (*update)(void* pool, uint8_t* dev) = nullptr;
    volatile uint32_t enable = 0;
    volatile LONG fg = 1;                  // 1 = generated frames are measured, or nothing is known yet: the game's order
    const volatile int* fgSetting = nullptr;  // the game's own FRAME_GENERATION option (0 = OFF)
    volatile LONG frames = 0, ahead = 0;
    volatile LONG64 ticks = 0;

    bool On() const { return enable && !fg && fgSetting && !*fgSetting; }
    void Wait(uint8_t* dev) {  // the first call: only called by the game when a Present thread exists
        if (!On()) wait(dev);
    }
    void Update(void* pool, uint8_t* dev) {  // the second call
        update(pool, dev);
        if (!dev[kHasThread]) return;
        if (On()) InterlockedIncrement(&frames);
        if (!*reinterpret_cast<volatile uint8_t*>(dev + kInPresent)) return;
        // Also when a switch changed between the two calls: the back-buffer index is never read before Present has returned.
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        wait(dev);
        QueryPerformanceCounter(&b);
        InterlockedIncrement(&ahead);
        InterlockedAdd64(&ticks, b.QuadPart - a.QuadPart);
    }
};

}  // namespace presentorder
