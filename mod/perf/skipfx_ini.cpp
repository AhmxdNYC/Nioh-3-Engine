// skipfx_ini.cpp - the stateless [Debug] SkipFx / [ExtraPerf] XHALF ini readers of skipfx (#159687).
// Split out of skipfx.cpp so pso_client (psocfg.h, IniWants) and offline harnesses link only these readers, not the SkipFx
// runtime and its osd frame counter. No state, no hooks: GetPrivateProfileIntW only.
#include <windows.h>

#include <string>

#include "skipfx.h"

namespace skipfx {

int HalfLevel(const wchar_t* ini) {
    // #80829: XHALF reused the GI / reflection result on half the frames and made the light flicker on every device
    // (Ally bisect #80801, main PC #80790). No preset turns it on any more, and an XHALF left in the ini by an older
    // Extreme / Risky menu save is ignored: it runs only with XHALF_Force = 1 (benchmark opt-in).
    if (GetPrivateProfileIntW(L"ExtraPerf", L"XHALF_Force", 0, ini) != 1) return 0;
    // #165770: [ExtraPerf] Enabled = 0 (the section's master switch, extraperf.cpp) turns a forced XHALF off too.
    if (GetPrivateProfileIntW(L"ExtraPerf", L"Enabled", 1, ini) != 1) return 0;
    int v = (int)GetPrivateProfileIntW(L"ExtraPerf", L"XHALF", 0, ini);
    return v < 0 ? 0 : v > 2 ? 2 : v;
}

int HalfMask(const wchar_t* ini, int level) {
    // #67915: clouds (4) and fog scatter (8) are never half-run any more. They are the sky / atmosphere light: reusing an old
    // or ping-pong-swapped result drew the sky brown and strobed (pc 13587 luma 118 / 44). Only the GI + reflection gathers
    // (bits 1 / 2, stale-but-valid) stay half-rate, at every level and for any XHALF_Mask in the ini.
    const int m = (int)GetPrivateProfileIntW(L"ExtraPerf", L"XHALF_Mask", -1, ini);
    if (m >= 0) return m & 3;
    return level >= 1 ? 3 : 0;
}

bool IniWants(const wchar_t* ini) {
    if (!ini) return false;
    const int lv = HalfLevel(ini);
    return GetPrivateProfileIntW(L"Debug", L"SkipFx", 0, ini) == 1 || (lv > 0 && HalfMask(ini, lv) != 0);
}

void HalfRate(const wchar_t* ini, int* period, int* run) {
    int pd = (int)GetPrivateProfileIntW(L"ExtraPerf", L"XHALF_Period", 4, ini);
    if (pd < 2) pd = 2;
    if (pd > 8) pd = 8;
    int r = (int)GetPrivateProfileIntW(L"ExtraPerf", L"XHALF_Run", -1, ini);
    if (r < 0) r = pd / 2;   // default: half the period, consecutive (2 of 4) - both frame parities get written each cycle
    if (r < 1) r = 1;
    if (r >= pd) r = pd - 1;
    *period = pd;
    *run = r;
}

}  // namespace skipfx
