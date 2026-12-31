// kicklimit.h - KL: how many draws the main thread records before it hands a command-stream segment to the D3D12 replay thread.
// KNOB (KL, [Tuning] KL_Div = 0, live 'Tuning.KL_Div = n'): KtglContext::CmdFlushLimit (GfxDevice+3C70h, the draw count
//   after which the main thread hands a stream segment to SynergisticDispatcherTask, KtglCmdStreamFlush 254110) =
//   max(16, stock / n). 0 = the engine's own value. Pure data: every reader compares 'limit <= count' at use time, the
//   hand-off and the replay are the engine's own code, so the same tokens reach the same command lists in the same order;
//   only the hand-off granularity changes. Re-asserted when the engine rewrites the field (device re-create).
#pragma once
#include <cstddef>
#include <cstdint>

namespace kicklimit {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;
    uintptr_t base = 0;       // Nioh3.exe image base
    unsigned waitMs = 20000;  // before the first check of a KL_Div from the ini: the engine makes its device first
    bool knownBuild = false;  // 3.00.02; another DLC2 build runs when this file's addresses are found by pattern (SitesOk)
};
void Start(const StartInfo& info);  // [Tuning] KL_Div = 0 and no live control: nothing runs
// LiveCtl 'Tuning.KL_Div = n' (dllmain LiveTuning): true = key handled (reply = new value text or the error)
bool SetTuning(const char* key, const char* val, char* reply, size_t n);
void Status(int32_t& stock, int32_t& divisor);  // stock = the engine's own value, -1 = not read; for Diagnostics' BKS line

}  // namespace kicklimit
