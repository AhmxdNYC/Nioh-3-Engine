// loaderwaits.cpp - see ../shared/ef/loaderwaits.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdint>

#include "../shared/ef/loaderwaits.h"
#include "../Nioh3EngineFix/src/patcher.h"
#include "../shared/pattern_skip.h"
#include "../shared/gamerva.h"

extern "C" {
extern uint64_t lw_event, lw_pWait, lw_pSleep, lw_pSet, lw_resSig;
extern uint32_t lw_waiting, lw_signals, lw_mode, lw_armed;
extern uint32_t mlm_enable, tsq_enable, tsm_enable, utm_enable;
extern uint64_t mlm_pSleep, mlm_loop, mlm_exit, mlm_sleeps, mlm_prog;
extern uint64_t tsq_pSleep, tsq_needsSync, tsq_reqRec, tsq_reqExit, tsq_syncRec, tsq_syncExit;
extern uint64_t tsq_reqSleeps, tsq_reqProg, tsq_syncSleeps, tsq_syncProg;
extern uint64_t tsm_stepRes, tsm_chkFall, tsm_chkSkip, tsm_prog, tsm_noProg, tsm_erased, tsm_urgYield;
extern uint64_t utm_fn, utm_pRelSrw, utm_pSleep, utm_loop, utm_exit, utm_sleeps, utm_prog;
}

namespace loaderwaits {

Settings set;

int g_loaderCap = 10;            // 1.7.14: resource-load in-flight cap (16 when LC is applied), for LoadStats
int g_lcCapWanted = 16;          // 1.7.30: LC = 1 -> 16, LC = 11..64 -> that cap (BuildRepl rewrites the LCa/LCb immediates)

namespace {

auto& Log = N3EngineFix_Log;
using patcher::Item;
constexpr auto calleeOf = &ef::Callee;

bool g_lwOn = false;              // #163749: LW applied (LoadStats leaves the 3 Sleep sites to it)
bool s_mlmDone = false, s_tsqDone = false, s_tsmDone = false, s_utmDone = false;

// ---- LC
void LoadLC(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.lc = I(L"Patches", L"LC", c.lc);
}
void InstallLC(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    // LC (1.7.14, notes\loading.md 3 row 4): resource-load managers keep up to 16 requests in flight instead of 10
    // (the boot-flag value 1 stays 1). Same requests and queue order, only more of them started at once.
    // 1.7.30: LC = 1 -> 16 (as before), LC = 11..64 -> that cap (Ally G8 = manager A draining ~1000 queued requests at cap 10,
    // notes\loading-ally-fixed.md 8.9); 2..10 or > 64 -> refused.
    const bool lcValid = cfg.lc == 1 || (cfg.lc >= 11 && cfg.lc <= 64);
    if (cfg.lc != 0 && !lcValid) Log("LC: %d is not 1 or 11..64 - not applied", cfg.lc);
    g_lcCapWanted = cfg.lc == 1 ? 16 : cfg.lc;
    if (expGroup("LC", cfg.lc != 0 && lcValid, nullptr)) {
        g_loaderCap = g_lcCapWanted;
        Log("LC: resource-load managers A/B in-flight cap 10 -> %d (ini LC = %d)", g_lcCapWanted, cfg.lc);
    }
}

// ---- LW
void LoadLW(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.lw = std::clamp(I(L"Patches", L"LW", c.lw), 0, 2);  // 2 = signal once per armed wait (#185491)
}
void InstallLW(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expOn = cx.on;
    const auto& findItem = cx.item;
    // LW (1.7.14, notes\loading.md 3 row 5): the managers' Sleep(1) polls wait on an event that finished ResourceStepJobs
    // set, still with the 1 ms timeout as the upper bound.
    if (expOn("LW", [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto pw = k ? GetProcAddress(k, "WaitForSingleObject") : nullptr;
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            auto pe = k ? GetProcAddress(k, "SetEvent") : nullptr;
            HANDLE ev = (pw && ps && pe) ? CreateEventW(nullptr, FALSE, FALSE, nullptr) : nullptr;
            if (!ev) { Log("LW: kernel32 entry points / event not available"); return false; }
            lw_event = (uint64_t)(uintptr_t)ev;
            lw_pWait = (uint64_t)(uintptr_t)pw;
            lw_pSleep = (uint64_t)(uintptr_t)ps;
            lw_pSet = (uint64_t)(uintptr_t)pe;
            lw_resSig = (uint64_t)(uintptr_t)(findItem("LWs")->addr + 8);  // 1343D3D
            lw_mode = (uint32_t)cfg.lw;  // 2 = signal once per armed wait (#185491 item 1); 1 = every completion while waiting
            return true;
        })) {
        g_lwOn = true;
        if (cfg.lw == 2)
            Log("LW: loader managers wait on an event (1 ms timeout) instead of Sleep(1); ResourceStepJob completion signals it once per armed wait (LW = 2, signal-once)");
        else
            Log("LW: loader managers wait on an event (1 ms timeout) instead of Sleep(1); ResourceStepJob completion signals it");
    }
}

// Streaming & cache spin-lock fixes (MLM, TSQ, TSM, UTM) - installed AFTER LW so LW's DepsOk runs on clean bytes.
// ---- MLM
void LoadMLM(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.mlm = I(L"Patches", L"MLM", c.mlm);
}
void InstallMLM(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    const auto InModule = cx.inModule;
    if (cfg.mlm) {
        s_mlmDone = expGroup("MLM", true, [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            uint8_t* a = findItem("MLM1")->addr;  // 0F 85 rel32 (jne 0x1ffb62)
            if (!ps || a[0] != 0x0F || a[1] != 0x85) return false;
            const uintptr_t loop = (uintptr_t)(a + 6) + *reinterpret_cast<const int32_t*>(a + 2);
            if (!InModule(loop)) { PSkip_Off("EngineFix", "MLM", "MLM"); return false; }
            mlm_pSleep = (uint64_t)(uintptr_t)ps;
            mlm_loop = (uint64_t)loop;
            mlm_exit = (uint64_t)(uintptr_t)(a + 6);
            mlm_enable = 1;
            return true;
        });
        Log("MLM: %s ([App]MuscleLoadManager 1FFD0D zero-erase spin -> Sleep(1) after mutex unlock)", s_mlmDone ? "ON" : "NOT installed (stock)");
    }
}

// ---- TSQ
void LoadTSQ(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.tsq = I(L"Patches", L"TSQ", c.tsq);
}
void InstallTSQ(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    const auto InModule = cx.inModule;
    if (cfg.tsq) {
        s_tsqDone = expGroup("TSQ", true, [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            uint8_t* ar = findItem("TSQr")->addr;  // 1343CDD in RequestLoadJob::Execute
            uint8_t* at = findItem("TSQt")->addr;  // 1343D1E in TrySyncJob::Execute
            if (!ps || at[-0x11] != 0xE8) { PSkip_Off("EngineFix", "TSQ", "TSQ"); return false; }
            const uintptr_t needsSync = calleeOf(at - 0x11);  // 0x1FF1E4
            if (!InModule(needsSync)) { PSkip_Off("EngineFix", "TSQ", "TSQ"); return false; }
            tsq_pSleep = (uint64_t)(uintptr_t)ps;
            tsq_needsSync = (uint64_t)needsSync;
            tsq_reqRec = (uint64_t)(uintptr_t)(ar + 0x0F);    // 1343CEC
            tsq_reqExit = (uint64_t)(uintptr_t)(ar + 0x1B);   // 1343CF8
            tsq_syncRec = (uint64_t)(uintptr_t)(at + 0x0F);   // 1343D2D (flows into LWs at 1343D35 if LW=1)
            tsq_syncExit = (uint64_t)(uintptr_t)(at + 0x57);  // 1343D75
            tsq_enable = 1;
            return true;
        });
        Log("TSQ: %s (RequestLoadJob 1343CDD & TrySyncJob 1343D1E no-progress Sleep(1) + wake skip; LW=%s)",
            s_tsqDone ? "ON" : "NOT installed (stock)", g_lwOn ? "ON" : "off");
    }
}

// ---- TSM
void LoadTSM(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.tsm = I(L"Patches", L"TSM", c.tsm);
}
void InstallTSM(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    const auto InModule = cx.inModule;
    if (cfg.tsm) {
        s_tsmDone = expGroup("TSM", true, [&]() {
            uint8_t* aa = findItem("TSMa")->addr;  // 1FF0D2
            uint8_t* ab = findItem("TSMb")->addr;  // 1FF12E: 40 84 F6 75 5F
            if (ab[0] != 0x40 || ab[1] != 0x84 || ab[2] != 0xF6 || ab[3] != 0x75) { PSkip_Off("EngineFix", "TSM", "TSM"); return false; }
            const uintptr_t skip = (uintptr_t)(ab + 5) + *reinterpret_cast<const int8_t*>(ab + 4);  // 1FF192
            if (!InModule(skip)) { PSkip_Off("EngineFix", "TSM", "TSM"); return false; }
            tsm_stepRes = (uint64_t)(uintptr_t)(aa + 0x19);   // 1FF0EB
            tsm_chkFall = (uint64_t)(uintptr_t)(ab + 5);      // 1FF133
            tsm_chkSkip = (uint64_t)skip;                     // 1FF192
            tsm_enable = 1;
            return true;
        });
        Log("TSM: %s ([App]TrySyncManager 1FF0D2/1FF12E progress-gated Sleep(1) fallthrough; LW=%s)",
            s_tsmDone ? "ON" : "NOT installed (stock)", g_lwOn ? "ON" : "off");
    }
}

// ---- UTM
void LoadUTM(const ef::LoadCtx& lc) {
    auto& c = set;
    const auto& I = lc.num;
    c.utm = I(L"Patches", L"UTM", c.utm);
}
void InstallUTM(const ef::InstallCtx& cx) {
    const Settings& cfg = set;
    const auto& expGroup = cx.group;
    const auto& findItem = cx.item;
    const auto InModule = cx.inModule;
    if (cfg.utm) {
        s_utmDone = expGroup("UTM", true, [&]() {
            HMODULE k = GetModuleHandleW(L"kernel32.dll");
            auto ps = k ? GetProcAddress(k, "Sleep") : nullptr;
            Item* it = findItem("UTM1");
            uint8_t* au = it->addr;  // 126689: E8 rel32 -> 0x290900
            const uintptr_t fn = calleeOf(au);
            if (!ps || fn != it->expect) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            if (au[0x17] != 0xFF || au[0x18] != 0x15 || au[0x29] != 0x75) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            uint8_t* relSlot = au + 0x1D + *reinterpret_cast<const int32_t*>(au + 0x19);  // 1266A0 ReleaseSRWLockExclusive IAT slot
            if (!InModule((uintptr_t)relSlot) || !*reinterpret_cast<void**>(relSlot)) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            const uintptr_t loop = (uintptr_t)(au + 0x2B) + *reinterpret_cast<const int8_t*>(au + 0x2A);  // 126660
            if (loop != (uintptr_t)(au - 0x29)) { PSkip_Off("EngineFix", "UTM", "UTM"); return false; }
            utm_fn = (uint64_t)fn;
            utm_pRelSrw = (uint64_t)(uintptr_t)*reinterpret_cast<void**>(relSlot);
            utm_pSleep = (uint64_t)(uintptr_t)ps;
            utm_loop = (uint64_t)loop;
            utm_exit = (uint64_t)(uintptr_t)(au + 0x2B);  // 1266B4
            utm_enable = 1;
            return true;
        });
        Log("UTM: %s (KTGLGraph.Cache.UpdateTileMapping 126689 ring-full spin -> Sleep(1) after SRWLock release)",
            s_utmDone ? "ON" : "NOT installed (stock)");
    }
}

}  // namespace

void LogSpins(int sec) {
    if (s_mlmDone && sec % 30 == 0) {
        static uint64_t pS = 0, pP = 0;
        const uint64_t s = mlm_sleeps, pr = mlm_prog;
        Log("stats/s MLM: sleeps %llu (+%llu/30s), progress %llu (+%llu/30s)",
            (unsigned long long)s, (unsigned long long)(s - pS),
            (unsigned long long)pr, (unsigned long long)(pr - pP));
        pS = s; pP = pr;
    }
    if (s_tsqDone && sec % 30 == 0) {
        static uint64_t pRS = 0, pRP = 0, pSS = 0, pSP = 0;
        const uint64_t rs = tsq_reqSleeps, rp = tsq_reqProg, ss = tsq_syncSleeps, sp = tsq_syncProg;
        Log("stats/s TSQ: ReqLoad sleeps %llu (+%llu/30s) prog %llu (+%llu/30s) | TrySync sleeps+wakeskip %llu (+%llu/30s) prog %llu (+%llu/30s)",
            (unsigned long long)rs, (unsigned long long)(rs - pRS), (unsigned long long)rp, (unsigned long long)(rp - pRP),
            (unsigned long long)ss, (unsigned long long)(ss - pSS), (unsigned long long)sp, (unsigned long long)(sp - pSP));
        pRS = rs; pRP = rp; pSS = ss; pSP = sp;
    }
    if (s_tsmDone && sec % 30 == 0) {
        static uint64_t pP = 0, pN = 0, pE = 0, pU = 0;
        const uint64_t pr = tsm_prog, np = tsm_noProg, er = tsm_erased, uy = tsm_urgYield;
        Log("stats/s TSM: step prog %llu (+%llu/30s), no-prog %llu (+%llu/30s), erased %llu (+%llu/30s), urgent-yield %llu (+%llu/30s)",
            (unsigned long long)pr, (unsigned long long)(pr - pP), (unsigned long long)np, (unsigned long long)(np - pN),
            (unsigned long long)er, (unsigned long long)(er - pE), (unsigned long long)uy, (unsigned long long)(uy - pU));
        pP = pr; pN = np; pE = er; pU = uy;
    }
    if (s_utmDone && sec % 30 == 0) {
        static uint64_t pS = 0, pP = 0;
        const uint64_t s = utm_sleeps, pr = utm_prog;
        Log("stats/s UTM: ring-full sleeps %llu (+%llu/30s), progress %llu (+%llu/30s)",
            (unsigned long long)s, (unsigned long long)(s - pS),
            (unsigned long long)pr, (unsigned long long)(pr - pP));
        pS = s; pP = pr;
    }
}

void LogLwTotals() {
    if (g_lwOn && lw_mode == 2) Log("LW totals: signals %u (signal-once)", lw_signals);
}

const ef::Feature kLC = {"LC", &LoadLC, &InstallLC};
const ef::Feature kLW = {"LW", &LoadLW, &InstallLW};
const ef::Feature kMLM = {"MLM", &LoadMLM, &InstallMLM};
const ef::Feature kTSQ = {"TSQ", &LoadTSQ, &InstallTSQ};
const ef::Feature kTSM = {"TSM", &LoadTSM, &InstallTSM};
const ef::Feature kUTM = {"UTM", &LoadUTM, &InstallUTM};

}  // namespace loaderwaits
