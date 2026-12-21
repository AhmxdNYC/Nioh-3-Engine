// aitimer120_test.cpp - runs the emitted AiTimer120 thunks (src/aitimer120_thunk.h) against a fake game.
// cl /nologo /EHsc /std:c++17 /W4 tests\aitimer120_test.cpp && aitimer120_test.exe
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../fps120/aitimer120_thunk.h"
#include "../../fps120/aistepreal_calc.h"
#include <cmath>
#include <random>
#include <intrin.h>

namespace T = aitimer120_thunk;

alignas(16) static uint8_t g_modeObj[0x40];
alignas(16) static uint8_t g_fpsObj[0x700];
static void* g_modeGlobal = g_modeObj;
static void* g_fpsGlobal = g_fpsObj;
alignas(16) static uint8_t g_char[0x400], g_comp[0x60], g_ctrl[0x1600];
// the two per-thread slots, as in aitimer120.cpp (static TLS of this exe, reached by the thunks via gs:[58h][_tls_index])
struct TSlots { uint64_t interval, stepInt, stepReal; };
static thread_local TSlots t_s = {0, 0, 0};
extern "C" unsigned long _tls_index;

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
    // report 200 (#174992): take every TEB TlsSlot (index < 64) first, as other DLLs did in that player's game; the
    // thunks must not need one
    std::vector<DWORD> taken;
    for (;;) {
        const DWORD i = TlsAlloc();
        assert(i != TLS_OUT_OF_INDEXES);
        taken.push_back(i);
        if (i >= 64) break;
    }
    const uintptr_t* tlsArr = (const uintptr_t*)__readgsqword(0x58);
    const T::Slots slot = T::ThreadSlots(_tls_index, tlsArr[_tls_index], &t_s.interval, &t_s.stepInt);
    assert(slot.ok && slot.stepInt == slot.interval + 8);
    assert(!T::ThreadSlots(_tls_index, 0, &t_s.interval, &t_s.stepInt).ok);
    assert(!T::Build(page, 0, 0, 0, 0, T::Slots{}).ok);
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
    auto setFps = [](int v) { memcpy(g_fpsObj + 0x61C, &v, 4); };
    auto count = [&]() { return *(volatile uint32_t*)(page + T::kCount); };

    // ---- Fps thunk ----
    setFps(120);
    t_s.interval = 0;
    assert(callFps() == 120);                       // slot unset (not inside an AI step) = stock
    t_s.interval = 1;
    assert(callFps() == 120 && count() == 0);       // full-rate step = stock
    t_s.interval = 2;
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
    memcpy(g_ctrl + 0x15A4, &one, 4);
    g_modeObj[0x1D] = 1;
    auto slotVal = []() { return (uintptr_t)t_s.interval; };
    t_s.interval = 0;
    assert(gated(g_char) == (uintptr_t)g_char && slotVal() == 2);  // half-rate path; jumps on with rcx intact
    assert(every(g_char) == (uintptr_t)g_char && slotVal() == 1);
    g_modeObj[0x1D] = 0;                                            // 60/30 mode: gate passes every frame
    assert(gated(g_char) == (uintptr_t)g_char && slotVal() == 1);
    g_modeObj[0x1D] = 1;
    memcpy(g_ctrl + 0x15A4, &two, 4);                               // controller not on the half-rate list
    gated(g_char); assert(slotVal() == 1);
    memcpy(g_ctrl + 0x15A4, &one, 4);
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

    // ---- #196781: [General] AiApproachReal gates only the +273EBE approach-rate site (aistepreal::RateGate) ----
    {
        namespace R = aistepreal;
        assert(R::RateGate(1, 3, true) == 0);   // default: installed
        assert(R::RateGate(7, 3, true) == 0);   // any non-zero = on
        assert(R::RateGate(0, 3, true) == 1);   // A/B off: skipped by the key even with all sites and bytes good
        assert(R::RateGate(0, 2, false) == 1);  // the key wins the log reason
        assert(R::RateGate(1, 2, true) == 2);   // not all 3 truncation sites: stock (IntB feeds its jle)
        assert(R::RateGate(1, 0, true) == 2);
        assert(R::RateGate(1, 3, false) == 3);  // bytes differ / no thunk
        printf("PASS AiApproachReal gate: 1 -> installed, 0 -> skipped by key, <3 sites / bad bytes -> stock\n");
    }

    // ---- AiStepReal: RealStep / Whole (aistepreal_calc.h) ----
    {
        namespace R = aistepreal;
        assert(R::RealStep(1.0f, 0.8108f, 2) == 2.0f * 0.8108f);  // half-rate step = 2 frames
        assert(R::RealStep(1.0f, 0.8108f, 1) == 1.0f && R::RealStep(1.18f, 1.18f, 0) == 1.18f);  // others: the game's
        assert(R::RealStep(1.0f, 0.0f, 2) == 1.0f && R::RealStep(1.0f, NAN, 2) == 1.0f);           // bad per-frame: stock
        static R::Ent tab[R::kTab];
        int k1 = 0, k2 = 0;
        // 1 real second at each setting: whole units must total 60 (+-1), every fps and pacing
        auto second = [&](void* key, float perFrame, int frames, int every, uint32_t t0) {
            int sum = 0;
            for (int f = 0; f < frames; f += every) sum += R::Whole(tab, key, (float)every * perFrame, t0);
            return sum;
        };
        int s1 = second(&k1, 60.0f / 51, 51, 1, 1000);   // 60 cap, 51 fps: stock truncation gives 51
        assert(s1 >= 59 && s1 <= 61);
        int s2 = second(&k2, 60.0f / 74, 74, 2, 1000);   // 120 cap, 74 fps, half rate: stock gives 37
        assert(s2 >= 59 && s2 <= 61);
        int k3 = 0, s3 = second(&k3, 0.5f, 120, 2, 1000); // true 120 fps half rate: 1 per step = stock
        assert(s3 == 60);
        int k4 = 0, s4 = second(&k4, 60.0f / 150, 150, 2, 1000);  // uncapped 150 fps: 0.8 per step
        assert(s4 >= 59 && s4 <= 61);
        int k5 = 0, s5 = second(&k5, 1.0f, 60, 1, 1000);  // 60 fps: 1 per frame = stock
        assert(s5 == 60);
        // uneven pacing: random frame times 4..40 ms for 10 s, half rate; units must track real time
        std::mt19937 rng(193);
        std::uniform_real_distribution<float> ms(4.0f, 40.0f);
        int k6 = 0, s6 = 0;
        double t = 0;
        while (t < 10000.0) {
            const float fa = ms(rng), fb = ms(rng);
            t += fa + fb;
            s6 += R::Whole(tab, &k6, 60.0f * fa / 1000.0f + 60.0f * fb / 1000.0f, 2000);
        }
        assert(std::fabs(s6 - t * 0.06) <= 1.0);
        // negative / NaN: the game's truncation, carry untouched
        assert(R::Whole(tab, &k6, -2.5f, 2000) == -2);
        // stale entry is taken over after 10 s; a fresh key never sees another key's carry
        R::Ent tab1[R::kTab] = {};
        int ka = 0, kb = 0;
        R::Whole(tab1, &ka, 0.75f, 0);
        assert(R::Whole(tab1, &kb, 0.75f, 100) == 0 && R::Whole(tab1, &kb, 0.75f, 200) == 1);
        assert(R::Whole(tab1, &ka, 0.75f, 300) == 1);  // ka kept its 0.75
        printf("PASS aistepreal calc: 60cap@51 %d, 120cap@74 %d, 120@120 %d, uncapped@150 %d, 60@60 %d units/s; uneven 10 s %d vs %.1f\n",
               s1, s2, s3, s4, s5, s6, t * 0.06);
    }

    // ---- AiStepReal thunks IntA/IntB/IntC ----
    {
        uint8_t* pg = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        const T::Layout M = T::Build(pg, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot, true);
        assert(M.ok && M.intA == T::kIntA && M.intB == T::kIntB && M.intC == T::kIntC && M.size <= T::kEnd);
        const T::Layout N0 = T::Build(pg + 0x400, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot);
        assert(N0.ok && N0.intA == 0);  // no second slot: no int thunks
        T::Build(pg, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot, true);
        // stubs (rcx = float*, rdx = out*, r8 = int* for eax): load the source xmm, call the thunk, store the result
        std::vector<uint8_t> va, b2, c2;
        Put(va, {0x41, 0x54, 0x48, 0x83, 0xEC, 0x20, 0xF3, 0x44, 0x0F, 0x7F, 0x24, 0x24, 0xF3, 0x44, 0x0F, 0x10, 0x21});
        Imm(va, 0x48, 0xB8, (uintptr_t)(pg + M.intA));
        Put(va, {0xFF, 0xD0, 0x44, 0x89, 0x22, 0xF3, 0x44, 0x0F, 0x6F, 0x24, 0x24, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5C, 0xC3});
        // IntB targets r15d in DLC2 (save/restore r15, store r15d to [rdx])
        Put(b2, {0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0xF3, 0x0F, 0x7F, 0x34, 0x24, 0xF3, 0x0F, 0x10, 0x31});
        Imm(b2, 0x48, 0xB8, (uintptr_t)(pg + M.intB));
        Put(b2, {0xFF, 0xD0, 0x44, 0x89, 0x3A, 0xF3, 0x0F, 0x6F, 0x34, 0x24, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5F, 0xC3});
        Put(c2, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xF3, 0x0F, 0x10, 0x09, 0x41, 0x8B, 0x00});
        Imm(c2, 0x49, 0xBB, (uintptr_t)(pg + M.intC));
        Put(c2, {0x41, 0xFF, 0xD3, 0x89, 0x32, 0x0F, 0x9F, 0xC0, 0x88, 0x42, 0x04, 0x48, 0x83, 0xC4, 0x20, 0x5E, 0xC3});
        memcpy(pg + 0x800, va.data(), va.size());
        memcpy(pg + 0x880, b2.data(), b2.size());
        memcpy(pg + 0x900, c2.data(), c2.size());
        FlushInstructionCache(GetCurrentProcess(), pg, 4096);
        auto runA = reinterpret_cast<void (*)(const float*, int32_t*)>(pg + 0x800);
        auto runB = reinterpret_cast<void (*)(const float*, int32_t*)>(pg + 0x880);
        auto runC = reinterpret_cast<void (*)(const float*, int32_t*, const int*)>(pg + 0x900);
        const float f = 1.62f;
        int32_t out[2] = {};
        const int pos = 5, zero = 0, neg = -3;
        t_s.stepInt = 0;  // slot empty: the game's truncation
        runA(&f, out); assert(out[0] == 1);
        runB(&f, out); assert(out[0] == 1);
        runC(&f, out, &pos); assert(out[0] == 1 && (out[1] & 0xFF) == 1);   // test eax,eax ; jg taken for 5
        runC(&f, out, &zero); assert(out[0] == 1 && (out[1] & 0xFF) == 0);
        t_s.stepInt = (1ull << 32) | 2u;  // AiStepReal wrote 2 whole units
        runA(&f, out); assert(out[0] == 2);
        runB(&f, out); assert(out[0] == 2);
        runC(&f, out, &pos); assert(out[0] == 2 && (out[1] & 0xFF) == 1);
        runC(&f, out, &neg); assert(out[0] == 2 && (out[1] & 0xFF) == 0);
        t_s.stepInt = 1ull << 32;         // 0 whole units (fraction carried): 0, not the truncation
        runA(&f, out); assert(out[0] == 0);
        // Exit clears both slots
        std::vector<uint8_t> x2;
        Put(x2, {0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x89, 0x4C, 0x24, 0x40, 0x31, 0xDB});
        Imm(x2, 0x48, 0xB8, (uintptr_t)(pg + M.exit));
        Put(x2, {0xFF, 0xD0, 0x48, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x48, 0x5B, 0xC3});
        memcpy(pg + 0xA00, x2.data(), x2.size());
        FlushInstructionCache(GetCurrentProcess(), pg, 4096);
        t_s.interval = 2;
        assert(reinterpret_cast<uint64_t (*)(uint64_t)>(pg + 0xA00)(9) == 9);
        assert(t_s.interval == 0 && t_s.stepInt == 0);
        runA(&f, out); assert(out[0] == 1);  // after the step: stock again
        // Real: r9 survives a callee that clobbers it (the game keeps r9 live across 27EC38), xmm0 = the callee's result,
        // and the unwind entry is found for an address inside it.
        {
            std::vector<uint8_t> cl, rs;
            Put(cl, {0x4D, 0x31, 0xC9, 0xB8, 0x00, 0x00, 0x20, 0x40, 0x66, 0x0F, 0x6E, 0xC0, 0xC3});  // xor r9,r9 ; xmm0 = 2.5f ; ret
            memcpy(pg + 0xB00, cl.data(), cl.size());
            const uintptr_t clobber = (uintptr_t)(pg + 0xB00);
            memcpy(pg + T::kPReal, &clobber, 8);
            Put(rs, {0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCB});
            Imm(rs, 0x49, 0xB9, 0x1122334455667788ull);
            Imm(rs, 0x48, 0xB8, (uintptr_t)(pg + M.real));
            Put(rs, {0xFF, 0xD0, 0x4C, 0x89, 0x0B, 0xF3, 0x0F, 0x11, 0x43, 0x08, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3});
            memcpy(pg + 0xB40, rs.data(), rs.size());
            FlushInstructionCache(GetCurrentProcess(), pg, 4096);
            uint64_t res[2] = {};
            reinterpret_cast<void (*)(uint64_t*)>(pg + 0xB40)(res);
            float got;
            memcpy(&got, &res[1], 4);
            assert(res[0] == 0x1122334455667788ull && got == 2.5f);
            assert(M.real == T::kReal && M.realEnd > M.real && M.realEnd <= T::kRealUnwind && M.realUnwind == T::kRealUnwind);
            RUNTIME_FUNCTION rf = {(DWORD)M.real, (DWORD)M.realEnd, (DWORD)M.realUnwind};
            const BOOLEAN added = RtlAddFunctionTable(&rf, 1, (DWORD64)pg);
            assert(added);
            DWORD64 ib = 0;
            const PRUNTIME_FUNCTION found = RtlLookupFunctionEntry((DWORD64)(pg + M.real + 8), &ib, nullptr);
            assert(found != nullptr && ib == (DWORD64)pg);
            RtlDeleteFunctionTable(&rf);
            printf("PASS aistepreal Real thunk: r9 kept across a clobbering callee, xmm0 returned, unwind entry registered\n");
        }
        VirtualFree(pg, 0, MEM_RELEASE);
        printf("PASS aistepreal thunks: IntA/IntB/IntC give the carried units inside a step, the truncation outside, "
               "IntC keeps test eax,eax flags, Exit clears both slots\n");
    }

    // ---- GH #219: the approach-rate divide (2732B8 +273EB9: d / n) over the step's real length ----
    {
        namespace R = aistepreal;
        // 1. pure: closing speed v (distance units per 1/60 s) seen through the game's divide at each cap / fps.
        //    stock = VRR on, no AiStepReal (n = 1 per step); real = AiStepReal whole units (v1.8.72..1.8.98); fix = RealRate.
        struct Cmp { double lo[3], hi[3]; };
        auto run = [&](float fps, int framesPerStep, int stockN, int v) {
            static R::Ent tab[R::kTab];
            memset(tab, 0, sizeof tab);
            int key = 0;
            const float s = (float)framesPerStep * 60.0f / fps;  // RealStep: the step's real length in 1/60 s units
            Cmp cm{{1e9, 1e9, 1e9}, {-1e9, -1e9, -1e9}};
            for (int i = 0; i < 600; ++i) {
                const int d = (int)std::lround(v * (double)s);  // distance change over the step
                const int n = R::Whole(tab, &key, s, 1000);
                const int e[3] = {R::StockRate(d, stockN), R::StockRate(d, n), R::RealRate(d, n, s)};
                for (int k = 0; k < 3; ++k) {
                    const double r = (double)e[k] / v;
                    if (r < cm.lo[k]) cm.lo[k] = r;
                    if (r > cm.hi[k]) cm.hi[k] = r;
                }
            }
            return cm;
        };
        const int v = 30;
        const Cmp c65 = run(65.0f, 2, 1, v), c95 = run(95.0f, 2, 1, v), c120 = run(120.0f, 2, 1, v), c60 = run(60.0f, 1, 1, v),
                  c50 = run(50.0f, 1, 1, v), c30 = run(30.0f, 1, 2, v);
        // the defect: 120 cap below 120 fps, stock VRR reads x1.85 / x1.26 every step, AiStepReal x0.92..x1.85 / x0.63..x1.26
        assert(c65.lo[0] > 1.8 && c95.lo[0] > 1.2);
        assert(c65.hi[1] > 1.8 && c65.lo[1] < 0.95 && c95.hi[1] > 1.2 && c95.lo[1] < 0.65);
        // the fix: the true speed within 1 unit at every cap and fps (truncation of d / length)
        for (const Cmp* cp : {&c65, &c95, &c120, &c60, &c50, &c30}) assert(cp->lo[2] >= (v - 1.0) / v && cp->hi[2] <= 1.0 + 1e-9);
        // full-speed caps: exactly the game's own value
        assert(c120.lo[2] == 1.0 && c60.lo[2] == 1.0 && c30.lo[2] == 1.0 && c120.lo[1] == 1.0 && c60.lo[1] == 1.0);
        assert(R::RealRate(30, 1, 1.008f) == 30 && R::RealRate(61, 2, 2.004f) == 30);  // VRR +-1 fps around a cadence: stock
        assert(R::RealRate(50, 1, 0.5f) == 50 && R::RealRate(-50, 1, NAN) == -50);   // <= 1 unit / NaN: stock
        assert(R::RealRate(-55, 2, 1.846f) == -29);                                   // receding: truncates toward 0 like idiv

        // 2. the Rate thunk == RealRate bit for bit, slot empty = the game's idiv, Exit clears the slot
        const T::Slots slot3 = T::ThreadSlots(_tls_index, tlsArr[_tls_index], &t_s.interval, &t_s.stepInt, &t_s.stepReal);
        assert(slot3.ok && slot3.stepReal == slot3.stepInt + 8);
        assert(!T::ThreadSlots(_tls_index, tlsArr[_tls_index], &t_s.interval, &t_s.stepInt, &t_s.stepInt).ok);
        uint8_t* pg = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        const T::Layout M = T::Build(pg, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot3, true);
        assert(M.ok && M.rate == T::kRate && M.size <= T::kEnd && M.intB == T::kIntB);
        const T::Layout M2 = T::Build(pg + 0x400, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot, true);
        assert(M2.ok && M2.rate == 0);  // no third slot: no Rate thunk
        T::Build(pg, (uintptr_t)&g_modeGlobal, (uintptr_t)&g_fpsGlobal, (uintptr_t)getFps, (uintptr_t)step, slot3, true);
        // stub int run(int d /*ecx*/, int n /*edx*/): push r15 ; sub rsp,20h ; mov r15d,edx ; call Rate ; mov eax,ecx ; ...
        std::vector<uint8_t> rs;
        Put(rs, {0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x41, 0x89, 0xD7});
        Imm(rs, 0x48, 0xB8, (uintptr_t)(pg + M.rate));
        Put(rs, {0xFF, 0xD0, 0x89, 0xC8, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5F, 0xC3});
        memcpy(pg + 0x800, rs.data(), rs.size());
        FlushInstructionCache(GetCurrentProcess(), pg, 4096);
        auto rate = reinterpret_cast<int (*)(int, int)>(pg + 0x800);
        auto setReal = [](float x) {
            uint32_t u;
            memcpy(&u, &x, 4);
            t_s.stepReal = (1ull << 32) | u;
        };
        t_s.stepReal = 0;  // not inside an AI step: the game's idiv
        assert(rate(37, 1) == 37 && rate(37, 2) == 18 && rate(-37, 2) == -18 && rate(37, 3) == 12);
        std::mt19937 rng2(219);
        std::uniform_int_distribution<int> dd(-4000, 4000), nn(1, 3);
        std::uniform_real_distribution<float> ss(0.25f, 3.5f);
        int checked = 0, divided = 0;
        for (int i = 0; i < 200000; ++i) {
            const int d = dd(rng2), n = nn(rng2);
            float rx = ss(rng2);
            if (i % 7 == 0) rx = (float)n + (i % 2 ? 0.01f : -0.019f);  // around the stock cadences
            if (i % 997 == 0) rx = NAN;
            setReal(rx);
            const int got = rate(d, n), exp = R::RealRate(d, n, rx);
            assert(got == exp);
            divided += exp != R::StockRate(d, n);
            ++checked;
        }
        setReal(1.846f);
        assert(rate(55, 2) == 29 && rate(55, 1) == 29);  // 65 fps half-rate step: same speed whatever n the carry gave
        // Exit clears the step-real slot
        std::vector<uint8_t> x2;
        Put(x2, {0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x89, 0x4C, 0x24, 0x40, 0x31, 0xDB});
        Imm(x2, 0x48, 0xB8, (uintptr_t)(pg + M.exit));
        Put(x2, {0xFF, 0xD0, 0x48, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x48, 0x5B, 0xC3});
        memcpy(pg + 0xA00, x2.data(), x2.size());
        FlushInstructionCache(GetCurrentProcess(), pg, 4096);
        assert(reinterpret_cast<uint64_t (*)(uint64_t)>(pg + 0xA00)(9) == 9);
        assert(t_s.stepReal == 0 && t_s.stepInt == 0 && t_s.interval == 0);
        assert(rate(55, 2) == 27);  // after the step: the game's idiv again
        VirtualFree(pg, 0, MEM_RELEASE);
        printf("PASS GH #219 approach rate (speed read / true speed): 120cap@65 stock x%.2f, AiStepReal x%.2f..x%.2f, fix x%.2f..x%.2f; "
               "120cap@95 stock x%.2f, AiStepReal x%.2f..x%.2f, fix x%.2f..x%.2f; 120@120 / 60@60 / 30cap@30 fix x%.2f / x%.2f / x%.2f "
               "(= game); Rate thunk == RealRate on %d cases (%d divided by the real length), Exit clears the slot\n",
               c65.lo[0], c65.lo[1], c65.hi[1], c65.lo[2], c65.hi[2], c95.lo[0], c95.lo[1], c95.hi[1], c95.lo[2], c95.hi[2],
               c120.lo[2], c60.lo[2], c30.lo[2], checked, divided);
    }

    const size_t nTaken = taken.size();
    const unsigned long lastIdx = taken.back();
    for (DWORD i : taken) TlsFree(i);
    VirtualFree(page, 0, MEM_RELEASE);
    printf("PASS aitimer120 thunks: %zu bytes; half-rate step 120 fps -> 60 (k*2/fps), 55 fps -> 27/28 mean %.5f (want %.5f), "
           "full-rate/unset/off/other thread stock, gate replica 7 cases, rcx..r11 kept, 1 s at 120 = 1 s of recast, "
           "step exit clears the slot (stock read after exit), rbx load kept; all TEB TlsSlots taken "
           "(%zu TlsAlloc, last index %lu >= 64)\n",
           L.size, mean, want, nTaken, lastIdx);
    return 0;
}
