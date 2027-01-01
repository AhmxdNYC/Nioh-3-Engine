// propplaces_test.cpp - the replaced instructions run for real beside the game's own, the number in the code (stock, Engine Fix's LC),
// and when the bigger number counts. No game.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <initializer_list>
#include "../propplaces_calc.h"
#include "../propsteps.h"

using namespace propplaces;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// out: [0] the number (r15), [1] places taken (rax), then the game's own next lines: [2] how many it may take now (rcx)
using Fn = void (*)(uint64_t flag, uint64_t bytes, uint64_t* out);
static uint8_t* Body(uint8_t* p, std::initializer_list<int> b) { for (const int v : b) *p++ = (uint8_t)v; return p; }

int main() {
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!page) return 1;
    uint8_t *stock = page, *ours = page + 256, *stub = page + 512;
    volatile uint64_t* number = (volatile uint64_t*)(page + 4096);
    uint8_t* sites[2] = {};
    for (int i = 0; i < 2; ++i) {
        uint8_t* p = i ? ours : stock;
        p = Body(p, {0x41, 0x57, 0x4D, 0x8B, 0xD0, 0x48, 0x8B, 0xC2, 0x48, 0xF7, 0xD9, 0x4D, 0x1B, 0xFF});  // push r15 / mov r10,r8 / mov rax,rdx / neg rcx / sbb r15,r15
        sites[i] = p;
        memcpy(p, kSite, kSiteLen);
        p += kSiteLen;
        // mov rcx,r15 / cmp r15,rax / jbe +3 / sub rcx,rax / mov [r10],r15 / mov [r10+8],rax / mov [r10+10h],rcx / pop r15 / ret
        Body(p, {0x49, 0x8B, 0xCF, 0x4C, 0x3B, 0xF8, 0x76, 0x03, 0x48, 0x2B, 0xC8, 0x4D, 0x89, 0x3A, 0x49, 0x89, 0x42, 0x08, 0x49, 0x89, 0x4A, 0x10, 0x41, 0x5F, 0xC3});
    }
    CHECK(InCode(sites[0]) == 10);
    const size_t n = Emit(stub, 256, (uint64_t)stub, (uint64_t)number, (uint64_t)(sites[1] + kSiteLen));
    CHECK(n == 29);
    CHECK(Emit(stub, 28, (uint64_t)stub, (uint64_t)number, (uint64_t)sites[1]) == 0);
    CHECK(Emit(page + 1024, 256, (uint64_t)(page + 1024), (uint64_t)number + (1ull << 33), (uint64_t)sites[1]) == 0);
    memset(sites[1], 0x90, kSiteLen);
    sites[1][0] = 0xE9;
    const int32_t rel = (int32_t)(stub - (sites[1] + 5));
    memcpy(sites[1] + 1, &rel, 4);
    CHECK(InCode(sites[1]) == 0);

    // at 10: the same as the game's own for every case; above: that number, the start flag still gives 1
    for (const int now : {10, 11, 24, 32}) {
        *number = (uint64_t)now;
        for (const uint64_t flag : {0ull, 1ull, 255ull})
            for (uint64_t taken = 0; taken < 60; ++taken) {
                uint64_t a[3] = {}, b[3] = {};
                ((Fn)stock)(flag, taken * 16, a);
                ((Fn)ours)(flag, taken * 16, b);
                if (now == 10 || flag) CHECK(memcmp(a, b, sizeof a) == 0);
                else CHECK(b[0] == (uint64_t)now && b[1] == taken && b[2] == (taken < (uint64_t)now ? now - taken : now));
            }
    }

    // the number in the code, with every LC Engine Fix allows
    for (int c = 11; c <= 64; ++c) {
        uint8_t lc[kSiteLen];
        memcpy(lc, kSite, sizeof lc);
        lc[3] = (uint8_t)(1 - c);
        lc[11] = (uint8_t)c;
        CHECK(InCode(lc) == c);
        lc[3] ^= 1;
        CHECK(InCode(lc) == 0);
    }

    CHECK(Wanted(0) == 0 && Wanted(-5) == 0 && Wanted(1) == 0 && Wanted(10) == 0 && Wanted(11) == 11 && Wanted(24) == 24 && Wanted(900) == kMost);
    CHECK(kMost + 10 + 15 <= propsteps::kMaxPlaces);  // the log lines can count all that can be in use

    Turn t;
    CHECK(t.Next(false, false, 24) == 10 && t.Next(true, false, 24) == 10);  // title menu, before the first load
    CHECK(t.Next(true, true, 24) == 10 && t.Next(true, false, 24) == 24);    // first load, then play
    CHECK(t.Next(true, true, 24) == 10 && t.Next(true, false, 24) == 24);    // travel
    CHECK(t.Next(false, false, 24) == 10);                                   // the game is closing

    std::printf(g_fail ? "propplaces_test: %d FAILED\n" : "propplaces_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
