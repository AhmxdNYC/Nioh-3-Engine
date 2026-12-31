// row_host.h - What Engine Fix's start hands to its own menu rows (Nioh3EngineFix/src/ef_rows*.cpp): the live switches, counters and start
// values of its fixes. Each fix file fills its part (FillRows); the menu does not know any of this.
#pragma once
#include <cstddef>
#include <cstdint>

namespace efrows {

enum class FixState : uint8_t { Off, On, WineSkipped, Failed };  // of the L1 / F1 patch groups

// experimental CPU-power patches (ini default 0), in menu order
enum ExpId : int { kExpW6, kExpB, kExpPP, kExpFPC, kExpAABB, kExpM1, kExpX1, kExpE1, kExpM2, kExpJ1, kExpS1,
                   kExpIK, kExpTS,  // input latency (1.2.0)
                   kExpWS, kExpED,  // worker wakes (1.3.0)
                   kExpGF,          // GPU-fence waits (1.4.0)
                   kExpWL,          // waitable-handle leak fix (1.5.0)
                   kExpWG, kExpTG, kExpDS,          // wake gate, tick governor, retry-spin sleep (1.6.0)
                   kExpLK, kExpCP, kExpSPF,         // worker jobs: locked loads, collision / stage prefetch (1.6.0)
                   kExpMQ, kExpPT1, kExpDL,         // matrix build SSE, texture pool lock, dead collision lookup (1.7.12)
                   kExpDQ, kExpP1E7,                // main-loop retry quantum, texture-loop prefetch (1.7.32 caves; rows 1.7.39)
                   kExpMA,                          // main-thread locked atomic loads -> plain loads (1.7.39, code bytes)
                   kExpBPO,                         // BoundsFromPartObbs quaternion memo / ready loads / copy (1.7.40, live)
                   kExpW1B, kExpRPA,                // glyph padding clear stores, RenderParamsAssign range copy (1.7.42, live)
                   kExpAS,                          // engine async-compute slots (1.7.44, boot slots + live producer switch)
                   kExpPJH,                         // PSO hand-over from the PJ prewarm (2026-10-09, live switch; psojournal.h)
                   kExpTR,                          // timer resolution held once (1.7.45, IAT hooks + live switch)
                   kExpVSMA, kExpLPVR, kExpSKYR, kExpFOGT, kExpCLDR,  // same-look package (1.7.49, samelook.cpp, live switches)
                   kExpRTP,                         // render threads at a higher scheduling priority (1.7.58, thrsched_rtp.cpp, live)
                   kExpPCM,                         // graphics-PSO lookup memo on the replay thread (1.7.58, psomemo.cpp, live)
                   kNumExp };
struct ExpFix {
    volatile uint32_t* enable = nullptr;  // live switch; nullptr = not installed this session or code-only (next launch)
    int ini = 0;                          // ini value at launch
    bool applied = false;                 // written this session
};

struct RowHost {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;             // copied
    uint8_t* base = nullptr;                      // Nioh3.exe
    bool knownBuild = false;
    bool wine = false;
    bool (*tuning)(const char* key, const char* value, char* reply, size_t n) = nullptr;  // sets a [Tuning] value of the running game
    // live switches (nullptr = the fix is not installed this session)
    volatile uint32_t* vrrEnable = nullptr;       // caves.asm vrr_enable (runtime active; 0 while online-suspended)
    volatile uint32_t* vrrUserEnable = nullptr;   // user's saved VRR preference (never clobbered by VRROnline suspension)
    volatile long* vrrOnlineState = nullptr;      // 1 while VRROnline has suspended VRR for an online session
    volatile uint32_t* hitStopOn = nullptr;       // caves.asm vrr_hsOn (GH #159 HitStopFix; null = P11 not installed)
    volatile long* w3Enable = nullptr;            // g_w3Enable
    volatile long* w3UseSleep = nullptr;          // g_w3UseSleep (Wine sleep mode)
    volatile uint32_t* r1Timeout = nullptr;       // near page r1Timeout (ms, 0 = stock poll)
    uint32_t r1Default = 2;                       // [Tuning] R1_TimeoutMs at launch
    volatile long* l1Enable = nullptr;            // g_l1Enable
    volatile long* fgEnable = nullptr;            // g_fgEnable
    volatile uint32_t* wkEnable = nullptr;        // caves.asm wk_enable
    FixState l1 = FixState::Off, f1 = FixState::Off;
    // counters (stats line)
    volatile long* w3Count = nullptr;
    volatile long* l1Count = nullptr;
    volatile long* fgCount = nullptr;
    volatile uint32_t* wkKept = nullptr;
    volatile uint32_t* wkSkipped = nullptr;
    // boot-time values the game was launched with ("applies next launch" items)
    int workerCap = 0, p12 = 0, l1OnWine = 0, fgOnWine = 0, fwp = 0, fgQueue = 0;
    // experimental patches + their counters (stats line)
    ExpFix exp[kNumExp];
    volatile uint32_t *ppRan = nullptr, *ppSkipped = nullptr, *m1Refresh = nullptr, *x1Skip = nullptr;
    volatile uint64_t *fpcHits = nullptr, *fpcMisses = nullptr, *e1Upd = nullptr, *e1Skip = nullptr;
    volatile long *w6Waits = nullptr, *w6Sleeps = nullptr;
    volatile long long* w6Ticks = nullptr;
    volatile long* tsInDispUs = nullptr;  // TS: input -> display median (us), -1 = no data yet
    const char* (*gpuStatus)(char* buf, size_t n) = nullptr;  // cached gpuopt status line (dllmain refreshes it)
    volatile long *gfWaits = nullptr, *gfFallbacks = nullptr;  // GF counters
    volatile long long* gfTicks = nullptr;
    volatile long long* wgSkipped = nullptr;      // WG skipped wakes
    volatile uint32_t* tgCap = nullptr;           // TG limiter cap (0 = stock)
    volatile long* tgState = nullptr;             // TG state (0 off, 1 governing, 2 refused: L1, 3 VRR not armed, 4 idle)
    volatile long* dsWaits = nullptr;             // DS timer sleeps
    const char* (*gpStatus)(char* buf, size_t n) = nullptr;  // GP profiler: frame ms + top 5 passes (empty = off)
};

}  // namespace efrows
