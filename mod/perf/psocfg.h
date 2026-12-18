// psocfg.h - which ini options hook PSO creation (rewrite M5 F7). psoswap (PSO -> shader-set tracking) and psojournal (PL =
// pipeline library refusal) both decide from these keys; they used to read them each on their own, with lists that
// disagree (decision log B1). Read() reads every key once; each module keeps its own rule below, unchanged.
#pragma once
#include <windows.h>

#include "../Nioh3EngineFix/src/patch_defaults.h"
#include "extraperf.h"
#include "skipfx.h"

namespace psocfg {

struct Cfg {
    int gpuProf = 0;          // [Profiler] GPUProf (>= 2 = GP2 per-PSO timing)
    bool frameCap = false;    // [Profiler] FrameCap != 0
    int fgStamp = 0;          // [Profiler] FgStamp (>= 3 = FGS per-list PSO tags, #168566)
    bool skipFx = false;      // skipfx::IniWants: [Debug] SkipFx or [ExtraPerf] XHALF (#66661)
    int vrsCeiling = 0;       // [Perf] VrsCeiling
    bool vrsMotion1x1 = false;  // [Perf] VrsGBufferMotion1x1 != 0
    int vrsWideExclude = 0;   // [Perf] VrsWideExclude
    bool extraPerfOn = true;  // [ExtraPerf] Enabled == 1
    int extraPerfPreset = 0;  // [ExtraPerf] Preset
    bool shaderSwap = false;  // [ShaderSwap] Enabled != 0
    bool giProbe = false;     // [Debug] GIProbe != 0
    bool giMerge = false;     // [Patches] GIMerge != 0 (shipped-default fallback)

    // psoswap: GP2 / SkipFx / FGS3 / FC need the PSO -> shader-set map.
    bool TrackForProfilers() const { return gpuProf >= 2 || skipFx || fgStamp >= 3 || frameCap; }
    // psoswap: VRS selective (mode 3), Handheld preset VRS with wide-exclude, or the 1x1 guards of modes 1-2 need per-PSO metadata.
    bool VrsCapture() const {
        const bool vrsFromPreset = vrsCeiling == 0 && extraPerfOn && extraperf::PresetWantsWorldShading(extraPerfPreset);
        return vrsCeiling == 3 || (vrsFromPreset && (extraperf::kHandheldVrsWide & 0xFF)) ||
               ((vrsCeiling == 1 || vrsCeiling == 2) && (vrsMotion1x1 || (vrsWideExclude & 0xFF)));
    }
    // psojournal: why PL = 1 is refused on Windows (another hook would see different creates), nullptr = not refused.
    // B1: FrameCap, SkipFx, VRS capture and ShaderHot also hook PSO creation but are not on this list (kept as shipped).
    const char* PlConflict() const {
        if (shaderSwap || gpuProf >= 2)
            return "[ShaderSwap] Enabled or [Profiler] GPUProf >= 2 hooks PSO creation (library loads would bypass it)";
        if (giProbe || giMerge) return "GIProbe / GIMerge hook PSO creation";
        return nullptr;
    }
};

inline Cfg Read(const wchar_t* ini) {
    Cfg c;
    c.gpuProf = (int)GetPrivateProfileIntW(L"Profiler", L"GPUProf", 0, ini);
    c.frameCap = GetPrivateProfileIntW(L"Profiler", L"FrameCap", 0, ini) != 0;
    c.fgStamp = (int)GetPrivateProfileIntW(L"Profiler", L"FgStamp", 0, ini);  // #168566
    c.skipFx = skipfx::IniWants(ini);
    c.vrsCeiling = (int)GetPrivateProfileIntW(L"Perf", L"VrsCeiling", 0, ini);
    c.vrsMotion1x1 = GetPrivateProfileIntW(L"Perf", L"VrsGBufferMotion1x1", 0, ini) != 0;
    c.vrsWideExclude = (int)GetPrivateProfileIntW(L"Perf", L"VrsWideExclude", 0, ini);
    c.extraPerfOn = GetPrivateProfileIntW(L"ExtraPerf", L"Enabled", 1, ini) == 1;
    c.extraPerfPreset = (int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, ini);
    c.shaderSwap = GetPrivateProfileIntW(L"ShaderSwap", L"Enabled", 0, ini) != 0;
    c.giProbe = GetPrivateProfileIntW(L"Debug", L"GIProbe", 0, ini) != 0;
    c.giMerge = patchdef::PatchIniInt(L"GIMerge", 0, ini) != 0;
    return c;
}

}  // namespace psocfg
