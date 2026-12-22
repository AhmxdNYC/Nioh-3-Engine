// padmap_harness.cpp - PadListGuard map-miss cave (GitHub #96) offline test. Not a game test.
//   padmap_harness.exe <Nioh3.dump.exe>   -> ALL OK, exit 0
// 1. Dump checks: at() miss path bytes at kAtMiss (lea rcx,[msg] ; call thrower), msg == "invalid unordered_map<K, T> key",
//    every kAtCalls entry is `call kAtFn`, and kAtFn is reached from the miss path's function.
// 2. Runs the cave built by BuildMapMiss: a caller in the table gets a zeroed scratch value (dirty scratch is re-zeroed),
//    callee-saved registers and rsp intact, counter +1; a caller NOT in the table reaches the original thrower with rcx = msg.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../crash_guards/padguard_cave.h"
#include "../../shared/gamerva.h"

using namespace padguard_cave;

namespace {
int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

CONTEXT g_ctx;
volatile int g_phase = 0;
volatile uintptr_t g_msgSeen = 0;
extern "C" void Thrower(uintptr_t msg) {  // stands in for the thrower (throws std::out_of_range in the game)
    g_msgSeen = msg;
    g_phase = 2;
    RtlRestoreContext(&g_ctx, nullptr);
}
}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const char* dump = argc > 1 ? argv[1] : "re\\Nioh3.dump.exe";
    FILE* f = fopen(dump, "rb");
    if (!f) {
        printf("FAIL cannot open %s\n", dump);
        return 2;
    }
    std::vector<uint8_t> d;
    _fseeki64(f, 0, SEEK_END);
    d.resize((size_t)_ftelli64(f));
    _fseeki64(f, 0, SEEK_SET);
    fread(d.data(), 1, d.size(), f);
    fclose(f);
    const uintptr_t B = (uintptr_t)d.data();
    // every address by pattern, like the mod on a version it does not know
    gamerva::Init(B, false, nullptr);
    const uint32_t atFn = Grva(padguard_cave::kAtFn), atMiss = Grva(padguard_cave::kAtMiss), at2Fn = Grva(padguard_cave::kAt2Fn),
                   at2Miss = Grva(padguard_cave::kAt2Miss);
    uint32_t atCalls[kNumAtCalls], at2Calls[kNumAt2Calls];
    for (int i = 0; i < kNumAtCalls; ++i) atCalls[i] = Grva(padguard_cave::kAtCalls[i]);
    for (int i = 0; i < kNumAt2Calls; ++i) at2Calls[i] = Grva(padguard_cave::kAt2Calls[i]);
    if (!atFn || !atMiss || !at2Fn || !at2Miss) return printf("FAIL: at() not found\n"), 1;

    // 1. dump
    CHECK(d[atMiss] == 0x48 && d[atMiss + 1] == 0x8D && d[atMiss + 2] == 0x0D && d[atMiss + 7] == 0xE8, "atMiss is not lea rcx ; call");
    int32_t disp;
    memcpy(&disp, d.data() + atMiss + 3, 4);
    const uintptr_t msgRva = atMiss + 7 + disp;
    CHECK(strcmp((const char*)d.data() + msgRva, "invalid unordered_map<K, T> key") == 0, "msg string at %zX", (size_t)msgRva);
    const uintptr_t thrower = CallTarget(B + atMiss + 7);
    const bool inlined = d[atCalls[kNumAtCalls - 1]] != 0xE8;  // 3.00.x: the last caller has its own copy of at()
    for (int i = 0; i < kNumAtCalls - (inlined ? 1 : 0); ++i) {
        CHECK(d[atCalls[i]] == 0xE8 && CallTarget(B + atCalls[i]) - B == atFn, "call %X is not call at()", atCalls[i]);
    }
    // every jump into the miss path comes from inside at() or its cold block (je 4316F9): count `je/jmp rel32` + `je rel8`
    const auto* nt = (const IMAGE_NT_HEADERS64*)(d.data() + ((const IMAGE_DOS_HEADER*)d.data())->e_lfanew);
    const size_t codeEnd = IMAGE_FIRST_SECTION(nt)->VirtualAddress + (size_t)IMAGE_FIRST_SECTION(nt)->Misc.VirtualSize;
    int into = 0;
    for (size_t a = 0x1000; a + 6 < d.size() && a < codeEnd; ++a) {
        if (d[a] == 0x0F && d[a + 1] == 0x84) {
            int32_t r;
            memcpy(&r, &d[a + 2], 4);
            if (a + 6 + (intptr_t)r == atMiss) ++into;
        } else if (d[a] == 0x74 && a + 2 + (int8_t)d[a + 1] == atMiss) {
            ++into;
        }
    }
    printf("jumps into the at() miss path: %d\n", into);
    CHECK(into >= 2, "expected the two je of at() into its miss path");

    // 2. run the cave
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    memset(page, 0xCC, 0x2000);
    memset(page + kMapScratch, 0, kMapScratchLen);
    memset(page + kMapCounter, 0, 4);
    uint8_t* stubs = page + 0x1000;
    // atStub (0x1000): sub rsp,28h ; mov rax, cave ; jmp rax   (at()'s frame, then its miss path)
    uint8_t* at = stubs;
    size_t n = 0;
    at[n++] = 0x48, at[n++] = 0x83, at[n++] = 0xEC, at[n++] = 0x28;
    at[n++] = 0x48, at[n++] = 0xB8;
    const uintptr_t cave = (uintptr_t)page + kMapCave;
    memcpy(at + n, &cave, 8), n += 8;
    at[n++] = 0xFF, at[n++] = 0xE0;
    // callers (0x1100 / 0x1200): push rbx,rbp,rsi,rdi,r12-r15 sentinel check is done by MSVC around the call; plain: call at ; ret
    auto caller = [&](uint8_t* c) {
        size_t k = 0;
        c[k++] = 0x48, c[k++] = 0x83, c[k++] = 0xEC, c[k++] = 0x28;  // sub rsp,28h (align + shadow)
        c[k++] = 0xE8;
        const int32_t r = (int32_t)((intptr_t)at - (intptr_t)(c + k + 4));
        memcpy(c + k, &r, 4), k += 4;
        const size_t retOff = k;
        c[k++] = 0x48, c[k++] = 0x83, c[k++] = 0xC4, c[k++] = 0x28;  // add rsp,28h
        c[k++] = 0xC3;
        return (uintptr_t)c + retOff;
    };
    const uintptr_t retA = caller(stubs + 0x100), retB = caller(stubs + 0x200);
    uintptr_t rets[kNumAtCalls];
    for (int i = 0; i < kNumAtCalls; ++i) rets[i] = 0x1111 + i;  // unrelated return addresses
    rets[kNumAtCalls - 1] = retA;                                // A is the last entry (the loop walks the whole table)
    const uintptr_t msg = 0xABCDEF12345678ull;
    const size_t len = BuildMapMiss(page, rets, kNumAtCalls, msg, (uintptr_t)&Thrower);
    printf("map-miss cave: %zu bytes\n", len);
    CHECK(len > 0 && len < kMapRets - kMapCave, "cave size %zu", len);
    FlushInstructionCache(GetCurrentProcess(), page, 0x2000);

    using Fn = uint8_t* (*)();
    const Fn callA = (Fn)(stubs + 0x100), callB = (Fn)(stubs + 0x200);
    memset(page + kMapScratch, 0x5A, kMapScratchLen);  // dirty: a previous caller wrote into the scratch value
    uint8_t* v = callA();
    CHECK(v == page + kMapScratch, "A: value %p, want scratch %p", (void*)v, (void*)(page + kMapScratch));
    bool zero = true;
    for (size_t i = 0; i < kMapScratchLen; ++i) zero = zero && page[kMapScratch + i] == 0;
    CHECK(zero, "A: scratch not zeroed");
    CHECK(*(volatile long*)(page + kMapCounter) == 1, "A: counter %ld", *(volatile long*)(page + kMapCounter));
    for (int i = 0; i < 1000; ++i) callA();
    CHECK(*(volatile long*)(page + kMapCounter) == 1001, "A x1000: counter %ld", *(volatile long*)(page + kMapCounter));

    RtlCaptureContext(&g_ctx);
    if (g_phase == 0) {
        g_phase = 1;
        callB();
        g_phase = 3;  // returned: wrong (the throw path never returns)
    }
    CHECK(g_phase == 2, "B: phase %d, want 2 (original thrower reached)", g_phase);
    CHECK(g_msgSeen == msg, "B: thrower rcx %zX, want msg", (size_t)g_msgSeen);
    CHECK(*(volatile long*)(page + kMapCounter) == 1001, "B counted as a hit");
    (void)retB;

    // 3. second map (#115): dump checks of at() 431E6C, its miss path and its 7 callers
    CHECK(d[at2Miss] == 0x48 && d[at2Miss + 1] == 0x8D && d[at2Miss + 2] == 0x0D && d[at2Miss + 7] == 0xE8, "at2Miss is not lea rcx ; call");
    static const uint8_t kHead[4] = {0x48, 0x83, 0xEC, 0x28};
    CHECK(memcmp(d.data() + at2Fn, kHead, 4) == 0, "at2 does not open with sub rsp,28h");
    memcpy(&disp, d.data() + at2Miss + 3, 4);
    const uintptr_t msg2Rva = at2Miss + 7 + disp;
    CHECK(strcmp((const char*)d.data() + msg2Rva, "invalid unordered_map<K, T> key") == 0, "msg2 string at %zX", (size_t)msg2Rva);
    CHECK(CallTarget(B + at2Miss + 7) == thrower, "thrower2 %zX", (size_t)(CallTarget(B + at2Miss + 7) - B));
    for (int i = 0; i < kNumAt2Calls; ++i) {
        CHECK(d[at2Calls[i]] == 0xE8 && CallTarget(B + at2Calls[i]) - B == at2Fn, "call %X is not call at2()", at2Calls[i]);
    }
    // every call of at2 in the image is in the table (a caller left out would still get the original throw: safe, but log it)
    int calls2 = 0;
    for (size_t a = 0x1000; a + 5 < d.size() && a < codeEnd; ++a) {
        if (d[a] != 0xE8) continue;
        int32_t r;
        memcpy(&r, &d[a + 1], 4);
        if (a + 5 + (intptr_t)r == at2Fn) ++calls2;
    }
    printf("calls of at2 in the image: %d (table %d)\n", calls2, kNumAt2Calls);
    CHECK(calls2 == kNumAt2Calls, "at2 has %d calls, table %d", calls2, kNumAt2Calls);
    int into2 = 0;
    for (size_t a = 0x1000; a + 6 < d.size() && a < codeEnd; ++a) {
        if (d[a] == 0x0F && d[a + 1] == 0x84) {
            int32_t r;
            memcpy(&r, &d[a + 2], 4);
            if (a + 6 + (intptr_t)r == at2Miss) ++into2;
        } else if (d[a] == 0x74 && a + 2 + (int8_t)d[a + 1] == at2Miss) {
            ++into2;
        }
    }
    printf("jumps into the at2 miss path: %d\n", into2);
    CHECK(into2 >= 3, "expected the two je of at2 + its cold chunk into its miss path");

    // 4. run the second cave in its own block; the first block's scratch / counter stay untouched
    memset(page + kMap2.scratch, 0, kMapScratchLen);
    memset(page + kMap2.counter, 0, 4);
    const uintptr_t cave2 = (uintptr_t)page + kMap2.cave;
    memcpy(at + 6, &cave2, 8);  // atStub now jumps to the second cave
    uintptr_t rets2[kNumAt2Calls];
    for (int i = 0; i < kNumAt2Calls; ++i) rets2[i] = 0x2222 + i;
    rets2[0] = retA;  // A first this time
    const size_t len2 = BuildMapMiss(page, rets2, kNumAt2Calls, msg, (uintptr_t)&Thrower, kMap2);
    printf("map-miss cave 2: %zu bytes\n", len2);
    CHECK(len2 > 0 && len2 < kMap2.rets - kMap2.cave, "cave2 size %zu", len2);
    FlushInstructionCache(GetCurrentProcess(), page, 0x2000);
    memset(page + kMapScratch, 0x11, kMapScratchLen);   // first block: must not be touched
    memset(page + kMap2.scratch, 0x5A, kMapScratchLen);  // second block: dirty, must be re-zeroed
    v = callA();
    CHECK(v == page + kMap2.scratch, "A2: value %p, want scratch2 %p", (void*)v, (void*)(page + kMap2.scratch));
    zero = true;
    for (size_t i = 0; i < kMapScratchLen; ++i) zero = zero && page[kMap2.scratch + i] == 0;
    CHECK(zero, "A2: scratch2 not zeroed");
    bool firstKept = true;
    for (size_t i = 0; i < kMapScratchLen; ++i) firstKept = firstKept && page[kMapScratch + i] == 0x11;
    CHECK(firstKept, "A2: first block scratch touched");
    CHECK(*(volatile long*)(page + kMap2.counter) == 1, "A2: counter2 %ld", *(volatile long*)(page + kMap2.counter));
    CHECK(*(volatile long*)(page + kMapCounter) == 1001, "A2: first counter changed");
    g_phase = 0;
    g_msgSeen = 0;
    RtlCaptureContext(&g_ctx);
    if (g_phase == 0) {
        g_phase = 1;
        callB();
        g_phase = 3;
    }
    CHECK(g_phase == 2, "B2: phase %d, want 2 (original thrower reached)", g_phase);
    CHECK(g_msgSeen == msg, "B2: thrower rcx %zX, want msg", (size_t)g_msgSeen);
    CHECK(*(volatile long*)(page + kMap2.counter) == 1, "B2 counted as a hit");

    // 5. null node inside at() (PC2 #167794): dump shape of both loop heads and their cold chunks, then run the cave
    {
        const uint32_t heads[2] = {atMiss - kNullOff, at2Miss - kNullOff}, misses[2] = {atMiss, at2Miss};
        for (int m = 0; m < 2; ++m) {
            const uint32_t h = heads[m];
            CHECK(NullShaped(d.data() + h), "null site %X: shape differs", h);
            const size_t cold = (size_t)(NullCold(B + h) - B);
            // cold: cmp rax, r8 ; je miss ; mov rax, [rax+8] ; jmp loop head
            CHECK(d[cold] == 0x49 && d[cold + 1] == 0x3B && d[cold + 2] == 0xC0 && d[cold + 3] == 0x0F && d[cold + 4] == 0x84,
                  "cold %zX: not cmp rax,r8 ; je", cold);
            int32_t r;
            memcpy(&r, d.data() + cold + 5, 4);
            CHECK(cold + 9 + (intptr_t)r == misses[m], "cold %zX: je not to the miss path", cold);
            CHECK(d[cold + 9] == 0x48 && d[cold + 10] == 0x8B && d[cold + 11] == 0x40 && d[cold + 12] == 0x08, "cold %zX: no mov rax,[rax+8]", cold);
            memcpy(&r, d.data() + cold + 14, 4);
            CHECK(d[cold + 13] == 0xE9 && cold + 18 + (intptr_t)r == h, "cold %zX: jmp not back to the loop head %X", cold, h);
            printf("null site %X: cold %zX, miss %X ok\n", h, cold, misses[m]);
        }
        // run: entry stub (rcx = node, edx = key): mov rax, rcx ; mov ecx, edx ; mov r11, cave ; jmp r11.
        // cont / cold / miss stubs return 1 / 2 / 3 to the caller (the cave never touches rsp).
        uint8_t* s5 = stubs + 0x400;
        uint8_t* outs[3] = {s5 + 0x80, s5 + 0x90, s5 + 0xA0};
        for (int i = 0; i < 3; ++i) {
            uint8_t* o = outs[i];
            o[0] = 0xB8, o[1] = (uint8_t)(i + 1), o[2] = o[3] = o[4] = 0, o[5] = 0xC3;  // mov eax, i+1 ; ret
        }
        for (int m = 0; m < 2; ++m) {
            const NullLayout& L = m ? kNull2 : kNull1;
            memset(page + L.counter, 0, 4);
            const size_t ln = BuildNull(page + L.cave, (uintptr_t)outs[0], (uintptr_t)outs[1], (uintptr_t)outs[2], (uintptr_t)(page + L.counter));
            CHECK(ln > 0 && ln <= kNullSlotCont, "null cave %d size %zu", m, ln);
            size_t k = 0;
            s5[k++] = 0x48, s5[k++] = 0x89, s5[k++] = 0xC8;  // mov rax, rcx
            s5[k++] = 0x89, s5[k++] = 0xD1;                  // mov ecx, edx
            s5[k++] = 0x49, s5[k++] = 0xBB;                  // mov r11, cave
            const uintptr_t c = (uintptr_t)(page + L.cave);
            memcpy(s5 + k, &c, 8), k += 8;
            s5[k++] = 0x41, s5[k++] = 0xFF, s5[k++] = 0xE3;  // jmp r11
            FlushInstructionCache(GetCurrentProcess(), page, 0x2000);
            using NFn = int (*)(const void* node, uint32_t key);
            const NFn run = (NFn)(void*)s5;
            uint8_t node[0x20] = {};
            const uint32_t key = 0x1234ABCD;
            memcpy(node + 0x10, &key, 4);
            CHECK(run(nullptr, key) == 3, "null %d: null node did not reach miss", m);
            CHECK(*(volatile long*)(page + L.counter) == 1, "null %d: counter %ld", m, *(volatile long*)(page + L.counter));
            CHECK(run(node, key) == 1, "null %d: matching node did not continue", m);
            CHECK(run(node, key + 1) == 2, "null %d: other key did not go to cold", m);
            CHECK(*(volatile long*)(page + L.counter) == 1, "null %d: non-null counted", m);
            printf("null cave %d: %zu bytes, null -> miss, match -> cont, other -> cold ok\n", m, ln);
        }
    }

    if (g_fail) {
        printf("FAILED %d\n", g_fail);
        return 1;
    }
    printf("ALL OK\n");
    return 0;
}
