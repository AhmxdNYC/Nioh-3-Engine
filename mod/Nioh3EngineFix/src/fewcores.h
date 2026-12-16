#pragma once
// #185936 + GH #258: few-cores gate for the #185491 wait fixes and 4-core auto-tuning.
// On a CPU-starved 4-core PC (4C/4T or 4C/8T such as i7-6700 / i3-12100 / Steam Deck), AX + LW2 + PD + RD +
// PoolConsolidate + PrioFix cut thread contention and stalls dramatically; on 6+ physical cores they can cost FPS.
// FewCoresOnly (FC) = 0: keys apply as written. 1: AX, PD and LW = 2 apply only when the process affinity spans at
// most FewCores_MaxCpus physical cores (LW = 2 falls back to LW = 1 above it). 2: as 1, and AW too.
// Checked once at install: the patches are startup-only.
#include <algorithm>
#include <cmath>
#include <cstddef>
#ifdef _WIN32
#include <windows.h>
#include <vector>
#endif

namespace fewcores {

inline int CountBits(unsigned long long m) {
    int n = 0;
    for (; m; m &= m - 1) ++n;
    return n;
}

// Pure testable core counter: counts how many physical-core logical masks intersect the process affinity mask.
inline int CountPhysicalCores(const unsigned long long* coreMasks, size_t count, unsigned long long affinityMask) {
    int n = 0;
    for (size_t i = 0; i < count; ++i) {
        if ((coreMasks[i] & affinityMask) != 0) ++n;
    }
    return n;
}

// Resolves a tri-state key (-1 = auto on <= maxCpus physical cores, 0 = force off, 1 = force on).
inline int ResolveAuto(int raw, int physCores, int maxCpus) {
    if (raw >= 0) return raw != 0 ? 1 : 0;
    return physCores <= maxCpus ? 1 : 0;
}

// Clamps TickGovernor ratio on <= maxCpus physical cores so 4-core rigs don't waste +15-25% double-ticks at 35-55 fps.
inline int EffectiveTgRatioPct(int configuredRatioPct, int physCores, int maxCpus, int fewCoreMaxRatio = 105) {
    if (physCores <= maxCpus && configuredRatioPct > fewCoreMaxRatio) return fewCoreMaxRatio;
    return configuredRatioPct;
}

inline int TgTarget(double rendered, int ratioPct, int headroom, int floorT) {
    const int t = static_cast<int>(std::ceil(rendered * static_cast<double>(ratioPct) / 100.0)) + headroom;
    return (std::max)(t, floorT);
}

#ifdef _WIN32
// Counts physical cores available to the current process (respecting process affinity mask on single-group hosts,
// and never undercounting multi-group >64-CPU hosts). Optionally returns logical CPU count via outLogical.
inline int PhysicalCoresForProcess(int* outLogical = nullptr) {
    DWORD_PTR pm = 0, sm = 0;
    const bool hasAff = GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm) != 0;
    const int affLogical = hasAff ? CountBits(static_cast<unsigned long long>(pm)) : 0;
    const DWORD activeLogical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    const bool multiGroup = GetActiveProcessorGroupCount() > 1;
    const bool fullGroupAff = hasAff && (pm == sm);
    const int logical = (!hasAff || (multiGroup && fullGroupAff))
                            ? (activeLogical ? static_cast<int>(activeLogical) : 64)
                            : (affLogical > 0 ? affLogical : 64);
    if (outLogical) *outLogical = logical;

    DWORD bytes = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes);
    if (bytes > 0) {
        std::vector<unsigned char> buf(bytes);
        if (GetLogicalProcessorInformationEx(
                RelationProcessorCore,
                reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &bytes)) {
            int totalPhys = 0;
            int affPhys = 0;
            size_t off = 0;
            while (off + sizeof(DWORD) * 2 <= bytes) {
                const auto* info =
                    reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + off);
                if (info->Size == 0 || off + info->Size > bytes) break;
                if (info->Relationship == RelationProcessorCore) {
                    ++totalPhys;
                    bool inAff = !hasAff || (multiGroup && fullGroupAff);
                    if (!inAff) {
                        for (WORD g = 0; g < info->Processor.GroupCount; ++g) {
                            if (info->Processor.GroupMask[g].Group == 0 &&
                                (static_cast<unsigned long long>(info->Processor.GroupMask[g].Mask) &
                                 static_cast<unsigned long long>(pm)) != 0) {
                                inAff = true;
                                break;
                            }
                        }
                    }
                    if (inAff) ++affPhys;
                }
                off += info->Size;
            }
            if (affPhys > 0) return affPhys;
            if (totalPhys > 0) return totalPhys;
        }
    }
    // Safe fallback if GLPIEx fails: assume 2-way SMT on full affinity when logical >= 6, else logical
    if (hasAff && !fullGroupAff) return logical;
    return logical >= 6 ? logical / 2 : logical;
}
#endif

struct Keys {
    int aw, ax, pd, lw;
};

struct Result {
    bool gated;   // FC on and cpus > cap: something was turned down
    Keys before;  // the ini values
};

inline Result Apply(int fc, int maxCpus, int cpus, Keys& k) {
    Result r{false, k};
    if (fc <= 0 || cpus <= maxCpus) return r;
    const Keys was = k;
    k.ax = 0;
    k.pd = 0;
    if (k.lw == 2) k.lw = 1;
    if (fc >= 2) k.aw = 0;
    r.gated = was.ax != k.ax || was.pd != k.pd || was.lw != k.lw || was.aw != k.aw;
    return r;
}

}  // namespace fewcores
