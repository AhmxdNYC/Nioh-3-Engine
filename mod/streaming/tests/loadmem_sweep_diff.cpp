// loadmem Sweep differential driver (M6 P5b #160163): same driver linked with base or new loadmem.cpp, outputs diffed.
// Build twice (zig c++ -target x86_64-windows-gnu -std=c++17 -fms-extensions -I<tree>/mod/Nioh3EngineFix -I<tree>/mod/shared drv <tree>/.../src/loadmem.cpp), base and new tree, run under wine, cmp outputs.
// 200 heaps x 6 sweeps: random free lists over 1..70 bins, bad nodes (misaligned / out of range / negative size), bins below base,
// lock failures 20%, reset failures 15%, 3 minBytes/slice configs; prints every reset (relative addr+len) and all Stats except timings.
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "src/loadmem.h"
using namespace loadmem::testing;
static uint64_t rs;
static uint64_t R() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static uint8_t* mem; static uintptr_t B;
static int locked, lockCalls, unlockCalls, resetUnlocked, lockFailPct, resetFailPct;
static FILE* o;
static int FLock(void*) { ++lockCalls; if ((int)(R() % 100) < lockFailPct) return 1; ++locked; return 0; }
static int FUnlock(void*) { ++unlockCalls; --locked; return 0; }
static bool FReset(uintptr_t a, size_t n) { const bool ok = (int)(R() % 100) >= resetFailPct; fprintf(o, " R%llx+%llx%s", (unsigned long long)(a - B), (unsigned long long)n, ok ? "" : "!"); if (!locked) ++resetUnlocked; return ok; }
static void W(uintptr_t a, uint64_t v) { memcpy((void*)a, &v, 8); }
struct Ch { uintptr_t c; int64_t S; };
int main() {
    o = stdout;
    const size_t size = 96u << 20;
    mem = (uint8_t*)VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    B = (uintptr_t)mem;
    static uint8_t heapObj[0xB0];
    const uintptr_t h = (uintptr_t)heapObj;
    Ops ops; ops.lock = FLock; ops.unlock = FUnlock; ops.reset = FReset; SetOps(ops);
    for (int ci = 0; ci < 200; ++ci) {
        rs = 0x9E3779B97F4A7C15ull ^ (uint64_t)ci * 7919;
        lockFailPct = ci % 5 == 1 ? 20 : 0; resetFailPct = ci % 4 == 2 ? 15 : 0;
        memset(heapObj, 0, sizeof heapObj);
        const uint32_t nb = 1 + R() % (ci % 9 == 0 ? 70 : 12);   // > 64 = rejected
        const uintptr_t bins = B + 0x100, first = B + 0x1000;
        std::vector<Ch> ch; uintptr_t c = first;
        while (c < B + size - (8u << 20) && ch.size() < 400) {
            const uint64_t kinds[] = {0x40, 0x1000, 0x3F000, 0x40000, 0x41230, 0x100000, 0x2A0000, 0x800000};
            int64_t S = (int64_t)(kinds[R() % 8] + (R() % 4) * 0x10);
            ch.push_back({c, S}); c += 0x20 + (uint64_t)S;
        }
        const uintptr_t end = c;
        W(h + 0x18, ci % 23 == 5 ? 0x30 : 0x20); W(h + 0x20, B); W(h + 0x28, first); W(h + 0x30, end); W(h + 0x38, bins);
        memcpy((void*)(h + 0x44), &nb, 4);
        Cfg cfg; cfg.budgetUs = 0xFFFFFFFFu; cfg.minBytes = (size_t[]){256 * 1024, 4096, 1}[ci % 3]; cfg.sliceBytes = (size_t[]){128u << 20, 0x10000, 0x3000}[ci % 3];
        HeapState* hs = NewState(h);
        Stats st;
        fprintf(o, "case %d nb %u chunks %zu valid %d\n", ci, nb, ch.size(), (int)ValidHeap(h));
        for (int sweep = 0; sweep < 6; ++sweep) {
            // relink: random subset free, spread over bins; a few bad nodes
            for (uint32_t b = 0; b < 64; ++b) W(bins + 8 * b, 0);
            std::vector<uintptr_t> head(nb, 0);
            for (size_t i = 0; i < ch.size(); ++i) {
                const bool fr = (R() % 100) < (sweep ? 85u : 60u);
                int64_t S = ch[i].S;
                if (sweep && R() % 40 == 0) S = -S;            // negative = allocated (bad if linked)
                W(ch[i].c, i ? ch[i - 1].c : 0); W(ch[i].c + 8, (uint64_t)S); W(ch[i].c + 0x10, 0);
                if (!fr) { W(ch[i].c + 0x18, 0); continue; }
                const uint32_t b = (uint32_t)(R() % nb);
                W(ch[i].c + 0x18, head[b]); head[b] = ch[i].c;
            }
            if (R() % 6 == 0 && nb) head[R() % nb] = first + 8;      // misaligned
            if (R() % 6 == 0 && nb) head[R() % nb] = end + 0x100;    // out of range
            for (uint32_t b = 0; b < nb && b < 64; ++b) W(bins + 8 * b, head[b]);
            if (ci % 31 == 7 && sweep == 3) W(h + 0x38, B - 0x100);   // bins below base
            Stats s0 = st;
            fprintf(o, "s%d:", sweep);
            Sweep(hs, cfg, st);
            fprintf(o, "\n  chunks %llu bytes %llu capped %llu fails %llu nodes %llu bad %llu | lock %d unlock %d unlockedReset %d (d nodes %llu)\n",
                    st.chunks, st.bytes, st.capped, st.resetFails, st.nodes, st.badNodes, lockCalls, unlockCalls, resetUnlocked, st.nodes - s0.nodes);
        }
        DeleteState(hs);
    }
    return 0;
}
