// bootio.cpp - boot-time IO patches TSY (TrySync pool threads) and SH (synchronous archive handles), called from
// streaming.cpp's boot loop (#330: any build; addresses by Grva pattern + value / byte checks). Split from readfix.cpp (M3 I-F5): they share nothing with the
// runtime read fixes. Contract in bootio.h, design in notes\loading-ally-fixed.md 8.7.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "st_ini.h"
#include "../shared/gamerva.h"

#include <cstdint>
#include <cstring>

#include "bootio.h"
#include "loadwin.h"
#include "st_boot_calc.h"
#include "../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off
#include "../shared/freeze_guard.h"

namespace bootio {
namespace {

// ---- v2.02 addresses (RVAs) ----
constexpr uint32_t kPoolCount = 0x4B723B4, kPoolWeight = 0x4B723B8;  // pool 9 (TrySync) entry of PoolTable 4B722D0
constexpr uint32_t kPoolBase = 0x4B72A10;                            // PoolTable+740h: base written by SizeWorkerPools
constexpr uint32_t kShSite = 0x314181;                               // FileOpenWin32: and eax,200h
constexpr uint8_t kShOrig[5] = {0x25, 0x00, 0x02, 0x00, 0x00};

void (*g_log)(const char*, ...) = nullptr;  // the first BootTry's log / base (the TSY report thread uses them)
uintptr_t g_base = 0;
bool g_shChecked = false;
using loadwin::SafeCopy;

int g_tsyWanted = 0;
int g_tsyN = 0;               // TSY thread count asked for, once the weight is written (0 = not written)
int g_tsyBi = 0;              // pool-9 base the written weight was computed for
unsigned long g_tsyLogical = 0;

// SizeWorkerPools: base = clamp(logical, 6, 32) (WC: cap instead of 32); pool 9 uses min(base, 12);
// count = (int)((float)b / (float)13 * (float)weight) (divisor 16 on Zen1: not handled, the report shows it).
// Smallest weight giving n threads; *bi = the pool-9 base.
int WeightFor(int n, int wcCap, unsigned long logicalCpus, int* bi) {
    int bse = (int)logicalCpus;
    const int cap = wcCap > 0 ? wcCap : 32;
    bse = bse > cap ? cap : bse < 6 ? 6 : bse;
    *bi = bse < 12 ? bse : 12;
    int wt = 4;
    while (wt < 64 && (int)((float)*bi / 13.0f * (float)wt) < n) ++wt;
    return wt;
}
DWORD WINAPI TsyReport(LPVOID) {
    volatile uint8_t* cnt = (volatile uint8_t*)(g_base + Grva(kPoolCount));
    volatile uint8_t* base = (volatile uint8_t*)(g_base + Grva(kPoolBase));
    const uint8_t base0 = *base;
    for (int i = 0; i < 1200; ++i) {  // up to 300 s
        if (*cnt != 3 || (base0 == 0 && *base != 0)) break;
        Sleep(250);
    }
    Sleep(500);
    const int c = *cnt;
    if (g_log)
        g_log(c == g_tsyWanted ? "TSY: TrySync pool sized to %d threads (wanted %d) - on"
                               : "TSY: TrySync pool has %d threads (wanted %d) - NOT in effect (pools sized before the write, or a Zen1 divisor)",
              c, g_tsyWanted);
    return 0;
}

}  // namespace

bool BootWanted(const ioctx::Ctx& ctx, BootCfg& cfg) {
    const wchar_t* iniPath = ctx.iniPath;
    if (!iniPath) return false;
    const int t = (int)stini::PatchIniInt(L"TSY", 0, iniPath);
    cfg.tsy = t <= 0 ? 0 : t < 3 ? 3 : t > 8 ? 8 : t;
    cfg.sh = stini::PatchIniInt(L"SH", 0, iniPath) != 0;
    return cfg.tsy || cfg.sh;
}

bool BootTry(const ioctx::Ctx& ctx, BootCfg& cfg, int wcCap, unsigned long logicalCpus, bool codeReady) {
    if (!stboot::MayLookUp(gamerva::g_known, codeReady)) return cfg.tsy || cfg.sh;
    const uintptr_t base = ctx.base;
    void (*const log)(const char*, ...) = ctx.log;
    if (!g_base) g_base = base;
    if (!g_log) g_log = log;
    if (cfg.sh && !g_shChecked) {  // once per process: the first attempt decides
        g_shChecked = true;
        if (!ctx.wine) {
            log("SH: refused - not running under Wine/Proton (synchronous file objects serialize I/O on Windows)");
            cfg.sh = false;
        }
    }
    if (cfg.sh) {
        uint8_t* p = (uint8_t*)(base + Grva(kShSite));
        if (memcmp(p, kShOrig, sizeof(kShOrig)) == 0) {
            codepatch::PageUnlock page(p, 5);
            if (page) {
                p[2] = 0x00;  // and eax,200h -> and eax,0 : no FILE_FLAG_OVERLAPPED on any FileOpenWin32 open
                page.Close();
                FlushInstructionCache(GetCurrentProcess(), p, 5);
                log("SH: archive handles open synchronous (FileOpenWin32 314181; AQ has no effect on them)");
            } else {
                log("SH: VirtualProtect failed (%lu)", GetLastError());
            }
            cfg.sh = false;
        }
    }
    if (cfg.tsy) {
        volatile uint32_t* cnt = (volatile uint32_t*)(base + Grva(kPoolCount));
        volatile int32_t* w = (volatile int32_t*)(base + Grva(kPoolWeight));
        uint32_t c = 0;
        int32_t wv = 0;
        if (SafeCopy(&c, (const void*)cnt, 4) && SafeCopy(&wv, (const void*)w, 4) && wv == 4 && (c & 0xFF) == 3) {
            int bi = 0;
            const int wt = WeightFor(cfg.tsy, wcCap, logicalCpus, &bi);
            const uint8_t sized = *(volatile uint8_t*)(base + Grva(kPoolBase));
            *w = wt;
            g_tsyWanted = (int)((float)bi / 13.0f * (float)wt);
            g_tsyN = cfg.tsy;
            g_tsyBi = bi;
            g_tsyLogical = logicalCpus;
            log("TSY: TrySync pool weight 4 -> %d (pool base %d: %d threads, stock 3)%s", wt, bi, g_tsyWanted,
                sized ? " - the pool base is already set, the pools may be sized already" : "");
            if (HANDLE t = CreateThread(nullptr, 0, &TsyReport, nullptr, 0, nullptr)) CloseHandle(t);
            cfg.tsy = 0;
        }
    }
    return cfg.tsy || cfg.sh;
}

void WcSettled(const ioctx::Ctx& ctx, int wcCap, bool final) {
    if (!g_tsyN) return;  // TSY not written
    int bi = 0;
    const int wt = WeightFor(g_tsyN, wcCap, g_tsyLogical, &bi);
    if (bi == g_tsyBi) return;  // same pool base: the written weight is right
    void (*const log)(const char*, ...) = ctx.log;
    if (*(volatile uint8_t*)(ctx.base + Grva(kPoolBase))) {
        log("TSY: weight set for pool base %d, but WorkerCap %s and the pools are sized already (pool base %d)", g_tsyBi,
            wcCap <= 0 ? "was not applied" : final ? "was applied" : "is on", bi);
        return;
    }
    *(volatile int32_t*)(ctx.base + Grva(kPoolWeight)) = wt;
    g_tsyBi = bi;
    g_tsyWanted = (int)((float)bi / 13.0f * (float)wt);
    log("TSY: WorkerCap %s - TrySync pool weight -> %d (pool base %d: %d threads)", wcCap <= 0 ? "not applied" : final ? "applied" : "is on",
        wt, bi, g_tsyWanted);
}

void BootGiveUp(const ioctx::Ctx& ctx, BootCfg& cfg) {
    void (*const log)(const char*, ...) = ctx.log;
    if (cfg.tsy) {
        log("TSY: pool table never held its stock values (weight 4 / count 3) - skipped");
        PSkip_Off("Streaming", "TSY", "TSY");  // #163749
    }
    if (cfg.sh) {
        log("SH: FileOpenWin32 314181 not in its original state after decryption - skipped");
        PSkip_Off("Streaming", "SH", "SH");  // #163749
    }
    cfg.tsy = 0;
    cfg.sh = false;
}

}  // namespace bootio
