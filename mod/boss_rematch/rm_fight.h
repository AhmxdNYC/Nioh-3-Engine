// rm_fight.h - Boss Matches' state: a start (replay menu, Fight now, shrine, teleport), the arena warp, the boss gate's right, the check that the
// fight began, and the way back to idle.
// Owns: the state, the active row and everything of the running fight.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {
enum State : int { kIdle = 0, kMenuOpen = 1, kInReplay = 2, kEmaki = 3 };
// Fight now verification (per start): armed -> warped -> PASS (a BossBattleMode after the first warp) / FAIL (none within 8 s of
// the first warp, loading time not counted; up to 3 warps when the player is not inside the trigger box 1.5 s after a warp)
enum FnState : int { kFnIdle = 0, kFnArmed = 1, kFnWarped = 2, kFnPass = 3, kFnFail = 4 };

// what other files may read
bool GateOk();
const char* GateWhy();
uint32_t GateWant();
int StateNow();
int ActiveRow();
bool ReplayIn();
bool FightOn();
bool PracticeOwned();
uint32_t LoadMs();
bool GateReq();
int FightLoads();
bool FightWarp();
bool TrainingDestination();
bool FightArenaOnly();
int FightRow();
int Warps();
int LastFightRow();
ULONGLONG LastFightEnd();
int FnNow();
ULONGLONG FnFirst();

// what other files may call
void SetPracticeNext(int on);
void FightScrollStarted(int row);
void PracticeOwnedSet();
void ArenaOnlyPick(int row);
const char* FnName(int v);
void Refuse(const char* why);
void ToIdle(const char* why, bool normalExit = false);
void ExecOpen(int row, const Snap& s);
bool TrainingSwapAvailable();
void TrainingPreload();
void ExecDirect(int row, const Snap& s, ULONGLONG t, bool fight, bool warp);
void ExecTeleport(int row, const Snap& s, ULONGLONG t);
void TrackReplay(const Snap& s, ULONGLONG t);
void PrepareGateRights();
}  // namespace rematch
}  // namespace addon
