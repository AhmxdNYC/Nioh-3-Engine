// replaycuts_harness.cpp - GCV (perf/replaycuts.*): the game's three compute flush functions, whole, from the dump, run with and
// without the five patches over the same random dispatches. Everything they do must be equal: each D3D12 call with its arguments,
// each wait, the rings, the context, the uploaded bytes. Not a game test.
//   replaycuts_harness <dump> <rva of GCV1..GCV5>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../../shared/ef/replaycuts.h"

static void NoLog(const char*, ...) {}
void (*N3EngineFix_Log)(const char* fmt, ...) = &NoLog;

extern "C" uint64_t gcv_tab[32];
extern "C" uint64_t gcv_hits;

namespace {
using V = std::vector<uint64_t>;
V g_log;
uint64_t g_fence = 0, g_reads = 0;
struct Obj { void** vt; int refs; };
void* g_vtFence[16];
void* g_vtDev[64];
void* g_vtList[64];
Obj g_fences[20], g_dev{g_vtDev, 1}, g_list{g_vtList, 1};
alignas(16) uint8_t g_ctx[0x3000];
uint64_t g_stamps[3][512];
struct Block { uint64_t off, size, stamp; Block *prev, *next; };
Block g_blocks[64];
uint8_t g_upload[1 << 16], g_shadow[14][1024];

template <class T> T& At(uint32_t o) { return *reinterpret_cast<T*>(g_ctx + o); }

uint32_t g_seed;
uint32_t Rnd(uint32_t n) { return (g_seed = g_seed * 1664525u + 1013904223u) >> 8, (g_seed >> 8) % n; }

ULONG __stdcall AddRef(Obj* o) { return ++o->refs; }
ULONG __stdcall Rel(Obj* o) { return --o->refs; }
uint64_t __stdcall Completed(Obj*) { ++g_reads; return g_fence; }
void __stdcall CreateCbv(Obj*, const uint64_t* d, uint64_t h) { g_log.insert(g_log.end(), {1, d[0], (uint32_t)d[1], h}); }
void __stdcall CopyDesc(Obj*, uint32_t n, uint64_t d, uint64_t s, uint32_t t) { g_log.insert(g_log.end(), {2, n, d, s, t}); }
void __stdcall SetTable(Obj*, uint32_t i, uint64_t h) { g_log.insert(g_log.end(), {3, i, h}); }
bool Kick(uint8_t* c, uint64_t v, uint8_t f) {  // the game's 78920: closes the list when the stamp waited for is this list's own
    g_log.insert(g_log.end(), {4, (uint64_t)(c == g_ctx), v, f});
    if (v >= At<uint64_t>(0x80)) At<uint64_t>(0x80) = v + 1;
    return true;
}
void WaitFor(uint8_t*, uint64_t v, void* ev) {
    g_log.insert(g_log.end(), {5, v, (uint64_t)ev});
    if (g_fence < v) g_fence = v;
}
bool Srv(uint8_t*) { g_log.push_back(6); return true; }

void Jmp(uint8_t* at, const void* to) {
    const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(at, j, 6);
    memcpy(at + 6, &to, 8);
}
struct Site { uint8_t* at; int len; uint8_t orig[6]; const void* cave; uint8_t* thunk; };

struct Totals { uint64_t reads = 0, hits = 0, waits = 0, kicks = 0, calls = 0; };

V Scenario(uint32_t seed, uint8_t* fn[3], Totals& t) {
    g_seed = seed;
    g_log.clear();
    memset(g_ctx, 0, sizeof g_ctx);
    memset(gcv_tab, 0, sizeof gcv_tab);
    memset(g_upload, 0, sizeof g_upload);
    memset(g_shadow, 0, sizeof g_shadow);  // the runs before must not show
    g_fence = 100;
    const bool manyFences = Rnd(8) == 0;
    const uint32_t cap = 64 + Rnd(448), lag = 1 + Rnd(12), uploadSize = (8 + Rnd(248)) << 8, pool = 1 + Rnd(Rnd(2) ? 3 : 60);
    memset(g_blocks, 0, sizeof g_blocks);
    g_blocks[0].size = uploadSize;
    for (uint32_t i = 1; i <= pool; ++i) g_blocks[i].next = i < pool ? &g_blocks[i + 1] : nullptr;
    At<void*>(0x20) = &g_fences[0];
    At<void*>(0x28) = reinterpret_cast<void*>(0x1234);
    At<void*>(0x50) = &g_list;
    At<uint64_t>(0x80) = 101;
    At<void*>(0x88) = At<void*>(0x90) = &g_dev;
    At<uint32_t>(0xE0) = 32;
    At<uint64_t>(0xE8) = 0x70000000;
    At<uint8_t*>(0x188 + 0x10) = g_upload;
    At<uint64_t>(0x188 + 0x18) = 0x900000000;
    At<Block*>(0x188 + 0x30) = &g_blocks[1];
    At<Block*>(0x188 + 0x38) = At<Block*>(0x188 + 0x40) = &g_blocks[0];
    for (int i = 0; i < 14; ++i) At<uint8_t*>(0x1D0 + 8 * i) = g_shadow[i];
    const uint32_t ringAt[3] = {0x4D8, 0x528, 0x578};
    for (int r = 0; r < 3; ++r) {
        memset(g_stamps[r], 0, sizeof g_stamps[r]);
        At<uint32_t>(ringAt[r] + 0x18) = 32;
        At<uint64_t>(ringAt[r] + 0x20) = 0x1000000ull * (r + 1);
        At<uint64_t>(ringAt[r] + 0x28) = 0x100000000ull * (r + 1);
        At<uint64_t*>(ringAt[r] + 0x30) = g_stamps[r];
        At<uint32_t>(ringAt[r] + 0x38) = 1000 * r;
        At<uint32_t>(ringAt[r] + 0x3C) = cap;
        At<uint32_t>(ringAt[r] + 0x40) = 16;
    }
    uint32_t entries[28];
    uint64_t layout[16]{};
    layout[7] = (uint64_t)entries;
    auto* lay = reinterpret_cast<uint32_t*>(layout);
    At<void*>(0x68) = layout;
    for (int call = 0; call < 400; ++call) {
        const uint32_t n = Rnd(5);
        uint32_t dirty = 0;
        for (uint32_t i = 0; i < n; ++i) {
            entries[2 * i] = 1 + Rnd(1000);
            entries[2 * i + 1] = i * 2 + Rnd(2);
            if (Rnd(4)) dirty |= 1u << entries[2 * i + 1];
            for (int k = 0; k < 8; ++k) g_shadow[entries[2 * i + 1]][Rnd(1000)] = (uint8_t)Rnd(256);
        }
        lay[0x40 / 4] = n;
        lay[0x44 / 4] = Rnd(17);
        lay[0x48 / 4] = Rnd(17);
        lay[0x4C / 4] = Rnd(17);
        const uint32_t bits = dirty | Rnd(8) << 16;
        if (manyFences) At<void*>(0x20) = &g_fences[Rnd(20)];
        At<uint32_t>(0x62C) = bits;
        const uint32_t which = Rnd(4);
        const bool ok = reinterpret_cast<bool (*)(uint8_t*)>(fn[which == 1 ? 1 : which == 2 ? 2 : 0])(g_ctx);
        g_log.insert(g_log.end(), {7, (uint64_t)ok, At<uint64_t>(0x80), At<uint32_t>(0x62C)});
        for (uint32_t r : ringAt) g_log.insert(g_log.end(), {At<uint32_t>(r + 0x44), At<uint32_t>(r + 0x4C)});
        uint64_t h = 1469598103934665603ull;
        auto mix = [&](const void* p, size_t len) { for (size_t i = 0; i < len / 8; ++i) h = (h ^ static_cast<const uint64_t*>(p)[i]) * 1099511628211ull; };
        mix(g_ctx, sizeof g_ctx);
        mix(g_blocks, sizeof g_blocks);
        mix(g_stamps, sizeof g_stamps);
        mix(g_upload, sizeof g_upload);
        g_log.push_back(h);
        if (Rnd(6) == 0) ++At<uint64_t>(0x80);  // list sent
        const uint64_t cur = At<uint64_t>(0x80);
        if (Rnd(3) == 0 && g_fence + 1 < cur) g_fence += Rnd((uint32_t)(cur - g_fence));  // the card moves on
        if (g_fence + lag < cur) g_fence = cur - lag;
    }
    t.calls += 400;
    t.reads += g_reads, t.hits += gcv_hits;
    g_reads = gcv_hits = 0;
    return g_log;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 7) return 2;
    FILE* f = nullptr;
    if (fopen_s(&f, argv[1], "rb") || !f) return 2;
    _fseeki64(f, 0, SEEK_END);
    const size_t size = (size_t)_ftelli64(f);
    rewind(f);
    auto* img = static_cast<uint8_t*>(VirtualAlloc(nullptr, size + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!img || fread(img, 1, size, f) != size) return 2;
    fclose(f);
    uint8_t* s[6]{};
    for (int i = 1; i <= 5; ++i) s[i] = img + strtoul(argv[i + 1], nullptr, 16);
    uint8_t* fn[3] = {s[1] - 0xEC, s[4] - 0x88, s[3] - 0x36};  // SynFlushComputeStateEx, SynFlushComputeDescriptors, ...ReserveDescRingRange
    auto callee = [](uint8_t* a) { return a + 5 + *reinterpret_cast<int32_t*>(a + 1); };
    if (s[4][0x42] != 0xE8 || s[4][0x5B] != 0xE8 || s[1][0x1E2] != 0xE8 || callee(s[1] - 0xEC + 0xA7) != fn[1]) return printf("FAIL: other code\n"), 1;
    replaycuts::g_alloc = reinterpret_cast<replaycuts::AllocFn>(callee(s[5]));
    uint8_t* th = img + size;
    Site sites[5] = {{s[1], 6, {}, &caveGcvA, th}, {s[2], 6, {}, &caveGcvB, th + 16}, {s[3], 6, {}, &caveGcvB, th + 32}, {s[4], 6, {}, &caveGcvD, th + 48}, {s[5], 5, {}, &caveGcvAlloc, th + 64}};
    for (Site& x : sites) memcpy(x.orig, x.at, 6), Jmp(x.thunk, x.cave);
    uint8_t *kick = callee(s[4] + 0x42), *wait = callee(s[4] + 0x5B), *srv = callee(s[1] + 0x1E2);
    Jmp(kick, reinterpret_cast<void*>(&Kick));
    Jmp(wait, reinterpret_cast<void*>(&WaitFor));
    Jmp(srv, reinterpret_cast<void*>(&Srv));
    g_vtFence[1] = reinterpret_cast<void*>(&AddRef), g_vtFence[2] = reinterpret_cast<void*>(&Rel), g_vtFence[8] = reinterpret_cast<void*>(&Completed);
    g_vtDev[0x88 / 8] = reinterpret_cast<void*>(&CreateCbv), g_vtDev[0xC0 / 8] = reinterpret_cast<void*>(&CopyDesc);
    g_vtList[0xF8 / 8] = reinterpret_cast<void*>(&SetTable);
    for (Obj& o : g_fences) o = {g_vtFence, 1};
    Totals a, b;
    int bad = 0;
    uint64_t waits = 0;
    for (uint32_t seed = 1; seed <= 3000 && bad < 5; ++seed) {
        const V x = Scenario(seed, fn, a);
        for (Site& q : sites) {
            q.at[0] = 0xE8;
            const int32_t d = (int32_t)(q.thunk - (q.at + 5));
            memcpy(q.at + 1, &d, 4);
            if (q.len == 6) q.at[5] = 0x90;
        }
        FlushInstructionCache(GetCurrentProcess(), img, size);
        const V y = Scenario(seed, fn, b);
        for (Site& q : sites) memcpy(q.at, q.orig, 6);
        FlushInstructionCache(GetCurrentProcess(), img, size);
        for (size_t i = 0; i + 1 < x.size(); ++i) waits += x[i] == 5 && x[i + 1] >= 100 && x[i + 1] < 100000;
        if (x != y) {
            size_t i = 0;
            while (i < x.size() && i < y.size() && x[i] == y[i]) ++i;
            printf("FAIL seed %u: %zu/%zu entries, first difference at %zu: %llX / %llX\n", seed, x.size(), y.size(), i, i < x.size() ? x[i] : 0, i < y.size() ? y[i] : 0);
            ++bad;
        }
    }
    printf("%llu calls, about %llu waits; fence reads %llu before, %llu after, %llu answered from the kept value\n", a.calls, waits, a.reads, b.reads, b.hits);
    if (b.reads * 2 > a.reads || !waits) printf("FAIL: the test does not cover it\n"), ++bad;
    for (Obj& o : g_fences) if (o.refs < 1) printf("FAIL: a fence was released\n"), ++bad;
    puts(bad ? "FAILED" : "ALL OK");
    return bad ? 1 : 0;
}
