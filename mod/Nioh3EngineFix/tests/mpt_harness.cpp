// mpt_harness.cpp - caveMpt against the game's own MeshletPageCountdownTick, run from a local dump. Not a game test.
//   mpt_harness.exe DUMP imageBase function       (hex; built and run by run_vst_harness.py)
// Both run on copies of the same random tracker: every byte of the tracker and the counters must be equal, nothing behind them touched.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

extern "C" {
void caveMpt();
extern uint32_t mpt_enable;
extern uint64_t mpt_count, mpt_resume, mpt_exit;
}
struct Tracker {  // the fields the function uses
    uint16_t* counters;
    uint32_t a[4];
    void* pool;
    uint32_t pageKb64, b[5];
};
static_assert(offsetof(Tracker, pool) == 0x18 && offsetof(Tracker, pageKb64) == 0x20);

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    const auto hx = [&](int i) { return strtoull(argv[i], nullptr, 16); };
    std::vector<uint8_t> dump;
    if (FILE* f = fopen(argv[1], "rb")) {
        fseek(f, 0, SEEK_END);
        dump.resize((size_t)ftell(f));
        rewind(f);
        if (fread(dump.data(), 1, dump.size(), f) != dump.size()) dump.clear();
        fclose(f);
    }
    if (dump.empty()) return 2;
    uint8_t* img = (uint8_t*)VirtualAlloc((void*)(uintptr_t)hx(2), dump.size(), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!img) { printf("SKIP: the dump's address is taken\n"); return 3; }
    memcpy(img, dump.data(), dump.size());
    uint8_t* const f = img + hx(3);
    uint8_t* const site = f + 7;
    using Fn = void (*)(Tracker*);
    mpt_count = (uint64_t)(uintptr_t)(site + 8 + *(int32_t*)(site + 4));
    mpt_resume = (uint64_t)(uintptr_t)(site + 8);
    mpt_exit = (uint64_t)(uintptr_t)(site + 0x53);
    img[0x100] = 0xFF, img[0x101] = 0x25, *(uint32_t*)(img + 0x102) = 0, *(uint64_t*)(img + 0x106) = (uint64_t)(uintptr_t)&caveMpt;
    uint8_t stock[8], jmp[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    memcpy(stock, site, 8);
    *(int32_t*)(jmp + 1) = (int32_t)(img + 0x100 - (site + 5));
    std::mt19937 r(7);
    const auto n = [&](uint32_t k) { return (uint32_t)(r() % k); };
    LARGE_INTEGER qf, q0, q1, q2;
    QueryPerformanceFrequency(&qf);
    double t0 = 0, t1 = 0;
    uint64_t lowered = 0;
    const int cases = 60000;
    for (int it = 0; it < cases; ++it) {
        static const uint32_t page[] = {4, 4, 4, 1, 2, 3, 5, 8, 0, 0x10000, 0x10004};
        Tracker a{};
        for (auto& v : a.a) v = n(4) ? n(6) : r();
        for (auto& v : a.b) v = n(4) ? n(6) : r();
        a.pageKb64 = page[n(11)];
        const uint32_t bytes = a.pageKb64 << 16, want = n(4) ? n(40) : n(5000);
        uint8_t pool[0x60];
        for (auto& v : pool) v = (uint8_t)r();
        *(uint32_t*)(pool + 0x48) = (uint32_t)((uint64_t)want * (bytes ? bytes : 1) + (bytes ? n(bytes) : 0));
        const uint32_t count = bytes ? *(uint32_t*)(pool + 0x48) / bytes : 0;
        a.pool = pool;
        std::vector<uint16_t> c0((size_t)count + 32);
        const uint32_t kind = n(4);
        for (auto& v : c0) v = kind == 0 ? 0 : kind == 1 ? (n(50) ? 0 : (uint16_t)n(9)) : kind == 2 ? (uint16_t)n(3) : (uint16_t)r();
        std::vector<uint16_t> c1 = c0;
        const std::vector<uint16_t> before = c0;
        Tracker b = a;
        a.counters = c0.data(), b.counters = c1.data();
        const bool on = n(20) != 0;  // off = the cave hands over to the game's loop
        mpt_enable = on;
        memcpy(site, stock, 8);
        FlushInstructionCache(GetCurrentProcess(), site, 8);
        QueryPerformanceCounter(&q0);
        ((Fn)f)(&a);
        QueryPerformanceCounter(&q1);
        if (on) t0 += (double)(q1.QuadPart - q0.QuadPart);
        memcpy(site, jmp, 8);
        FlushInstructionCache(GetCurrentProcess(), site, 8);
        QueryPerformanceCounter(&q1);
        ((Fn)f)(&b);
        QueryPerformanceCounter(&q2);
        if (on) t1 += (double)(q2.QuadPart - q1.QuadPart);
        a.counters = b.counters = nullptr;
        if (memcmp(&a, &b, sizeof a) || c0 != c1) { printf("FAIL case %d: %u counters, page %u\n", it, count, a.pageKb64); return 1; }
        for (size_t i = 0; i < c0.size(); ++i) lowered += c0[i] != before[i];
    }
    if (lowered < 1000000) { printf("FAIL: the test tested nothing (%llu)\n", lowered); return 1; }
    printf("MPT: %d cases, %llu counters lowered: identical; the game %.2f us, MPT %.2f us per call\n", cases, lowered, t0 * 1e6 / qf.QuadPart / cases, t1 * 1e6 / qf.QuadPart / cases);
    return 0;
}
