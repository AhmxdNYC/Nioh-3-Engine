// devresetguard_harness.cpp - DeviceResetGuard offline test (src/devresetguard.cpp + .asm, GitHub #215). Not a game test.
// Works on copies of a whole game dump, every site found by pattern (the addresses written here are v2.02, see R): checks the install / refuse paths, then RUNS the patched sites through entry stubs:
//  - frames with a ready device call the real frame function and the renderer's pre-frame method;
//  - a failed reset re-arms the watcher's own retry (pending 138h, countdown 140h, full-reset byte 13Ah);
//  - while the command stream / swapchain are null no frame and no pre-frame call runs, and the loop sees al = 0;
//  - the retry that succeeds logs the recovery and the next frame is stock again;
//  - GH #227: the post-frame submit-queue flush (1A74A0B / 1A74A24 call [vtbl+88h]) is not made on a torn device;
//  - after the give-up time the frame sites get their original bytes back and a failure is no longer re-armed.
// devresetguard_harness.exe <Nioh3.dump.exe> prints ALL OK, exit 0.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../../crash_guards/devresetguard.h"
#include "../../shared/tests/dump_image.h"

namespace {

int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

char g_logBuf[16384];
size_t g_logLen = 0;
void Log(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("  log: %s\n", line);
    const size_t n = strlen(line);
    if (g_logLen + n + 2 < sizeof g_logBuf) {
        memcpy(g_logBuf + g_logLen, line, n);
        g_logLen += n;
        g_logBuf[g_logLen++] = '\n';
        g_logBuf[g_logLen] = 0;
    }
}
bool LogHas(const char* s) { return strstr(g_logBuf, s) != nullptr; }
void LogClear() {
    g_logLen = 0;
    g_logBuf[0] = 0;
}

uint32_t g_clock = 1000;
uint32_t Clock() { return g_clock; }

uint8_t* g_stock = nullptr;  // the dump as read; every test works on a copy
constexpr uint32_t kStubs = 0x2000;  // harness entry stubs, over game code this test never runs

// This version's place of a v2.02 address: the site it belongs to is found by pattern, the rest is the distance inside that code
// (the guard checks the bytes in between itself). 0 = site not found.
uint32_t R(uint32_t v202) {
    static const struct {
        uint32_t lo, hi, site;
    } kNear[] = {{0x1350210, 0x1350230, devresetguard::kWatcher},   {0x1350A80, 0x1350AB0, devresetguard::kRsArm},
                 {0x1350C90, 0x1350CC0, devresetguard::kRsClear},   {0x1A746E0, 0x1A74700, devresetguard::kPreCall},
                 {0x1A749B0, 0x1A749E0, devresetguard::kFrameCall}, {0x1A749E0, 0x1A74A1C, devresetguard::kPostA},
                 {0x1A74A1C, 0x1A74A33, devresetguard::kPostB},     {0x1A74A33, 0x1A74A40, devresetguard::kPostA},
                 {0x4A5320, 0x4A5360, devresetguard::kRfbSwap},     {0x4A5460, 0x4A5470, devresetguard::kRfbDev},
                 {0x2F00A70, 0x2F00AA0, devresetguard::kFlush}};
    for (const auto& n : kNear)
        if (v202 >= n.lo && v202 < n.hi) return Grva(n.site) ? Grva(n.site) + (v202 - n.site) : 0;
    // places the game code jumps to
    if (v202 >= 0x3D1F20 && v202 < 0x3D1F40) return dumpimg::RelTarget(g_stock, R(0x1A749CB), 1, 5) + (v202 - 0x3D1F20);
    if (v202 >= 0x4A56C4 && v202 < 0x4A56D0) return dumpimg::RelTarget(g_stock, R(0x4A5468), 2, 6) + (v202 - 0x4A56C4);
    if (v202 == 0x2F01108) return dumpimg::RelTarget(g_stock, R(0x2F00A7C), 2, 6);
    if (v202 == 0x2F14328) return dumpimg::RelTarget(g_stock, R(0x2F00A90), 1, 5);
    printf("FAIL no place for %X\n", v202);
    ++g_fail;
    return 0;
}

int g_frameCalls = 0, g_preCalls = 0;
void* g_frameEngine = nullptr;
uint64_t g_frameArgs[3] = {};
uint8_t __fastcall FakeFrame(void* engine, uint64_t a2, uint64_t a3, uint64_t a4) {
    ++g_frameCalls;
    g_frameEngine = engine;
    g_frameArgs[0] = a2;
    g_frameArgs[1] = a3;
    g_frameArgs[2] = a4;
    return 1;
}
int g_watcherCalls = 0;
void* g_watcherArgs[2] = {};
uint64_t g_watcherFlag = 99;
void __fastcall FakeWatcher(void* app, void* renderer, uint64_t flag) {
    ++g_watcherCalls;
    g_watcherArgs[0] = app;
    g_watcherArgs[1] = renderer;
    g_watcherFlag = flag;
}
int g_postCalls = 0;
void* g_postObj = nullptr;
uint64_t g_postEdx = 99;
uint64_t __fastcall FakePost(void* obj, uint64_t edx) {
    ++g_postCalls;
    g_postObj = obj;
    g_postEdx = edx;
    return 0x77;
}
uint64_t __fastcall FakePre(void*) {
    ++g_preCalls;
    return 0x55;
}

uint8_t* LoadImage(const char* dump) {
    if (!g_stock) g_stock = dumpimg::Load(dump);
    if (!g_stock) return nullptr;
    auto* img = static_cast<uint8_t*>(VirtualAlloc(nullptr, dumpimg::g_size + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (img) memcpy(img, g_stock, dumpimg::g_size);
    return img;
}

void Put(uint8_t* at, const uint8_t* b, size_t n) {
    memcpy(at, b, n);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}

void PutCall(uint8_t* at, const uint8_t* to) {
    at[0] = 0xE8;
    const int32_t rel = static_cast<int32_t>(to - (at + 5));
    memcpy(at + 1, &rel, 4);
}

void PutJmp(uint8_t* at, const uint8_t* to) {
    PutCall(at, to);
    at[0] = 0xE9;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("usage: devresetguard_harness <Nioh3.dump.exe>  (addresses in this file are v2.02, see R)\n");
        return 2;
    }
    devresetguard::SetClockForTest(&Clock);

    if (!LoadImage(argv[1])) return 1;
    for (uint32_t key : {devresetguard::kRsClear, devresetguard::kRsArm, devresetguard::kFrameCall, devresetguard::kPreCall,
                         devresetguard::kRfbSwap, devresetguard::kRfbDev, devresetguard::kPostA, devresetguard::kPostB,
                         devresetguard::kFlush, devresetguard::kWatcher})
        CHECK(Grva(key) != 0, "%X not found by its pattern", key);
    if (g_fail) return 1;

    // 1. Refuse: one changed byte at any checked place leaves every site untouched.
    {
        struct Mut {
            uint32_t rva;
            const char* what;
        } muts[] = {{0x1350CB0, "reset site"},    {0x1350A8B + 6, "arm countdown"}, {0x1350C99, "saved 139h"},
                    {0x1350CB7, "test rdx"},      {0x1A749C2, "frame args"},     {0x1A749CB, "frame call"},
                    {0x1A749D9, "sete sil"},      {0x3D1F25, "frame head"},      {0x1A746EF, "pre call"},
                    {0x1A746E6, "renderer load"}, {0x1A746F4, "pre result"},
                    {0x4A532E, "fb swap load"},   {0x4A532D, "fb je rel8"},      {0x4A5323, "fb global load"},
                    {0x4A5336, "fb swap use"},    {0x4A5461, "fb dev load"},     {0x4A5466, "fb dev test"},
                    {0x4A5469, "fb je"},          {0x4A56C6, "fb exit"},         {0x1350215, "watcher head"},
                    {0x1A74A0C, "post call A"},   {0x1A74A12, "post A jmp"},     {0x1A74A25, "post call B"},
                    {0x1A74A2A, "post B reload"}, {0x1A749EE, "post flag"},      {0x1A74A09, "post A edx"},
                    {0x1A74A1F, "post B edx"},    {0x1A74A35, "post flag clear"},
                    {0x2F00A74, "flush cmp"},     {0x2F00A7C, "flush jne"},      {0x2F00A82, "flush lea"},
                    {0x2F00A89, "flush add"},     {0x2F00A90, "flush jmp"}};
        for (const Mut& m : muts) {
            uint8_t* img = LoadImage(argv[1]);
            CHECK(img, "dump %s not loaded", argv[1]);
            if (!img) return 1;
            const uint32_t changed = R(m.rva);
            img[changed] ^= 0x01;
            LogClear();
            const bool ok =
                devresetguard::InstallForTest(reinterpret_cast<uintptr_t>(img), &Log, &FakeFrame, &FakeWatcher);
            CHECK(!ok, "installed with a changed %s byte", m.what);
            img[changed] ^= 0x01;
            CHECK(!memcmp(img, g_stock, dumpimg::g_size), "%s: refused, but game code was written", m.what);
            VirtualFree(img, 0, MEM_RELEASE);
        }
    }

    // 1b. GH #224 (#190421): WL (default on, applied first) turns 4A5338 `call [rax+108h]` into `call caveWL; nop`.
    //     The guard must still install on that form, and still refuse any other change there.
    {
        uint8_t* img = LoadImage(argv[1]);
        CHECK(img, "dump %s not loaded", argv[1]);
        if (!img) return 1;
        static const uint8_t kWl[] = {0xE8, 0x11, 0x22, 0x33, 0x04, 0x90};
        Put(img + R(0x4A5338), kWl, sizeof kWl);
        LogClear();
        CHECK(devresetguard::InstallForTest(reinterpret_cast<uintptr_t>(img), &Log, &FakeFrame, &FakeWatcher),
              "WL on: install refused (frame-begin swapchain bytes = WL's call)");
        CHECK(img[R(0x4A532E)] == 0xE8, "WL on: frame-begin swapchain site not written");
        CHECK(memcmp(img + R(0x4A5338), kWl, sizeof kWl) == 0, "WL on: WL's call was changed");
        VirtualFree(img, 0, MEM_RELEASE);
        static const uint8_t kBad[][6] = {{0xE8, 0x11, 0x22, 0x33, 0x04, 0xCC}, {0xE9, 0x11, 0x22, 0x33, 0x04, 0x90}};
        for (const auto& b : kBad) {
            img = LoadImage(argv[1]);
            if (!img) return 1;
            Put(img + R(0x4A5338), b, 6);
            LogClear();
            CHECK(!devresetguard::InstallForTest(reinterpret_cast<uintptr_t>(img), &Log, &FakeFrame, &FakeWatcher),
                  "installed with a foreign patch at 4A5338 (%02X..%02X)", b[0], b[5]);
            CHECK(img[R(0x4A532E)] == 0x48, "foreign 4A5338: frame-begin swapchain site written");
            VirtualFree(img, 0, MEM_RELEASE);
        }
    }

    // 2. Install on the real bytes.
    uint8_t* img = LoadImage(argv[1]);
    CHECK(img, "dump not loaded");
    if (!img) return 1;
    uint8_t frameOrig[5], preOrig[6], fbSwapOrig[7], fbDevOrig[7], postAOrig[7], postBOrig[6], flushOrig[7];
    memcpy(postAOrig, img + R(0x1A74A0B), 7);
    memcpy(postBOrig, img + R(0x1A74A24), 6);
    memcpy(flushOrig, img + R(0x2F00A82), 7);
    memcpy(frameOrig, img + R(0x1A749CB), 5);
    memcpy(preOrig, img + R(0x1A746EE), 6);
    memcpy(fbSwapOrig, img + R(0x4A532E), 7);
    memcpy(fbDevOrig, img + R(0x4A5461), 7);
    LogClear();
    CHECK(devresetguard::InstallForTest(reinterpret_cast<uintptr_t>(img), &Log, &FakeFrame, &FakeWatcher),
          "install refused on the stock bytes");
    if (g_fail) {
        printf("%d failure(s)\n", g_fail);
        return 1;
    }
    // The watcher's register and fields as this exe's own code has them: `mov dword [reg+countdown],5` (1350A8B) and
    // `mov byte [reg+full],0` (1350C9D). reg: 3 = rbx, 7 = rdi.
    const uint8_t reg = g_stock[R(0x1350A8B) + 1] & 7;
    CHECK((reg == 3 || reg == 7) && (g_stock[R(0x1350C9D) + 1] & 7) == reg && (g_stock[R(0x1350CB0) + 1] & 7) == reg,
          "watcher register differs between its own writes");
    uint32_t cd = 0, full = 0;
    memcpy(&cd, g_stock + R(0x1350A8B) + 2, 4);
    memcpy(&full, g_stock + R(0x1350C9D) + 2, 4);
    CHECK(cd < 0x200 && full < 0x200 && cd != full, "watcher fields %X %X", cd, full);
    if (g_fail) return 1;
    CHECK(img[R(0x1350CB0)] == 0xE8 && img[R(0x1350CB5)] == 0x90 && img[R(0x1350CB6)] == 0x90, "reset site not a call + pad");
    CHECK(img[R(0x1A749CB)] == 0xE8 && memcmp(img + R(0x1A749CB), frameOrig, 5) != 0, "frame call not retargeted");
    CHECK(img[R(0x1A746EE)] == 0xE8 && img[R(0x1A746F3)] == 0x90, "pre-frame site not a call + pad");
    CHECK(img[R(0x4A532E)] == 0xE8 && img[R(0x4A5333)] == 0x90 && img[R(0x4A5334)] == 0x90, "fb swapchain site not a call + pad");
    CHECK(img[R(0x4A5461)] == 0xE8 && img[R(0x4A5466)] == 0x90 && img[R(0x4A5467)] == 0x90, "fb device site not a call + pad");
    CHECK(img[R(0x1A74A0B)] == 0xE8 && img[R(0x1A74A10)] == 0x90 && img[R(0x1A74A11)] == 0x90, "post A site not a call + pad");
    CHECK(img[R(0x1A74A24)] == 0xE8 && img[R(0x1A74A29)] == 0x90, "post B site not a call + pad");
    CHECK(img[R(0x2F00A82)] == 0xE8 && img[R(0x2F00A87)] == 0x90 && img[R(0x2F00A88)] == 0x90, "flush site not a call + pad");

    // Markers where the game code continues (bytes already checked at install): 1350CB7: ret; 1A749D0 / 1A746F4 jump
    // back into the frame / pre entry stubs below.
    static const uint8_t kRet[] = {0xC3};
    Put(img + R(0x1350CB7), kRet, 1);
    // RenderFrameBegin markers: 4A5335 (swapchain used) -> eax 1; 4A5359 (the game's no-device path) -> eax 2;
    // 4A5468 (where `je 4A56C4` reads ZF) -> eax = ZF (1 = the game's no-device exit), rdx = rbp.
    static const uint8_t kRet1[] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3};
    static const uint8_t kRet2[] = {0xB8, 0x02, 0x00, 0x00, 0x00, 0xC3};
    static const uint8_t kZf[] = {0x0F, 0x94, 0xC0, 0x0F, 0xB6, 0xC0, 0x48, 0x8B, 0xD5, 0xC3};
    Put(img + R(0x4A5335), kRet1, sizeof kRet1);
    Put(img + R(0x4A5359), kRet2, sizeof kRet2);
    Put(img + R(0x4A5468), kZf, sizeof kZf);
    // Teardown flush markers (GH #256): 2F01108 (live queue path) -> eax 1; 2F14328 (live ring fallback) -> eax 2.
    Put(img + R(0x2F01108), kRet1, sizeof kRet1);
    Put(img + R(0x2F14328), kRet2, sizeof kRet2);

    // Entry stubs (the registers the sites expect):
    //  frame(engine):  push r13; sub rsp,20h; mov r13,rcx; xor r9d,r9d; mov r8d,7; xor edx,edx; mov rcx,r13;
    //                  jmp 1A749CB; (1A749D0 jumps back here) add rsp,20h; pop r13; ret
    //  pre(renderer):  sub rsp,28h; mov rax,[rcx]; jmp 1A746EE; (1A746F4 jumps back here) add rsp,28h; ret
    //                  (rax after = the method's result or kept)
    //  Both enter the site with jmp, not call: the site's own call then sees the caller's 32-byte home space exactly as
    //  in the game's frame loop. With a call, the extra return address sat in the callee's home space and an -Od build
    //  of DrgFrame / FakePre spilled its arguments over it (crash at -Od only, #190931).
    uint8_t* fs = img + kStubs;
    {
        uint8_t b[] = {0x41, 0x55, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B, 0xE9, 0x45, 0x33, 0xC9, 0x41, 0xB8, 0x07, 0x00,
                       0x00, 0x00, 0x33, 0xD2, 0x49, 0x8B, 0xCD, 0, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5D, 0xC3};
        memcpy(fs, b, sizeof b);
        PutJmp(fs + 23, img + R(0x1A749CB));
        PutJmp(img + R(0x1A749D0), fs + 28);
    }
    uint8_t* ps = fs + 0x30;
    {
        uint8_t b[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01, 0, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3};
        memcpy(ps, b, sizeof b);
        PutJmp(ps + 7, img + R(0x1A746EE));
        PutJmp(img + R(0x1A746F4), ps + 12);
    }
    //  reset(w,ok,f,r): push rbx; push r15; sub rsp,40h; mov rbx,rcx; mov r15,r9; mov [rsp+31h],r8b; mov al,dl;
    //                   call 1350CB0; add rsp,40h; pop r15; pop rbx; ret (total frame 0x50 -> site rsp % 16 == 0,
    //                   site [rsp+39h] = our [rsp+31h], and r15 = renderer just like DisplaySettingsWatcher 1350210)
    uint8_t* rs = fs + 0x50;
    {
        uint8_t b[] = {0x53, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0xD9, 0x4D, 0x8B, 0xF9,
                       0x44, 0x88, 0x44, 0x24, 0x31, 0x8A, 0xC2, 0, 0, 0, 0, 0,
                       0x48, 0x83, 0xC4, 0x40, 0x41, 0x5F, 0x5B, 0xC3};
        if (reg == 7) b[0] = 0x57, b[9] = 0xF9, b[31] = 0x5F;  // game 2.02: the watcher in rdi
        memcpy(rs, b, sizeof b);
        PutCall(rs + 20, img + R(0x1350CB0));
    }
    //  fbSwap(gdev):   call 4A532E; ret                                     (eax 1 = swapchain used, 2 = skipped)
    //  fbDev(renderer): push rbx; push rbp; mov rbx,rcx; call 4A5461; pop rbp; pop rbx; ret   (eax 1 = no-device exit)
    uint8_t* fbs = fs + 0x80;
    {
        uint8_t b[] = {0, 0, 0, 0, 0, 0xC3};
        memcpy(fbs, b, sizeof b);
        PutCall(fbs, img + R(0x4A532E));
    }
    uint8_t* fbd = fs + 0xA0;
    {
        uint8_t b[] = {0x53, 0x55, 0x48, 0x8B, 0xD9, 0, 0, 0, 0, 0, 0x5D, 0x5B, 0xC3};
        memcpy(fbd, b, sizeof b);
        PutCall(fbd + 5, img + R(0x4A5461));
    }
    //  postA(engine, obj): push r13; sub rsp,20h; mov r13,rcx; mov rcx,rdx; mov r8,[rcx]; xor edx,edx; jmp 1A74A0B;
    //                     (1A74A12 jumps back here) add rsp,20h; pop r13; ret
    //  postB(engine, obj): same with mov rax,[rcx]; jmp 1A74A24; (1A74A2A jumps back here)
    uint8_t* pas = fs + 0xC0;
    uint8_t* pbs = fs + 0xE0;
    {
        uint8_t a[] = {0x41, 0x55, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B, 0xE9, 0x48, 0x8B, 0xCA, 0x4C, 0x8B, 0x01,
                       0x33, 0xD2, 0, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5D, 0xC3};
        memcpy(pas, a, sizeof a);
        PutJmp(pas + 17, img + R(0x1A74A0B));
        PutJmp(img + R(0x1A74A12), pas + 22);
        memcpy(pbs, a, sizeof a);
        pbs[12] = 0x48;  // mov rax,[rcx]
        PutJmp(pbs + 17, img + R(0x1A74A24));
        PutJmp(img + R(0x1A74A2A), pbs + 22);
    }
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    using FrameEntry = uint8_t(__fastcall*)(void* engine);
    using PreEntry = uint64_t(__fastcall*)(void* renderer);
    using ResetEntry = void(__fastcall*)(void* watcher, uint64_t ok, uint64_t force, void* renderer);
    auto frame = reinterpret_cast<FrameEntry>(fs);
    auto pre = reinterpret_cast<PreEntry>(ps);
    auto reset = reinterpret_cast<ResetEntry>(rs);
    using PostEntry = void(__fastcall*)(void* engine, void* obj);
    auto postA = reinterpret_cast<PostEntry>(pas);
    auto postB = reinterpret_cast<PostEntry>(pbs);
    static void* postVtbl[0x20];
    static void* postObj[2] = {postVtbl, nullptr};
    postVtbl[0x88 / 8] = reinterpret_cast<void*>(&FakePost);
    using FbEntry = uint32_t(__fastcall*)(void* p);
    auto fbSwap = reinterpret_cast<FbEntry>(fbs);
    auto fbDev = reinterpret_cast<FbEntry>(fbd);

    static uint8_t dev[0x8000];
    static uint8_t renderer[0x100];
    static uint8_t engine[0x200];
    static uint8_t watcher[0x200];
    static void* rendererVtbl[0x40];
    rendererVtbl[0x100 / 8] = reinterpret_cast<void*>(&FakePre);
    *reinterpret_cast<void**>(renderer) = rendererVtbl;
    *reinterpret_cast<void**>(renderer + 0x70) = dev;
    *reinterpret_cast<void**>(engine + 0xF8) = renderer;
    auto setDev = [&](bool swap, bool stream) {
        *reinterpret_cast<uint64_t*>(dev + 0x4278) = swap ? 0x2000 : 0;
        *reinterpret_cast<uint64_t*>(dev + 0x3C30) = stream ? 0x1000 : 0;
        *reinterpret_cast<uint64_t*>(dev + 0x3C40) = stream ? 0x1010 : 0;
    };

    // 3. Device ready: stock path everywhere (same arguments reach the frame function).
    setDev(true, true);
    CHECK(frame(engine) == 1 && g_frameCalls == 1, "ready device: frame not run");
    CHECK(g_frameEngine == engine && g_frameArgs[0] == 0 && g_frameArgs[1] == 7 && g_frameArgs[2] == 0,
          "ready device: frame arguments changed");
    CHECK(pre(renderer) == 0x55 && g_preCalls == 1, "ready device: pre-frame method not run");
    CHECK(fbSwap(dev) == 1, "ready device: frame-begin swapchain path changed");
    CHECK(fbDev(renderer) == 0, "ready device: frame-begin took the no-device exit");
    postA(engine, postObj);
    postB(engine, postObj);
    CHECK(g_postCalls == 2 && g_postObj == postObj && g_postEdx == 0, "ready device: post-frame flush not run as stock");
    setDev(false, true);  // swapchain null but no failed reset: not ours to judge (stock)
    CHECK(frame(engine) == 1 && g_frameCalls == 2, "swapchain null without a failed reset: frame changed");
    postA(engine, postObj);
    CHECK(g_postCalls == 3, "swapchain null without a failed reset: post-frame flush changed");
    *reinterpret_cast<void**>(renderer + 0x70) = nullptr;  // no device at all: stock
    CHECK(frame(engine) == 1 && pre(renderer) == 0x55, "null device: not stock");
    CHECK(fbDev(renderer) == 1, "null device: frame-begin must take the game's own exit");
    *reinterpret_cast<void**>(renderer + 0x70) = dev;
    setDev(true, false);  // stream null: every frame would crash at 2526D1 -> held
    CHECK(frame(engine) == 0 && g_frameCalls == 3, "null command stream: frame not held");
    CHECK(devresetguard::FramesSkipped() == 1, "frames held %llu", (unsigned long long)devresetguard::FramesSkipped());
    CHECK(fbDev(renderer) == 1, "null command stream: frame-begin not sent to the no-device exit");
    postA(engine, postObj);
    postB(engine, postObj);
    CHECK(g_postCalls == 3, "null command stream: post-frame flush ran (3D2D09 divide by zero, GH #227)");
    setDev(true, true);
    *reinterpret_cast<uint64_t*>(dev + 0x3C40) = 0;  // GH #224 shape: stream cursor null (2526D1 writes through it)
    CHECK(frame(engine) == 0 && g_frameCalls == 3, "null stream cursor: frame not held");
    CHECK(fbDev(renderer) == 1, "null stream cursor: frame-begin not sent to the no-device exit");
    {
        const int pc = g_preCalls;
        CHECK(pre(renderer) != 0x55 && g_preCalls == pc, "null stream cursor: pre-frame stream work ran");
    }
    CHECK(g_watcherCalls == 0, "no failed reset: watcher ticked by the guard");
    setDev(true, true);
    g_frameCalls = g_preCalls = 0;

    // 4. A successful reset with no failure before it: only the original clear, no log.
    watcher[0x138] = 1;
    LogClear();
    reset(watcher, 1, 0, renderer);
    CHECK(watcher[0x138] == 0, "ok reset: pending flag not cleared");
    CHECK(!LogHas("DEVRESETGUARD"), "ok reset logged");

    // 5. The #215 case: the recreate fails and leaves the device torn down.
    setDev(false, false);
    watcher[0x138] = 1;
    watcher[full] = 0;  // the watcher cleared it before the call; its saved copy is the stack byte
    *reinterpret_cast<int32_t*>(watcher + cd) = 0;
    reset(watcher, 0, 1, renderer);
    CHECK(watcher[0x138] == 1, "failed reset: retry not armed");
    CHECK(*reinterpret_cast<int32_t*>(watcher + cd) == devresetguard::kRetryFrames, "failed reset: countdown %d",
          *reinterpret_cast<int32_t*>(watcher + cd));
    CHECK(watcher[full] == 1, "failed reset: full-reset byte not restored");
    CHECK(LogHas("retry 1"), "failed reset not logged");
    CHECK(devresetguard::ResetFails() == 1, "fail count %llu", (unsigned long long)devresetguard::ResetFails());

    // 5b. GH #224: the reset fails INSIDE the frame call (listener walk before RenderFrameBegin), so the frame-level
    // check has already passed; RenderFrameBegin of that same frame must take the game's own exits.
    CHECK(fbDev(renderer) == 1, "same frame after the failed reset: frame-begin ran on the torn device (2526D1)");
    *reinterpret_cast<uint64_t*>(dev + 0x4278) = 0;
    CHECK(fbSwap(dev) == 2, "null swapchain: frame-begin read it (4A5335, #216)");
    setDev(false, true);  // stream recreated, swapchain not, after the failed reset
    CHECK(fbDev(renderer) == 1, "failed reset + null swapchain: frame-begin not sent to the no-device exit");
    postA(engine, postObj);  // GH #227: the loop flushes the submit queues right after that frame
    postB(engine, postObj);
    CHECK(g_postCalls == 3, "same frame after the failed reset: post-frame flush ran (3D2D09, GH #227)");
    setDev(false, false);
    postA(engine, postObj);
    CHECK(g_postCalls == 3, "torn device: post-frame flush ran");
    CHECK(devresetguard::PostSkipped() == 5, "post-frame skips %llu (want 5)",
          (unsigned long long)devresetguard::PostSkipped());
    // 5c. GH #256: teardown ring flush 2F00A74 called on retry 1 after teardown #1 zeroed [rcx+580h], [rcx+5B0h], [rcx+588h].
    {
        using FlushEntry = uint32_t(__fastcall*)(void* devPlus10);
        auto flushFn = reinterpret_cast<FlushEntry>(img + R(0x2F00A74));
        alignas(16) static uint8_t fdev[0x700];
        memset(fdev, 0, sizeof fdev);
        // Live queue ([+580h] != 0) -> jumps to 2F01108 (returns 1), 0 skips
        *reinterpret_cast<uint64_t*>(fdev + 0x580) = 1;
        CHECK(flushFn(fdev) == 1 && devresetguard::FlushSkipped() == 0, "live queue flush must take 2F01108");
        // Live ring + waiter ([+580h] == 0, [+5B0h] != 0, [+588h] != 0) -> jumps to 2F14328 (returns 2), 0 skips
        *reinterpret_cast<uint64_t*>(fdev + 0x580) = 0;
        *reinterpret_cast<uint64_t*>(fdev + 0x5B0) = 0x1234;
        *reinterpret_cast<uint64_t*>(fdev + 0x588) = 0x5678;
        CHECK(flushFn(fdev) == 2 && devresetguard::FlushSkipped() == 0, "live ring flush must reach 2F14328");
        // Exact GH #256 crash state: all zero after teardown #1 -> must skip 2F14328 cleanly, increment FlushSkipped
        memset(fdev, 0, sizeof fdev);
        flushFn(fdev);
        CHECK(devresetguard::FlushSkipped() == 1, "torn-down ring flush must skip (got %llu)",
              (unsigned long long)devresetguard::FlushSkipped());
        // Null waiter only -> must also skip cleanly (prevents 2F1434C crash)
        *reinterpret_cast<uint64_t*>(fdev + 0x5B0) = 0x1234;
        flushFn(fdev);
        CHECK(devresetguard::FlushSkipped() == 2, "null waiter flush must skip (got %llu)",
              (unsigned long long)devresetguard::FlushSkipped());
    }
    const uint64_t fbHeld = devresetguard::FrameBeginSkipped();

    // 6. Frames while torn down: nothing runs on the device; the loop sees "not rendered".
    CHECK(frame(engine) == 0 && g_frameCalls == 0, "torn device: frame ran (would crash at 4A5335 / 2526D1)");
    CHECK(pre(renderer) != 0x55 && g_preCalls == 0, "torn device: pre-frame stream work ran");
    setDev(true, false);  // swapchain back, stream still null (#215 2526D1 shape)
    CHECK(frame(engine) == 0 && pre(renderer) != 0x55, "null command stream: not held");
    setDev(false, true);  // #216 shape, after the failed reset
    CHECK(frame(engine) == 0 && pre(renderer) != 0x55, "null swapchain after a failed reset: not held");
    CHECK(g_frameCalls == 0 && g_preCalls == 0, "torn device: game code ran");
    // held frames tick the watcher themselves: App + renderer + 0 (GH #257: MUST be renderer, whose +70h == dev, NEVER engine!)
    CHECK(g_watcherCalls == 3 && g_watcherArgs[0] == watcher && g_watcherArgs[1] == renderer && g_watcherFlag == 0,
          "held frames: watcher ticks %d (want 3, App/renderer/0)", g_watcherCalls);
    CHECK(g_watcherArgs[1] != engine &&
              *reinterpret_cast<void**>(static_cast<uint8_t*>(g_watcherArgs[1]) + 0x70) == dev,
          "GH #257 regression: watcher arg2 must be renderer with [arg2+70h]==dev");
    CHECK(devresetguard::HeldWatcherTicks() == 3, "held watcher ticks %llu",
          (unsigned long long)devresetguard::HeldWatcherTicks());
    CHECK(fbHeld == 5, "frame-begin holds %llu (want 5)", (unsigned long long)fbHeld);
    CHECK(devresetguard::FramesSkipped() == 5, "frames held %llu", (unsigned long long)devresetguard::FramesSkipped());
    CHECK(devresetguard::PreSkipped() == 4, "pre-frame skips %llu", (unsigned long long)devresetguard::PreSkipped());

    // 7. Second try fails too (re-armed again), third succeeds: logged, cleared, next frame stock.
    g_clock += 500;
    reset(watcher, 0, 0, renderer);
    CHECK(watcher[0x138] == 1 && watcher[full] == 0, "second failure: retry not armed (or full-reset byte wrong)");
    g_clock += 500;
    setDev(true, true);
    LogClear();
    reset(watcher, 1, 0, renderer);
    CHECK(watcher[0x138] == 0, "recovered: pending flag not cleared");
    CHECK(LogHas("succeeded on retry 2") && LogHas("3 frames held"), "recovery not logged");
    CHECK(devresetguard::ResetRecovered() == 1, "recovered count");
    CHECK(frame(engine) == 1 && g_frameCalls == 1, "after recovery: frame not stock");
    CHECK(fbDev(renderer) == 0 && fbSwap(dev) == 1, "after recovery: frame-begin not stock");
    CHECK(pre(renderer) == 0x55 && g_preCalls == 1, "after recovery: pre-frame not stock");
    postA(engine, postObj);
    postB(engine, postObj);
    CHECK(g_postCalls == 5 && g_postEdx == 0, "after recovery: post-frame flush not stock");
    const int ticksBefore = g_watcherCalls;
    setDev(false, true);
    CHECK(frame(engine) == 1, "after recovery: a null swapchain alone is stock again");
    CHECK(fbDev(renderer) == 0, "after recovery: a null swapchain alone sent frame-begin to the exit");
    CHECK(g_watcherCalls == ticksBefore, "after recovery: watcher ticked by the guard");
    setDev(true, true);

    // 8. Give-up: failures for longer than kGiveUpSec put the frame sites back and stop re-arming.
    setDev(false, false);
    for (int i = 0; i < 5; ++i) {
        reset(watcher, 0, 0, renderer);
        CHECK(watcher[0x138] == 1, "give-up run: try %d not re-armed", i + 1);
        g_clock += 1000;
    }
    g_clock += devresetguard::kGiveUpSec * 1000;
    LogClear();
    reset(watcher, 0, 0, renderer);
    CHECK(devresetguard::GaveUp(), "no give-up after %u s", devresetguard::kGiveUpSec);
    CHECK(watcher[0x138] == 0, "give-up: still re-armed");
    CHECK(LogHas("guard removed"), "give-up not logged");
    CHECK(memcmp(img + R(0x1A749CB), frameOrig, 5) == 0, "give-up: frame call not restored");
    CHECK(memcmp(img + R(0x1A746EE), preOrig, 6) == 0, "give-up: pre-frame call not restored");
    CHECK(memcmp(img + R(0x4A532E), fbSwapOrig, 7) == 0, "give-up: frame-begin swapchain site not restored");
    CHECK(memcmp(img + R(0x4A5461), fbDevOrig, 7) == 0, "give-up: frame-begin device site not restored");
    CHECK(memcmp(img + R(0x1A74A0B), postAOrig, 7) == 0, "give-up: post-frame flush A not restored");
    CHECK(memcmp(img + R(0x1A74A24), postBOrig, 6) == 0, "give-up: post-frame flush B not restored");
    CHECK(memcmp(img + R(0x2F00A82), flushOrig, 7) == 0, "give-up: teardown flush site not restored");
    CHECK(img[R(0x1350CB0)] == 0xE8, "give-up: reset site must stay (we return into it)");
    watcher[0x138] = 1;
    reset(watcher, 0, 0, renderer);
    CHECK(watcher[0x138] == 0, "after give-up: reset site no longer does the original clear");

    if (g_fail) {
        printf("%d failure(s)\n", g_fail);
        return 1;
    }
    printf("ALL OK\n");
    return 0;
}
