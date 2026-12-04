// fullrate120.cpp - FullRate120 ([General] FullRate120). See fullrate120.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../shared/pattern_skip.h"  // #163749: report line when a byte check turns a feature off

#include <cstring>

#include "fullrate120.h"
#include "gamerva.h"

namespace fullrate120 {
namespace {
bool g_installed = false;
}

bool Installed() { return g_installed; }

void Start(const StartInfo& info) {
    if (!info.log || !info.base || !info.iniPath || g_installed) return;
    const int want = (int)GetPrivateProfileIntW(L"General", L"FullRate120", 0, info.iniPath);
    if (want == 0) {
        info.log("FULLRATE120: off ([General] FullRate120 = 0) - the 120 fps cap keeps the game's half-rate mode");
        return;
    }
    if (!info.knownBuild) {
        info.log("FULLRATE120: not installed (v2.02 only)");
        PSkip_UnknownBuild("EngineFix", "FullRate120", "FullRate120");  // #169438
        return;
    }
    if (!Grva(kSetFrameMode)) {
        info.log("FULLRATE120: not installed (SetFrameMode pattern not found)");
        PSkip_Off("EngineFix", "FULLRATE120", "FullRate120");  // #163749
        return;
    }
    uint8_t* fn = reinterpret_cast<uint8_t*>(info.base + Grva(kSetFrameMode));
    const uint32_t rva = Grva(kSetFrameMode);
    uint8_t copy[36];
    memcpy(copy, fn, sizeof copy);
    if (!Apply(copy)) {
        info.log("FULLRATE120: not installed (SetFrameMode +%X bytes differ - another patch or build)", rva);
        PSkip_Off("EngineFix", "FULLRATE120", "FullRate120");  // #163749
        return;
    }
    DWORD old = 0;
    if (!VirtualProtect(fn + kImm120, 1, PAGE_EXECUTE_READWRITE, &old)) {
        info.log("FULLRATE120: not installed (VirtualProtect failed)");
        return;
    }
    fn[kImm120] = 0x00;
    VirtualProtect(fn + kImm120, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 36);
    g_installed = true;
    info.log("FULLRATE120: installed - [General] FullRate120 = %d: the 120 fps cap uses the game's full-rate (60-tier) mode "
             "flags (SetFrameMode +%X), so every character updates every frame and every timer counts 1/fps; frame cap, "
             "tier fps and VRR unchanged; AiTimer120 / GroupTimer120 see no half-rate step", want, rva);
}

}  // namespace fullrate120
