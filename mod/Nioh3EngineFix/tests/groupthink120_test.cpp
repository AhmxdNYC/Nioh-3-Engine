// groupthink120_test.cpp - GroupTimer120 offline proof (no game): the per-tick value vs stock and real time, and the thunk
// run inside a copy of the game's value code at 23D819E (mov ecx,1 ; call ; lea edx,[rcx+1] ; test al,al ; cmovne ecx,edx).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <intrin.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "../../fps120/groupthink120_calc.h"
#include "../../fps120/groupthink120_thunk.h"
#include "../../fps120/groupthink120_retarget.h"

using namespace groupthink120;

static int g_fail = 0;
#define CHECK(c, ...)                         \
    do {                                      \
        if (!(c)) {                           \
            ++g_fail;                         \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
        }                                     \
    } while (0)

// Run `frames` game frames at a steady real fps; the script ticks every frame (30/60) or on one parity (120 mode, gated).
// Returns the counts one gated character adds per real second.
static double Rate(int fps, bool is30, bool is120, int frames, int callsPerTick = 3) {
    Acc a;
    long sum = 0;
    for (int f = 0; f < frames; ++f) {
        const uint8_t parity = (uint8_t)(f & 1);
        if (is120 && parity != 0) continue;  // our character's phase
        int first = -1;
        for (int k = 0; k < callsPerTick; ++k) {
            const int n = Add(a, fps, is30, is120, parity, (uint32_t)f);
            if (first < 0) first = n;
            CHECK(n == first, "same tick different value");
        }
        sum += first;
    }
    return sum / (frames / (double)fps);
}

static int g_ret = 0;
static int g_misaligned = 0;
static int TestFn() {
    if (((uintptr_t)_AddressOfReturnAddress() & 15) != 8) ++g_misaligned;
    return g_ret;
}

int main() {
    // stock values at full speed (VRR off: fps = setting)
    {
        Acc a;
        for (uint32_t t = 0; t < 100; ++t) CHECK(Add(a, 60, false, false, 0, t) == 1, "60 mode");
        Acc b;
        for (uint32_t t = 0; t < 100; ++t) CHECK(Add(b, 30, true, false, 0, t) == 2, "30 mode");
        Acc c;
        for (uint32_t t = 0; t < 100; ++t) CHECK(Add(c, 120, false, true, (uint8_t)(t & 1), t) == 1, "120 mode");
    }
    CHECK(Add(*new Acc, 0, true, false, 0, 1) == 2 && Add(*new Acc, -5, false, true, 0, 1) == 1, "fps <= 0 = stock");
    // real-time rate: 60 counts per second at any real fps
    struct {
        int fps;
        bool is30, is120;
    } cases[] = {{55, false, true}, {120, false, true}, {90, false, true}, {48, false, true},
                 {45, false, false}, {60, false, false}, {25, true, false}, {30, true, false}};
    for (auto& c : cases) {
        const double r = Rate(c.fps, c.is30, c.is120, c.fps * 600);
        CHECK(std::fabs(r - 60.0) < 0.1, "fps %d mode %s: %.3f counts/s", c.fps, c.is120 ? "120" : c.is30 ? "30" : "60", r);
        printf("fps %3d %s-mode: %.3f counts/s (stock %.1f)\n", c.fps, c.is120 ? "120" : c.is30 ? " 30" : " 60", r,
               c.is120 ? c.fps / 2.0 : c.fps * (c.is30 ? 2.0 : 1.0));
    }
    // carry is per parity: the two phases each get 60/s
    {
        Acc a;
        long s0 = 0, s1 = 0;
        for (uint32_t f = 0; f < 55 * 100; ++f) (f & 1 ? s1 : s0) += Add(a, 55, false, true, (uint8_t)(f & 1), f);
        CHECK(std::abs(s0 - 6000) <= 1 && std::abs(s1 - 6000) <= 1, "parity carry %ld %ld", s0, s1);
    }
    // a long hitch is capped
    {
        Acc a;
        CHECK(Add(a, 1, false, true, 0, 1) == kMaxAdd, "cap");
    }
    // mode change resets the carry
    {
        Acc a;
        Add(a, 55, false, true, 0, 1);
        CHECK(Add(a, 60, false, false, 0, 2) == 1, "mode reset");
    }

    // thunk inside the game's value code (rsp 16-aligned at the call like in 23D8178)
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    const auto L = groupthink120_thunk::Build(page + 0x800, (uintptr_t)&TestFn);
    CHECK(L.codeEnd <= groupthink120_thunk::kUnwind, "code overlaps unwind");
    uint8_t* s = page;
    const uint8_t pre[] = {0x48, 0x83, 0xEC, 0x08, 0xB9, 0x01, 0x00, 0x00, 0x00, 0xE8};  // sub rsp,8 ; mov ecx,1 ; call
    memcpy(s, pre, sizeof pre);
    const int32_t rel = (int32_t)((page + 0x800) - (s + sizeof pre + 4));
    memcpy(s + sizeof pre, &rel, 4);
    const uint8_t post[] = {0x8D, 0x51, 0x01, 0x84, 0xC0, 0x0F, 0x45, 0xCA,  // game bytes after the call
                            0x8B, 0xC1, 0x48, 0x83, 0xC4, 0x08, 0xC3};       // mov eax,ecx ; add rsp,8 ; ret
    memcpy(s + sizeof pre + 4, post, sizeof post);
    RUNTIME_FUNCTION fn = {(DWORD)L.code, (DWORD)L.codeEnd, (DWORD)L.unwind};
    CHECK(RtlAddFunctionTable(&fn, 1, (DWORD64)(page + 0x800)), "unwind registration");
    FlushInstructionCache(GetCurrentProcess(), page, 4096);
    auto run = (int (*)())page;
    const int vals[] = {0, 1, 2, 3, 7, 30};
    for (int v : vals) {
        g_ret = v;
        const int got = run();
        CHECK(got == v, "thunk value %d -> %d", v, got);
    }
    CHECK(g_misaligned == 0, "C function entered with a misaligned stack");
    // unwind lookup resolves the thunk
    DWORD64 img = 0;
    CHECK(RtlLookupFunctionEntry((DWORD64)(page + 0x800 + 6), &img, nullptr) != nullptr, "unwind lookup");

    // RetargetCall: the call site's offset in its 16-byte line decides how it is written. v2.02 +23D81A3 (3), 3.00.01
    // +265A8C7 (7): whole call; 3.00.02 +265BE5F (15): rel32 only (was "call write failed"); 13: neither fits -> frozen
    {
        uint8_t* buf = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        struct Case { int off; RetargetHow want; } rcases[] = {{0x1A3 % 16 + 0x40, kRetargetWhole}, {0x8C7 % 16 + 0x80, kRetargetWhole},
                                                         {0xE5F % 16 + 0xC0, kRetargetRel32}, {0x10D, kRetargetFrozen}};
        for (const Case& c : rcases) {
            uint8_t* site = buf + c.off;
            memset(site - 8, 0x90, 32);
            const uint8_t stock[5] = {0xE8, 0x50, 0x67, 0xE3, 0xFD};
            memcpy(site, stock, 5);
            const uintptr_t to = (uintptr_t)buf + 0x800;
            const RetargetHow how = RetargetCall((uintptr_t)site, to);
            int32_t newRel = 0;
            memcpy(&newRel, site + 1, 4);
            CHECK(how == c.want, "offset %X: how %d, want %d", c.off, (int)how, (int)c.want);
            CHECK(site[0] == 0xE8 && (uintptr_t)site + 5 + newRel == to, "offset %X: call does not reach the thunk", c.off);
            CHECK(site[-1] == 0x90 && site[5] == 0x90, "offset %X: neighbours touched", c.off);
        }
        uint8_t* notcall = buf + 0x200;
        notcall[0] = 0x90;
        CHECK(RetargetCall((uintptr_t)notcall, (uintptr_t)buf + 0x800) == kRetargetFailed && notcall[0] == 0x90, "non-call written");
        VirtualFree(buf, 0, MEM_RELEASE);
    }

    printf(g_fail ? "groupthink120_test: %d FAILED\n" : "groupthink120_test: PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
