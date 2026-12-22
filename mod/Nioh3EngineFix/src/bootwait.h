// bootwait.h - Engine Fix before the game's code is unpacked: the hooks and settings that must be there first, the wait for the
// Steam wrapper (never touched, only watched), and the patches that must land before the engine sizes its pools or starts its
// renderer (P12, WC, AS0, AS, PTS, pool sizes): they are written from inside the wait, the moment their bytes appear.
#pragma once
#include <cstdint>

namespace asyncslots { struct BootCfg; }

namespace bootwait {

struct Settings {
    bool p12 = false, as0 = false;
    int workerCap = 0;       // 0 = the game's own
    int kidstsCapCpus = 0;   // KidstsCap: the CPUs it saw, < 0 = unreadable (for the log)
    int waitSec = 60;        // [General] DecryptWaitSeconds
};

// Returns when the code is unpacked (or the wait gave up) and every game address has been looked up.
void Run(const Settings& s, uint8_t* base, bool known);

const asyncslots::BootCfg& AsyncSlots();   // what AS did before the renderer started
bool AsyncTableKnown();                    // the engine's async slot table is found
bool Slot0On();                            // AS0 or AS keeps slot 0 on

}  // namespace bootwait
