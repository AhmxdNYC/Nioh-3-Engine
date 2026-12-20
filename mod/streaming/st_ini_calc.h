// st_ini_calc.h - Nioh3Streaming.ini, the pure part (audit #1: Streaming owns its settings). Test: tests/st_ini_test.cpp.
//
// Streaming's keys lived in Nioh3EngineFix.ini (EngineFix drew the rows and passed its ini path into every Start). They move
// once into Nioh3Streaming.ini beside the DLL ([Migrated] FromEngineFix = 1; common/own_ini_calc.h rules: the own value wins,
// never twice), and the DLL reads its own file from then on. No default ini is shipped: a missing key is the shipped value.
#pragma once
#include <cstdio>
#include <cstring>

namespace stini {

struct Key {
    const char* section;
    const char* key;
};
// Every key the Streaming modules read (mod/loading: ioctx Ini, bootio, ptstart, loadmem, zinflate, readfix, prefetch,
// loadstats, readprobe) plus [Patches] LoadOnlyCpuFixes (loadonly's switch, EngineFix asks the DLL for it).
inline constexpr Key kKeys[] = {
    {"Patches", "LoadOnlyCpuFixes"}, {"Patches", "EP"}, {"Patches", "SR"}, {"Patches", "RC"}, {"Patches", "Inflate"},
    {"Patches", "RCMB"}, {"Patches", "RCKB"}, {"Patches", "RCMaxReadKB"}, {"Patches", "AQ"}, {"Patches", "AQThreads"},
    {"Patches", "TSY"}, {"Patches", "SH"}, {"Patches", "PTS"}, {"Patches", "PF"}, {"Patches", "PFThreads"},
    {"Patches", "PFLeadMB"}, {"Patches", "PFTraces"}, {"Patches", "PFMatchPct"},
    {"Profiler", "LoadStats"}, {"Profiler", "LoadGates"}, {"Profiler", "ReadProbe"},
    {"Memory", "LM"}, {"Memory", "LM_Force"}, {"Memory", "LM_PeriodMs"}, {"Memory", "LM_MinKB"}, {"Memory", "LM_BudgetUs"},
    {"Memory", "LM_SliceMB"},
};
inline constexpr int kKeyN = (int)(sizeof kKeys / sizeof kKeys[0]);

// Where EngineFix's ini can be, most likely first: Mods\Performance\EngineFix\ (the pack layout; this DLL is in
// Mods\Performance\Streaming\), this DLL's own folder, the game folder (layout 1: the root .asi's ini). ownDir / exeDir end in '\'.
inline int OldIniCandidates(const char* ownDir, const char* exeDir, char out[3][260]) {
    int n = 0;
    if (ownDir && ownDir[0]) {
        std::snprintf(out[n++], 260, "%s..\\EngineFix\\Nioh3EngineFix.ini", ownDir);
        std::snprintf(out[n++], 260, "%sNioh3EngineFix.ini", ownDir);
    }
    if (exeDir && exeDir[0]) std::snprintf(out[n++], 260, "%sNioh3EngineFix.ini", exeDir);
    return n;
}

// The value to carry over. EngineFix's one-time loading-fix default (v1.8.22, LoadFixDefaultV): an ini that never ran it and
// still says RC = 0 means "the old shipped 0", which EngineFix would have flipped to 2 on its next start. Do the same here,
// once, so the move never keeps the old opt-out.
inline const char* CarryValue(const char* section, const char* key, const char* oldValue, int oldLoadFixDefaultV) {
    if (oldLoadFixDefaultV < 1 && !std::strcmp(section, "Patches") && !std::strcmp(key, "RC") && oldValue && !std::strcmp(oldValue, "0"))
        return "2";
    return oldValue;
}

}  // namespace stini
