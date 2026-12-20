// fp_ini_calc.h - Frame Pacing's own settings file (2.0.28, audit crossmod #1/#3; user rules 2, 13): the keys that moved out of
// Nioh3EngineFix.ini into Nioh3FramePacing.ini, and the one-time default flips EngineFix used to apply to them. Pure (no
// Windows calls): tests/fp_ini_test.cpp. framepacing.cpp does the file work with common/own_ini_calc.h's per-key plan.
#pragma once
#include <cstring>

namespace fpini {

struct Key {
    const char* section;
    const char* key;
    int shared;  // 1 = EngineFix still reads it too: copied, never removed from EngineFix's ini
};

// Every key a Frame Pacing source reads (tests/fp_ini_test.cpp checks the list against the sources).
inline constexpr Key kKeys[] = {
    {"Debug", "PresentModeLog", 0},
    {"General", "AiApproachReal", 0},
    {"General", "AiClock120", 0},
    {"General", "AiStepReal", 0},
    {"General", "AiStepTime", 0},
    {"General", "AiTimer120", 0},
    {"General", "FullRate120", 0},
    {"General", "GroupTimer120", 0},
    {"GpuOpt", "FrameOverlap", 0},
    {"Latency", "VrrPresent", 0},
    {"Patches", "FileLoadPoll", 0},
    {"Patches", "FileLoadPrio", 0},
    {"Patches", "FpwDefaultV", 0},
    {"Patches", "PollFix", 0},
    {"Patches", "RTP", 0},
    {"Patches", "TR", 0},
    {"Profiler", "NodeTimer", 0},
    {"Profiler", "ReportSec", 1},      // EngineFix's profilers (sp, jt, bkstats, padlat, fnprobe) read it too
    {"Profiler", "StartDelaySec", 1},  // EngineFix's sampling profiler (sp) reads it too
    {"Profiler", "ThreadState", 0},
    {"Profiler", "ThreadStateDelaySec", 0},
    {"Profiler", "ThreadStateSec", 0},
    {"Profiler", "ThreadStateTop", 0},
    {"Profiler", "ThreadStateUs", 0},
    {"Report", "AiLog", 0},
    {"Tuning", "FO_PPWait", 0},
    {"Tuning", "FO_Pct", 0},
    {"Tuning", "FO_ReplayDelayUs", 0},
    {"Tuning", "FileLoadPoll_MaxCpus", 0},
    {"Tuning", "FileLoadPoll_SleepUs", 0},
    {"Tuning", "FileLoadPoll_SpinUs", 0},
    {"Tuning", "FileLoadPoll_YieldUs", 0},
    {"Tuning", "FileLoadPrio_MaxCpus", 0},
    {"Tuning", "FileLoadPrio_Stream", 0},
    {"Tuning", "RTP_Level", 0},
};
inline constexpr int kKeyN = (int)(sizeof(kKeys) / sizeof(kKeys[0]));

// EngineFix's one-time default stamps ([Patches] in Nioh3EngineFix.ini) at the moment of the move: 1 = that flip already ran.
struct Stamps {
    int walkFix;    // WalkFixDefaultV: FileLoadPrio 0 -> 1 (v1.8.19)
    int loadFix;    // LoadFixDefaultV: PollFix 0 -> 1 (v1.8.22)
    int streamFix;  // StreamFixDefaultV: FileLoadPoll_MaxCpus 6 -> 8, FileLoadPrio_Stream 0 -> 1 (#150427)
};

// The value a moved key gets in the own ini: EngineFix's old value, with the flip EngineFix would still have applied once
// (its stamp not set yet) - the stamps stay with EngineFix, so this is the only time they can apply. Other keys: unchanged.
inline int FlipOnMove(const char* key, int v, const Stamps& s) {
    if (!key) return v;
    if (!s.walkFix && !strcmp(key, "FileLoadPrio") && v == 0) return 1;
    if (!s.loadFix && !strcmp(key, "PollFix") && v == 0) return 1;
    if (!s.streamFix && !strcmp(key, "FileLoadPoll_MaxCpus") && v == 6) return 8;
    if (!s.streamFix && !strcmp(key, "FileLoadPrio_Stream") && v == 0) return 1;
    return v;
}

// A key that holds a plain integer in the ini (all of them today): FlipOnMove applies. text = the old ini text.
inline bool IsInt(const char* text, int* out) {
    if (!text || !*text) return false;
    const char* p = text;
    int sign = 1, v = 0, digits = 0;
    if (*p == '-') {
        sign = -1;
        ++p;
    }
    for (; *p >= '0' && *p <= '9'; ++p, ++digits) v = v * 10 + (*p - '0');
    while (*p == ' ' || *p == '\t') ++p;
    if (!digits || *p) return false;
    if (out) *out = sign * v;
    return true;
}

}  // namespace fpini
