// ef_feature.h - one Engine Fix fix as one table entry. Every fix lives in a feature file (mod/perf/<file>.cpp, ef/<file>.h), which owns
// the fix's settings, install step, 30 s log lines, live values and menu switch. src/ef_features.cpp holds the ordered list.
//   * load:    read the fix's own keys. LoadConfig calls it at a fixed place: some reads write a log line, so the order shows.
//   * install: find, check and write the fix's sites through InstallCtx. Runs in list order: some fixes patch the same code.
//   * tick:    once a second on the stats thread (sec counts from 1; the log lines use sec % 30 == 0).
//   * stats:   the fix's part of the shared "stats/s" line, without separators. Called every 30 s for every fix, installed or
//              not; the fix keeps its own previous counts. dllmain's stats thread is the one place that builds the line.
//   * tuning:  a live [Tuning] value (lever.h rules: true = this fix's key and applied).
//   * rows:    what the menu shows and switches. live = null: code bytes only, the switch counts at the next start.
// A null callback means the fix has none. There is no unload: patches stay until the game exits.
// A fix that needs another one asks it by name (e.g. kidswaits::AwInstalled()), never through shared globals.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace patcher { struct Item; }

// Engine Fix's log, for tick / tuning / stats (install gets the same one in InstallCtx)
extern void (*N3EngineFix_Log)(const char* fmt, ...);

namespace ef {

struct LoadCtx {
    const wchar_t* iniPath = nullptr;  // Nioh3EngineFix.ini
    bool wine = false;                 // Proton / Wine
    bool controllerFeatures = true;    // [General] ControllerFeatures
    void (*log)(const char* fmt, ...) = nullptr;
    std::function<int(const wchar_t* sec, const wchar_t* key, int def)> num;
    std::function<bool(const wchar_t* iniPath)> padLatency;  // [Debug] PadLatency wants the TS probes
    // -1 in the ini = by OS: wineV or winV, with one log line that says why
    std::function<int(const wchar_t* sec, const wchar_t* key, int def, int wineV, int winV, const char* why)> autoNum;
};

// the page within 2 GB of Nioh3.exe: values the patched code reads (InstallCtx::nearPage)
struct NearData {
    volatile uint32_t ticks120;   // P3 x7: mov eax,[ticks120]
    volatile uint32_t ticks60;    // P6:    mov eax,[ticks60]
    volatile uint32_t r1Timeout;  // R1:    mov edx,[r1Timeout]  (0 = stock poll)
    uint32_t pad;
};

struct InstallCtx {
    // One all-or-nothing group: every site found, its deps checked, prep() true, then one write. want = false: nothing happens.
    std::function<bool(const char* group, bool want, const std::function<bool()>& prep)> group;
    std::function<bool(const char* group, const std::function<bool()>& prep)> on;  // want = the group's patches.json condition
    std::function<void(const char* group, bool (*write)())> own;                    // like on, but the group has its own writer
    std::function<patcher::Item*(const char* id)> item;                            // null = no such site
    // hand-picked sites, or a group with its own checks: the caller decides ok (allFound, depsOk)
    std::function<bool(const char* name, std::vector<patcher::Item*> sites, bool ok)> run;
    std::function<std::vector<patcher::Item*>(const char* group)> sites;
    bool (*allFound)(const std::vector<patcher::Item*>& sites) = nullptr;
    bool (*depsOk)(const char* group) = nullptr;
    // address of a game function / variable for a cave; false = not on this build (logged, the caller returns false)
    bool (*gameAddr)(uint32_t rva, uint64_t& out, const char* group, const char* iniName) = nullptr;
    bool (*inModule)(uintptr_t a) = nullptr;  // inside Nioh3.exe
    void (*log)(const char* fmt, ...) = nullptr;
    uint8_t* base = nullptr;      // Nioh3.exe
    uint8_t* nearPage = nullptr;  // null = no memory within 2 GB: only in-place patches work
    bool known = false;           // the known build
    bool wine = false;
    const char* wineVersion = nullptr;  // null = not Wine / Proton
    int64_t qpcFreq = 0;
    int physCores = 0, fewCoresMax = 0;     // physical cores of this PC, [Tuning] FewCores_MaxCpus
    bool framePacingReady = false;          // Nioh3FramePacing said so (N3CTX_FP_VRR_READY)
    int64_t (*lastPresent)() = nullptr;     // QPC of the newest Present, 0 = none yet
    void (*connectedPadsText)(char* out, int cap) = nullptr;     // the connected gamepads by name, or "none"
    size_t (*gpuRemovedText)(char* out, size_t cap) = nullptr;  // why the game's device is gone (Reports tool); 0 and "" = nothing known
    bool (*rwbCave)() = nullptr;  // writes RWb's cave (loading/loadonly.cpp)
};

inline uintptr_t Callee(const uint8_t* a) { return (uintptr_t)(a + 5 + *(const int32_t*)(a + 1)); }  // E8 / E9 rel32 at a

struct SwitchRow {
    const char* key;                    // the ini key; src/ef_features.cpp maps it to the menu row
    const int* ini = nullptr;           // the value from the ini
    const bool* applied = nullptr;      // installed this session
    volatile uint32_t* live = nullptr;  // the switch the installed code reads
};

struct Feature {
    const char* id;
    void (*load)(const LoadCtx& c) = nullptr;
    void (*install)(const InstallCtx& c) = nullptr;
    void (*tick)(unsigned sec) = nullptr;
    void (*stats)(char* out, size_t n) = nullptr;
    bool (*tuning)(const char* key, const char* val, char* reply, size_t n) = nullptr;
    const SwitchRow* rows = nullptr;
    int nRows = 0;
};

}  // namespace ef
