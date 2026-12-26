// startskip_test.cpp - SkipStartLogos (startskip_calc.h): its byte checks, the emptied list, the changed place run for real on stand-ins built
// from the game's bytes, the safety net on a model of the logo step, and why the shader screen is left alone. No game.
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <vector>
#include "../../shared/codepatch.h"
#include "../startskip_calc.h"

using namespace startskip;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct Screen {  // the parts of the logo screen used here
    void** vtable;
    uint8_t rest[0x500];
    uint8_t* at(size_t o) { return reinterpret_cast<uint8_t*>(this) + o; }
};
static int g_closed = -1, g_fills = 0;
static void Close(void*, bool now) { g_closed = now ? 1 : 0; }
static void (*g_fill)(void*) = nullptr;
static void OnFill(void* s) { g_fill(s); EmptyList(static_cast<uint8_t*>(s)); ++g_fills; }
static uint64_t Q(Screen& s, size_t o) { uint64_t v; memcpy(&v, s.at(o), 8); return v; }

// ---- the start's two steps as the game's code has them (3.00.02), to see whether the start goes on
struct Model {
    alignas(8) uint8_t m[0x500] = {};
    uint64_t& q(size_t o) { return *reinterpret_cast<uint64_t*>(m + o); }
    uint32_t& state() { return *reinterpret_cast<uint32_t*>(m + kState); }
};
// The logo screen's tick 2A33260 and the closing one 350B7C, one call = one second. deaf: its close does nothing while no picture was
// shown (the kind of game change the safety net is for).
static void LogoTick(Model& s, bool deaf, int& shown) {
    if (s.state() == 3) { s.state() = 0; return; }
    if (s.state() != 2) return;
    if (!s.q(kListCount)) {
        if (!deaf || shown) s.state() = 3;
        return;
    }
    ++shown;
    if (--s.q(kListCount)) ++s.q(kListFirst);
    else s.q(kListFirst) = 0;
}
// Seconds until the logo step 1E59F70 sees the screen closed, -1 = never. net: with the safety net's looks.
static int LogoStep(bool deaf, bool net, int& shown) {
    Model s;
    s.q(0) = 0x43A3F88;
    s.state() = 2;
    s.q(kListCount) = 5;
    s.q(kListFirst) = 3;
    const Dropped d = Remember(s.m);
    CHECK(EmptyList(s.m) == 5);
    shown = 0;
    bool watching = net;
    for (int sec = 0; sec < 600; ++sec) {
        if (!s.state()) return sec;
        if (watching) {
            const Next next = Look(d, true, {s.q(0), s.q(kListCount), s.state()}, (uint64_t)sec * 1000);
            if (next == kPutBack) {
                PutBack(s.m, d);
                CHECK(s.q(kListCount) == 5 && s.q(kListFirst) == 3);
            }
            if (next != kWait) watching = false;
        }
        LogoTick(s, deaf, shown);
    }
    return -1;
}
// The shader step 1E59660 from "work done" on, one call per frame. now = the close argument at 1E5978A. Frames until it goes on, -1 = never.
static int ShaderStep(bool now) {
    uint32_t state = 2;  // the screen's +2Ch
    int step = 2, fade = 90;
    for (int frame = 0; frame < 100000; ++frame) {
        if (step == 2) {
            if (state) state = now ? 0 : 3, step = 3;       // [1E5978F] close: 3, and with "at once" 0 before it returns [7C6B9F]
            if (!state) state = 1;                          // [1E597A5 -> 1E55292] the refresh opens a closed screen
        } else if (!state) {
            return frame;                                   // [1E59747] step 3: closed, go on
        }
        if (state == 1) state = 2;                          // the screen's own ticks
        else if (state == 3 && !--fade) state = 0;
    }
    return -1;
}

int main() {
    void* vt[8] = {};
    vt[7] = (void*)&Close;  // [rax+38h]
    uint8_t* code = (uint8_t*)VirtualAlloc(nullptr, 0x3000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!code) return 1;
    memset(code, 0xCC, 0x3000);
    size_t n = 0;
    const auto put = [&](std::initializer_list<int> b) { for (const int v : b) code[n++] = (uint8_t)v; };

    // fill(screen) at 0: list = first 1234h, count 5, mark +408h = 1 at the place the check reads
    uint8_t* fill = code;
    put({0x48, 0xC7, 0x81, 0xE0, 0x03, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00});  // mov qword [rcx+3E0h], 5
    put({0x48, 0xC7, 0x81, 0xD8, 0x03, 0x00, 0x00, 0x34, 0x12, 0x00, 0x00});  // mov qword [rcx+3D8h], 1234h
    while (n < (size_t)kFillMark) put({0x90});
    put({0xC6, 0x81, 0x08, 0x04, 0x00, 0x00, 0x01, 0xC3});
    // "pictures loaded" at 100h, the call at +26h
    uint8_t* ready = code + 0x100;
    n = 0x100;
    put({0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9});  // push rbx; sub rsp,20h; mov rbx,rcx
    while (n < 0x100 + (size_t)kFillCall) put({0x90});
    put({0xE8, 0, 0, 0, 0});
    int32_t rel = (int32_t)(fill - (code + n));
    memcpy(code + n - 4, &rel, 4);
    put({0xC6, 0x83, 0x11, 0x04, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3});  // mov byte [rbx+411h],0; leave
    CHECK(LogoReadyOk(ready) && FillOf(ready) == fill && FillOk(fill));

    // the tick's list test at 210h behind a frame with rbx = screen, r14 = 0
    n = 0x200;
    put({0x53, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xD9, 0x45, 0x33, 0xF6});  // push rbx; push r14; sub rsp,28h; mov rbx,rcx; xor r14d,r14d
    uint8_t* tick = code + n;
    put({0x4C, 0x39, 0xB3, 0xE0, 0x03, 0x00, 0x00, 0x75, 0x0B});
    put({0x48, 0x8B, 0x03, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x38});
    put({0x48, 0x83, 0xC4, 0x28, 0x41, 0x5E, 0x5B, 0xC3});
    memcpy(tick + kTickLast, kTickLastBytes, sizeof kTickLastBytes);
    CHECK(TickOk(tick));

    // each checked byte matters
    const auto each = [&](uint8_t* at, size_t from, size_t len, auto ok) {
        for (size_t i = from; i < from + len; ++i) {
            at[i] ^= 0x10;
            CHECK(!ok());
            at[i] ^= 0x10;
        }
        CHECK(ok());
    };
    each(ready, kFillCall, 1, [&] { return LogoReadyOk(ready); });
    each(ready, kFillCall + 5, sizeof kAfterFill, [&] { return LogoReadyOk(ready); });
    each(fill, kFillMark, sizeof kFillMarkBytes, [&] { return FillOk(fill); });
    each(tick, 0, 8, [&] { return TickOk(tick); });
    each(tick, kTickCloseAt, sizeof kTickClose, [&] { return TickOk(tick); });
    each(tick, kTickLast, sizeof kTickLastBytes, [&] { return TickOk(tick); });

    using Fn = void (*)(void*);
    const Fn runReady = (Fn)(void*)ready, runTick = (Fn)(void*)(code + 0x200);
    static Screen s;
    s.vtable = vt;
    // before: the list stays, the tick does not close
    *s.at(0x411) = 1;
    runReady(&s);
    CHECK(Q(s, kListCount) == 5 && Q(s, kListFirst) == 0x1234 && *s.at(0x408) == 1 && *s.at(0x411) == 0);
    runTick(&s);
    CHECK(g_closed == -1);

    // the changes, as startskip.cpp writes them
    uint8_t* page = codepatch::AllocNear((uintptr_t)code, (uintptr_t)code + 0x3000, 4096);
    CHECK(page != nullptr);
    if (!page) return 1;
    codepatch::WriteRelay(page, (void*)&OnFill);
    g_fill = (Fn)(void*)fill;
    rel = (int32_t)(page - (ready + kFillCall + 5));
    memcpy(ready + kFillCall + 1, &rel, 4);
    FlushInstructionCache(GetCurrentProcess(), code, 0x3000);
    memset(s.rest, 0, sizeof s.rest);
    *s.at(0x411) = 1;
    g_closed = -1;
    runReady(&s);
    CHECK(g_fills == 1 && Q(s, kListCount) == 0 && Q(s, kListFirst) == 0 && *s.at(0x408) == 1 && *s.at(0x411) == 0);
    runTick(&s);
    CHECK(g_closed == 0);  // the logo screen's own close, its argument as the game gives it

    // a count this screen cannot have: nothing changed
    uint64_t v = 17, f = 99;
    memcpy(s.at(kListCount), &v, 8);
    memcpy(s.at(kListFirst), &f, 8);
    CHECK(EmptyList(s.at(0)) == -1 && Q(s, kListCount) == 17 && Q(s, kListFirst) == 99);
    v = 16;
    memcpy(s.at(kListCount), &v, 8);
    CHECK(EmptyList(s.at(0)) == 16 && Q(s, kListCount) == 0 && EmptyList(s.at(0)) == 0);

    // the safety net: a screen that closes is left alone; one that does not gets its pictures back and the start goes on. Without it: never
    int shown = 0;
    CHECK(LogoStep(false, true, shown) == 2 && shown == 0);
    CHECK(LogoStep(true, false, shown) == -1);
    const int late = LogoStep(true, true, shown);
    CHECK(late > (int)(kGiveUpMs / 1000) && late < 15 && shown == 5);
    {
        const Dropped d = {7, 3, 5};
        CHECK(Look(d, true, {7, 0, 2}, 0) == kWait && Look(d, true, {7, 0, 2}, kGiveUpMs - 1) == kWait && Look(d, true, {7, 0, 2}, kGiveUpMs) == kPutBack);
        CHECK(Look(d, true, {7, 0, 0}, kGiveUpMs) == kGone);   // closed
        CHECK(Look(d, true, {8, 0, 2}, kGiveUpMs) == kGone);   // other memory by now
        CHECK(Look(d, true, {7, 2, 2}, kGiveUpMs) == kGone);   // filled again
        CHECK(Look(d, false, {}, kGiveUpMs) == kGone);         // gone
    }
    // why the shader screen is left alone: closed "at once" it opens again in the same frame and the start waits for good
    CHECK(ShaderStep(false) > 0);
    CHECK(ShaderStep(true) == -1);

    std::printf(g_fail ? "startskip_test: %d FAILED\n" : "startskip_test: OK\n", g_fail);
    return g_fail ? 1 : 0;
}
