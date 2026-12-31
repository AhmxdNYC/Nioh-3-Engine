// wkgate_harness.cpp - offline tests of the WK wake gate (src/wkgate.asm, #183411 lost-wake fix). Not a game test.
// Built and run by tests/run_wkgate_harness.py. Prints ALL OK on success.
// Stand-in for the game's job pool (layouts from re/Nioh3.dump.exe, notes/wk-race-183255.md):
//   r15+440h -> pool; pool+10h -> worker array (stride 458h), pool+28h = worker count;
//   worker+418h -> 128 list heads (qword, 0 = empty), worker+448h -> 4-dword priority bitmap.
// Cases: WK off = keep; all empty = skip (r8 = 0); bit set = keep; THE RACE WINDOW (job on a list, its bit not set yet,
// as between 3FB6B and 3FB87 of JobPushToOwner) = keep + wk_rescued (the old gate skipped here); pop-side window (bit
// cleared at 40970, head still holding a job) = keep; null head/bitmap pointers; a live pusher thread.
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>

extern "C" {
int RunGate(void* r15);
extern uint64_t wk_out_rcx, wk_out_r8;
extern uint32_t wk_enable, wk_skipped, wk_kept, wk_rescued;
// caves.asm symbols the gate reads (WS split, off here)
uint32_t ws_enable = 0;
uint64_t ws_ret[3] = {};
uint64_t ws_chk[32] = {};
}

static int g_fail = 0;
#define CHECK(c)                                                 \
    do {                                                         \
        if (!(c)) {                                              \
            printf("FAIL line %d: %s\n", __LINE__, #c);          \
            ++g_fail;                                            \
        }                                                        \
    } while (0)

constexpr int kWorkers = 6;
constexpr size_t kStride = 0x458;
struct Fake {
    alignas(16) uint8_t r15[0x500] = {};
    alignas(16) uint8_t pool[0x40] = {};
    alignas(16) uint8_t workers[kWorkers * kStride] = {};
    alignas(16) volatile uint64_t heads[kWorkers][128] = {};
    alignas(16) volatile uint32_t bits[kWorkers][4] = {};
    Fake() {
        void* p = pool;
        memcpy(r15 + 0x440, &p, 8);
        void* w = workers;
        memcpy(pool + 0x10, &w, 8);
        int n = kWorkers;
        memcpy(pool + 0x28, &n, 4);
        for (int i = 0; i < kWorkers; ++i) {
            void* h = (void*)heads[i];
            void* b = (void*)bits[i];
            memcpy(workers + i * kStride + 0x418, &h, 8);
            memcpy(workers + i * kStride + 0x448, &b, 8);
        }
    }
    void Clear() {
        for (auto& w : heads) for (auto& h : w) h = 0;
        for (auto& w : bits) for (auto& b : w) b = 0;
    }
    uint64_t Pool() const { uint64_t v; memcpy(&v, r15 + 0x440, 8); return v; }
};

int main() {
    static Fake f;
    uint32_t s0, k0, r0;
    auto snap = [&] { s0 = wk_skipped; k0 = wk_kept; r0 = wk_rescued; };

    // 1. WK off: always the stock wake (keep, rcx = [r15+440h]), no counters
    wk_enable = 0;
    snap();
    CHECK(RunGate(f.r15) == 1);
    CHECK(wk_out_rcx == f.Pool() && wk_out_r8 == 0x1234);
    CHECK(wk_skipped == s0 && wk_kept == k0 && wk_rescued == r0);

    wk_enable = 1;
    // 2. nothing queued anywhere: skip, r8 = 0 (the stock "no sleeper" path)
    f.Clear();
    snap();
    CHECK(RunGate(f.r15) == 2);
    CHECK(wk_out_r8 == 0);
    CHECK(wk_skipped == s0 + 1 && wk_kept == k0 && wk_rescued == r0);

    // 3. a bit set (normal queued job): keep by the bitmap pass, not a rescue
    f.Clear();
    f.heads[3][40] = (5ull << 32) | 0x100;
    f.bits[3][1] = 1u << 8;
    snap();
    CHECK(RunGate(f.r15) == 1);
    CHECK(wk_out_rcx == f.Pool() && wk_out_r8 == 0x1234);
    CHECK(wk_kept == k0 + 1 && wk_rescued == r0 && wk_skipped == s0);

    // 4. THE RACE (#183255): pusher did the head CAS (3FB6B) but not the bit (3FB87) yet. Every bitmap reads 0, so the
    //    pre-fix gate skipped here and dropped the only wake. The fix must keep it.
    for (int w = 0; w < kWorkers; ++w)
        for (int prio : {0, 1, 31, 32, 64, 127}) {
            f.Clear();
            f.heads[w][prio] = (0ull << 32) | 0x7;  // tag 0 on a first push: low dword (index) still non-zero
            bool oldGateSkips = true;
            for (auto& ww : f.bits) for (auto b : ww) if (b) oldGateSkips = false;
            CHECK(oldGateSkips);
            snap();
            CHECK(RunGate(f.r15) == 1);
            CHECK(wk_out_rcx == f.Pool() && wk_out_r8 == 0x1234);
            CHECK(wk_rescued == r0 + 1 && wk_kept == k0 + 1 && wk_skipped == s0);
        }
    // tag-only high dword (index wrapped to a negative self-relative value) still counts as a job
    f.Clear();
    f.heads[0][5] = 0xFFFFFFF0ull | (9ull << 32);
    CHECK(RunGate(f.r15) == 1);

    // 5. pop-side window: JobWorkerPoll cleared the bit (40970) while a job still sits on the head (re-set at 409A0)
    f.Clear();
    f.heads[1][3] = (2ull << 32) | 0x40;
    snap();
    CHECK(RunGate(f.r15) == 1);
    CHECK(wk_rescued == r0 + 1);

    // 6. null head / bitmap pointers are skipped, not dereferenced
    f.Clear();
    {
        static Fake g;
        g.Clear();
        void* z = nullptr;
        memcpy(g.workers + 2 * kStride + 0x418, &z, 8);
        memcpy(g.workers + 2 * kStride + 0x448, &z, 8);
        CHECK(RunGate(g.r15) == 2);
        g.heads[4][9] = 1;
        CHECK(RunGate(g.r15) == 1);
    }

    // 7. live pusher: thread P publishes the head first and the bit 0-200 us later (the 3FB6B..3FB87 window, widened as a
    //    preempted pusher would); thread G gates continuously. A skip while a job is on any list is a lost wake.
    {
        f.Clear();
        std::atomic<bool> stop{false};
        std::atomic<int> lost{0}, windowHits{0};
        const uint32_t r1 = wk_rescued;
        std::thread pusher([&] {
            // 20000 pushes, and on a busy PC (pusher done before the gate thread got a time slice) on until the window was hit
            for (int i = 0; (i < 20000 || (*(volatile uint32_t*)&wk_rescued == r1 && i < 50000000)) && !stop; ++i) {
                const int w = i % kWorkers, prio = (i * 7) % 128;
                InterlockedExchange64((volatile LONG64*)&f.heads[w][prio], (LONG64)(((uint64_t)i << 32) | 0x10));
                for (volatile int s = 0; s < (i % 50) * 40; ++s) {}
                InterlockedOr((volatile LONG*)&f.bits[w][prio / 32], (LONG)(1u << (prio % 32)));
                // pop: clear the bit, then the head (pop side order 40970 -> 4098C)
                InterlockedAnd((volatile LONG*)&f.bits[w][prio / 32], (LONG) ~(1u << (prio % 32)));
                InterlockedExchange64((volatile LONG64*)&f.heads[w][prio], 0);
            }
            stop = true;
        });
        while (!stop) {
            // a job that sits on the same head (same unique word) before AND after the gate call was queued the whole
            // time the gate scanned: a skip then is a lost wake.
            int fw = -1, fp = -1;
            uint64_t fv = 0;
            for (int w = 0; w < kWorkers && fw < 0; ++w)
                for (int p = 0; p < 128; ++p)
                    if (const uint64_t v = f.heads[w][p]) { fw = w; fp = p; fv = v; break; }
            const int r = RunGate(f.r15);
            if (r == 2 && fw >= 0 && f.heads[fw][fp] == fv) ++lost;
        }
        pusher.join();
        windowHits = (int)(wk_rescued - r1);
        printf("live pusher: re-check kept %d wakes in the push window, suspicious skips %d\n", windowHits.load(), lost.load());
        CHECK(windowHits > 0);
        CHECK(lost == 0);
    }

    if (g_fail) {
        printf("%d FAILED\n", g_fail);
        return 1;
    }
    printf("ALL OK (skipped %u kept %u rescued %u)\n", wk_skipped, wk_kept, wk_rescued);
    return 0;
}
