// rm_waves.h - missions with waves and missions never beaten: the clear guard, the staged start (Full climb / Final wave).
// Owns: the guard, the staged run and its choice.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {

// what other files may read
bool ClearGuardOk();
uint16_t BypassId();
bool WaveVetoOk();
int StagedFinal();

// what other files may call
void UnbeatenJourney(uint8_t j);
bool VetoRosterClearWait(int);
void StagedBossSeen(uint64_t placement);
void StagedFinalSet(int v);
void StagedWaveReset();
void StagedWaveWatch(const Snap& s, uint32_t mission);
void StagedPlaceTick(const Snap& s);
void InstallClearGuard();
void UnbeatenArm(uint16_t id, const char* row);
void UnbeatenTick(const Snap& s, ULONGLONG t);
bool ClearedNow(uint16_t id, const char** why, bool bossMatch = false, uint8_t onJourney = 0);
}  // namespace rematch
}  // namespace addon
