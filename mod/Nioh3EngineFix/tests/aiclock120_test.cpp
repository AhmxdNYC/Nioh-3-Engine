// aiclock120_test.cpp - AiClock120 offline proof (GH #333, no game): the site byte check on the real v2.02 / DLC2 bytes,
// the units a half-rate step adds (real time at any fps, stock at a true 120), and the Clock thunk run inside a copy of the
// game's clock code (DLC2 3.00.01 / 3.00.02 +20828A: test rax,rax ; je ; mov eax,[rax+8F0h] ; add eax,[rdi+84h] ; jmp ;
// mov eax,[rdi+84h] ; add [rdi+1AF8h],eax).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <intrin.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../fps120/aitimer120_thunk.h"
#include "../../fps120/aistepreal_calc.h"
#include "../../fps120/aiclock120_calc.h"

namespace T = aitimer120_thunk;

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

// the per-thread slots, laid out as aitimer120.cpp's AiSlots (static TLS of this exe, reached via gs:[58h][_tls_index])
struct TSlots { uint64_t interval, stepInt, stepReal, clock; };
static thread_local TSlots t_s = {0, 0, 0, 0};
extern "C" unsigned long _tls_index;

// The clock code as it is in the dumps, from 20 bytes before the site to the mov r9b after it.
// v2.02 (C:/nioh3-re/Nioh3.mem.bin +27D5CD) and DLC2 3.00.01 / 3.00.02 (+20828F, the same bytes in both).
static const uint8_t kV202[] = {0x8B, 0x80, 0xDC, 0x08, 0x00, 0x00, 0x03, 0x87, 0x84, 0x00, 0x00, 0x00, 0xEB,
                                0x06, 0x8B, 0x87, 0x84, 0x00, 0x00, 0x00, 0x01, 0x87, 0xB8, 0x1A, 0x00, 0x00,
                                0xF3, 0x0F, 0x10, 0x97, 0x2C, 0x19, 0x00, 0x00, 0x45, 0x8A, 0xCD};
static const uint8_t kDlc2[] = {0x8B, 0x80, 0xF0, 0x08, 0x00, 0x00, 0x03, 0x87, 0x84, 0x00, 0x00, 0x00, 0xEB,
                                0x06, 0x8B, 0x87, 0x84, 0x00, 0x00, 0x00, 0x01, 0x87, 0xF8, 0x1A, 0x00, 0x00,
                                0xF3, 0x0F, 0x10, 0x97, 0x5C, 0x19, 0x00, 0x00, 0x45, 0x8A, 0xCD};

static void SiteCheck() {
    CHECK(T::ClockSiteDisp(kV202 + T::kClockBack) == 0x1AB8, "v2.02 clock disp");
    CHECK(T::ClockSiteDisp(kDlc2 + T::kClockBack) == 0x1AF8, "DLC2 clock disp");
    // any non-displacement byte changed (another patch, another instruction) = not installed
    int refused = 0, kept = 0;
    for (size_t i = 0; i < sizeof kDlc2; ++i) {
        uint8_t b[sizeof kDlc2];
        memcpy(b, kDlc2, sizeof b);
        b[i] ^= 0x01;
        const uint32_t d = T::ClockSiteDisp(b + T::kClockBack);
        if (T::kClockMask[i]) refused += d == 0;
        else kept += d != 0;
    }
    size_t masked = 0, fixed = 0;
    for (bool m : T::kClockMask) (m ? fixed : masked)++;
    CHECK(refused == (int)fixed && masked == 6 && kept == (int)masked, "mask: %d/%zu refused, %d/%zu kept", refused, fixed, kept, masked);
    uint8_t bad[sizeof kDlc2];
    memcpy(bad, kDlc2, sizeof bad);
    bad[24] = 0x01;  // disp 0x11AF8: outside the controller block = refused
    CHECK(T::ClockSiteDisp(bad + T::kClockBack) == 0, "insane disp refused");
    CHECK(T::ClockSiteDisp(nullptr) == 0, "null");
    printf("PASS aiclock120 site: v2.02 C+1AB8h, DLC2 C+1AF8h; %zu fixed bytes each refuse a change, the %zu displacement "
           "bytes are masked\n", fixed, masked);
}

// 120 fps cap, real fps F, one character on the half-rate gate: a step every 2nd frame with [chr+8FCh] = 60 / F.
// Returns the behaviour clock gained per real second (fix), and the stock gain via *stock.
static double ClockRate(double fps, double* stock, int* minU, int* maxU, double jitter = 0.0) {
    static aistepreal::Ent tab[aistepreal::kTab];
    memset(tab, 0, sizeof tab);
    int key = 0;
    const int frames = (int)(fps * 20);  // 20 s
    double t = 0;
    long sum = 0, st = 0;
    *minU = 1 << 30;
    *maxU = -1;
    uint32_t ms = 1000;
    for (int f = 0; f < frames; ++f) {
        double dt = 1.0 / fps;
        if (jitter > 0) dt *= (f % 3 == 0) ? 1.0 + jitter : (f % 3 == 1 ? 1.0 - jitter : 1.0);
        t += dt;
        ms = 1000 + (uint32_t)(t * 1000);
        const float perFrame = (float)(60.0 * dt);
        if (f % 2 == 1) {  // this character's parity: RealStep = 2 x this frame's [chr+8FCh]
            const int u = aiclock120::Units(tab, &key, perFrame, ms);
            sum += u;
            st += 1;  // C+84h
            if (u < *minU) *minU = u;
            if (u > *maxU) *maxU = u;
        }
    }
    *stock = st / t;
    return sum / t;
}

static void UnitsCheck() {
    struct Case { double fps; } cs[] = {{120}, {119}, {110}, {108}, {90}, {75.9}, {66}, {50}, {48}};
    char buf[512];
    size_t k = 0;
    for (const Case& c : cs) {
        double st = 0;
        int lo = 0, hi = 0;
        const double r = ClockRate(c.fps, &st, &lo, &hi);
        CHECK(std::fabs(r - 60.0) < 0.5, "fps %.1f: clock %.2f/s, want 60", c.fps, r);
        CHECK(std::fabs(st - c.fps / 2) < 0.6, "fps %.1f: stock %.2f/s, want %.1f", c.fps, st, c.fps / 2);
        if (c.fps == 120) CHECK(lo == 1 && hi == 1, "true 120 must add exactly 1 every step (stock): %d..%d", lo, hi);
        k += (size_t)snprintf(buf + k, sizeof buf - k, " %.0f fps: stock %.1f/s fix %.1f/s (%d..%d);", c.fps, st, r, lo, hi);
    }
    // uneven frame pacing (+-30 % around the mean): still real time
    double st = 0;
    int lo = 0, hi = 0;
    const double r = ClockRate(80, &st, &lo, &hi, 0.3);
    CHECK(std::fabs(r - 60.0) < 1.0, "jitter: clock %.2f/s", r);
    // a hitch: a 1 s frame adds at most kMax, a bad [chr+8FCh] gives the game's 1
    aistepreal::Ent tab[aistepreal::kTab];
    memset(tab, 0, sizeof tab);
    int key = 0;
    CHECK(aiclock120::Units(tab, &key, 60.0f, 5000) == aiclock120::kMax, "hitch clamp");
    CHECK(aiclock120::Units(tab, &key, NAN, 5000) == 1 && aiclock120::Units(tab, &key, -1.0f, 5000) == 1, "bad step = 1");
    CHECK(aiclock120::Units(tab, &key, 0.5f, 5000, 3) == 3, "AiStepReal's units used as given");
    CHECK(aiclock120::Units(tab, &key, 0.5f, 5000, 99) == aiclock120::kMax, "AiStepReal units clamped");
    printf("PASS aiclock120 units (120 cap, half-rate step):%s jitter 80 fps fix %.1f/s; hitch <= %d\n", buf, r, aiclock120::kMax);
}

struct ThreadArg { uint8_t* c; void (*run)(uint8_t*, uint8_t*); };
static DWORD WINAPI OtherThread(void* p) {
    ThreadArg* x = (ThreadArg*)p;
    x->run(x->c, nullptr);
    return 0;
}

// run(C = rcx, chr = rdx (0 = no character)) through a copy of the game's clock code whose site calls the Clock thunk.
static void ThunkCheck() {
    uint8_t* pg = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    CHECK(pg != nullptr, "page");
    if (!pg) return;
    const uintptr_t* tlsArr = (const uintptr_t*)__readgsqword(0x58);
    const uintptr_t blk = tlsArr[_tls_index];
    const T::Slots s4 = T::ThreadSlots(_tls_index, blk, &t_s.interval, &t_s.stepInt, &t_s.stepReal, &t_s.clock);
    CHECK(s4.ok && s4.clock == s4.stepReal + 8, "slots");
    CHECK(!T::ThreadSlots(_tls_index, blk, &t_s.interval, &t_s.stepInt, &t_s.stepReal, &t_s.stepReal).ok, "dup clock slot");
    CHECK(!T::ThreadSlots(_tls_index, blk, &t_s.interval, &t_s.stepInt, &t_s.stepReal, &t_s.interval).ok, "dup clock slot 2");
    const T::Slots s3 = T::ThreadSlots(_tls_index, blk, &t_s.interval, &t_s.stepInt, &t_s.stepReal);
    CHECK(s3.ok && s3.clock == 0, "no clock slot");
    CHECK(!T::BuildClock(pg, s3, 0x1AF8), "no slot = no thunk");
    CHECK(!T::BuildClock(pg, s4, 0), "no disp = no thunk");
    // the rest of the page: an AiTimer120 page (Build) must stay intact below kClock
    const T::Layout L = T::Build(pg, 0x1000, 0x2000, 0x3000, 0x4000, s4, true);
    CHECK(L.ok && L.size <= T::kClock, "Build ends below the Clock thunk (%zu)", L.size);
    std::vector<uint8_t> before(pg, pg + T::kClock);
    size_t at = 0;
    CHECK(T::BuildClock(pg, s4, 0x1AF8, &at) && at == T::kClock, "BuildClock");
    CHECK(memcmp(before.data(), pg, T::kClock) == 0, "BuildClock touched the AiTimer120 thunks");

    // stub at +0x800: push rdi ; push rbx ; sub rsp,28h ; mov rdi,rcx ; mov rax,rdx ; <game bytes +20828A with the site
    // patched> ; mov rbx,r10-check... ; add rsp,28h ; pop rbx ; pop rdi ; ret
    std::vector<uint8_t> v = {0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF, 0x48, 0x89, 0xD0};
    const uint8_t game[] = {0x48, 0x85, 0xC0, 0x74, 0x0E,              // test rax,rax ; je +0Eh (to mov eax,[rdi+84h])
                            0x8B, 0x80, 0xF0, 0x08, 0x00, 0x00,        // mov eax,[rax+8F0h]
                            0x03, 0x87, 0x84, 0x00, 0x00, 0x00,        // add eax,[rdi+84h]
                            0xEB, 0x06,                                // jmp site
                            0x8B, 0x87, 0x84, 0x00, 0x00, 0x00};       // mov eax,[rdi+84h]
    v.insert(v.end(), game, game + sizeof game);
    const size_t site = 0x800 + v.size();
    v.insert(v.end(), {0x01, 0x87, 0xF8, 0x1A, 0x00, 0x00});         // the original add (patched below)
    v.insert(v.end(), {0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5F, 0xC3});
    memcpy(pg + 0x800, v.data(), v.size());
    CHECK(T::ClockSiteDisp(pg + site) == 0, "stub bytes are not the full pattern (no movss after): not used for install");
    auto run = reinterpret_cast<void (*)(uint8_t*, uint8_t*)>(pg + 0x800);
    alignas(16) static uint8_t C[0x2000], chr[0xA00];
    *(int32_t*)(C + 0x84) = 1;
    *(int32_t*)(C + 0x1AF8) = 100;
    *(int32_t*)(chr + 0x8F0) = 3;
    FlushInstructionCache(GetCurrentProcess(), pg, 8192);
    run(C, chr);  // stock code: 100 + 3 + 1
    CHECK(*(int32_t*)(C + 0x1AF8) == 104, "stock add %d", *(int32_t*)(C + 0x1AF8));
    // patch the site: call Clock ; nop
    const int32_t rel = (int32_t)((intptr_t)(pg + T::kClock) - (intptr_t)(pg + site + 5));
    pg[site] = 0xE8;
    memcpy(pg + site + 1, &rel, 4);
    pg[site + 5] = 0x90;
    FlushInstructionCache(GetCurrentProcess(), pg, 8192);
    t_s.clock = 0;  // outside an AI step / full-rate step: the game's add
    run(C, chr);
    CHECK(*(int32_t*)(C + 0x1AF8) == 108, "slot empty = stock (%d)", *(int32_t*)(C + 0x1AF8));
    t_s.clock = (1ull << 32) | 2u;  // half-rate step that covered 2 units: frozen 3 + 2
    run(C, chr);
    CHECK(*(int32_t*)(C + 0x1AF8) == 113 && t_s.clock == 0, "set slot: +5 and consumed (%d, slot %llx)",
          *(int32_t*)(C + 0x1AF8), (unsigned long long)t_s.clock);
    run(C, chr);  // consumed: the next add (outside a step) is stock again
    CHECK(*(int32_t*)(C + 0x1AF8) == 117, "after consume = stock (%d)", *(int32_t*)(C + 0x1AF8));
    t_s.clock = 1ull << 32;  // 0 whole units this step (fraction carried), no character
    run(C, nullptr);
    CHECK(*(int32_t*)(C + 0x1AF8) == 117 && t_s.clock == 0, "0 units, no character (%d)", *(int32_t*)(C + 0x1AF8));
    t_s.clock = (1ull << 32) | 1u;  // true 120 fps: 1 unit = the game's C+84h
    run(C, nullptr);
    CHECK(*(int32_t*)(C + 0x1AF8) == 118, "1 unit = stock (%d)", *(int32_t*)(C + 0x1AF8));
    // 30 fps cap: C+84h = 2, slot never set there (full-rate step): stock 2
    *(int32_t*)(C + 0x84) = 2;
    run(C, nullptr);
    CHECK(*(int32_t*)(C + 0x1AF8) == 120, "30 cap stock (%d)", *(int32_t*)(C + 0x1AF8));
    // another thread's slot is its own: a set slot here is not seen there
    t_s.clock = (1ull << 32) | 7u;
    ThreadArg a = {C, run};
    HANDLE h = CreateThread(nullptr, 0, OtherThread, &a, 0, nullptr);
    WaitForSingleObject(h, INFINITE);
    CloseHandle(h);
    CHECK(*(int32_t*)(C + 0x1AF8) == 122 && t_s.clock == ((1ull << 32) | 7u), "other thread stock (%d)", *(int32_t*)(C + 0x1AF8));
    t_s.clock = 0;
    // volatile registers other than rax / r11 and every non-volatile one survive the thunk; flags are dead at the site
    std::vector<uint8_t> w = {0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF, 0x31, 0xC0,  // rdi = C ; eax = 0
                              0x48, 0xB9, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,            // rcx
                              0x48, 0xBA, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,            // rdx
                              0x49, 0xB8, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33,            // r8
                              0x49, 0xB9, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44,            // r9
                              0x49, 0xBA, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55,            // r10
                              0xBB, 0x66, 0x00, 0x00, 0x00};                                         // ebx
    const size_t callAt = w.size();
    w.insert(w.end(), {0xE8, 0, 0, 0, 0});
    // xor each with its value; or all into rax ; add rsp ; pop ; ret
    w.insert(w.end(), {0x48, 0xB8, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x48, 0x31, 0xC1,   // rcx ^= ..
                       0x48, 0xB8, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x48, 0x31, 0xC2,   // rdx
                       0x48, 0xB8, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x49, 0x31, 0xC0,   // r8
                       0x48, 0xB8, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x49, 0x31, 0xC1,   // r9
                       0x48, 0xB8, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x49, 0x31, 0xC2,   // r10
                       0x48, 0x83, 0xF3, 0x66,                                                         // rbx ^= 66h
                       0x48, 0x89, 0xC8, 0x48, 0x09, 0xD0, 0x4C, 0x09, 0xC0, 0x4C, 0x09, 0xC8, 0x4C, 0x09, 0xD0,
                       0x48, 0x09, 0xD8,                                                               // rax = or of all
                       0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5F, 0xC3});
    const int32_t rel2 = (int32_t)((intptr_t)(pg + T::kClock) - (intptr_t)(pg + 0xC00 + callAt + 5));
    memcpy(w.data() + callAt + 1, &rel2, 4);
    memcpy(pg + 0xC00, w.data(), w.size());
    FlushInstructionCache(GetCurrentProcess(), pg, 8192);
    t_s.clock = (1ull << 32) | 4u;
    const uint64_t diff = reinterpret_cast<uint64_t (*)(uint8_t*)>(pg + 0xC00)(C);
    CHECK(diff == 0, "registers changed by the thunk: %llx", (unsigned long long)diff);
    VirtualFree(pg, 0, MEM_RELEASE);
    printf("PASS aiclock120 thunk: slot set = frozen frames + carried units, consumed once; empty / other thread / 30 cap = "
           "the game's add; rcx rdx r8 r9 r10 rbx kept; Build's thunks untouched\n");
}

int main() {
    SiteCheck();
    UnitsCheck();
    ThunkCheck();
    if (g_fail) {
        printf("aiclock120_test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("aiclock120_test: all PASS\n");
    return 0;
}
