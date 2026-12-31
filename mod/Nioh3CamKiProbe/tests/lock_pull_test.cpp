// lock_pull_test.cpp - LockOnPull (mod/camki/lock_pull.h): the numbers, and the hook's code around the game's own bytes at 2B2164
// with the registers the game has there. At 0 every result must be the game's, bit for bit. Built and run by build.bat; no game.
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <initializer_list>

#include "../../camki/hook.h"
#include "../../camki/lock_pull.h"
#include "../../camki/rt.h"

static int g_fail, g_n, g_v;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void Numbers() {
    using namespace lockpull;
    CHECK(Factor(-100) == 0.f && Factor(-50) == .5f && Factor(0) == 1.f && Factor(50) == 2.f && Factor(100) == 3.f);
    CHECK(Factor(-999) == 0.f && Factor(999) == 3.f);
    CHECK(Step(.02f, .5f, -100) == 0.f && Step(.02f, .5f, -50) == .01f && Step(.02f, .5f, 100) == .02f * 3.f);
    CHECK(Step(-.02f, -.5f, 100) == -.02f * 3.f && Step(-.4f, -.5f, 100) == -.5f && Step(.4f, .5f, 100) == .5f);  // never past the target
    CHECK(Step(.5f, .5f, 100) == .5f && Step(0.f, .5f, 100) == 0.f && Step(.02f, 0.f, 100) == .02f);
    CHECK(isnan(Step(NAN, .5f, 50)) && Step(.02f, NAN, 50) == .02f && Step(.02f, INFINITY, -100) == .02f);
    for (int v = kMin; v < kMax; ++v) CHECK(Step(.02f, .5f, v) < Step(.02f, .5f, v + 1));
    // how long a turn takes: stronger is sooner, and every one that turns at all arrives without swinging over
    int before = 100000;
    for (int v = -90; v <= 100; v += 10) {
        float left = 1.f; int frames = 0;
        for (; left > .01f && frames < 5000; ++frames) {
            left -= Step(fminf(left * .1f, .1396f), left, v);
            if (left < 0.f) break;
        }
        CHECK(left >= 0.f && left <= .01f && frames < before);
        before = frames;
    }
}

struct Regs { float yawStep, yawLeft, pitchStep, pitchLeft, blend; uint32_t yawOut, pitchOut, yawStepOut; uint8_t budget; };

static void Touch(lockpull::Turn* t, const uint8_t* cam) { lockpull::Apply(t, cam, g_v); }

// void f(Regs*, camera): the game's registers from Regs, the bytes at 2B2164 and the mulss after them, and what they leave.
static uint8_t* GameCode(int* siteAt) {
    static const uint8_t in[] = {
        0x57, 0x48, 0x81, 0xEC, 0xB0, 0, 0, 0,           // push rdi; sub rsp, B0h
        0x0F, 0x29, 0x74, 0x24, 0x30,                    // xmm6, 10, 11, 14, 15 are the caller's
        0x44, 0x0F, 0x29, 0x54, 0x24, 0x40, 0x44, 0x0F, 0x29, 0x5C, 0x24, 0x50,
        0x44, 0x0F, 0x29, 0x74, 0x24, 0x60, 0x44, 0x0F, 0x29, 0x7C, 0x24, 0x70,
        0x48, 0x89, 0x8C, 0x24, 0x90, 0, 0, 0,           // mov [rsp+90h], rcx
        0x48, 0x89, 0xD7,                                // mov rdi, rdx
        0xF3, 0x44, 0x0F, 0x10, 0x11, 0xF3, 0x44, 0x0F, 0x10, 0x79, 0x04,        // xmm10, xmm15
        0xF3, 0x0F, 0x10, 0x41, 0x08, 0xF3, 0x44, 0x0F, 0x10, 0x71, 0x0C,        // xmm0, xmm14
        0xF3, 0x44, 0x0F, 0x10, 0x59, 0x10};                                     // xmm11
    static const uint8_t out[] = {
        0xF3, 0x41, 0x0F, 0x59, 0xC3,                    // mulss xmm0, xmm11 (the game's next one)
        0x48, 0x8B, 0x8C, 0x24, 0x90, 0, 0, 0,           // mov rcx, [rsp+90h]
        0xF3, 0x0F, 0x11, 0x71, 0x14, 0xF3, 0x0F, 0x11, 0x41, 0x18, 0xF3, 0x44, 0x0F, 0x11, 0x51, 0x1C,
        0x0F, 0x95, 0x41, 0x20,                          // setne [rcx+20h]: the game's je reads the flags of the cmp
        0x0F, 0x28, 0x74, 0x24, 0x30,
        0x44, 0x0F, 0x28, 0x54, 0x24, 0x40, 0x44, 0x0F, 0x28, 0x5C, 0x24, 0x50,
        0x44, 0x0F, 0x28, 0x74, 0x24, 0x60, 0x44, 0x0F, 0x28, 0x7C, 0x24, 0x70,
        0x48, 0x81, 0xC4, 0xB0, 0, 0, 0, 0x5F, 0xC3};
    uint8_t* p = (uint8_t*)VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(p, in, sizeof in);
    memcpy(p + sizeof in, lockpull::kHead, sizeof lockpull::kHead);
    memcpy(p + sizeof in + sizeof lockpull::kHead, out, sizeof out);
    *siteAt = (int)sizeof in;
    return p;
}

static void Hook() {
    typedef void (*Fn)(Regs*, const uint8_t*);
    int at = 0;
    uint8_t *game = GameCode(&at), *hooked = GameCode(&at), *site = hooked + at;
    CHECK(HeadMatches("LOCKPULL", "", site, lockpull::kHead, sizeof lockpull::kHead));
    uint8_t* stub = AllocStub("LOCKPULL", 128);
    const int n = EmitTail(stub, lockpull::EmitCall(stub, (uint64_t)(void*)Touch), lockpull::kHead, sizeof lockpull::kHead,
                           (uint64_t)(site + sizeof lockpull::kHead));
    CHECK(n > 0 && n <= 128);
    CHECK(PatchJmp("LOCKPULL", site, sizeof lockpull::kHead, stub, 128) && memcmp(site, lockpull::kHead, 14) != 0);
    static uint8_t cam[0x800];
    auto run = [&](uint8_t* code, float ys, float yl, float ps, float pl, float blend) {
        Regs r = {ys, yl, ps, pl, blend, 0, 0, 0, 9};
        ((Fn)code)(&r, cam);
        return r;
    };
    auto same = [](const Regs& a, const Regs& b) { return a.yawOut == b.yawOut && a.pitchOut == b.pitchOut && a.yawStepOut == b.yawStepOut && a.budget == b.budget; };
    auto f = [](uint32_t u) { float x; memcpy(&x, &u, 4); return x; };
    const float vals[] = {0.f, -0.f, 1e-40f, .0123f, -.0123f, .1396f, -3.1f, 1e30f, INFINITY, NAN};
    g_v = 0;
    for (float a : vals) for (float b : vals) for (float c : vals) for (float d : {0.f, .37f, 1.f})
        CHECK(same(run(game, a, b, c, .2f, d), run(hooked, a, b, c, .2f, d)));
    g_v = -100;
    Regs r = run(hooked, .02f, .5f, -.01f, -.3f, .5f);
    CHECK(f(r.yawOut) == 0.f && f(r.pitchOut) == 0.f && r.budget == 0);
    g_v = 100;
    r = run(hooked, .02f, .5f, -.2f, -.3f, .5f);
    CHECK(f(r.yawOut) == .02f * 3.f * .5f && f(r.pitchOut) == -.3f * .5f && f(r.yawStepOut) == .02f * 3.f);
    // the turns the game times itself
    for (int v : {-100, -30, 70, 100}) {
        g_v = v;
        cam[0x5FC] = 1;
        CHECK(same(run(game, .02f, .5f, .01f, .3f, 1.f), run(hooked, .02f, .5f, .01f, .3f, 1.f)) && run(hooked, .02f, .5f, .01f, .3f, 1.f).budget == 1);
        cam[0x5FC] = 0; cam[0x5B0] = 2; cam[0x568] = 1;
        CHECK(same(run(game, .02f, .5f, .01f, .3f, 1.f), run(hooked, .02f, .5f, .01f, .3f, 1.f)));
        cam[0x568] = 0;
        CHECK(!same(run(game, .02f, .5f, .01f, .3f, 1.f), run(hooked, .02f, .5f, .01f, .3f, 1.f)));
        cam[0x5B0] = 0;
    }
}

int main() {
    Numbers();
    Hook();
    printf("lock_pull_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
