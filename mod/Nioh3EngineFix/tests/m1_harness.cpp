// m1_harness.cpp - M1 (page-pool capacity sum once per call): runs the game's own MeshletRequestWorker, stock and patched, on random
// inputs and compares everything it writes and every call it makes. Built and run by run_m1_harness.py, which supplies the code bytes
// cut from a local dump. Not a game test.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <thread>
#include <vector>

extern "C" {
extern uint32_t m1_enable, m1_refresh;
extern uint64_t m1_resume, m1_stock, m1c_resume;
void caveM1();
void caveM1cReset();
}

namespace {
using Bytes = std::vector<uint8_t>;
using Worker = void (*)(uint8_t* mgr, uint32_t* have, uint32_t* want, uint32_t slot, uint32_t lod, uint32_t* out);
int g_fail = 0;
#define CHECK(c) do { if (!(c)) { if (g_fail++ < 10) printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Call { uint64_t a[7]; bool operator==(const Call& o) const { return !memcmp(a, o.a, sizeof a); } };
thread_local std::vector<Call> g_calls;
uint32_t g_growList = 0;
uint8_t* g_growPool = nullptr;  // set: every page mapping appends a node to the pool list, like another thread growing the heap
std::vector<Bytes>* g_growNodes = nullptr;

uint8_t* Node(std::vector<Bytes>& nodes, uint32_t pages) {
    nodes.emplace_back(0x40);
    memcpy(nodes.back().data() + 0x14, &pages, 4);
    return nodes.back().data();
}
void Append(uint8_t* pool, uint32_t list, uint8_t* node) {
    uint8_t** at = reinterpret_cast<uint8_t**>(pool + 0x67A8 + 8 * list);
    while (*at) at = reinterpret_cast<uint8_t**>(*at + 0x30);
    *at = node;
}
void MapPages(uint64_t heap, uint64_t off, uint64_t size, uint64_t src, uint64_t obj, uint64_t, uint64_t, uint64_t last) {
    g_calls.push_back({{heap, off, size, src, obj, last & 0xFFFF, 0}});
    if (g_growPool) Append(g_growPool, g_growList, Node(*g_growNodes, 1));
}
void SetDone(uint32_t* flags, uint32_t set, uint32_t mask) { *flags = (*flags & ~mask) | set; g_calls.push_back({{1, set, mask, 0, 0, 0, 0}}); }
thread_local uint64_t g_objSize = 0;
uint64_t ObjSize(void*) { return g_objSize; }

void Jmp(uint8_t* at, const void* to, uint8_t*& thunk) {  // rel32 to a near FF25 thunk, like the mod's trampolines
    memcpy(thunk, "\xFF\x25\0\0\0\0", 6);
    memcpy(thunk + 6, &to, 8);
    const int32_t rel = (int32_t)(thunk - (at + 5));
    memcpy(at + 1, &rel, 4);
    thunk += 16;
}

struct Layout { uint32_t fn, size, part, mark, map, done, siteSum, siteReset; };

Worker Load(const Bytes& code, const Layout& l, bool patched) {
    uint8_t* m = (uint8_t*)VirtualAlloc(nullptr, code.size() + 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!m) exit(2);
    memcpy(m, code.data(), code.size());
    uint8_t* thunk = m + code.size() + 64;
    Jmp(m + l.map, (void*)&MapPages, thunk);
    if (l.done) Jmp(m + l.done, (void*)&SetDone, thunk);  // inlined in 2.02
    if (patched) {
        uint8_t *s = m + l.siteSum, *r = m + l.siteReset;
        m1_stock = (uint64_t)(s + 7);
        m1_resume = (uint64_t)(s + (0xA0ECC - 0xA0E51));
        m1c_resume = (uint64_t)(r + 5);
        s[0] = r[0] = 0xE9;
        s[5] = 0x66; s[6] = 0x90;
        Jmp(s, (void*)&caveM1, thunk);
        Jmp(r, (void*)&caveM1cReset, thunk);
    }
    return (Worker)m;
}

struct World {
    Bytes mgr = Bytes(0x700), pool = Bytes(0x6800), part = Bytes(0x200), model = Bytes(0x200), obj = Bytes(16), vt = Bytes(0x60);
    std::vector<uint32_t> have, want, counters, partBits, pageBits, starts, slots, sel;
    std::vector<uint32_t> table, chunks, entries;
    std::vector<Bytes> nodes;
    uint32_t lods = 1, groups = 0, out = 0xDEAD, lod = 0;
    template <class T> static void Put(Bytes& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof v); }

    World(uint32_t seed, uint32_t nGroups, uint32_t perGroup, uint32_t nNodes, bool tight) {
        std::mt19937 r(seed);
        auto rnd = [&](uint32_t n) { return n ? (uint32_t)(r() % n) : 0u; };
        groups = nGroups;
        lods = 1 + rnd(3);
        lod = rnd(lods);
        starts.resize(lods + 2);
        for (uint32_t i = 0; i < lods; ++i) starts[i + 1] = groups * i / lods;
        const uint32_t words = groups / 32 + 4;
        have.resize(words); want.resize(words); partBits.resize(words); counters.resize(64);
        for (uint32_t& w : have) w = r() & r();
        for (uint32_t& w : want) w = r();
        for (uint32_t g = 0; g < groups; ++g) {
            const uint32_t n = rnd(perGroup + 1), first = (uint32_t)chunks.size() / 2;
            table.insert(table.end(), {first, n, 0, 0, 0, 0});
            for (uint32_t c = 0; c < n; ++c) chunks.insert(chunks.end(), {rnd(3001), rnd(8) ? 1 + rnd(3) : 0});
            entries.insert(entries.end(), {rnd(9), rnd(9)});
        }
        entries.insert(entries.end(), {0, rnd(9), rnd(9), 0});
        for (uint32_t& e : entries) e &= 7;
        if (chunks.empty()) chunks.resize(2);
        pageBits.resize(4096);
        for (uint32_t& w : pageBits) w = tight ? r() & r() : 0;
        slots.resize(8 * 4);
        sel.resize(12 * 4);
        const uint32_t slot = 2, heap = rnd(3);
        sel[slot * 12] = heap;
        sel[slot * 12 + 1] = rnd(64) << 16;
        slots[slot * 8] = rnd(2);
        Put(mgr, 0x134, 1 + rnd(4)); Put(mgr, 0x13C, tight ? rnd(200) : 0x7FFFFFFFu); Put(mgr, 0x14C, (uint16_t)rnd(60000));
        Put(mgr, 0x1C8, pool.data()); Put(mgr, 0x2E8, rnd(3));
        for (uint32_t i = 0; i < 4; ++i) Put(mgr, 0x2F0 + 8 * i, (uint64_t)0x1000 + i);
        Put(mgr, 0x498, sel.data()); Put(mgr, 0x540, pageBits.data());
        Put(mgr, 0x550, (uint32_t)pageBits.size() * 32); Put(mgr, 0x568, slots.data());
        *reinterpret_cast<uint8_t**>(slots.data() + slot * 8 + 2) = part.data();
        *reinterpret_cast<uint8_t**>(slots.data() + slot * 8 + 6) = obj.data();
        Put(obj, 0, vt.data()); Put(vt, 0x50, (void*)&ObjSize);
        g_objSize = (uint64_t)(3000 + rnd(2000)) << 16;
        Put(part, 0x30, model.data()); Put(part, 0x40, table.data()); Put(part, 0x48, chunks.data());
        Put(part, 0x58, counters.data()); Put(part, 0x68, partBits.data()); Put(part, 0xB8, rnd(3) << 16);
        Put(model, 0x158, &lods); Put(model, 0x190, &groups); Put(model, 0x1A8, starts.data()); Put(model, 0x1B0, entries.data());
        const bool three = rnd(2) != 0;
        pool[0x67C0] = three ? 0 : 1;
        for (uint32_t i = 0; i < nNodes; ++i) Append(pool.data(), three ? rnd(3) : 0, Node(nodes, tight ? rnd(12) : 100000));
    }
    void Run(Worker w) { g_calls.clear(); w(mgr.data(), have.data(), want.data(), 2, lod, &out); }
    uint64_t Used() const { uint64_t v; memcpy(&v, mgr.data() + 0x488, 8); return v; }
    uint64_t Capacity() const {
        uint32_t s = 0, k, n;
        for (const Bytes& b : nodes) { memcpy(&n, b.data() + 0x14, 4); s += n; }
        memcpy(&k, mgr.data() + 0x134, 4);
        return (uint64_t)(uint32_t)(s * k) << 16;
    }
};

// everything the worker writes, without the addresses that differ between two worlds
bool Same(const World& a, const World& b) {
    return a.out == b.out && a.counters == b.counters && a.partBits == b.partBits && a.pageBits == b.pageBits && a.slots[16] == b.slots[16] &&
           !memcmp(a.mgr.data() + 0x488, b.mgr.data() + 0x488, 12) && !memcmp(a.part.data() + 0x78, b.part.data() + 0x78, 4) &&
           !memcmp(a.part.data() + 0xB8, b.part.data() + 0xB8, 4);
}
std::vector<Call> Calls(const World& w) {  // the object pointer is a world address
    std::vector<Call> c = g_calls;
    for (Call& x : c) if (x.a[4] == (uint64_t)w.obj.data()) x.a[4] = 7;
    return c;
}
double Time(Worker w, uint32_t nodes) {
    double best = 1e9;
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    for (int k = 0; k < 40; ++k) {
        World x(77, 2000, 3, nodes, false);
        g_calls.reserve(100000);
        QueryPerformanceCounter(&a);
        x.Run(w);
        QueryPerformanceCounter(&b);
        const double us = 1e6 * (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart;
        if (us < best) best = us;
    }
    return best;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 10) return 2;
    std::ifstream in(argv[1], std::ios::binary);
    const Bytes code((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Layout l{};
    uint32_t* f = &l.fn;
    for (int i = 0; i < 8; ++i) f[i] = (uint32_t)strtoul(argv[2 + i], nullptr, 16);
    const Worker stock = Load(code, l, false), patched = Load(code, l, true);

    size_t maps = 0, full = 0, walks = 0;
    for (uint32_t on = 0; on < 2; ++on) {
        m1_enable = on;
        for (uint32_t seed = 1; seed <= 20000; ++seed) {
            const bool tight = seed % 4 != 0;
            const uint32_t groups = seed % 150, per = seed % 7, nodes = seed % 23;
            World a(seed, groups, per, nodes, tight), b(seed, groups, per, nodes, tight);
            a.Run(stock);
            const std::vector<Call> ca = Calls(a);
            m1_refresh = 0;
            b.Run(patched);
            CHECK(ca == Calls(b));
            CHECK(Same(a, b));
            CHECK(m1_refresh <= on);  // on: at most one walk per call; off: none in the cave
            walks += m1_refresh;
            maps += ca.size();
            full += a.out == 0xDEAD;
        }
    }
    CHECK(maps > 10000 && full > 100 && walks > 1000);  // the inputs reach page mapping and the full-pool exit
    // the heap grows during a call (every mapped range appends a segment to one of the lists): still the same result
    m1_enable = 1;
    size_t grown = 0;
    for (uint32_t seed = 1; seed <= 20000; ++seed) {
        const uint32_t groups = seed % 150, per = seed % 7, nodes = seed % 23;
        World a(seed, groups, per, nodes, true), b(seed, groups, per, nodes, true);
        g_growList = a.pool[0x67C0] ? 0 : seed % 3;
        g_growPool = a.pool.data(); g_growNodes = &a.nodes;
        a.Run(stock);
        const std::vector<Call> ca = Calls(a);
        g_growPool = b.pool.data(); g_growNodes = &b.nodes;
        b.Run(patched);
        g_growPool = nullptr;
        CHECK(ca == Calls(b) && Same(a, b) && b.Used() <= b.Capacity());
        grown += a.nodes.size() - nodes;
    }
    CHECK(grown > 10000);
    // many threads at once, more than the cave has entries: each result as stock
    size_t threadBad = 0;
    {
        std::vector<std::thread> ts;
        std::atomic<size_t> bad{0};
        std::atomic<int> ready{0};
        for (uint32_t t = 0; t < 96; ++t) ts.emplace_back([&, t] {
            ++ready;
            while (ready < 96) std::this_thread::yield();
            for (uint32_t seed = 1 + t * 1000; seed <= 300 + t * 1000; ++seed) {
                World a(seed, seed % 150, seed % 7, seed % 23, true), b(seed, seed % 150, seed % 7, seed % 23, true);
                a.Run(stock);
                const std::vector<Call> ca = Calls(a);
                b.Run(patched);
                if (!(ca == Calls(b)) || !Same(a, b)) ++bad;
            }
        });
        for (std::thread& x : ts) x.join();
        threadBad = bad;
    }
    CHECK(threadBad == 0);
    printf("20000 random calls x (off, on): %zu calls out, %zu with a full pool, %zu list walks\n", maps, full, walks);
    for (uint32_t n : {1u, 8u, 32u, 128u}) printf("synthetic timing, %3u pool nodes: stock %.1f us, M1 %.1f us per call\n", n, Time(stock, n), Time(patched, n));
    printf(g_fail ? "FAILED: %d\n" : "m1_harness: ALL OK\n", g_fail);
    return g_fail != 0;
}
