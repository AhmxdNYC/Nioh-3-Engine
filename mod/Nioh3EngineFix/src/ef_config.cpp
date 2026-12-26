// ef_config.cpp - see ef_config.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "../../controller_features.h"
#include "ef_config.h"
#include "ef_features.h"
#include "ef_runtime.h"
#include "patch_defaults.h"
#include "platform.h"
#include "../../perf/extraperf.h"
#include "../../perf/gpuopt.h"
#include "../../perf/vrs_menu.h"

using efrt::Log;

namespace efconfig {
namespace {

// OS-auto keys (ini value -1): resolved here, logged right after the version line (the log is not open yet).
std::string g_autoNote;
std::string g_migrateNote;  // #155425 "ini migrate: KEY 0->N" lines (patch_defaults.h)

// ---- one-time migrations of settings files from older versions ---------------------------------------------------
// Everything about them is in this block; without it delete the two migrations:: calls in Load() and g_migrateNote too.
namespace migrations {

std::string g_early;  // the notes of BeforeSpinKeys: they come after those of the CPU fixes

void BeforeSpinKeys(const wchar_t* f) {
    // #169145: R1 / L1OnWine / FGOnWine shipped 0 and now ship -1 (auto); flip an upgraded ini's stale 0 once (patch_defaults.h)
    g_early = patchdef::MigrateSpinCutDefaults(f);
    // Rewrite v2 one-time red-flag cleanup: turns off risky/experimental switches left ON in old INIs (RedFlagCleanV = 1).
    g_early += patchdef::MigrateRedFlagOff(f);
}

void WaitDefaults(const wchar_t* f) {
    const auto I = [f](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
    // Walk-fix defaults (v1.8.19, Ally PASS #105500): KidstsCap defaults to 1 (a no-op on a full-affinity PC). Shipped
    // inis up to v1.8.18 wrote 0; flip an explicit 0 to 1 once and stamp WalkFixDefaultV = 1; with the marker present the key
    // is never touched again (a later manual 0 sticks).
    if (I(L"Patches", L"WalkFixDefaultV", 0) < 1) {
        if (I(L"Patches", L"KidstsCap", 1) == 0) WritePrivateProfileStringW(L"Patches", L"KidstsCap", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"WalkFixDefaultV", L"1", f);
    }
    // MW default on (#185131 4C/4T Main PC +82% fps, flat on 4C/8T/6C/12T; regression #185146). Inis up to v1.8.97 shipped
    // MW = 0 (opt-in experiment); flip that exact 0 once and stamp MWDefaultV = 1; with the marker present a later manual 0 sticks.
    if (I(L"Patches", L"MWDefaultV", 0) < 1) {
        if (I(L"Patches", L"MW", 1) == 0) WritePrivateProfileStringW(L"Patches", L"MW", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"MWDefaultV", L"1", f);
    }
    // AW default on (#185253 4C/4T Main PC +69% fps, 6C/12T +11%; regression GO #185330/#185444). Older inis can
    // hold AW = 0 (pre-v1.8.98 test builds); flip that exact 0 once and stamp AWDefaultV = 1; with the marker present a later manual 0 sticks.
    if (I(L"Patches", L"AWDefaultV", 0) < 1) {
        if (I(L"Patches", L"AW", 1) == 0) WritePrivateProfileStringW(L"Patches", L"AW", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"AWDefaultV", L"1", f);
    }
    // Few-core waits default (#185491/#185936, v1.8.98 few-cores variant): AX, PD and LW = 2 ship on, gated by FewCoresOnly = 1 so
    // they apply only when the game may use at most FewCores_MaxCpus (4) CPUs (4C/4T +13% fps, stalls 55 s -> 12 s; 6+ cores
    // keep stock AX/PD and LW = 1). Inis up to v1.8.98-final held LW = 1 and no AX/PD/FewCoresOnly (test builds: 0); flip those
    // exact values once and stamp WaitsDefaultV = 1; with the marker present a later manual value sticks.
    if (I(L"Patches", L"WaitsDefaultV", 0) < 1) {
        if (I(L"Patches", L"LW", 2) == 1) WritePrivateProfileStringW(L"Patches", L"LW", L"2", f);
        if (I(L"Patches", L"AX", 1) == 0) WritePrivateProfileStringW(L"Patches", L"AX", L"1", f);
        if (I(L"Patches", L"PD", 1) == 0) WritePrivateProfileStringW(L"Patches", L"PD", L"1", f);
        if (I(L"Patches", L"FewCoresOnly", 1) == 0) WritePrivateProfileStringW(L"Patches", L"FewCoresOnly", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"WaitsDefaultV", L"1", f);
    }
}

void VrsDefaults(const wchar_t* f) {
    const auto I = [f](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
    // Handheld World shading default (#150571, human #150565 approved the look on the Ally itself; Ally ABBA #148868 stand
    // 38.7 -> 40.7 fps +5.0 %, move 31.4 -> 32.5 +3.4 %; VRS v3 measured only +1.4 % there, #150481): on a UMA / integrated
    // GPU (APU handhelds) turn World shading on (VrsCeiling 1 + VrsWideExclude 6, the menu's World shading toggle). Same
    // keys, no new setting. Only the shipped VRS-off values (0 / 0) are flipped, once; the marker VrsHandheldDefaultV = 1
    // makes a later manual Off stick. Discrete GPUs: marker only, nothing changes. Unknown GPU class: retried next boot.
    if (I(L"Perf", L"VrsHandheldDefaultV", 0) < 1) {
        const int uma = gpuopt::DefaultAdapterUma(&Log);
        if (uma >= 0) {
            const bool flip = uma == 1 && I(L"Perf", L"VrsCeiling", 0) == 0 && I(L"Perf", L"VrsWideExclude", 0) == 0;
            if (flip) {
                WritePrivateProfileStringW(L"Perf", L"VrsWideExclude", L"70", f);  // #151155 guard + characters sharp
                WritePrivateProfileStringW(L"Perf", L"VrsCeiling", L"1", f);
            }
            WritePrivateProfileStringW(L"Perf", L"VrsHandheldDefaultV", L"1", f);
            Log("VRS handheld default (#150571): default GPU %s -> %s", uma ? "UMA/integrated" : "discrete",
                flip ? "World shading ON (VrsCeiling 1, VrsWideExclude 70)" : "ini unchanged");
        } else {
            Log("VRS handheld default (#150571): GPU class unknown - ini unchanged, retry next boot");
        }
    }
    if (I(L"Perf", L"VrsGuardFixV", 0) < 1) {
        const int ceil = I(L"Perf", L"VrsCeiling", 0);
        const int wide = I(L"Perf", L"VrsWideExclude", 0);
        const bool flip = (ceil == 1 || ceil == 2) && (wide == 0 || wide == 6);
        if (flip) WritePrivateProfileStringW(L"Perf", L"VrsWideExclude", L"70", f);
        WritePrivateProfileStringW(L"Perf", L"VrsGuardFixV", L"1", f);
        Log("VRS guard fix (#151155): %s (was %d)", flip ? "VrsWideExclude -> 70 (lights, effects, HUD and characters full rate)" : "ini unchanged", wide);
    }
    // VRS level 2 default (#190505, human #190501): World shading strength 2 (Selective high) on for discrete GPUs, fresh
    // installs and upgrades alike. Runs after the handheld default above so integrated GPUs keep their tested strength 4;
    // rule in vrsmenu::DefaultStrengthFlip. Only VRS-off inis (0 / 0, no Handheld preset) are flipped, once; the marker
    // VrsL2DefaultV = 1 makes a later manual Off stick. Unknown GPU class: retried next boot (same as the handheld default).
    if (I(L"Perf", L"VrsL2DefaultV", 0) < 1 && I(L"Perf", L"VrsHandheldDefaultV", 0) >= 1) {
        const int uma = gpuopt::DefaultAdapterUma(&Log);
        if (uma >= 0) {
            const bool flip = vrsmenu::DefaultStrengthFlip(I(L"Perf", L"VrsCeiling", 0), I(L"Perf", L"VrsWideExclude", 0),
                                                           extraperf::PresetWantsWorldShading(I(L"ExtraPerf", L"Preset", 0)), uma);
            if (flip) vrsmenu::SaveValues(vrsmenu::StrengthValues(vrsmenu::kDefaultStrength),
                                          [&](const wchar_t* sec, const wchar_t* key, const wchar_t* val) { WritePrivateProfileStringW(sec, key, val, f); });
            WritePrivateProfileStringW(L"Perf", L"VrsL2DefaultV", L"1", f);
            Log("VRS level 2 default (#190505): default GPU %s -> %s", uma ? "UMA/integrated" : "discrete",
                flip ? "World shading strength 2 ON (VrsCeiling 3, Selective high)" : "ini unchanged");
        } else {
            Log("VRS level 2 default (#190505): GPU class unknown - ini unchanged, retry next boot");
        }
    }
}

void ShippedOnFixes(const wchar_t* f) {
    const auto I = [f](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
    // Held attack fix default (human #143300): inis since v1.8.24 shipped [General] HoldKeyGap = 0 (opt-in). Mode 3 is live-proven
    // (Main PC keyboard late MA 7/16 -> 0/16, pad 9/16 -> 1/32, notes/hold-re-120730.md). Flip an explicit 0 once and stamp
    // HoldKeyGapDefaultV = 1 (same pattern as WalkFixDefaultV); with the marker present a later manual 0 sticks.
    // Runs here, before holdkeygap reads the key at install.
    if (I(L"Patches", L"HoldKeyGapDefaultV", 0) < 1) {
        if (GetPrivateProfileIntW(L"General", L"HoldKeyGap", 3, f) == 0) WritePrivateProfileStringW(L"General", L"HoldKeyGap", L"3", f);
        WritePrivateProfileStringW(L"Patches", L"HoldKeyGapDefaultV", L"1", f);
    }
    // Shipped-on CPU fixes (#155425, cause #155410): inis from older versions carry explicit AABB/J1/LK/BPO/DQ/MA = 0. Flip those 0s
    // to the shipped value once and stamp CpuFixDefaultV = 1 (same pattern as DSDefaultV); with the marker present a later manual 0
    // sticks. Runs before any of the six keys is read (here and drawprep DQ). Logged after the version line.
    g_migrateNote = patchdef::MigrateCpuFixDefaults(f) + g_early;
    // v2.0.16: PL ships 1; an upgraded ini's explicit PL = 0 flips once (PLDefaultV stamp; not on Proton). Before pj::Start.
    g_migrateNote += patchdef::MigratePLDefault(f, platform::IsWine());
}

void PerfDefaults(const wchar_t* f) {
    const auto I = [f](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
    // 1.8.72 (#172164): AS, C419 and FgUiWait shipped 0 and now ship 1 (PC2 AS +2.4% #172002, C419 #172019, Ally FG
    // FgUiWait #172075). An ini already stamped CpuFixDefaultV = 1 never re-runs that list, so an upgraded install keeps the
    // stale shipped 0. Flip those explicit 0s once and stamp PerfDefaultV = 1, so a later manual 0 sticks.
    if (I(L"Patches", L"PerfDefaultV", 0) < 1) {
        if (GetPrivateProfileIntW(L"Patches", L"AS", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"AS", L"1", f);
        if (GetPrivateProfileIntW(L"Patches", L"C419", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"C419", L"1", f);
        if (GetPrivateProfileIntW(L"Patches", L"FgUiWait", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"FgUiWait", L"1", f);
    }
    // 1.8.72 (#172601): FgQueue shipped 0 and now ships 1 (human #172592; Ally FG input lag 109 -> 68 ms #165789). Its own step 2,
    // so an ini already stamped PerfDefaultV = 1 by an earlier 1.8.72 candidate still gets it once; a later manual 0 sticks.
    if (I(L"Patches", L"PerfDefaultV", 0) < 2) {
        if (GetPrivateProfileIntW(L"Patches", L"FgQueue", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"FgQueue", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"PerfDefaultV", L"2", f);
    }
    // human #188739: TG switched off once for everyone (GH #256); TGDefaultV stamp keeps a later manual 1. Runs before TG is read.
    g_migrateNote += patchdef::MigrateTGOff(f);
    // GH #258: RD and PrioFix shipped 0 and now ship -1 (auto: on on <= 4 physical cores, off above).
    // GH #269: PoolConsolidate caused 100%-CPU TrySync/slot-3 freezes on 4-core CPUs, so FewCoreOptDefaultV = 2
    // disables it by default (0) and flips legacy -1 -> 0 once; an explicit manual 1 still sticks.
    if (I(L"Patches", L"FewCoreOptDefaultV", 0) < 1) {
        if (GetPrivateProfileIntW(L"Patches", L"RD", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"RD", L"-1", f);
        if (GetPrivateProfileIntW(L"Patches", L"PrioFix", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"PrioFix", L"-1", f);
        WritePrivateProfileStringW(L"Patches", L"FewCoreOptDefaultV", L"1", f);
    }
    if (I(L"Patches", L"FewCoreOptDefaultV", 0) < 2) {
        if (GetPrivateProfileIntW(L"Patches", L"PoolConsolidate", -99999, f) < 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"PoolConsolidate", L"0", f);
        WritePrivateProfileStringW(L"Patches", L"FewCoreOptDefaultV", L"2", f);
    }
    // #180459: [GpuOpt] Barriers shipped 2 (1.8.2-1.8.90: hooks installed with batching off) and now ships 0 (no idle
    // command-list hooks on the replay thread; Main PC profile 1.8% of it -> 0, the menu row still installs them live).
    // Step 4: an upgraded ini's explicit shipped 2 flips once; a later manual 1 or 2 sticks. Runs before gpuopt::Start.
    if (I(L"Patches", L"PerfDefaultV", 0) < 4) {
        if (GetPrivateProfileIntW(L"GpuOpt", L"Barriers", -99999, f) == 2)
            g_migrateNote += patchdef::MigrateWrite(L"GpuOpt", L"Barriers", L"0", f);
        WritePrivateProfileStringW(L"Patches", L"PerfDefaultV", L"4", f);
    }
    // X1 shipped 0 (a controller plugged in later could be missed) and now ships 1 (pad_search.h finds it). Step 5: an explicit shipped 0
    // flips once; a later manual 0 sticks.
    if (I(L"Patches", L"PerfDefaultV", 0) < 5) {
        if (GetPrivateProfileIntW(L"Patches", L"X1", -99999, f) == 0)
            g_migrateNote += patchdef::MigrateWrite(L"Patches", L"X1", L"1", f);
        WritePrivateProfileStringW(L"Patches", L"PerfDefaultV", L"5", f);
    }
}

void BeforeOtherKeys(const wchar_t* f) {
    WaitDefaults(f);
    VrsDefaults(f);
    ShippedOnFixes(f);
    PerfDefaults(f);
}

}  // namespace migrations
// ---- end of the migrations ----------------------------------------------------------------------------------------

template <class Read> void CapWorkersToCpus(Config& c, const Read& I) {
    // KidstsCap (#102935, default 1 since v1.8.19): size the job pools for the CPUs the game may actually use. 1 = the process affinity
    // mask at boot, N >= 2 = treat the machine as N CPUs (rigs that set affinity after launch). Only when WorkerCap = 0
    // and the count is below the logical CPU count; becomes WorkerCap = max(6, count) because the engine's own pool base
    // is clamp(logical, 6, 32) (a real 4-core CPU gets base 6). notes/walk-hitch-102842.md.
    {
        const int kc = I(L"Patches", L"KidstsCap", 1);
        if (kc > 0 && c.workerCap == 0) {
            DWORD_PTR pm = 0, sm = 0;
            int n = kc;
            if (kc == 1) {
                n = 0;  // affinity unreadable -> skip (no WorkerCap), logged via kidstsCapCpus = -1
                if (GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm))
                    for (DWORD_PTR m = pm; m; m &= m - 1) ++n;
                else
                    n = -1;
            }
            const int logical = (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
            if (n >= 1 && n < logical) c.workerCap = std::clamp(n, 6, 31) < logical ? std::clamp(n, 6, 31) : 0;
            c.kidstsCapCpus = n;
        }
    }
}

}  // namespace

Config Load() {
    Config c;
    std::wstring ini = efrt::SelfPathWithExt(L".ini");
    const wchar_t* f = ini.c_str();
    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };
    // -1 = auto by OS (one ini for Windows and Proton): wineV under Wine/Proton, winV on native Windows
    const bool wineHost = platform::IsWine();
    auto A = [&](const wchar_t* sec, const wchar_t* key, int def, int wineV, int winV, const char* why) {
        const int raw = I(sec, key, def);
        if (raw >= 0) return raw;
        const int v = wineHost ? wineV : winV;
        char b[400];
        snprintf(b, sizeof(b), "  auto %ls = %d (%s: %s)\n", key, v, wineHost ? "Proton/Wine" : "native Windows", why);
        g_autoNote += b;
        return v;
    };
    ef::LoadCtx lc;
    lc.iniPath = f;
    lc.wine = wineHost;
    lc.controllerFeatures = ControllerFeaturesOn();
    lc.num = I;
    lc.log = &Log;
    lc.autoNum = A;
    // a fix in its own file reads its keys at the place its keys have always been read (the reads can write log lines)
    c.enabled = I(L"General", L"Enabled", c.enabled);
    c.log = I(L"General", L"Log", c.log);
    c.decryptWaitSec = std::clamp(I(L"General", L"DecryptWaitSeconds", c.decryptWaitSec), 1, 600);
    effeatures::Load(lc, {&wcmem::kW1, &wcmem::kW2, &vrr::kVRR});
    migrations::BeforeSpinKeys(f);
    effeatures::Load(lc, {&framewaits::kR1, &framewaits::kL1, &framewaits::kF1, &fgopts::kFGC});
    c.p12 = I(L"Patches", L"P12", c.p12);
    effeatures::Load(lc, {&jobwakes::kWK});
    c.workerCap = I(L"Patches", L"WorkerCap", c.workerCap);
    migrations::BeforeOtherKeys(f);
    CapWorkersToCpus(c, I);
    c.as0 = I(L"Patches", L"AS0", c.as0);
    effeatures::Load(lc, {&framewaits::kW3});
    effeatures::Load(lc, {&cpucaves::kB, &cpucaves::kPP, &cpucaves::kFPC, &cpucaves::kAABB, &cpucaves::kM1, &cpucaves::kM2, &cpucaves::kM2S, &fgopts::kFGQ, &fgopts::kFGA, &fgopts::kFGU});
    effeatures::Load(lc, {&cpucaves::kJ1, &cpucaves::kX1, &cpucaves::kPGR, &cpucaves::kVST, &cpucaves::kMPT, &stagewait::kSJW, &clothsolve::kCLS, &cpucaves::kE1, &presentwaits::kDPW});
    effeatures::Load(lc, {&kidswaits::kRD, &kidswaits::kMW, &kidswaits::kAW, &kidswaits::kAX, &kidswaits::kPD, &haptics::kHV});
    c.fc = std::clamp(I(L"Patches", L"FewCoresOnly", 1), 0, 2);  // #185936; default 1 (gated waits only on few cores)
    c.fcMaxCpus = std::clamp(I(L"Tuning", L"FewCores_MaxCpus", 4), 1, 64);
    effeatures::Load(lc, {&kidswaits::kFWP});
    effeatures::Load(lc, {&presentwaits::kW6, &cpucaves::kS1});
    effeatures::Load(lc, {&latency::kIK, &latency::kTS});
    effeatures::Load(lc, {&jobwakes::kWS, &jobwakes::kED});
    effeatures::Load(lc, {&presentwaits::kGF, &presentwaits::kWL});
    effeatures::Load(lc, {&resetlog::kRS});
    c.skipOds = I(L"Debug", L"SkipDebugString", c.skipOds);
    effeatures::Load(lc, {&jobwakes::kWG, &vrr::kTG});
    effeatures::Load(lc, {&framewaits::kDS});
    effeatures::Load(lc, {&objopt::kLK, &objopt::kMA, &objopt::kBPO, &cpucaves::kCP, &cpucaves::kSPF, &cpucaves::kMQ, &cpucaves::kPT1, &cpucaves::kDL});
    effeatures::Load(lc, {&jobwakes::kRWb, &cpucaves::kESM1, &cpucaves::kMPCS, &cpucaves::kGL1});
    effeatures::Load(lc, {&sprtiming::kSPR});
    c.iats = I(L"Perf", L"IATS", c.iats);
    effeatures::Load(lc, {&loaderwaits::kLC, &loaderwaits::kLW, &loaderwaits::kMLM, &loaderwaits::kTSQ, &loaderwaits::kTSM, &loaderwaits::kUTM});
    effeatures::Load(lc, {&jobwakes::kWGTuning});
    effeatures::Load(lc, {&jobwakes::kWF, &jobwakes::kJ2, &jobwakes::kNS, &jobwakes::kPFG, &objopt::kSFA, &objopt::kSFB, &objopt::kLRL, &objopt::kOPF, &objopt::kOBJN, &replaycuts::kGCV});
    effeatures::Load(lc, {&jobwakes::kNSTuning});
    c.loadOnly = I(L"Patches", L"LoadOnlyCpuFixes", c.loadOnly);
    c.rwbUser = jobwakes::set.rwb;
    presentwaits::ApplyLoadOnly(c.loadOnly != 0);
    if (c.loadOnly) jobwakes::set.rwb = 0;  // RWb goes to loadonly's cave
    return c;
}

void LogNotes() {
    Log("OS: %s; ini keys set to -1 (auto) resolve by OS%s", platform::IsWine() ? "Proton/Wine" : "native Windows", g_autoNote.empty() ? " - none are -1 in this ini" : ":");
    for (size_t p = 0, q; p < g_autoNote.size(); p = q + 1) { q = g_autoNote.find('\n', p); if (q == std::string::npos) q = g_autoNote.size(); Log("%s", g_autoNote.substr(p, q - p).c_str()); }
    for (size_t p = 0, q; p < g_migrateNote.size(); p = q + 1) { q = g_migrateNote.find('\n', p); if (q == std::string::npos) q = g_migrateNote.size(); Log("%s", g_migrateNote.substr(p, q - p).c_str()); }
}

}  // namespace efconfig
