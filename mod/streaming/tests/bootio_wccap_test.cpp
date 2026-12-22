// bootio_wccap_test.cpp - TSY's pool weight follows the WorkerCap really in force (M3 behaviour change 2, #161490).
// Not a game test. TSY's table (data) holds its stock values long before WC's code site is decrypted, so BootTry gets the cap
// EngineFix is expected to apply (Core value ef.boot.worker_cap); when WC then fails, SizeWorkerPools uses the stock clamp and
// the TrySync pool gets another thread count than [Patches] TSY asked for. Streaming loads first, so the cap can also arrive
// after the weight was written. bootio::WcSettled rewrites the weight in both cases.
// StartCase: TSY and SH on a build that is still packed when Streaming starts (BootTry's codeReady). Built by run_bootio_wccap_test.py.
#include "../bootio.cpp"

#include <cstdarg>
#include <cstdio>
#include <initializer_list>
#include <map>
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

static void Case(uint8_t* img, const char* what, int tsy, bool wcApplied, bool sized, int wantThreads, const char* wantLog,
                 bool capLate = false) {
    using namespace bootio;
    const unsigned long logical = 16;
    const int workerCap = 10;
    *(uint32_t*)(img + kPoolCount) = 3;
    *(int32_t*)(img + kPoolWeight) = 4;
    img[kPoolBase] = 0;
    g_tsyN = 0;
    g_logText.clear();
    ioctx::Ctx c;
    c.log = &Log;
    c.base = (uintptr_t)img;
    BootCfg bc;
    bc.tsy = tsy;
    BootTry(c, bc, capLate ? 0 : workerCap, logical, true);
    if (sized) img[kPoolBase] = 12;
    if (capLate) WcSettled(c, workerCap, false);
    WcSettled(c, wcApplied ? workerCap : 0);
    const int w = *(int32_t*)(img + kPoolWeight);
    const int got = PoolThreads(logical, wcApplied ? workerCap : 0, w);
    const bool logOk = !wantLog[0] ? g_logText.find("TSY: WorkerCap") == std::string::npos && g_logText.find("sized already") == std::string::npos
                                   : g_logText.find(wantLog) != std::string::npos;
    const bool ok = got == wantThreads && logOk;
    if (!ok) ++g_fail;
    printf("%s %-46s weight %d -> %d TrySync threads (want %d)%s\n", ok ? "ok  " : "FAIL", what, w, got, wantThreads,
           logOk ? "" : " - log line missing/unexpected");
}

// The pattern lookup of gamerva_impl.h Resolve: the first answer for an address is kept, also when it is a miss in packed code.
static bool g_unpacked = false;
static DWORD g_mainThread = 0;
static std::map<uint32_t, uint32_t> g_kept;
static uint32_t KeepFirst(uint32_t rva) {
    if (GetCurrentThreadId() != g_mainThread) return rva;  // the TSY report thread of an earlier case
    return g_kept.emplace(rva, g_unpacked ? rva : 0).first->second;
}

// The boot loop of streaming.cpp (WaitForCode) while the code is unpacked piece by piece. engineKnown: known_build.h lists the
// build; tableFits: Streaming's own table was made from it. earlyTsy: TSY's table is data, there before the code is.
static void StartCase(uint8_t* img, const char* what, bool engineKnown, bool tableFits, bool earlyTsy) {
    using namespace bootio;
    *(uint32_t*)(img + kPoolCount) = 3;
    *(int32_t*)(img + kPoolWeight) = 4;
    img[kPoolBase] = 0;
    memset(img + kShSite, 0xAA, sizeof kShOrig);  // packed
    g_tsyN = 0;
    g_unpacked = false;
    g_kept.clear();
    gamerva::g_known = tableFits;
    gamerva::g_resolve = &KeepFirst;
    ioctx::Ctx c;
    c.log = &Log;
    c.base = (uintptr_t)img;
    c.knownBuild = engineKnown;
    c.wine = true;  // SH is refused elsewhere
    BootCfg bc;
    bc.tsy = 5;
    bc.sh = true;
    bool pending = true, early = false, ready = false;
    for (const int spots : {0, 0, 1, 2, 3}) {
        pending = BootTry(c, bc, 0, 16, ready);
        early |= *(int32_t*)(img + kPoolWeight) != 4;
        g_unpacked = spots == 3;
        if (g_unpacked) memcpy(img + kShSite, kShOrig, sizeof kShOrig);
        ready = stboot::CodeReady(spots, 3, 0);
    }
    if (pending) pending = BootTry(c, bc, 0, 16, ready);
    const bool tsy = *(int32_t*)(img + kPoolWeight) == 6, sh = img[kShSite + 2] == 0;
    const bool ok = tsy && sh && !pending && early == earlyTsy;
    if (!ok) ++g_fail;
    printf("%s %-46s TSY %s%s, SH %s\n", ok ? "ok  " : "FAIL", what, tsy ? "written" : "LOST", early ? " before the code was unpacked" : "",
           sh ? "written" : "LOST");
    gamerva::g_known = true;
    gamerva::g_resolve = nullptr;
}

int main() {
    g_mainThread = GetCurrentThreadId();
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, bootio::kPoolBase + 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!img) return 2;
    Case(img, "WC applied (cap 10)", 5, true, false, 5, "");
    Case(img, "WC not applied, pools not sized yet", 5, false, false, 5, "TSY: WorkerCap not applied - TrySync pool weight -> 6");
    Case(img, "WC not applied, pools sized already", 5, false, true, 6, "the pools are sized already");
    Case(img, "cap known after the write, applied", 5, true, false, 5, "TSY: WorkerCap is on - TrySync pool weight -> 7", true);
    Case(img, "cap known after the write, not applied", 5, false, false, 5, "TSY: WorkerCap not applied - TrySync pool weight -> 6", true);
    Case(img, "TSY off", 0, false, false, 3, "");
    StartCase(img, "packed, our address table fits", true, true, true);
    StartCase(img, "packed, known build but not our table's", true, false, false);
    StartCase(img, "packed, unknown build", false, false, false);
    printf("%s\n", g_fail ? "BOOTIO WCCAP: FAILED" : "BOOTIO WCCAP: ALL OK");
    return g_fail ? 1 : 0;
}
