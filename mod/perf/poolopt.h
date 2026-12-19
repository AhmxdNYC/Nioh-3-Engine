// poolopt.h - Batch 3 thread-pool & CPU-topology optimizations (all default 0, strictly independent):
//   [Patches] MeshletCap        = 0  (0 = stock N-2; N >= 1 = cap TS_MESHLET_REQ slot 0x42 at min(stock, N))
//   [Patches] PoolConsolidate   = 0  (consolidate 8 prio=5 frame-sync pools -> 1, 3 background pools -> 1)
//   [Patches] HybridPin         = 0  (activate engine P-core/E-core CpuSets + HighQoS/EcoQoS on hybrid CPUs)
//   [Patches] PrioFix           = 0  (de-inflate HIGHEST (+2) worker pools -> NORMAL (0), KIDSTaskScheduler -> ABOVE_NORMAL (+1),
//                                     KTGLGraph.Cache.UpdateTileMapping/Release -> BELOW_NORMAL (-1))
//   [Tuning]  PoolConsolidate_Workers   = 0  (0 = auto min(max(4, physical_or_P_cores), 8))
//   [Tuning]  PoolConsolidate_BgWorkers = 3
//   [Tuning]  HybridPin_SingleCCD       = 0  (on non-hybrid dual-CCD CPUs with HybridPin=1, pin frame-critical pools to CCD0)
//
// Boot timing: installed from dllmain's decrypt-wait loop (like P12/WC/AS/RF/PTS) the instant .text decrypts,
// BEFORE SizeWorkerPools (0x1FE2FD4), CreateResourceLoadPool (0x2703048), and MainLoopFrameCaller (0x27049CC) run.
#pragma once
#include <cstdint>

namespace poolopt {

using LogFn = void (*)(const char* fmt, ...);

// Reads INI keys and initializes boot-hook state. Returns true if at least one feature is enabled (any build: hook targets by pattern)
// and BootTry() should be polled during the decrypt-wait loop.
bool BootInit(uintptr_t base, const wchar_t* iniPath, bool knownBuild, LogFn log);

// Attempts to install pending hooks once their v2.02 prologues are decrypted. Returns true while still pending.
bool BootTry();

// Called after the decrypt-wait loop if BootTry() is still pending; logs skipped features.
void BootGiveUp();

}  // namespace poolopt
