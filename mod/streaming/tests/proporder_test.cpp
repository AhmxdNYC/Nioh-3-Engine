// proporder_test.cpp - nearest first in the loader's list (proporder_calc.h): the numbers, the order the game's sort gives with them, and
// the code at the two places run for real. No game.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <limits>
#include <vector>
#include "../proporder_calc.h"

using namespace proporder;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct Regs {  // what the game has in its registers at the two places
    uint64_t loader, request, object, input, owner;
    int64_t stock;
};
static Regs g_got;
static int g_calls = 0;
static void Got(uint64_t request, uint64_t object, uint64_t input, int stock, uint64_t owner) {
    g_got = {0, request, object, input, owner, stock};
    ++g_calls;
    volatile char scratch[64];  // uses its stack
    for (char volatile& c : scratch) c = 1;
}

// A stand-in for the object update: its frame, its registers, then the place itself; returns rcx.
static size_t Frame(uint8_t* p, bool shared, const uint8_t* site, size_t siteLen, size_t* siteAt) {
    size_t n = 0;
    const auto put = [&](std::initializer_list<int> b) { for (const int v : b) p[n++] = (uint8_t)v; };
    put({0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x56, 0x48, 0x83, 0xEC, 0x68});  // push r12,r14,r15,rsi ; sub rsp,68h
    put({0x4C, 0x8B, 0x31, 0x48, 0x8B, 0x31});                               // mov r14,[rcx] ; mov rsi,[rcx]
    put({0x48, 0x8B, 0x41, 0x10, 0x48, 0x89, 0x44, 0x24, 0x48});             // [rsp+48h] = object
    put({0x48, 0x8B, 0x41, 0x18, 0x48, 0x89, 0x44, 0x24, 0x58});             // [rsp+58h] = input
    put({0x4C, 0x8B, 0x61, 0x20});                                           // mov r12,[rcx+20h]
    put({0x8B, 0x41, 0x28});                                                 // mov eax,[rcx+28h]
    if (shared) put({0x4C, 0x8B, 0x79, 0x08});                               // mov r15,[rcx+8]  (request)
    else put({0x4C, 0x8B, 0x79, 0x10, 0x48, 0x8B, 0x49, 0x08});              // mov r15,[rcx+10h] (object) ; mov rcx,[rcx+8]
    *siteAt = n;
    memcpy(p + n, site, siteLen);
    n += siteLen;
    put({0x48, 0x8B, 0xC1, 0x48, 0x83, 0xC4, 0x68, 0x5E, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5C, 0xC3});  // mov rax,rcx ; frame off ; ret
    return n;
}

int main() {
    // ---- numbers ----
    const float eye[3] = {100, 200, 300}, pos[3] = {100, 200, 5300}, one[3] = {1, 1, 1}, none[3] = {0, 0, 0}, big[3] = {0, 0, 4000};
    CHECK(Distance(eye, pos, one, none) == 5000.0f && Distance(eye, pos, one, big) == 3000.0f);
    const float half[3] = {1, 1, 0.5f}, huge[3] = {0, 0, 90000}, nan[3] = {std::numeric_limits<float>::quiet_NaN(), 0, 0};
    CHECK(Distance(eye, pos, half, big) == 4000.0f && Distance(eye, pos, one, huge) == 0.0f && Distance(eye, nan, one, none) == 0.0f);
    for (int p : {-3, -2, -1, 0, 1, 2, 3, 6, 255}) CHECK(Priority(p, 90000.0f, 777) == p);  // other kinds: untouched
    CHECK(Priority(4, 0, 0) == 4 && Priority(5, 499, 0) == 5 && Priority(5, 500, 0) == 6 && Priority(4, 1e9f, 0) == 404);
    CHECK(Priority(5, std::numeric_limits<float>::infinity(), 0) == 405 && Priority(5, std::numeric_limits<float>::quiet_NaN(), 0) == 5);
    CHECK(Priority(5, 0, 10) == 15);

    // ---- the order: 3000 far objects asked for first, then one 8 m away; the game's sort is stable and puts the smallest first ----
    struct Req { int number, id; };
    const auto placeOf = [](bool nearFirst) {
        std::vector<Req> q;
        for (int i = 0; i < 3000; ++i) q.push_back({nearFirst ? Priority(i % 2 ? 4 : 5, 5000.0f + i * 10, 0) : (i % 2 ? 4 : 5), i});
        q.push_back({nearFirst ? Priority(5, 800, 0) : 5, 9999});
        q.push_back({3, 7777});  // another kind stays in front
        std::stable_sort(q.begin(), q.end(), [](const Req& a, const Req& b) { return a.number < b.number; });
        CHECK(q[0].id == 7777);
        return (int)(std::find_if(q.begin(), q.end(), [](const Req& r) { return r.id == 9999; }) - q.begin());
    };
    CHECK(placeOf(false) == 3001 && placeOf(true) == 1);
    // 100 m away, asked for at 0 s, is not passed by a near one asked for after 20 s
    CHECK(Priority(5, 10000, 0) <= Priority(5, 0, 20) && Priority(5, 10000, 0) > Priority(5, 0, 19));

    // ---- what became of a request ----
    CHECK(FateOf(true, true, 3, 5000) == Fate::kPending && FateOf(true, true, 0, 100) == Fate::kPending && FateOf(true, true, 0, 300) == Fate::kGone);
    CHECK(FateOf(true, true, 5, 10) == Fate::kLoaded && FateOf(false, true, 5, 10) == Fate::kGone && FateOf(true, false, 5, 10) == Fate::kGone);
    CHECK(FateOf(true, true, 3, 120001) == Fate::kGone);
    Waits w;
    w.Add(1000);
    w.Add(3000);
    CHECK(w.n == 2 && w.maxMs == 3000 && w.AvgS() == 2.0 && Waits().AvgS() == 0.0);

    // ---- the code at the two places ----
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!page) return 1;
    Shared* s = (Shared*)(page + 4096);
    s->fn = (uint64_t)&Got;
    CHECK(EmitHook(page, 40, true, (uint64_t)page, (uint64_t)s, (uint64_t)page) == 0);
    CHECK(EmitHook(page, 256, true, (uint64_t)page, (uint64_t)page + 0x100000000ull, (uint64_t)page) == 0);
    for (const bool shared : {true, false}) {
        uint8_t* game = page + 1024;
        uint8_t* code = page + 512;
        const uint8_t* site = shared ? kSharedSite : kOwnSite;
        const size_t len = shared ? sizeof kSharedSite : sizeof kOwnSite;
        size_t at = 0;
        Frame(game, shared, site, len, &at);
        const auto call = (uint64_t(*)(const Regs*))game;
        uint8_t request[0x90] = {};
        const Regs r = {0x10000, (uint64_t)request, 0x2222, 0x3333, 0x4444, 5};
        CHECK(call(&r) == 0x10098 && *(int*)(request + 0x50) == 5);  // the game's own bytes: the stand-in is right
        const size_t n = EmitHook(code, 256, shared, (uint64_t)code, (uint64_t)s, (uint64_t)(game + at + len));
        CHECK(n > 0 && n < 80);
        memset(game + at, 0x90, len);
        game[at] = 0xE9;
        const int32_t rel = (int32_t)(code - (game + at + 5));
        memcpy(game + at + 1, &rel, 4);
        FlushInstructionCache(GetCurrentProcess(), page, 4096);
        g_calls = 0;
        s->loader = 0;
        CHECK(call(&r) == 0x10098 && g_calls == 1 && s->loader == r.loader);
        CHECK(g_got.request == r.request && g_got.object == r.object && g_got.input == r.input && g_got.stock == 5);
        CHECK(g_got.owner == (shared ? r.owner : r.object));
    }
    std::printf(g_fail ? "proporder_test: %d FAILED\n" : "proporder_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
