// pageload_test.cpp - the two changed places of PageLoad run as real code beside the game's own bytes, and the numbers of the "Pages:" line
// (pageload_calc.h). No game.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include "../pageload_calc.h"

using namespace pageload;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct List {  // the game's ring of batch numbers
    uint64_t pad, count, cap, data, head, tail;
};

int main() {
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!page) return 1;

    // ---- the list's set-up, whole function as the game has it
    const uint8_t rest[] = {0x48, 0x89, 0x51, 0x18, 0x4C, 0x89, 0x41, 0x10, 0x49, 0x8B, 0xC8, 0x48, 0xD1, 0xE9, 0x49, 0x03, 0xC8,
                            0x49, 0x89, 0x49, 0x28, 0x49, 0x89, 0x49, 0x20, 0xC3};
    using Setup = void (*)(List*, uint64_t*);
    uint64_t inside[128] = {}, ours[kBatches] = {};
    uint8_t* game = page;
    memcpy(game, kListSetup, sizeof kListSetup);
    memcpy(game + sizeof kListSetup, rest, sizeof rest);
    uint8_t* mine = page + 256;
    memcpy(mine, game, sizeof kListSetup + sizeof rest);
    uint8_t b[kListLen];
    static_assert(kListLen == 20);
    EmitList(b, (uint64_t)(uintptr_t)ours, kBatches);
    memcpy(mine + kListAt, b, sizeof b);
    FlushInstructionCache(GetCurrentProcess(), page, 8192);
    List g = {1, 0, 2, 3, 4, 5}, m = g;
    ((Setup)game)(&g, inside);
    ((Setup)mine)(&m, inside);
    CHECK(g.cap == kStockBatches && g.data == (uint64_t)(uintptr_t)inside && g.head == 192 && g.tail == 192 && g.count == 0 && g.pad == 1);
    CHECK(m.cap == kBatches && m.data == (uint64_t)(uintptr_t)ours && m.head == 768 && m.tail == 768 && m.count == 0 && m.pad == 1);

    // ---- the settings: same field as the game writes, plus the number of upload buffers; flags and registers stay
    uint8_t* cave = page + 1024;
    uint8_t* fn = page + 512;
    const uint8_t head[] = {0x53, 0x48, 0x8B, 0xD9, 0xF9};             // push rbx ; mov rbx,rcx ; stc
    const uint8_t tail[] = {0xB8, 7, 0, 0, 0, 0x83, 0xD0, 0, 0x5B, 0xC3};  // mov eax,7 ; adc eax,0 (reads the flag) ; pop rbx ; ret
    memcpy(fn, head, sizeof head);
    uint8_t* site = fn + sizeof head;
    memcpy(site, kSettings, sizeof kSettings);
    memcpy(site + sizeof kSettings, tail, sizeof tail);
    using Fill = int (*)(uint8_t*);
    uint8_t set[0x400], was[0x400];
    memset(set, 0xAA, sizeof set);
    CHECK(((Fill)fn)(set) == 8);
    memcpy(was, set, sizeof set);
    CHECK(EmitSettings(cave, 16, 0, 0, 8) == 0);
    CHECK(EmitSettings(cave, 64, (uint64_t)(uintptr_t)cave, (uint64_t)(uintptr_t)cave + 0x100000000ull, 8) == 0);
    CHECK(EmitSettings(cave, 64, (uint64_t)(uintptr_t)cave, (uint64_t)(uintptr_t)(site + sizeof kSettings), kCopiesWide) == 25);
    const int32_t rel = (int32_t)(cave - (site + 5));
    memset(site, 0x90, sizeof kSettings);
    site[0] = 0xE9;
    memcpy(site + 1, &rel, 4);
    FlushInstructionCache(GetCurrentProcess(), page, 8192);
    memset(set, 0xAA, sizeof set);
    CHECK(((Fill)fn)(set) == 8);
    uint32_t v = 0;
    memcpy(&v, set + kCopiesField, 4);
    CHECK(v == kCopiesWide);
    memcpy(set + kCopiesField, was + kCopiesField, 4);
    CHECK(!memcmp(set, was, sizeof set));  // nothing else changed

    // ---- the setting
    CHECK(Parts(0) == 0 && Parts(1) == 3 && Parts(2) == kMapping && Parts(3) == kCopies && Parts(4) == 0 && Parts(-1) == 0);

    // ---- the numbers
    Pool p;
    p.ring.cap = 65536;
    p.batchCap = 128;
    p.reads = 8;
    p.copies = 1;
    CHECK(Sane(p));
    Pool bad = p;
    bad.ring.cap = 65535;
    CHECK(!Sane(bad));
    bad = p;
    bad.copies = 0;
    CHECK(!Sane(bad));
    bad = p;
    bad.batches = 129;
    CHECK(!Sane(bad));
    bad = p;
    bad.ring.c[0] = 70000;  // more on the way than the ring holds
    CHECK(!Sane(bad));
    Window w;
    // 200 pages/s done, 1000 always on their way: 700 not mapped yet, 300 at the copy -> 5 s each
    uint32_t done = 65000;
    for (int i = 0; i < 601; ++i) {
        const uint32_t at[7] = {done + 1000, done + 300, done + 300, done + 300, done + 1, done, done};
        memcpy(p.ring.c, at, sizeof at);
        p.batches = 127;
        p.calls = 500 + 5ull * i;  // two pages per call
        w.Sample(p, 50);
        if (i == 0) w.Next();
        done += 10;
        if (done > 70000) done -= 65536;  // the game takes all counters back now and then
    }
    CHECK(w.ms == 30000 && w.done == 6000 && w.PerSecond() == 200.0 && w.Average(kNoMemory) == 700.0 && w.Average(kReadOrCopy) == 299.0 &&
          w.Average(kCopyOnGpu) == 1.0);
    CHECK(w.Seconds() == 5.0 && w.Late() && w.mapFullMs == 30000 && w.mapWorkMs == 0 && w.copyFullMs == 30000 && w.peak == 1000);
    CHECK(w.HasCalls() && w.calls == 3000 && w.mapped == 6000 && w.PagesPerCall() == 2.0 && w.MsPerCall() == 0.0);
    w.Next();
    p.batches = 0;  // free batches and still pages waiting: the calls take the time
    p.calls += 5;
    p.ring.c[0] += 10, p.ring.c[1] += 10;
    w.Sample(p, 50);
    CHECK(w.calls == 5 + 0 && w.mapped == 10 && w.MsPerCall() == 10.0 && w.HasCalls());
    p.calls = 3;  // goes back: not the counter it should be, no line
    w.Sample(p, 50);
    CHECK(!w.HasCalls());
    w.Next();
    CHECK(!w.HasCalls() && w.callsOk);
    CHECK(w.have && w.ms == 0 && w.done == 0 && !w.Late());
    CHECK(Between(3, 5) == 0 && Between(2, 0xFFFFFFFEu) == 4);

    std::printf(g_fail ? "pageload_test: %d FAILED\n" : "pageload_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
