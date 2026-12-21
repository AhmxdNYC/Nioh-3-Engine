// FgUiWait (#170894): the patched Present site must call ID3D12CommandQueue::Wait (vtable slot 15) on the same queue
// and fence, with framesSent (stock, sub 0) or framesSent - 2 clamped at 0 (sub 2).
#include "../../perf/fguiwait.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

struct FakeQueue { void** vt; };
static void* g_q; static void* g_f; static uint64_t g_v; static int g_calls;
static long __stdcall FakeWait(void* q, void* f, uint64_t v) { g_q = q; g_f = f; g_v = v; ++g_calls; return 0x1234; }
static long __stdcall Wrong(void*, void*, uint64_t) { ++fails; std::printf("FAIL wrong vtable slot\n"); return -1; }

int main() {
    using fguiwait::WaitValue;
    CHECK(WaitValue(0, 0) == 0);
    CHECK(WaitValue(7, 0) == 7);          // stock
    CHECK(WaitValue(7, 2) == 5);          // one Present older
    CHECK(WaitValue(2, 2) == 0);
    CHECK(WaitValue(1, 2) == 0);          // clamp: never a value above what was ever signalled... nor wrap
    CHECK(WaitValue(0, 2) == 0);
    CHECK(WaitValue(~0ull, 2) == ~0ull - 2);

    void* vt[16];
    for (auto& p : vt) p = (void*)&Wrong;
    vt[15] = (void*)&FakeWait;
    FakeQueue q{vt};
    int fence = 0;
    long hr = fguiwait::CallQueueWait(&q, &fence, 41, 0);
    CHECK(hr == 0x1234 && g_calls == 1 && g_q == &q && g_f == &fence && g_v == 41);
    hr = fguiwait::CallQueueWait(&q, &fence, 41, 2);
    CHECK(hr == 0x1234 && g_calls == 2 && g_q == &q && g_f == &fence && g_v == 39);
    fguiwait::CallQueueWait(&q, &fence, 1, 2);
    CHECK(g_v == 0);
    if (fails) { std::printf("fguiwait_test: %d FAILED\n", fails); return 1; }
    std::printf("fguiwait_test: OK\n");
    return 0;
}
