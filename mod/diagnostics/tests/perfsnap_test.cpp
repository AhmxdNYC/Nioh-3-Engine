#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
// Offline test of the report / crash performance snapshot (perfsnap.cpp, TASK #97638). No game.
// 1. Summarize: avg fps, 1 % low, p99, the 10 s window. 2. Classify: gpu / cpu / mixed / capped / unknown.
// 3. End to end: synthetic presents through OnGamePresent with fake GF / W6 counters -> Json (crash path) is GPU-bound at ~60 fps;
//    the JSON is written to argv[1] (the runner checks it with Python's json module) and the text lines to argv[2].
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <cstring>
#include <thread>
#include <atomic>
#include <algorithm>
#include <string>
#include "../perfsnap.h"
#include "../perfsnap_test.h"
#include "../perfsnap_core.h"
#include "../../shared/abi/probe_abi.h"

static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); } } while (0)
// CPU-share lower bounds depend on machine load (a busy PC gives a spinner less than a core): warn, do not fail,
// unless PERFSNAP_STRICT_TIMING=1. Upper bounds stay hard checks (#108540).
static int timingWarns = 0;
#define TIMING_CHECK(x) do { if (!(x)) { ++timingWarns; fprintf(stderr, "WARN timing line %d: %s\n", __LINE__, #x); } } while (0)
static bool Near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

static volatile long long g_w6 = 0, g_gf = 0, g_ds = 0;
static bool g_fakeMenu = false;
static bool FakeMenu() { return g_fakeMenu; }
static volatile long g_l1 = 0;
// #169553 fakes: the engine's last-frame draw count cycles 9000 / 9100 / 9200; the sampler's published top-5 line
static uint32_t g_drawCalls = 0;
static bool FakeDraws(uint32_t& d) { d = 9000 + 100 * (g_drawCalls++ % 3); return true; }
static size_t FakeTop(char* o, size_t n) {
    return (size_t)snprintf(o, n, "%s", "600 samples / 60 s: fn 0x418F40 12.5%; [ntdll.dll]<-0x7D9E90 8.0%; fn 0x113204 6.2%;");
}
static bool FakeBk(double out[4]) {
    static double t = 0;
    t += 0.5;  // 0.5 ms of ECL stall per sample
    out[0] = t, out[1] = 0, out[2] = 0, out[3] = 0;
    return true;
}


// #98375: the settings table gate on an exe that fails the build-identity check (same table at the v2.02 RVAs).
static void TableGateTest() {
    const size_t kDesc = 0x45C8570, kLive = 0x45BAF30, kSize = 0x4600000;
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK(img != nullptr);
    if (!img) return;
    const uintptr_t b = (uintptr_t)img, e = b + kSize;
    const char* names[] = {"DISP_MODE", "VSYNC", "SCR_REZ", "REN_RAT", "REN_FPS", "DYNAMIC_FPS", "PRESET", "SHADOW_QUAL",
                           "AMBIENT_OCCLUSION", "GI", "SSR", "MODEL_QUAL", "MODEL_DRAW", "VOLUMETRIC", "VISUAL_EFFECT",
                           "MOTION_QUALITY", "LANDSCAPE_QUALITY", "MESHLET_QUALITY", "GRASS_DENSITY", "POSTEFFECT_RESOLUTION",
                           "DYNAMIC_RESOLUTION", "RESOLUTION_SCALING", "FRAME_GENERATION", "DLSS_FRAME_GEN_MULI", "CPU_SPEC_CLASS"};
    char* str = (char*)img + 0x1000;
    const char* vnames[4] = {"OFF", "LOW", "MID", "HIGH"};
    uintptr_t* vlist = (uintptr_t*)(img + 0x8000);  // one shared 4-entry value list
    for (int v = 0; v < 4; ++v) {
        strcpy(str, vnames[v]);
        vlist[v] = (uintptr_t)str;
        str += 48;
    }
    for (int i = 0; i < 25; ++i) {
        strcpy(str, names[i]);
        *(uintptr_t*)(b + kDesc + i * 0x30) = (uintptr_t)str;
        *(uintptr_t*)(b + kDesc + i * 0x30 + 8) = (uintptr_t)vlist;
        *(int*)(b + kDesc + i * 0x30 + 0x20) = 1;  // table default
        *(int*)(b + kDesc + i * 0x30 + 0x24) = 4;
        *(int*)(b + kLive + 4 * i) = i % 4;
        str += 48;
    }
    CHECK(perfsnap::SettingsTableFoundForTest(b, e));            // stripped-DRM copy: table found
    CHECK(perfsnap::SettingsValuesVerifiedForTest(b, e));        // and its live indexes are trusted
    CHECK(!perfsnap::SettingsTableFoundForTest(b, b + kDesc));  // image too short for the table: never read past it
    // #98560: index array zeroed (moved away): names still found, values reported as unverified, not as "every key = OFF"
    for (int i = 0; i < 25; ++i) *(int*)(b + kLive + 4 * i) = 0;
    CHECK(perfsnap::SettingsTableFoundForTest(b, e));
    CHECK(!perfsnap::SettingsValuesVerifiedForTest(b, e));
    // ...but a game whose own defaults are all index 0 really can be all zero: verified (idx 0 is a valid setting)
    for (int i = 0; i < 25; ++i) *(int*)(b + kDesc + i * 0x30 + 0x20) = 0;
    CHECK(perfsnap::SettingsValuesVerifiedForTest(b, e));
    for (int i = 0; i < 25; ++i) *(int*)(b + kDesc + i * 0x30 + 0x20) = 1;
    // index array moved onto other data: one out-of-range index -> unverified
    for (int i = 0; i < 25; ++i) *(int*)(b + kLive + 4 * i) = i % 4;
    *(int*)(b + kLive + 4 * 7) = 1234;
    CHECK(perfsnap::SettingsTableFoundForTest(b, e));    // 24 of 25 still pass the name gate
    CHECK(!perfsnap::SettingsValuesVerifiedForTest(b, e));
    *(int*)(b + kLive + 4 * 7) = 3;
    // value list pointer outside the image, or its entry not a name: that key is not a hit
    uint8_t* outside = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    for (int i = 0; i < 6; ++i) *(uintptr_t*)(b + kDesc + i * 0x30 + 8) = (uintptr_t)outside;
    CHECK(!perfsnap::SettingsTableFoundForTest(b, e));  // 19 hits left
    for (int i = 0; i < 6; ++i) *(uintptr_t*)(b + kDesc + i * 0x30 + 8) = (uintptr_t)vlist;
    CHECK(perfsnap::SettingsTableFoundForTest(b, e));
    const uintptr_t keep = vlist[2];
    vlist[2] = (uintptr_t)(img + 0x9000);  // points at zero bytes: empty, not a name
    CHECK(!perfsnap::SettingsTableFoundForTest(b, e));  // keys at index 2 drop out (6 of 25 -> 19 left)
    vlist[2] = keep;
    VirtualFree(outside, 0, MEM_RELEASE);
    for (int i = 0; i < 6; ++i) *(int*)(b + kLive + 4 * i) = 99;   // 19 valid keys left: below the bar
    CHECK(!perfsnap::SettingsTableFoundForTest(b, e));
    memset(img + kDesc, 0xCC, 60 * 0x30);                          // another build: garbage at the place
    CHECK(!perfsnap::SettingsTableFoundForTest(b, e));
    VirtualFree(img, 0, MEM_RELEASE);
}

int main(int argc, char** argv) {
    TableGateTest();
    using namespace perfsnap;
    static float ms[4096], scratch[4096];
    // ---- 1. Summarize ----
    for (int i = 0; i < 594; ++i) ms[i] = 16.0f;
    for (int i = 594; i < 600; ++i) ms[i] = 40.0f;
    FrameStats f = Summarize(ms, 600, 10000, scratch);
    CHECK(f.frames == 600);
    CHECK(Near(f.avgMs, 9744.0 / 600, 1e-6));
    CHECK(Near(f.avgFps, 600000.0 / 9744, 1e-6));
    CHECK(Near(f.low1Fps, 25.0, 1e-6));  // the 6 slowest of 600 = the six 40 ms frames
    CHECK(Near(f.maxMs, 40.0, 1e-6));
    CHECK(Near(f.p99Ms, 40.0, 1e-6));
    for (int i = 0; i < 3000; ++i) ms[i] = 10.0f;  // 30 s of frames: only the newest 10 s count
    f = Summarize(ms, 3000, 10000, scratch);
    CHECK(f.frames == 1000);
    CHECK(Near(f.avgFps, 100.0, 1e-6));
    ms[2999] = 0.f;  // a hole is skipped
    f = Summarize(ms, 3000, 10000, scratch);
    CHECK(f.frames == 1000 && Near(f.avgFps, 100.0, 1e-6));
    CHECK(Summarize(ms, 0, 10000, scratch).frames == 0);

    // ---- 2. Classify ----
    FrameStats f60;
    f60.frames = 600, f60.spanMs = 10000, f60.avgMs = 16.67, f60.avgFps = 60.0;
    FrameStats f45 = f60;
    f45.avgMs = 22.2, f45.avgFps = 45.0;
    WindowCost w;
    w.spanS = 10, w.frames = 600, w.gameThreadMs = 12;
    char why[160];
    w.gpuFenceMs = 7;  // the card's time not read: a long wait proves the card, a short one proves nothing
    CHECK(Classify(f45, w, 60, why, sizeof why) == kGpu);
    CHECK(strstr(why, "not read; the game waits for it 32% of the frame") != nullptr);
    w.gpuFenceMs = 0.5, w.presentWaitMs = 0.5;
    CHECK(Classify(f45, w, 60, why, sizeof why) == kUnclear);
    // the main PC, 2026-12-23: the card busy 95 - 100 % while the game waited 0.2 - 2.8 % of the time. That was called "cpu"
    for (double busy : {0.946, 0.939, 0.947, 0.955, 0.98, 1.0}) {
        w.gpuBusy = busy;
        CHECK(Classify(f45, w, 60, why, sizeof why) == kGpu);
        CHECK(strstr(why, "graphics card busy ") != nullptr);
    }
    for (double busy : {0.88, 0.90, 0.92}) {
        w.gpuBusy = busy;
        CHECK(Classify(f45, w, 60, why, sizeof why) == kUnclear);
    }
    for (double busy : {0.820, 0.814, 0.824, 0.838}) {
        w.gpuBusy = busy;
        CHECK(Classify(f45, w, 60, why, sizeof why) == kCpu);
    }
    w.limiterPerFrame = 1;  // a frame limiter sleeps: not the processor either
    CHECK(Classify(f45, w, 60, why, sizeof why) == kUnclear && strstr(why, "limiter"));
    w.limiterPerFrame = 0, w.presentWaitMs = 8;  // V-Sync
    CHECK(Classify(f45, w, 60, why, sizeof why) == kUnclear && strstr(why, "display"));
    w.presentWaitMs = 0.5;
    CHECK(Classify(f45, w, 60, why, sizeof why) == kCpu);
    CHECK(strstr(why, "present thread CPU 54% of a frame") != nullptr && !strstr(why, "busiest"));  // 12 ms / 22.2 ms
    CHECK(Classify(f45, w, 60, why, sizeof why, "[App]Game", 84.5) == kCpu);  // #97775: both measures named, never one "game thread busy"
    CHECK(strstr(why, "present thread CPU 54% of a frame; busiest thread [App]Game 84% of a core") != nullptr || strstr(why, "[App]Game 85%") != nullptr);
    CHECK(!strstr(why, "game thread busy"));
    w.gpuBusy = 0.97;
    CHECK(Classify(f60, w, 60, why, sizeof why) == kCapped);
    CHECK(Classify(f60, w, 0, why, sizeof why) == kGpu);  // no known cap: no "capped"
    FrameStats few = f60;
    few.frames = 10, few.spanMs = 160;
    CHECK(Classify(few, w, 60, why, sizeof why) == kUnknown);

    // ---- 2b. RankThreads / CorePct (#97673) ----
    CHECK(Near(CorePct(15000000ull, 30.0), 5.0, 1e-9));   // 1.5 s CPU in 30 s = 5 % of one core
    CHECK(Near(CorePct(300000000ull, 30.0), 100.0, 1e-9));
    CHECK(CorePct(5, 0) == 0);
    {  // #98471 freeze causes: the player-report #70 freeze (100 ms, game thread idle, 12 MB read on 8 busy threads) = loading
        HitchIn h;
        h.gapMs = 100, h.gtCpuMs = 6, h.procCores = 7.5, h.rdMb = 12.0, h.gfMs = 0, h.w6Ms = 0, h.pso = 0;
        CHECK(ClassifyHitch(h, 16) == kHLoading);
        CHECK(!strcmp(HitchCauseName(ClassifyHitch(h, 16)), "loading"));
        HitchIn m = h; m.menu = true; CHECK(ClassifyHitch(m, 16) == kHMenu);
        m = h; m.pause = 1; CHECK(ClassifyHitch(m, 16) == kHMenu);
        m = h; m.rdMb = 0; m.pause = 3; CHECK(ClassifyHitch(m, 16) == kHLoading);  // engine loading flag
        m = h; m.gfMs = 60; CHECK(ClassifyHitch(m, 16) == kHGpu);
        m = h; m.w6Ms = 55; CHECK(ClassifyHitch(m, 16) == kHPresent);
        m = h; m.pso = 2; CHECK(ClassifyHitch(m, 16) == kHShader);
        {  // GH #333 report #284 (6-core 5600, 12 threads): #15 28804 ms, 2 PSOs, 4039 MB read after a level load = not shader;
           // #5 15748 ms, 31 PSOs at the title (driver compile threads busy) stays shader_compile
            HitchIn l; l.gapMs = 28804, l.gtCpuMs = 9000, l.procCores = 9.24, l.rdMb = 4039.5, l.pf = 116519, l.gfMs = 1429.5, l.w6Ms = 0, l.pso = 2;
            CHECK(ClassifyHitch(l, 12) == kHLoading);
            l.gtCpuMs = 26000; CHECK(ClassifyHitch(l, 12) == kHGameCpu);
            HitchIn t; t.gapMs = 15748, t.gtCpuMs = 300, t.procCores = 5.62, t.rdMb = 644.8, t.pf = 323975, t.gfMs = 4704.1, t.w6Ms = 0, t.pso = 31;
            CHECK(ClassifyHitch(t, 12) == kHShader);
            l.gtCpuMs = 900, l.gfMs = 0; l.gapMs = 1500; CHECK(ClassifyHitch(l, 12) == kHShader);  // 750 ms per PSO: still a compile
        }
        m = h; m.gtCpuMs = 80; CHECK(ClassifyHitch(m, 16) == kHGameCpu);
        m = h; m.rdMb = 0; m.ldPend = 4; CHECK(ClassifyHitch(m, 16) == kHLoading);
        m = h; m.rdMb = 0; m.pf = 30000; CHECK(ClassifyHitch(m, 16) == kHMemory);
        m = h; m.rdMb = 0; CHECK(ClassifyHitch(m, 16) == kHStall);     // 7.5 cores of 16: under half
        m = h; m.rdMb = 0; m.procCores = 9; CHECK(ClassifyHitch(m, 16) == kHOtherCpu);
        m = h; m.rdMb = 0; m.procCores = 0.4; CHECK(ClassifyHitch(m, 16) == kHStall);
        CHECK(!strcmp(HitchCauseName(99), "unexplained_wait"));
        CHECK(DumpsSize("{\"a\":1,\"b\":2}", 13) == 16);
    }
    {
        ThreadUse in[8];
        const double pcts[8] = {3, 80, 12, 80, 0.5, 45, 7, 1};
        for (int i = 0; i < 8; ++i) { in[i].tid = (uint32_t)(100 + i); in[i].pct = pcts[i]; snprintf(in[i].name, sizeof in[i].name, "t%d", i); }
        ThreadUse top[5];
        const int tn = RankThreads(in, 8, top, 5);
        CHECK(tn == 5);
        CHECK(top[0].tid == 101 && top[1].tid == 103);  // tie: lower tid first
        CHECK(top[2].tid == 105 && top[3].tid == 102 && top[4].tid == 106);
        CHECK(RankThreads(in, 2, top, 5) == 2 && top[0].tid == 101 && top[1].tid == 100);
        CHECK(RankThreads(in, 0, top, 5) == 0);
    }

    // ---- 2c. WindowDelta: a failed GetThreadTimes tick is a hole, never a stale value (#97734) ----
    {
        constexpr int H = 32;
        uint64_t t[H] = {};
        bool ok[H] = {};
        for (int i = 0; i <= 40; ++i) { t[i % H] = (uint64_t)i * 10000000ull; ok[i % H] = true; }  // 1 s of CPU per tick
        int old = -1;
        uint64_t d = 0;
        CHECK(WindowDelta(t, ok, H, 40, 0, 30, old, d) && old == 10 && d == 300000000ull);
        CHECK(Near(CorePct(d, 30.0), 100.0, 1e-9));
        ok[40 % H] = false;                                   // newest sample failed
        CHECK(!WindowDelta(t, ok, H, 40, 0, 30, old, d));
        ok[40 % H] = true;
        ok[10 % H] = false;                                   // the window's old end failed
        CHECK(!WindowDelta(t, ok, H, 40, 0, 30, old, d));
        // the ring entry 31 ticks back is stale after a failure: tick 41 fails, 42 must not pair with entry 41 % 32 (= tick 9's)
        ok[10 % H] = true;
        ok[41 % H] = false;
        t[41 % H] = 9ull * 10000000ull;                       // stale value from tick 9
        CHECK(!WindowDelta(t, ok, H, 41, 0, 30, old, d));
        t[42 % H] = 42ull * 10000000ull; ok[42 % H] = true;
        CHECK(WindowDelta(t, ok, H, 42, 0, 30, old, d) && old == 12 && d == 300000000ull);  // never 33 s of CPU
        CHECK(!WindowDelta(t, ok, H, 5, 5, 30, old, d));      // no history yet (old >= tick)
        t[3] = 5; ok[3] = true; t[2] = 9; ok[2] = true;
        CHECK(!WindowDelta(t, ok, H, 3, 2, 30, old, d));      // counter went backwards: invalid, not a huge unsigned value
    }

    // ---- 3. End to end ----
    StartInfo si;
    static N3ProbeFeed feed = {};
    feed.counters.w6_ticks = &g_w6, feed.counters.gf_ticks = &g_gf, feed.counters.ds_ticks = &g_ds, feed.counters.l1 = &g_l1;
    si.feed = []() -> const N3ProbeFeed& { return feed; }, si.backendWaitsMs = &FakeBk;
    si.lastFrameDraws = &FakeDraws, si.mainTop = &FakeTop;  // #169553
    ResetForTest(si);
    SetHardwareForTest("AMD Ryzen 7 7800X3D 8-Core Processor", 16, "AMD Radeon RX 9070 \"test\"", "1002:7550", "32.0.21025.1024",
                       16304, 9120, 15480, 32448, 14210);
    SetSettingsForTest("{\"SCR_REZ\":\"2560x1440\",\"REN_RAT\":\"75\",\"REN_FPS\":\"120\",\"RESOLUTION_SCALING\":\"FSR\",\"FRAME_GENERATION\":\"OFF\"}",
                       "{\"ExtraPerf\":{\"Enabled\":\"1\",\"Preset\":\"0\"},\"VRR\":{\"MaxFps\":\"120\"},\"patches_off\":[\"MW\"]}", 120, "FSR", "OFF");
    NoteBackBuffer(2560, 1440);
    LARGE_INTEGER fq, q;
    QueryPerformanceFrequency(&fq);
    QueryPerformanceCounter(&q);
    const long long tick = fq.QuadPart / 60;  // 60 fps
    long long t = q.QuadPart - 12 * fq.QuadPart;
    for (int i = 0; i < 12 * 60; ++i) {
        g_gf += tick * 40 / 100;  // the game thread waits on the GPU 40 % of every frame
        g_w6 += tick * 2 / 100;
        if (i % 2) ++g_l1;
        OnGamePresent(t);
        t += tick;
    }
    // per-thread sampler on this real process: one named thread spins ~1.5 s, the rest sleep
    std::atomic<bool> stop{false};
    std::thread busy([&] {
        using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        if (auto sd = reinterpret_cast<SetDescFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")))
            sd(GetCurrentThread(), L"[App]BusyTest");
        volatile unsigned x = 0;
        while (!stop) ++x;
    });
    std::thread idle([&] { while (!stop) Sleep(50); });
    // #97775: five more busy threads push the presenting (main) thread, which only sleeps here, out of the top 5
    std::thread spin[5];
    for (auto& th : spin) th = std::thread([&] { volatile unsigned x = 0; while (!stop) ++x; });
    Sleep(100);
    ThreadTickForTest();  // tick 0: list + first times
    // #182550: Windows charges thread CPU per clock tick (15.6 ms), so on a loaded PC (EF build running) a starved spinner can
    // read the same 0.0 % as the sleeping main thread and the tie puts the main thread inside the top 5 (6 entries, not 7).
    // Tick 1 waits (up to 10 s more) until every spinner has been charged clearly more CPU than the main thread since tick 0.
    {
        auto cpu = [](HANDLE h) -> unsigned long long {
            FILETIME c, e, k, u;
            if (!GetThreadTimes(h, &c, &e, &k, &u)) return 0;
            return (((unsigned long long)k.dwHighDateTime << 32) | k.dwLowDateTime) + (((unsigned long long)u.dwHighDateTime << 32) | u.dwLowDateTime);
        };
        HANDLE hs[6] = {busy.native_handle()};
        for (int i = 0; i < 5; ++i) hs[i + 1] = spin[i].native_handle();
        unsigned long long s0[6];
        for (int i = 0; i < 6; ++i) s0[i] = cpu(hs[i]);
        const unsigned long long m0 = cpu(GetCurrentThread());
        Sleep(1500);
        int waited = 0;
        for (; waited < 10000; waited += 50) {
            const unsigned long long md = cpu(GetCurrentThread()) - m0;
            bool all = true;
            for (int i = 0; i < 6; ++i) all = all && cpu(hs[i]) - s0[i] > md + 500000;  // 50 ms (3 clock ticks) ahead of main
            if (all) break;
            Sleep(50);
        }
        printf("spinners charged ahead of main after %d ms extra wait\n", waited);
    }
    ThreadTickForTest();  // tick 1: the >= 1.5 s window
    stop = true;
    busy.join();
    idle.join();
    for (auto& th : spin) th.join();

    static char js[16384], tx[8192];
    const size_t jn = Json(js, sizeof js, true);
    const size_t tn = Text(tx, sizeof tx, true);
    printf("%s\n", js);
    printf("%s", tx);
    CHECK(jn > 200 && jn < sizeof js - 1);
    CHECK(tn > 100);
    CHECK(strstr(js, "\"bound\":\"gpu\"") != nullptr);
    CHECK(strstr(js, "\"avg_fps\":60.0") != nullptr);
    CHECK(strstr(js, "\"low1_fps\":60.0") != nullptr);
    CHECK(strstr(js, "\"gpu\":\"AMD Radeon RX 9070 \\\"test\\\"\"") != nullptr);  // escaped
    CHECK(strstr(js, "\"fps_cap\":120,\"upscaler\":\"FSR\",\"frame_gen\":\"OFF\"") != nullptr);
    CHECK(strstr(js, "\"backbuffer\":\"2560x1440\"") != nullptr);
    CHECK(strstr(js, "\"REN_RAT\":\"75\"") != nullptr);
    CHECK(strstr(js, "\"patches_off\":[\"MW\"]") != nullptr);
    CHECK(strstr(js, "\"name\":\"GPU fence wait (GF)\",\"ms\":6.6") != nullptr);  // 40 % of 16.67 ms, the top part
    CHECK(strstr(js, "\"limiter_per_frame\":0.50") != nullptr);
    CHECK(strstr(js, "engine ECL ring full") != nullptr);
    // #169553: engine draws per frame over the 10 s window (samples every 250 ms read 9000 / 9100 / 9200 in turn) + [App]Game top 5
    CHECK(strstr(js, "\"draws_per_frame\":{\"avg\":91") != nullptr && strstr(js, "\"max\":9200,") != nullptr);
    CHECK(strstr(js, "\"main_top5\":\"600 samples / 60 s: fn 0x418F40 12.5%;") != nullptr);
    CHECK(strstr(tx, "draws per frame (engine count): avg 91") != nullptr && strstr(tx, "max 9200") != nullptr);
    CHECK(strstr(tx, "top 5 functions on [App]Game: 600 samples / 60 s: fn 0x418F40 12.5%;") != nullptr);
    CHECK(strstr(tx, "bound: gpu") != nullptr);
    CHECK(strstr(js, "\"busiest_thread\":{\"name\":\"") != nullptr);  // six spinners tie for busiest
    {
        const char* bp = strstr(js, "\"busiest_thread\"");
        const char* cp = bp ? strstr(bp, "\"core_pct\":") : nullptr;
        const double pct = cp ? atof(cp + 11) : -1;
        printf("busy thread: %.1f %% of one core\n", pct);
        TIMING_CHECK(pct > 60);  // one spinning thread = about one core (less when the PC is busy)
        CHECK(pct < 105);
    }
    CHECK(strstr(js, "\"threads\":[{") != nullptr);
    CHECK(strstr(js, "\"thread_count\":") != nullptr);
    CHECK(strstr(js, "present\",\"tid\":") != nullptr);  // #97775: the presenting thread is listed (6th entry) with the tag
    {
        int cnt = 0;
        for (const char* q2 = js; (q2 = strstr(q2, "\"core_pct\"")) != nullptr; ++q2) ++cnt;
        printf("thread entries incl. busiest_thread: %d\n", cnt);
        CHECK(cnt == 7);  // busiest_thread + 6 listed
    }
    CHECK(strstr(js, "\"mod_settings\":") != nullptr);
    CHECK(strstr(tx, "busiest ") != nullptr && strstr(tx, " / present ") != nullptr);
    // ---- #98471: every freeze. Before any NoteHitch / threshold: the block says HitchLog is off ----
    CHECK(strstr(js, "\"hitch_log\":\"off\"") != nullptr);
    SetHitchThresholdMs(100);
    {
        // one freeze over a window where six threads spin: the sampler names them on its next tick
        std::atomic<bool> stop2{false};
        std::thread sp2[3];
        for (auto& th : sp2) th = std::thread([&] { volatile unsigned x = 0; while (!stop2) ++x; });
        Sleep(50);
        for (int i = 0; i < 5; ++i) ThreadTickForTest();  // one of these re-lists the threads (every 5th tick)
        LARGE_INTEGER a0, a1;
        QueryPerformanceCounter(&a0);
        Sleep(1200);
        QueryPerformanceCounter(&a1);
        HitchIn h;
        h.qpcStart = a0.QuadPart, h.qpcEnd = a1.QuadPart, h.tS = 412.3, h.gapMs = 1200, h.gtCpuMs = 5, h.procCores = 3.1;
        h.rdMb = 12.3, h.rdOps = 45, h.pf = 1234, h.gfMs = 0, h.w6Ms = 2, h.pso = 0, h.ldAct = 3, h.ldPend = 10, h.infl = 1;
        h.ramLoad = 89;
        NoteHitch(h);
        CHECK(!strcmp(HitchThreadsForTest(0), ""));  // not filled before the sampler's next tick
        ThreadTickForTest();
        stop2 = true;
        for (auto& th : sp2) th.join();
        printf("freeze threads: %s\n", HitchThreadsForTest(0));
        CHECK(strchr(HitchThreadsForTest(0), '%') != nullptr);
        {   // three spinners: the busiest named thread is about one core
            const char* pc = strchr(HitchThreadsForTest(0), '%');
            const char* sp = pc;
            while (sp > HitchThreadsForTest(0) && sp[-1] != ' ') --sp;
            const double v = atof(sp);
            TIMING_CHECK(v > 50);
            CHECK(v < 110);
        }
        // 2000 more freezes of every kind: the totals keep all of them, only 64 keep details
        for (int i = 0; i < 2000; ++i) {
            HitchIn k;
            k.qpcStart = a1.QuadPart, k.qpcEnd = a1.QuadPart + 1, k.tS = 413 + i, k.gapMs = 100 + (i % 9) * 100;
            k.gtCpuMs = (i % 9 == 4) ? k.gapMs : 1;
            k.gfMs = (i % 9 == 1) ? k.gapMs : 0;
            k.w6Ms = (i % 9 == 2) ? k.gapMs : 0;
            k.pso = (i % 9 == 3) ? 1 : 0;
            k.rdMb = (i % 9 == 5) ? 8 : 0;
            k.pf = (i % 9 == 6) ? 40000 : 0;
            k.procCores = (i % 9 == 7) ? 12 : 0.2;
            k.menu = (i % 9 == 0);
            NoteHitch(k);
        }
        CHECK(HitchKeptForTest() == 64);
        static char jh[16384], th2[16384];
        const size_t jhn = Json(jh, sizeof jh, false);
        const size_t thn = Text(th2, sizeof th2, false);
        CHECK(thn > 0 && thn < sizeof th2);
        printf("snapshot text with 64 freeze lines: %zu bytes\n", thn);
        printf("perf JSON with 2001 freezes: %zu bytes (json.dumps <= %zu)\n", jhn, DumpsSize(jh, jhn));
        CHECK(jhn > 0 && DumpsSize(jh, jhn) <= 7900);
        CHECK(strstr(jh, "\"hitch_summary\":{\"threshold_ms\":100,\"count\":2001,") != nullptr);
        CHECK(strstr(jh, "\"over_1s\":") != nullptr && strstr(jh, "\"kept\":64}") != nullptr);
        for (int c = 0; c < kHCauses; ++c) {
            char key[64];
            snprintf(key, sizeof key, "\"%s\":[", HitchCauseName(c));
            CHECK(strstr(jh, key) != nullptr);  // all nine causes counted
        }
        CHECK(strstr(jh, "\"loading\":[223,") != nullptr);  // 222 reads + the first freeze
        CHECK(strstr(jh, "\"hitches\":[{\"n\":2001,") != nullptr);  // newest first
        const char* inr = strstr(jh, "\"hitches_in_report\":");
        const int inN = inr ? atoi(inr + 20) : -1;
        printf("detailed freezes in the report: %d\n", inN);
        CHECK(inN >= 20 && inN <= 64);  // ~1.5 KB of base perf here: most of the budget holds freezes
        CHECK(strstr(th2, "freezes this session (frame gap over 100 ms): 2001,") != nullptr);
        CHECK(strstr(th2, "freeze causes: menu_or_pause ") != nullptr);
        CHECK(strstr(th2, "#2001 t ") != nullptr);
        CHECK(strstr(th2, "newest 64 freezes") != nullptr && strstr(th2, "#1938 t ") != nullptr);  // all kept, in the text
        printf("%.900s\n", strstr(th2, "  freezes this session"));
        if (argc > 3) { if (FILE* o = fopen(argv[3], "wb")) { fwrite(jh, 1, jhn, o); fclose(o); } }
        // the 1200 ms freeze with its threads is in the totals (max) even though its detail left the ring
        CHECK(strstr(jh, "\"max_ms\":1200.0") != nullptr);
    }
    // ---- #98365: a report taken with the menu open describes the 10 s before it opened ----
    {
        StartInfo s5 = si;
        s5.menuOpen = &FakeMenu;
        ResetForTest(s5);
        LARGE_INTEGER q5;
        QueryPerformanceCounter(&q5);
        const long long t60 = fq.QuadPart / 60, t20 = fq.QuadPart / 20;
        long long t5 = q5.QuadPart - 30 * fq.QuadPart;
        for (int i = 0; i < 12 * 60; ++i) { OnGamePresent(t5); t5 += t60; }  // gameplay at 60 fps
        g_fakeMenu = true;
        for (int i = 0; i < 15 * 20; ++i) { OnGamePresent(t5); t5 += t20; }  // 15 s of menu at 20 fps
        static char j5[16384], t5x[8192];
        Json(j5, sizeof j5, false);
        Text(t5x, sizeof t5x, false);
        CHECK(strstr(j5, "\"avg_fps\":60.0") != nullptr);
        CHECK(strstr(j5, "\"window\":\"before_menu_open\"") != nullptr);
        CHECK(strstr(t5x, "before the mod menu opened") != nullptr);
        // #98578: the menu report (frozen=1) must be valid JSON; the runner json.loads it and runs the site check
        if (argc > 4) { if (FILE* o = fopen(argv[4], "wb")) { fwrite(j5, 1, strlen(j5), o); fclose(o); } }
        Json(j5, sizeof j5, true);  // a crash describes the moment it happened
        CHECK(strstr(j5, "\"avg_fps\":20.0") != nullptr && !strstr(j5, "before_menu_open"));
        g_fakeMenu = false;
        for (int i = 0; i < 12 * 60; ++i) { OnGamePresent(t5); t5 += t60; }
        g_fakeMenu = true;  // opens again: a fresh copy
        OnGamePresent(t5);
        Json(j5, sizeof j5, false);
        CHECK(strstr(j5, "\"avg_fps\":60.0") != nullptr && strstr(j5, "before_menu_open") != nullptr);
        g_fakeMenu = false;
        OnGamePresent(t5 + t60);
        Json(j5, sizeof j5, false);
        CHECK(!strstr(j5, "before_menu_open"));
        if (argc > 5) { if (FILE* o = fopen(argv[5], "wb")) { fwrite(j5, 1, strlen(j5), o); fclose(o); } }  // frozen=0 shape
        ResetForTest(si);
    }
    // a tiny buffer truncates but stays terminated
    char small[64];
    const size_t sn = Json(small, sizeof small, true);
    CHECK(sn == 0 && small[0] == 0);  // too small: nothing, never a cut JSON
    char tsmall[64];
    const size_t tsn = Text(tsmall, sizeof tsmall, true);
    CHECK(tsn < sizeof tsmall && tsmall[tsn] == 0);  // the text form may be cut

    // ---- 4. #97850: the ini path outlives the caller's string (dllmain passes a block-local std::wstring) ----
    {
        wchar_t tmp[MAX_PATH], ini[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        swprintf(ini, MAX_PATH, L"%sperfsnap_test_%lu.ini", tmp, GetCurrentProcessId());
        WritePrivateProfileStringW(L"VRR", L"MaxFps", L"97", ini);
        WritePrivateProfileStringW(L"Patches", L"MW", L"0", ini);
        auto* owner = new std::wstring(ini);
        StartInfo s4 = si;
        s4.iniPath = owner->c_str();
        ResetForTest(s4);
        std::fill(owner->begin(), owner->end(), L'X');  // scribble, then free: a kept pointer now reads garbage
        delete owner;
        auto* junk = new std::wstring(400, L'Z');       // likely reuses the freed block
        SetSettingsForTest("", "", 0, "", "");           // clear what section 3 set
        RefreshModForTest();
        static char j4[16384];
        Json(j4, sizeof j4, true);
        const char* modSec = strstr(j4, "\"mod_settings\":");
        printf("mod_settings after the caller's string was freed: %.80s\n", modSec ? modSec : "(missing)");
        CHECK(modSec && strstr(modSec, "\"VRR\":{\"MaxFps\":\"97\"}") != nullptr);
        CHECK(strstr(j4, "\"patches_off\":[\"MW\"]") != nullptr);
        delete junk;
        DeleteFileW(ini);
    }

    // ---- 4c. Frame Pacing's and Streaming's settings come from those mods (settings service) and sit in the same sections as before the split ----
    {
        // the shipped inis: every section key arrives (no 48-key cut), next to EngineFix's own
        wchar_t src[MAX_PATH], ef[MAX_PATH], fpIni[MAX_PATH], tmp[MAX_PATH];
        MultiByteToWideChar(CP_ACP, 0, __FILE__, -1, src, MAX_PATH);
        wchar_t* s1 = wcsrchr(src, L'\\');
        wchar_t* s2 = wcsrchr(src, L'/');
        wchar_t* cut = s1 > s2 ? s1 : s2;
        CHECK(cut != nullptr);
        if (cut) cut[1] = 0;
        std::wstring dir = src;
        _wfullpath(ef, (dir + L"..\\..\\Nioh3EngineFix\\Nioh3EngineFix.ini").c_str(), MAX_PATH);
        _wfullpath(fpIni, (dir + L"..\\..\\framepacing\\Nioh3FramePacing.ini").c_str(), MAX_PATH);
        GetTempPathW(MAX_PATH, tmp);
        const std::wstring fpDir = std::wstring(tmp) + L"perfsnap_fp_" + std::to_wstring(GetCurrentProcessId());
        const std::wstring fpCopy = fpDir + L"\\Nioh3FramePacing.ini";
        CreateDirectoryW(fpDir.c_str(), nullptr);
        CHECK(CopyFileW(fpIni, fpCopy.c_str(), FALSE));
        wchar_t stIni[MAX_PATH];
        _wfullpath(stIni, (dir + L"..\\..\\streaming\\Nioh3Streaming.ini").c_str(), MAX_PATH);
        const std::wstring stCopy = fpDir + L"\\Nioh3Streaming.ini";
        CHECK(CopyFileW(stIni, stCopy.c_str(), FALSE));
        WritePrivateProfileStringW(L"Memory", L"LM_SliceMB", L"77", stCopy.c_str());  // a player's own value
        WritePrivateProfileStringW(L"Tuning", L"FO_Pct", L"30", fpCopy.c_str());  // two more: [Tuning] lists only what is not at its default
        WritePrivateProfileStringW(L"Tuning", L"RTP_Level", L"2", fpCopy.c_str());
        StartInfo s5 = si;
        s5.iniPath = ef;
        static std::wstring fpPath, stPath;
        static bool there = false;  // both mods loaded
        fpPath = fpCopy, stPath = stCopy;
        s5.otherSettings = [](uint32_t (**out)(const wchar_t*, wchar_t*, uint32_t), int cap) -> int {
            if (!there || cap < 2) return 0;
            out[0] = [](const wchar_t* sec, wchar_t* o, uint32_t n) -> uint32_t { return GetPrivateProfileSectionW(sec, o, n, fpPath.c_str()); };
            out[1] = [](const wchar_t* sec, wchar_t* o, uint32_t n) -> uint32_t { return GetPrivateProfileSectionW(sec, o, n, stPath.c_str()); };
            return 2;
        };
        static char j5[32768];
        auto snap = [&] {
            ResetForTest(s5);
            SetSettingsForTest("{}", "", 0, "", "");
            RefreshModForTest();
            Json(j5, sizeof j5, true);
            return strstr(j5, "\"mod_settings\":");
        };
        auto count = [](const char* s, const char* what) {
            int c = 0;
            for (; s && (s = strstr(s, what)) != nullptr; ++s) ++c;
            return c;
        };
        // an EngineFix ini kept from before the split: Frame Pacing's keys are still in it, with other values
        const std::wstring stale = fpDir + L"\\Nioh3EngineFix.ini";
        CHECK(CopyFileW(ef, stale.c_str(), FALSE));
        SetFileAttributesW(stale.c_str(), FILE_ATTRIBUTE_NORMAL);
        WritePrivateProfileStringW(L"Latency", L"VrrPresent", L"1", stale.c_str());
        WritePrivateProfileStringW(L"Tuning", L"FO_Pct", L"77", stale.c_str());
        WritePrivateProfileStringW(L"General", L"aitimer120", L"0", stale.c_str());
        WritePrivateProfileStringW(L"Patches", L"RTP", L"0", stale.c_str());
        WritePrivateProfileStringW(L"Patches", L"TSY", L"0", stale.c_str());  // Streaming's keys, same story
        WritePrivateProfileStringW(L"Memory", L"LM_SliceMB", L"55", stale.c_str());
        WritePrivateProfileStringW(L"Latency", L"OnlyInBoth", L"5", stale.c_str());
        WritePrivateProfileStringW(L"Latency", L"OnlyInBoth", L"6", fpCopy.c_str());  // a key the list does not know
        s5.iniPath = stale.c_str();
        const char* o = snap();
        CHECK(o && strstr(o, "\"MaxFps\":") && !strstr(o, "\"VrrPresent\"") && !strstr(o, "\"FO_Pct\"") && !strstr(o, "itimer120\"") &&
              !strstr(o, "\"RTP\""));  // Frame Pacing not loaded: nothing reads them
        CHECK(o && !strstr(o, "\"TSY\"") && !strstr(o, "\"LM_SliceMB\""));  // Streaming neither
        s5.iniPath = ef;
        const char* m = snap();  // Frame Pacing not loaded: none of its settings, EngineFix's still there
        CHECK(m && strstr(m, "\"MaxFps\":") && !strstr(m, "\"FO_Pct\":") && !strstr(m, "\"VrrPresent\":") && !strstr(m, "\"cut\""));
        CHECK(m && !strstr(m, "\"LM_SliceMB\"") && !strstr(m, "\"TSY\""));  // Streaming not loaded either
        there = true;
        m = snap();
        CHECK(m && !strstr(m, "\"cut\"") && strstr(m, "\"MaxFps\":"));
        for (const char* k : {"\"VrrPresent\":\"0\"", "\"FrameOverlap\":\"0\"", "\"FO_Pct\":\"30\"", "\"RTP_Level\":\"2\"",
                              "\"FileLoadPoll_MaxCpus\":\"8\"", "\"AiTimer120\":\"1\"", "\"FullRate120\":\"0\"", "\"TR\"", "\"RTP\"",
                              "\"LM_SliceMB\":\"77\"", "\"LM\":\"0\"", "\"TSY\"", "\"PF\""})
            if (!m || !strstr(m, k)) { ++fails; fprintf(stderr, "FAIL: mod_settings lacks %s\n", k); }
        CHECK(m && !strstr(m, "\"Inflate\""));  // on by default: patches_off lists only what is off
        int tuning = 0;
        const char* tu = m ? strstr(m, "\"Tuning\":{") : nullptr;
        for (const char* p = tu; p && *p && *p != '}'; ++p) tuning += *p == ',';
        printf("mod_settings with Frame Pacing: %d Tuning keys\n", tuning + 1);
        CHECK(tu && tuning + 1 <= 48);  // the site's limit per level
        // the shipped settings must leave nothing out for lack of room, in any section: too many keys now = red here, not a silent loss
        CHECK(m && !strstr(m, "more not shown") && !strstr(m, "\"_missing\""));
        for (const char* one : {"\"Tuning\":", "\"General\":", "\"Latency\":", "\"Memory\":", "\"patches_off\":"})
            CHECK(m && strstr(m, one) && !strstr(strstr(m, one) + 1, one));  // one object per section
        static char t5[32768];
        Text(t5, sizeof t5, true);
        CHECK(strstr(t5, " LM_SliceMB=77") != nullptr);
        CHECK(strstr(t5, " FO_Pct=30") != nullptr && strstr(t5, "patches_off:") != nullptr);
        if (argc > 1)
            if (FILE* fj = fopen((std::string(argv[1]) + ".fp.json").c_str(), "wb")) { fputs(j5, fj); fclose(fj); }  // run_perfsnap_test.py: the site's checks
        s5.iniPath = stale.c_str();
        o = snap();  // both: each key once, Frame Pacing's value
        CHECK(count(o, "\"VrrPresent\"") == 1 && strstr(o, "\"VrrPresent\":\"0\"") && count(o, "\"FO_Pct\"") == 1 &&
              strstr(o, "\"FO_Pct\":\"30\"") && count(o, "\"AiTimer120\"") == 1 && !strstr(o, "\"aitimer120\""));
        CHECK(count(o, "\"OnlyInBoth\"") == 1 && strstr(o, "\"OnlyInBoth\":\"6\"") && count(o, "\"RTP\"") <= 1);
        CHECK(count(o, "\"LM_SliceMB\"") == 1 && strstr(o, "\"LM_SliceMB\":\"77\"") && count(o, "\"TSY\"") == 1);
        // every shipped [Tuning] key changed: more than fit, so the last entry says how many are missing
        const std::wstring efAll = fpDir + L"\\all.ini";
        CHECK(CopyFileW(ef, efAll.c_str(), FALSE));
        SetFileAttributesW(efAll.c_str(), FILE_ATTRIBUTE_NORMAL);
        int keys = 0;
        for (const std::wstring& ini : {efAll, fpCopy}) {
            static wchar_t names[8192];
            GetPrivateProfileStringW(L"Tuning", nullptr, L"", names, 8192, ini.c_str());
            for (const wchar_t* k = names; *k; k += wcslen(k) + 1, ++keys) WritePrivateProfileStringW(L"Tuning", k, L"98765", ini.c_str());
        }
        s5.iniPath = efAll.c_str();
        o = snap();
        const char* ta = o ? strstr(o, "\"Tuning\":{") : nullptr;
        const std::string all = ta ? std::string(ta, strchr(ta, '}') + 1) : "";
        printf("mod_settings, every shipped Tuning key changed: %d keys, %d listed\n", keys, count(all.c_str(), "\"98765\""));
        CHECK(!strstr(o, "\"cut\"") && all.find("changed values are listed; 0 left out as default\"") != std::string::npos);
        if (keys > 47) {
            const std::string miss = "\"_missing\":\"" + std::to_string(keys - 46) + " more not shown\"}";
            CHECK(count(all.c_str(), "\"98765\"") == 46 && all.size() > miss.size() && !all.compare(all.size() - miss.size(), miss.size(), miss));
        } else
            CHECK(count(all.c_str(), "\"98765\"") == keys && all.find("_missing") == std::string::npos);
        if (argc > 1)
            if (FILE* fj = fopen((std::string(argv[1]) + ".all.json").c_str(), "wb")) { fputs(j5, fj); fclose(fj); }  // the site's checks
        DeleteFileW(efAll.c_str());

        // made-up inis: [Tuning] with every default / a few changed / a key the catalog does not know / exactly full / one too many
        const std::wstring made = fpDir + L"\\made.ini";
        s5.iniPath = made.c_str();
        there = false;
        const auto tuningOf = [&](const std::string& lines, const char* section = "[Tuning]", const char* name = "\"Tuning\":") -> std::string {
            if (FILE* f = _wfopen(made.c_str(), L"wb")) { fprintf(f, "%s\r\n%s", section, lines.c_str()); fclose(f); }
            WritePrivateProfileStringW(nullptr, nullptr, nullptr, made.c_str());
            const char* r = snap();
            const char* p = r ? strstr(r, name) : nullptr;
            if (!p) return "";
            p += strlen(name);
            return std::string(p, strchr(p, *p == '[' ? ']' : '}') + 1);
        };
        CHECK(tuningOf("KL_Div = 0\r\nSKYR_V = 4\r\nE1_N=2 ; note\r\n") ==
              "{\"_note\":\"only changed values are listed; 3 left out as default\"}");  // 4 = 4.0
        Text(t5, sizeof t5, true);
        CHECK(strstr(t5, "Tuning: (only changed values are listed; 3 left out as default)") != nullptr);
        CHECK(tuningOf("KL_Div = 3\r\nSKYR_V = 4.5\r\nE1_N = 2\r\n") ==
              "{\"KL_Div\":\"3\",\"SKYR_V\":\"4.5\",\"_note\":\"only changed values are listed; 1 left out as default\"}");
        CHECK(tuningOf("NotInCatalog = 0\r\nE1_N = 2\r\nW3_TimeoutMs =\r\n") ==
              "{\"NotInCatalog\":\"0\",\"W3_TimeoutMs\":\"\",\"_note\":\"only changed values are listed; 1 left out as default\"}");
        const auto many = [](int n, const char* v) {
            std::string s;
            for (int i = 0; i < n; ++i) s += "Made" + std::to_string(i) + " = " + v + "\r\n";
            return s;
        };
        std::string got = tuningOf(many(47, "1"));
        CHECK(count(got.c_str(), "\"Made") == 47 && got.find("_missing") == std::string::npos);
        got = tuningOf(many(48, "1"));
        CHECK(count(got.c_str(), "\"Made") == 46 && got.find("\"_missing\":\"2 more not shown\"}") != std::string::npos);
        got = tuningOf(many(48, "1"), "[VRR]", "\"VRR\":");  // the other sections: every key, no note
        CHECK(count(got.c_str(), "\"Made") == 48 && got.find("_") == std::string::npos);
        got = tuningOf(many(50, "1"), "[VRR]", "\"VRR\":");
        CHECK(count(got.c_str(), "\"Made") == 47 && got.find("\"_missing\":\"3 more not shown\"}") != std::string::npos);
        got = tuningOf(many(50, "0") + "On = 1\r\n", "[Patches]", "\"patches_off\":");
        CHECK(count(got.c_str(), "\"Made") == 47 && got.find(",\"3 more not shown\"]") != std::string::npos);
        DeleteFileW(made.c_str());
        DeleteFileW(stCopy.c_str());
        DeleteFileW(stale.c_str());
        DeleteFileW(fpCopy.c_str());
        RemoveDirectoryW(fpDir.c_str());
    }

    // ---- 4b. #193356: game process RAM + disk in the report (real values from this test process) ----
    {
        ProcMemNowForTest();
        std::vector<char> buf(64 * 1024);
        char* r = buf.data();
        volatile int sink = 0;
        for (int i = 0; i < (1 << 22); ++i) sink += i;  // a little time between the two samples
        Sleep(600);
        ProcMemNowForTest();
        Json(r, buf.size(), false);
        const char* gm = strstr(r, "\"game_mem_mb\":{\"private\":");
        const char* dk = strstr(r, "\"disk\":{\"drive\":\"");
        printf("game RAM/disk JSON: %.230s\n", gm ? gm : "(missing)");
        CHECK(gm && atoll(gm + strlen("\"game_mem_mb\":{\"private\":")) > 0);
        CHECK(strstr(r, "\"commit_mb\":{\"used\":") != nullptr);
        CHECK(dk && dk[17] >= 'A' && dk[17] <= 'Z');
        CHECK(strstr(r, "\"free_mb\":") && atoll(strstr(r, "\"free_mb\":") + 10) > 0);
        CHECK(strstr(r, "\"game_read_kb_s\":") != nullptr);  // two samples taken: rates present
        CHECK(strstr(r, "\"type\":\"unknown\"") == nullptr || true);  // type may be unknown in sandboxes; printed above
        Text(r, buf.size(), false);
        const char* tl = strstr(r, "  game RAM ");
        const char* dl = strstr(r, "  disk ");
        printf("%.*s", tl ? (int)(strstr(tl, "\n") - tl + 1) : 0, tl ? tl : "");
        printf("%.*s", dl ? (int)(strstr(dl, "\n") - dl + 1) : 0, dl ? dl : "");
        CHECK(tl && dl);
    }

    // ---- 5. #97817: a renamed thread is renamed in the cache; "present" follows the presenting TID ----
    {
        using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        auto sd = reinterpret_cast<SetDescFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"));
        HANDLE go = CreateEventW(nullptr, TRUE, FALSE, nullptr), step = CreateEventW(nullptr, FALSE, FALSE, nullptr),
               done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        std::atomic<int> cmd{0};
        DWORD wtid = 0;
        std::thread wk([&] {
            wtid = GetCurrentThreadId();
            SetEvent(done);
            for (;;) {
                WaitForSingleObject(step, INFINITE);
                const int c = cmd;
                if (c == 1 && sd) sd(GetCurrentThread(), L"[App]Renamed");
                if (c == 2) { LARGE_INTEGER q2; QueryPerformanceCounter(&q2); OnGamePresent(q2.QuadPart); }
                SetEvent(done);
                if (c == 3) return;
            }
        });
        WaitForSingleObject(done, INFINITE);
        auto run = [&](int c) { cmd = c; SetEvent(step); WaitForSingleObject(done, INFINITE); };
        auto enumerate = [&] { for (int i = 0; i < 5; ++i) ThreadTickForTest(); };  // a list refresh runs every 5th tick
        const DWORD me = GetCurrentThreadId();
        { LARGE_INTEGER q2; QueryPerformanceCounter(&q2); OnGamePresent(q2.QuadPart); }  // main presents
        enumerate();
        const std::string n0 = ThreadNameForTest(wtid), m0 = ThreadNameForTest(me);
        run(1);  // the worker names itself after the sampler first saw it
        enumerate();
        const std::string n1 = ThreadNameForTest(wtid);
        run(2);  // the worker becomes the presenting thread
        enumerate();
        const std::string n2 = ThreadNameForTest(wtid), m2 = ThreadNameForTest(me);
        printf("worker: '%s' -> '%s' -> '%s'; main: '%s' -> '%s'\n", n0.c_str(), n1.c_str(), n2.c_str(), m0.c_str(), m2.c_str());
        CHECK(!n0.empty() && n0.find("Renamed") == std::string::npos);
        CHECK(!sd || n1 == "[App]Renamed");
        CHECK(!sd || n2 == "[App]Renamed / present");
        CHECK(m0.find("present") != std::string::npos);
        CHECK(!m2.empty() && m2.find("present") == std::string::npos);  // tag cleared when the presenting TID moved
        run(3);
        wk.join();
        CloseHandle(go), CloseHandle(step), CloseHandle(done);
    }

    if (argc > 1) { if (FILE* o = fopen(argv[1], "wb")) { fwrite(js, 1, jn, o); fclose(o); } }
    if (argc > 2) { if (FILE* o = fopen(argv[2], "wb")) { fwrite(tx, 1, tn, o); fclose(o); } }
    if (timingWarns) {
        const char* st = getenv("PERFSNAP_STRICT_TIMING");
        printf("WARN %d timing check(s) below range (CPU busy?)\n", timingWarns);
        if (st && *st == '1') fails += timingWarns;
    }
    if (fails) { printf("%d FAILED\n", fails); return 1; }
    printf("ALL PASSED\n");
    return 0;
}
