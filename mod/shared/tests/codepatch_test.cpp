// codepatch_test.cpp - mod/shared/codepatch.h vs the per-file copies it replaced (codepatch_old_copies.inc, verbatim), same inputs.
// zig c++ -target x86_64-windows-gnu -std=c++17 -O2 codepatch_test.cpp (Linux: run under Proton wine) or cl /EHsc /O2 codepatch_test.cpp
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "../codepatch.h"
#include "codepatch_old_copies.inc"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static volatile LONG g_stop = 0;
static DWORD WINAPI Spin(void*) { volatile uint64_t x = 0; while (!g_stop) ++x; return 0; }
int main() {
    HANDLE th[3]; for (auto& t : th) t = CreateThread(nullptr, 0, Spin, nullptr, 0, nullptr);
    const uintptr_t lo = (uintptr_t)GetModuleHandleW(nullptr), hi = lo + 0x100000;
    // AllocIn / AllocNear: same block on the same address-space state (free between runs)
    for (size_t sz : {(size_t)4096, (size_t)16384, (size_t)0x10000}) {
        uint8_t* a = old::AllocNear(lo, hi, sz); VirtualFree(a, 0, MEM_RELEASE);
        uint8_t* b = codepatch::AllocNear(lo, hi, sz);
        CHECK(a && a == b); VirtualFree(b, 0, MEM_RELEASE);
        uint8_t* c = old::AllocIn(hi, hi + 0x40000000, sz); VirtualFree(c, 0, MEM_RELEASE);
        uint8_t* d = codepatch::AllocIn(hi, hi + 0x40000000, sz);
        CHECK(c == d); VirtualFree(d, 0, MEM_RELEASE);
    }
    CHECK(old::AllocIn(0x10000, 0x10000, 4096) == codepatch::AllocIn(0x10000, 0x10000, 4096));  // empty range
    // frozen writers on an RX page, 3 spinning threads live
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
    const uint8_t five[5] = {0xE8, 1, 2, 3, 4}, five2[5] = {0xE9, 5, 6, 7, 8};
    CHECK(old::FrozenWriteBytes(page, five, 5)); CHECK(!memcmp(page, five, 5));
    CHECK(codepatch::FrozenWriteBytes(page + 64, five2, 5)); CHECK(!memcmp(page + 64, five2, 5));
    DWORD info = 0; MEMORY_BASIC_INFORMATION mbi; VirtualQuery(page, &mbi, sizeof mbi); CHECK(mbi.Protect == PAGE_EXECUTE_READ);
    old::Write w[4] = {}; for (int i = 0; i < 4; ++i) { w[i].at = page + 128 + 32 * i; w[i].len = 8 + i; memset(w[i].bytes, 0x90 + i, sizeof w[i].bytes); }
    CHECK(old::FrozenWrite(w, 4));
    for (int i = 0; i < 4; ++i) { w[i].at += 1024; memset(w[i].bytes, 0xA0 + i, sizeof w[i].bytes); }
    CHECK(codepatch::FrozenWrite<old::kMaxWrites>(w, 4));
    for (int i = 0; i < 4; ++i) CHECK(!memcmp(w[i].at, w[i].bytes, w[i].len) && !memcmp(w[i].at - 1024, w[i].bytes, w[i].len) == false);
    {   // several writes on one page: the page's own protection comes back (restored first to last it stayed RWX)
        uint8_t* rx = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
        old::Write v[3] = {}; for (int i = 0; i < 3; ++i) { v[i].at = rx + 64 * i; v[i].len = 5; memset(v[i].bytes, 0xCC, sizeof v[i].bytes); }
        CHECK(codepatch::FrozenWrite<old::kMaxWrites>(v, 3));
        VirtualQuery(rx, &mbi, sizeof mbi); CHECK(mbi.Protect == PAGE_EXECUTE_READ);
    }
    CHECK(old::FrozenWrite(w, 5) == codepatch::FrozenWrite<old::kMaxWrites>(w, 5));   // too many: both refuse
    CHECK(old::FrozenWrite(w, -1) == codepatch::FrozenWrite<old::kMaxWrites>(w, -1));
    old::Write bad[1] = {}; bad[0].at = (uint8_t*)0x10; bad[0].len = 4;               // unmapped: both fail at VirtualProtect
    CHECK(old::FrozenWrite(bad, 1) == false && codepatch::FrozenWrite<old::kMaxWrites>(bad, 1) == false);
    CHECK(old::FrozenWriteBytes((uint8_t*)0x10, five, 5) == codepatch::FrozenWriteBytes((uint8_t*)0x10, five, 5));
    // WritePtr: read-only data slot
    void** slot = (void**)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READONLY);
    CHECK(old::WritePtr((uintptr_t)slot, 0x1234) && *slot == (void*)0x1234);
    CHECK(codepatch::WritePtr(slot + 1, (void*)0x5678) && slot[1] == (void*)0x5678);
    VirtualQuery(slot, &mbi, sizeof mbi); CHECK(mbi.Protect == PAGE_READONLY);
    CHECK(old::WritePtr(0x10, 1) == codepatch::WritePtr((void**)0x10, (void*)1));
    // relay bytes
    uint8_t r1[12], r2[12] = {}; r1[0] = 0x48; r1[1] = 0xB8; uint64_t fa = (uint64_t)(uintptr_t)&Spin; memcpy(r1 + 2, &fa, 8); r1[10] = 0xFF; r1[11] = 0xE0;
    codepatch::WriteRelay(r2, (void*)&Spin); CHECK(!memcmp(r1, r2, 12));
    // PatchAtomic / PatchSpin / Patch: same return + same bytes for fit8, fit16, straddle (spin park), too short, unmapped
    uint8_t* cp = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READ);
    uint8_t* ca = cp + 2048;
    const uint8_t pb[5] = {0xB8, 0x11, 0x22, 0x33, 0x44};
    for (size_t off : {(size_t)0, (size_t)3, (size_t)10, (size_t)13, (size_t)14, (size_t)15}) {
        for (size_t len : {(size_t)2, (size_t)5}) {
            const bool o = old::PatchAtomic(cp + 64 * off + off, pb, len), n = codepatch::PatchAtomic(ca + 64 * off + off, pb, len);
            CHECK(o == n); CHECK(!memcmp(cp + 64 * off, ca + 64 * off, 32));
            const bool os = old::Patch(cp + 64 * off + 32 + off, pb, len), ns = codepatch::Patch(ca + 64 * off + 32 + off, pb, len);
            CHECK(os == ns); CHECK(!memcmp(cp + 64 * off + 32, ca + 64 * off + 32, 32));
            const bool fits = off % 8 + len <= 8 || off + len <= 16;
            CHECK(n == fits); CHECK(ns == (fits || (len >= 3 && off % 16 != 15)));  // off 15: even the 2-byte park straddles
        }
    }
    CHECK(!codepatch::PatchSpin(ca + 1022, pb, 2) && !old::PatchSpin(cp + 1022, pb, 2));   // straddle, len < 3: both refuse
    CHECK(old::PatchAtomic((uint8_t*)0x10, pb, 2) == codepatch::PatchAtomic((uint8_t*)0x10, pb, 2));
    VirtualQuery(ca, &mbi, sizeof mbi); CHECK(mbi.Protect == PAGE_EXECUTE_READ);
    // live: a thread keeps calling `mov eax, imm32; ret` placed across a 16-byte line while Patch flips the immediate
    uint8_t* fn = ca + 1024 + 14;
    const uint8_t fA[6] = {0xB8, 1, 0, 0, 0, 0xC3}, fB[6] = {0xB8, 2, 0, 0, 0, 0xC3};
    CHECK(codepatch::FrozenWriteBytes(fn, fA, 6));
    static volatile LONG s_stopCall = 0, s_bad = 0, s_calls = 0;
    struct Caller { static DWORD WINAPI Run(void* f) { auto g = (int (*)())f; while (!s_stopCall) { const int v = g(); if (v != 1 && v != 2) InterlockedIncrement(&s_bad); InterlockedIncrement(&s_calls); } return 0; } };
    HANDLE ct = CreateThread(nullptr, 0, Caller::Run, fn, 0, nullptr);
    while (!s_calls) Sleep(1);  // the caller thread runs before the first flip
    int flips = 0;
    for (int i = 0; i < 2000; ++i) flips += codepatch::Patch(fn, (i & 1) ? fA : fB, 5);
    s_stopCall = 1; WaitForSingleObject(ct, 2000);
    CHECK(flips == 2000); CHECK(s_bad == 0); CHECK(s_calls > 0);
    std::printf("live Patch: %d flips, %ld calls, %ld bad\n", flips, (long)s_calls, (long)s_bad);
    g_stop = 1; WaitForMultipleObjects(3, th, TRUE, 2000); (void)info;
    std::printf("%s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails != 0;
}
