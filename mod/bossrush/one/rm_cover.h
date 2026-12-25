// rm_cover.h - the loading cover of a hosted start and the teleport's fast load.
// Owns: the cover model and the teleport load.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {
// #12444: the teleport's mission load is not plain: once the target world's stage is ready inside a load, end the loading screen early (lsfade) and
// request the boss gate sooner. [Rematch] TeleportFastLoad (1), TeleportLoadingScreenEndMs (-2 = Nioh3Trips.ini [ArenaSwap] LoadingScreenEndMs, the
// Fight now value; -1 off), TeleportCoverReleaseMs (-2 = [ArenaSwap] CoverReleaseMs), TeleportGateMs (gate request delay after landing, 2500 = plain).
struct TfState {
    bool on = false, inLoad = false, lsDone = false;
    int row = -1, world = -1, lsMs = -1, coverMs = -1, gateMs = 2500, loads = 0, lastWorld = -2, lastStage = -2, covers = 0;
    ULONGLONG t0 = 0, loadAt = 0, readyAt = 0;
};

// what other files may read
const TfState& TeleLoad();

// what other files may call
void TeleReset();
void ExecDirectTeleportArm(int row, const Row& r, ULONGLONG t);
void CoverStart();
bool CoverReady();  // the cover can watch the load on this game version; if not, a hosted start goes without it
bool CoverBegin(int row,uint64_t* token=nullptr);
void CoverSaving(bool failed, ULONGLONG t);  // the game saves before the trip: the cover's limits wait with it
void CoverTick(const Snap& s, ULONGLONG);
void HkCoverCreate(uint64_t placement,uint64_t,uint64_t,uint64_t,const uint64_t*);
void CoverFightBegan();
void TfTick(const Snap& s, ULONGLONG t);
void CmdCover(char* reply, size_t n);
}  // namespace rematch
}  // namespace addon
