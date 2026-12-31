// ef_start.h - starts the modules that are complete on their own (each has a Start of its own and installs itself), in order.
// The fixes that go through Engine Fix's patch writer are in ef_features.h.
#pragma once
#include <cstdint>

#include "ef_runtime.h"

namespace asyncslots { struct BootCfg; }
namespace efrows { struct RowHost; }

namespace efstart {

struct Ctx {
    const wchar_t* iniPath = nullptr;
    uint8_t* base = nullptr;  // Nioh3.exe
    bool known = false;       // the known build
    const char* wine = nullptr;  // Wine version, null = Windows
    const asyncslots::BootCfg* asBoot = nullptr;  // what AS did before the renderer started
    int loadOnly = 0, rwbUser = 0;  // [Patches] LoadOnlyCpuFixes, RWb as in the ini
    int iats = 1;
};

// What nearly every module asks for
template <class StartInfo>
StartInfo Info(const Ctx& c) {
    StartInfo s;
    s.log = &efrt::Log;
    s.iniPath = c.iniPath;
    s.base = reinterpret_cast<uintptr_t>(c.base);
    s.knownBuild = c.known;
    return s;
}

enum class Phase {
    MenuRows,  // before efrows::Start, which takes the rows these fill in
    Gpu,       // after it
    LoadOnly,  // before EF_BOOT_DONE: Streaming may put its hooks on the same code after that
    Rest,
};
void Run(Phase p, const Ctx& c, efrows::RowHost* rows = nullptr);  // rows: only for MenuRows

}  // namespace efstart
