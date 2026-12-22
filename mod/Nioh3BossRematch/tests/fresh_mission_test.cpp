// fresh_mission_test.cpp - boss_rematch/fresh_mission_calc.h: both forms of the game's reset function, wrong code, and the writes.
#include "../../boss_rematch/fresh_mission_calc.h"
#include <cstdio>
#include <vector>
static int bad = 0;
static void Check(bool ok, const char* what) { if (!ok) { ++bad; printf("FAIL: %s\n", what); } }

static const std::vector<uint8_t> k202 = {
    0x48,0x8B,0x41,0x08, 0x33,0xD2, 0x41,0xB8,0,4,0,0, 0x89,0x50,0x48, 0x48,0x8B,0x41,0x08, 0x89,0x50,0x68, 0x48,0x8B,0x41,0x08,
    0x89,0x90,0x88,0,0,0, 0xBA,0xFF,0,0,0, 0x48,0x8B,0x49,0x08, 0x48,0x81,0xC1,0x30,1,0,0, 0xE9,1,2,3,4, 0xCC,0xCC,0xCC,
    0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC};
static const std::vector<uint8_t> k300 = {
    0x48,0x89,0x5C,0x24,0x10, 0x57, 0x48,0x83,0xEC,0x20, 0x48,0x8B,0x41,0x08, 0x33,0xFF, 0x48,0x8B,0xD9, 0xBA,0xFF,0,0,0,
    0x41,0xB8,0,4,0,0, 0x89,0xB8,0x04,2,0,0, 0x48,0x8B,0x41,0x08, 0x89,0xB8,0x24,2,0,0, 0x48,0x8B,0x41,0x08, 0x89,0xB8,0x44,2,0,0,
    0x48,0x8B,0x49,0x08, 0x48,0x81,0xC1,0xF0,2,0,0, 0xE8};

int main() {
    Check(k202.size() >= kFreshCodeSize && k300.size() == kFreshCodeSize, "fixture sizes");
    FreshLayout a, b;
    Check(FreshLayoutOf(k202.data(), a) && a.counter[0] == 0x48 && a.counter[1] == 0x68 && a.counter[2] == 0x88 && a.row == 0x130, "2.02");
    Check(FreshLayoutOf(k300.data(), b) && b.counter[0] == 0x204 && b.counter[1] == 0x224 && b.counter[2] == 0x244 && b.row == 0x2F0, "3.00.x");
    const auto refused = [](std::vector<uint8_t> c, size_t at, uint8_t v) {
        c[at] = v;
        FreshLayout l;
        return !FreshLayoutOf(c.data(), l) && !l.row;
    };
    Check(refused(k300, 26, 1), "another row size");
    Check(refused(k300, 32, 8), "counters not 20h apart");
    Check(refused(k300, 64, 0), "row over the counters");
    Check(refused(k300, 65, 1), "row far outside");
    Check(refused(k300, 67, 0x90) && refused(k202, 48, 0x90), "no fill call");
    Check(refused(k202, 14, 0x28), "counter on the mission id");
    for (const FreshLayout& l : {a, b}) {
        std::vector<uint8_t> ms(0x1400, 0x11), want = ms;
        for (const uint32_t c : l.counter) memset(&want[c], 0, 4);
        memset(&want[l.row], 0xFF, kFreshRowSize);
        Check(FreshReset(l, [&](uint32_t at, const void* p, size_t n) { memcpy(&ms[at], p, n); return true; }) && ms == want, "exactly the counters and the row");
        int n = 0;
        Check(!FreshReset(l, [&](uint32_t, const void*, size_t) { return ++n < 2; }) && n == 2, "stops at a failed write");
    }
    int n = 0;
    Check(!FreshReset(FreshLayout{}, [&](uint32_t, const void*, size_t) { ++n; return true; }) && !n, "unknown layout: no write");
    printf("fresh mission: %s\n", bad ? "FAILED" : "ALL OK");
    return bad != 0;
}
