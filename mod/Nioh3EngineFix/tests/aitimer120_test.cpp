// aitimer120_test.cpp - runs the emitted AiTimer120 thunks (src/aitimer120_thunk.h) against a fake game.
// cl /nologo /EHsc /std:c++17 /W4 tests\aitimer120_test.cpp && aitimer120_test.exe
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/aitimer120_thunk.h"

namespace T = aitimer120_thunk;

alignas(16) static uint8_t g_modeObj[0x40];
alignas(16) static uint8_t g_fpsObj[0x700];
static void* g_modeGlobal = g_modeObj;
static void* g_fpsGlobal = g_fpsObj;
alignas(16) static uint8_t g_char[0x400], g_comp[0x60], g_ctrl[0x1600];
static DWORD g_tls;

struct Regs { uint64_t rax, rcx, rdx, r8, r9, r10, r11; };

static void Put(std::vector<uint8_t>& v, std::initializer_list<uint8_t> x) { v.insert(v.end(), x); }
static void Imm(std::vector<uint8_t>& v, uint8_t rex, uint8_t op, uint64_t x) {
    v.push_back(rex);
    v.push_back(op);
    for (int i = 0; i < 8; ++i) v.push_back(uint8_t(x >> (i * 8)));
}

int main() {
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(page);
    g_tls = TlsAlloc();
    const uint32_t slot = T::SlotOffset(g_tls);
    assert(slot);
    // fake callees: GetFps fallback = mov eax,777 ; ret   step factor = mov rax,rcx ; ret
    uint8_t* getFps = page + 0x800;
    memcpy(getFps, "\xB8\x09\x03\x00\x00\xC3", 6);
    uint8_t* step = page + 0x820;
    memcpy(step, "\x48\x89\xC8\xC3", 4);
    const T::Layout L = T::Build(page, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot);
    assert(L.ok && L.size <= T::kEnd);
    // caller: sets rcx..r11 to markers, calls the Fps thunk, stores rax + rcx..r11 (all must survive)
    std::vector<uint8_t> c;
    Put(c, {0x53, 0x48, 0x89, 0xCB});
    Imm(c, 0x48, 0xB9, 11); Imm(c, 0x48, 0xBA, 12);
    Imm(c, 0x49, 0xB8, 13); Imm(c, 0x49, 0xB9, 14); Imm(c, 0x49, 0xBA, 15); Imm(c, 0x49, 0xBB, 16);
    Imm(c, 0x48, 0xB8, (uintptr_t)(page + L.fps));
    Put(c, {0xFF, 0xD0, 0x48, 0x89, 0x03, 0x48, 0x89, 0x4B, 0x08, 0x48, 0x89, 0x53, 0x10, 0x4C, 0x89, 0x43, 0x18,
            0x4C, 0x89, 0x4B, 0x20, 0x4C, 0x89, 0x53, 0x28, 0x4C, 0x89, 0x5B, 0x30, 0x5B, 0xC3});
    memcpy(page + 0x900, c.data(), c.size());
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    auto callFps = [&]() {
        Regs r{};
        reinterpret_cast<void (*)(Regs*)>(page + 0x900)(&r);
        assert(r.rcx == 11 && r.rdx == 12 && r.r8 == 13 && r.r9 == 14 && r.r10 == 15 && r.r11 == 16);
        return (uint32_t)r.rax;
    };
    auto setFps = [](int v) { memcpy(g_fpsObj + 0x614, &v, 4); };
    auto count = [&]() { return *(volatile uint32_t*)(page + T::kCount); };

    // ---- Fps thunk ----
    setFps(120);
    TlsSetValue(g_tls, (void*)0);
    assert(callFps() == 120);                       // slot unset (not inside an AI step) = stock
    TlsSetValue(g_tls, (void*)1);
    assert(callFps() == 120 && count() == 0);       // full-rate step = stock
    TlsSetValue(g_tls, (void*)2);
    assert(callFps() == 60 && callFps() == 60 && count() == 2);  // half-rate step: k/60 = 2 frames of 1/120
    setFps(55);
    const uint32_t a = callFps(), b = callFps();
    assert((a == 27 && b == 28) || (a == 28 && b == 27));          // odd fps alternates floor/ceil
    const double mean = (1.0 / a + 1.0 / b) / 2, want = 2.0 / 55;
    assert(mean / want > 0.999 && mean / want < 1.001);
    setFps(1);
    assert(callFps() == 1);                         // < 2: stock (never 0, which the sites read as 60)
    setFps(120);
    page[T::kSwitch] = 0;
    assert(callFps() == 120);                       // switched off = stock
    page[T::kSwitch] = 1;
    g_fpsGlobal = nullptr;
    assert(callFps() == 777);                       // null timing object: GetFps (its own fallback)
    g_fpsGlobal = g_fpsObj;
    // another thread has its own slot (0): stock while this thread's slot is 2
    HANDLE th = CreateThread(nullptr, 0, [](void* p) -> DWORD {
        Regs r{};
        reinterpret_cast<void (*)(Regs*)>(p)(&r);
        return (DWORD)r.rax;
    }, page + 0x900, 0, nullptr);
    WaitForSingleObject(th, INFINITE);
    DWORD other = 0;
    GetExitCodeThread(th, &other);
    CloseHandle(th);
    assert(other == 120);

    // ---- Gated / Every thunks ----
    auto gated = reinterpret_cast<uint64_t (*)(void*)>(page + L.gated);
    auto every = reinterpret_cast<uint64_t (*)(void*)>(page + L.every);
    void* p = g_comp; memcpy(g_char + 0x3B0, &p, 8);
    p = g_ctrl; memcpy(g_comp + 0x50, &p, 8);
    const int one = 1, two = 2;
    memcpy(g_ctrl + 0x1574, &one, 4);
    g_modeObj[0x1D] = 1;
    auto slotVal = []() { return (uintptr_t)TlsGetValue(g_tls); };
    TlsSetValue(g_tls, (void*)0);
    assert(gated(g_char) == (uintptr_t)g_char && slotVal() == 2);  // half-rate path; jumps on with rcx intact
    assert(every(g_char) == (uintptr_t)g_char && slotVal() == 1);
    g_modeObj[0x1D] = 0;                                            // 60/30 mode: gate passes every frame
    assert(gated(g_char) == (uintptr_t)g_char && slotVal() == 1);
    g_modeObj[0x1D] = 1;
    memcpy(g_ctrl + 0x1574, &two, 4);                               // controller not on the half-rate list
    gated(g_char); assert(slotVal() == 1);
    memcpy(g_ctrl + 0x1574, &one, 4);
    gated(g_char); assert(slotVal() == 2);
    p = nullptr; memcpy(g_comp + 0x50, &p, 8);
    gated(g_char); assert(slotVal() == 1);
    p = g_ctrl; memcpy(g_comp + 0x50, &p, 8);
    p = nullptr; memcpy(g_char + 0x3B0, &p, 8);
    gated(g_char); assert(slotVal() == 1);
    p = g_comp; memcpy(g_char + 0x3B0, &p, 8);
    g_modeGlobal = nullptr;
    gated(g_char); assert(slotVal() == 1);
    g_modeGlobal = g_modeObj;
    gated(g_char); assert(slotVal() == 2);

    // end to end: half-rate step at a true 120 fps for 1 real second = 60 steps; the recast decrement k/fps must total 1 s
    setFps(120);
    double recast = 3.0;
    for (int i = 0; i < 60; ++i) {
        gated(g_char);
        recast -= 1.0 / (float)callFps();
    }
    assert(recast > 1.999 && recast < 2.001);
    every(g_char);  // full-rate (60 cap / ungated): 60 steps of 1/60
    setFps(60);
    recast = 3.0;
    for (int i = 0; i < 60; ++i) recast -= 1.0 / (float)callFps();
    assert(recast > 1.999 && recast < 2.001);

    // ---- Exit thunk (27EC26 epilogue): slot back to 0, rbx = [caller rsp+40h], a timer read after the step is stock ----
    // stub: push rbx ; sub rsp,48h ; mov [rsp+40h],rcx ; xor ebx,ebx ; mov rax,exit ; call rax ; mov rax,rbx ;
    //       add rsp,48h ; pop rbx ; ret
    std::vector<uint8_t> x;
    Put(x, {0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x89, 0x4C, 0x24, 0x40, 0x31, 0xDB});
    Imm(x, 0x48, 0xB8, (uintptr_t)(page + L.exit));
    Put(x, {0xFF, 0xD0, 0x48, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x48, 0x5B, 0xC3});
    memcpy(page + 0xA00, x.data(), x.size());
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    auto stepExit = reinterpret_cast<uint64_t (*)(uint64_t)>(page + 0xA00);
    setFps(120);
    gated(g_char);
    assert(slotVal() == 2 && callFps() == 60);                      // inside the half-rate step: halved
    const uint32_t before = count();
    assert(stepExit(0x1122334455667788ull) == 0x1122334455667788ull);  // the replaced mov rbx,[rsp+40h]
    assert(slotVal() == 0);
    assert(callFps() == 120 && callFps() == 120 && count() == before);  // timer site outside a step: stock, not stale 2
    every(g_char);
    assert(slotVal() == 1);
    stepExit(7);
    assert(slotVal() == 0);
    stepExit(7);                                                     // exit without a setter (gate failed / no AI): stays 0
    assert(slotVal() == 0);

    TlsFree(g_tls);
    VirtualFree(page, 0, MEM_RELEASE);
    printf("PASS aitimer120 thunks: %zu bytes; half-rate step 120 fps -> 60 (k*2/fps), 55 fps -> 27/28 mean %.5f (want %.5f), "
           "full-rate/unset/off/other thread stock, gate replica 7 cases, rcx..r11 kept, 1 s at 120 = 1 s of recast, "
           "step exit clears the slot (stock read after exit), rbx load kept\n",
           L.size, mean, want);
    return 0;
}
