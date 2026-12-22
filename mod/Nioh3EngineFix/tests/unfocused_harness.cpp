// unfocused_harness.cpp - the KeepRunningUnfocused thunk (../../input/unfocused.cpp), run natively. Not a game test.
// Built and run by tests/run_unfocused_test.py: answers "active" only while the switch is on and the real answer is "inactive", and
// counts it; prints its bytes for the disassembly check there.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>

#include "../../input/unfocused.h"

static int g_fail = 0;
#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            ++g_fail;                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
        }                                               \
    } while (0)

static volatile uint8_t g_fakeActive = 0;
static volatile int g_fakeCalls = 0;
__declspec(noinline) static uint8_t FakeIsActive() {
    ++g_fakeCalls;
    return g_fakeActive;
}
static void TestThunk() {
    uint8_t* t = unfocused::TestBuildThunk((void*)&FakeIsActive);
    CHECK(t != nullptr, "thunk page");
    if (!t) return;
    auto f = reinterpret_cast<uint8_t (*)()>(t);
    volatile uint8_t* sw = t + 0x28;
    volatile long* cnt = (volatile long*)(t + 0x2C);
    CHECK(*sw == 1 && *cnt == 0, "switch on, count 0 after build");
    g_fakeActive = 0;
    CHECK(f() == 1 && *cnt == 1, "inactive + switch on -> active, counted");
    *sw = 0;
    CHECK(f() == 0 && *cnt == 1, "switch off -> the real answer");
    g_fakeActive = 1;
    *sw = 1;
    CHECK(f() == 1 && *cnt == 1, "really active -> active, not counted");
    CHECK(g_fakeCalls == 3, "the original is called every time (%d)", g_fakeCalls);
    printf("THUNK");
    for (int i = 0; i < 0x30; ++i) printf(" %02X", t[i]);
    printf("\n");
}

int main() {
    TestThunk();
    printf(g_fail ? "FAILED\n" : "ALL PASSED\n");
    return g_fail != 0;
}
