// bootio_wccap_test.cpp - TSY's pool weight follows the WorkerCap really in force (M3 behaviour change 2, #161490).
// Not a game test. dllmain's decrypt-wait order: TSY's table (data) holds its stock values long before WC's code site is
// decrypted, so BootTry gets the cap WC is expected to apply; when WC then fails, SizeWorkerPools uses the stock clamp
// and the TrySync pool gets another thread count than [Patches] TSY asked for. bootio::WcSettled rewrites the weight.
// run_bootio_wccap_test.py builds this #including src/bootio.cpp (or --source, the pre-fix one: PRE_FIX, no WcSettled).
#ifdef PRE_FIX
#include "../src/_wccap_old_bootio.cpp"
#else
#include "../../loading/bootio.cpp"
#endif

#include <cstdarg>
#include <cstdio>
#include <string>

static std::string g_logText;
static void Log(const char* fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_logText += b;
    g_logText += "\n";
}

static int g_fail = 0;

// SizeWorkerPools for pool 9: base = clamp(logical, 6, cap or 32), min 12; count = (int)(b / 13 * weight)
static int PoolThreads(unsigned long logical, int capInForce, int weight) {
    int b = (int)logical;
    const int cap = capInForce > 0 ? capInForce : 32;
    b = b > cap ? cap : b < 6 ? 6 : b;
    if (b > 12) b = 12;
    return (int)((float)b / 13.0f * (float)weight);
}

static void Case(uint8_t* img, const char* what, int tsy, bool wcApplied, bool sized, int wantThreads, const char* wantLog) {
    using namespace bootio;
    const unsigned long logical = 16;
    const int workerCap = 10;
    *(uint32_t*)(img + kPoolCount) = 3;
    *(int32_t*)(img + kPoolWeight) = 4;
    img[kPoolBase] = 0;
#ifndef PRE_FIX
    g_tsyN = 0;
#endif
    g_logText.clear();
    ioctx::Ctx c;
    c.log = &Log;
    c.base = (uintptr_t)img;
    BootCfg bc;
    bc.tsy = tsy;
    BootTry(c, bc, workerCap, logical);  // dllmain: WC still pending, rfCap = WorkerCap
    if (sized) img[kPoolBase] = 12;
#ifndef PRE_FIX
    WcSettled(c, wcApplied ? workerCap : 0);
#endif
    const int w = *(int32_t*)(img + kPoolWeight);
    const int got = PoolThreads(logical, wcApplied ? workerCap : 0, w);
    const bool logOk = !wantLog[0] ? g_logText.find("TSY: WorkerCap") == std::string::npos && g_logText.find("sized already") == std::string::npos
                                   : g_logText.find(wantLog) != std::string::npos;
    const bool ok = got == wantThreads && logOk;
    if (!ok) ++g_fail;
    printf("%s %-46s weight %d -> %d TrySync threads (want %d)%s\n", ok ? "ok  " : "FAIL", what, w, got, wantThreads,
           logOk ? "" : " - log line missing/unexpected");
}

int main() {
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, bootio::kPoolBase + 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) return 2;
    Case(img, "WC applied (cap 10)", 5, true, false, 5, "");
    Case(img, "WC not applied, pools not sized yet", 5, false, false, 5, "TSY: WorkerCap not applied - TrySync pool weight -> 6");
    Case(img, "WC not applied, pools sized already", 5, false, true, 6, "the pools are sized already");
    Case(img, "TSY off", 0, false, false, 3, "");
    printf("%s\n", g_fail ? "BOOTIO WCCAP: FAILED" : "BOOTIO WCCAP: ALL OK");
    return g_fail ? 1 : 0;
}
