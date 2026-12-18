// pmode_engine_diff.cpp - differential driver for pmode::EngineSample (M6 P5c split proof, cx-pc2 #160353).
// Build once per tree with /DPMSRC="<tree>/mod/Nioh3EngineFix/src/pmode.cpp" and compare stdout: every PresentMode
// log line plus the whole Engine state after each sample must be byte-identical base vs split.
// Fake image + GfxDevices live at fixed addresses so the %p values match across processes. Usage: drv [steps] [seed]
#include PMSRC

#include <cstdarg>
#include <cstdlib>

extern "C" {
volatile uint64_t pm_wSeq = 0, pm_wDev = 0, pm_sSeq = 0, pm_sDev = 0, pm_sRet = 0;
volatile uint32_t pm_wVal = 0, pm_sVal = 0;
}

static void LogF(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    putchar('\n');
}

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static uint32_t R(uint32_t n) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return (uint32_t)(g_rng % n);
}

int main(int argc, char** argv) {
    const int steps = argc > 1 ? atoi(argv[1]) : 20000;
    if (argc > 2) g_rng = strtoull(argv[2], nullptr, 0) | 1;
    const uint32_t imgSize = 0x45BC000;
    uint8_t* img = (uint8_t*)VirtualAlloc((void*)0x500000000ull, imgSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    uint8_t* devs = (uint8_t*)VirtualAlloc((void*)0x600000000ull, 0x30000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img || !devs) {
        printf("alloc failed %p %p\n", (void*)img, (void*)devs);
        return 2;
    }
    using namespace pmode;
    g_log = LogF;
    g_freq.QuadPart = 1000;
    g_known = true;
    g_base = img;
    const uintptr_t devList[6] = {(uintptr_t)devs, (uintptr_t)devs + 0x10000, (uintptr_t)devs + 0x20000,
                                  0, 0x5000, 0x700000000ull /* unmapped: SI read fails */};
    const uintptr_t sRets[3] = {0, (uintptr_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "Sleep"),
                                (uintptr_t)img + 0x1234};
    int64_t now = 1;
    int cur = 0;
    for (int i = 0; i < steps; ++i) {
        // engine state this frame
        if (R(10) == 0) cur = R(6);
        else if (R(30) == 0) cur = R(3);
        const uintptr_t dev = devList[cur];
        *(uintptr_t*)(img + kRvaGfxDevice) = dev;
        for (int d = 0; d < 3; ++d)
            if (R(8) == 0) *(int*)(devs + d * 0x10000 + kOffSi) = (int)R(4) - 1;  // -1..2
        if (R(12) == 0) *(int*)(img + kRvaVsync) = (int)R(4) - 1;
        if (R(20) == 0) *(int*)(img + kRvaFrameGen) = (int)R(3);
        const int si = cur < 3 ? *(int*)(devs + cur * 0x10000 + kOffSi) : 0;
        // probe stores (watcher / setter), sometimes matching this frame's value+device
        if (R(4) == 0) {
            ++pm_wSeq;
            pm_wVal = R(3) ? (uint32_t)si : (uint32_t)R(3);
            pm_wDev = R(4) ? dev : devList[R(3)];
        }
        if (R(5) == 0) {
            ++pm_sSeq;
            pm_sVal = R(3) ? (uint32_t)si : (uint32_t)R(3);
            pm_sDev = R(4) ? dev : devList[R(3)];
            pm_sRet = sRets[R(3)];
        }
        if (R(50) == 0) g_probes = !g_probes;
        if (R(400) == 0) g_eng = Engine{};  // first-look paths again
        if (R(300) == 0) g_lines = 0;       // keep logging after the 200-line cap
        const bool known = g_known, hasBase = g_base != nullptr;
        if (R(200) == 0) g_known = false;
        if (R(200) == 0) g_base = nullptr;
        now += R(4) ? R(1500) : R(5000);
        EngineSample(now);
        g_known = known;
        if (hasBase) g_base = img;
        printf("#%d dev=%p si=%d vs=%d sW=%llu sS=%llu same=%llu/%llu ms=%lld ml=%d lines=%d sup=%llu\n", i,
               (void*)g_eng.dev, g_eng.si, g_eng.vs, (unsigned long long)g_eng.seenW, (unsigned long long)g_eng.seenS,
               (unsigned long long)g_eng.sameW, (unsigned long long)g_eng.sameS, (long long)g_eng.mismatchSince,
               (int)g_eng.mismatchLogged, g_lines, (unsigned long long)g_suppressed);
    }
    return 0;
}
