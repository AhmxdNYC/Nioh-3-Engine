// rm_start.h - start-up: finds the game addresses and feature groups, reads [Rematch], installs everything once, then goes live.
// Owns: the addresses (at::), which groups work and why not, the settings of [Rematch], the live switch.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {
struct Cfg {
    bool hiddenDuels = false, directStart = false, showAll = true, showUnverified = false, fightNow = true, fightWarp = true, arenaCapture = false,
         fightSpawn = true, anyBoss = true, fightAgainDirect = false,  // #100232: [Rematch] FightAgainDirect
         ignoreProgress = false;
    int fightSettleMs = 1000, fightNudgeMs = 1000;  // #70586; anyBoss: legacy ini compatibility; ignoreProgress = [Dev] IgnoreProgress (#69305 test)
};

// what other files may read
namespace at {  // addresses of the game, 0 = not found
uintptr_t MissionCleared();
uintptr_t OpenReplay();
uintptr_t RequestById();
uintptr_t CharMgr();
uintptr_t ClearDb();
uintptr_t DataDb();
uintptr_t GameMain();
uintptr_t Inventory();
uintptr_t MenuMgr();
uintptr_t MissionMgr();
uintptr_t NetMgr();
uintptr_t PlayMode();
uintptr_t PlayerTab();
uintptr_t MissionQueue();
uintptr_t WaveMgr();
uintptr_t RequestReturn();
}
bool EmakiOk();
bool FnowOk();
bool RaOk();
bool WarpOk();
const char* EmakiWhy();
const char* FnowWhy();
const char* RaWhy();
const char* WarpWhy();
const FreshLayout& FreshAt();
bool ExitOk();
const char* ExitWhy();
const Cfg& Config();

// what other files may call
bool ApplyLiveSetting(int index, bool log = true);
bool GateStartOn();           // [Rematch] GateStart, "Start before the boss gate" (gate_start_calc.h)
void GateStartToggle();       // saved at once
bool GateStartNow(int row);  // "Shrine before the boss" of this row goes on to the gate
}  // namespace rematch
}  // namespace addon
