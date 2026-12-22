// bootio.h - boot-time IO patches (v2.02 only), split from readfix (M3 I-F5):
//   TSY [Patches] TSY = 0|3..8    TrySync pool threads (boot-time; next launch). Stock = 3.
//   SH  [Patches] SH = 0|1        synchronous archive handles (boot-time; Wine/Proton only - refused on Windows, where
//       a synchronous file object serializes its I/O). FileOpenWin32 314181 `and eax,200h` -> `and eax,0`: no open gets
//       FILE_FLAG_OVERLAPPED. The file object keeps mode bit 0x200, so FileReadAsyncCheck 313128 still allows async
//       submits; their ReadFile (OVERLAPPED + hEvent) then completes synchronously, returns TRUE and signals hEvent - a
//       path the callers already take (31305A / 3130D6 / 740392: TRUE = ok, then FileReqWaitAll). Excludes AQ (readfix.h).
#pragma once
#include <cstdint>

#include "ioctx.h"

namespace bootio {

// Called from streaming.cpp's boot loop (WaitForCode; #330: any build; Grva pattern + value / byte checks).
struct BootCfg {
    int tsy = 0;     // 0 off, else 3..8 TrySync threads
    bool sh = false; // synchronous archive handles (Wine only)
};
// Reads [Patches] TSY / SH (ctx.iniPath). True when either is on.
bool BootWanted(const ioctx::Ctx& ctx, BootCfg& cfg);
// One attempt per call; returns true while something is still pending. TSY writes the TrySync pool weight (data
// 4B723B8, stock 4, count u8 at 4B723B4 = 3) once the table holds its stock values; SH writes the open-flag immediate
// once the code is decrypted. wcCap = EngineFix's [Patches] WorkerCap (Core value ef.boot.worker_cap) when it is on, else 0 (the pool base it implies picks the
// weight). After TSY lands a report thread logs the pool's real thread count once SizeWorkerPools has run. SH is refused
// when !ctx.wine.
// codeReady = the game's code is unpacked. Until then this only waits, unless Streaming's own address table fits the running
// build (stboot::MayLookUp): a pattern looked up in packed code is missed for the whole session.
bool BootTry(const ioctx::Ctx& ctx, BootCfg& cfg, int wcCap, unsigned long logicalCpus, bool codeReady);
// #161490 (M3 behaviour change 2): TSY's table holds its stock values long before WC's code is decrypted, so TSY is
// written for the cap WC is expected to apply. Streaming passes the cap again whenever EngineFix publishes one
// (final = the cap in force: WC applied: WorkerCap, else 0); if it gives another pool base and the pools are not sized yet, the weight is written
// again (logged). No-op when TSY was not written or the pool base is the same.
void WcSettled(const ioctx::Ctx& ctx, int wcCap, bool final = true);
// Logs what is still pending after the decrypt-wait loop and gives up on it.
void BootGiveUp(const ioctx::Ctx& ctx, BootCfg& cfg);

}  // namespace bootio
