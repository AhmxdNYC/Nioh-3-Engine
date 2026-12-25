// rematch.h - Boss Rematch's frame: the request queue and what runs every frame.
// Owns: the waiting request and what the last frame saw.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {
// ---- requests ----
enum ReqKind : uint32_t { kReqNone = 0, kReqOpen = 1, kReqDirect = 2, kReqAbort = 3, kReqEmaki = 4, kReqScroll = 5, kReqFight = 6, kReqShrine = 7, kReqExit = 8, kReqPractice = 9, kReqPracticeExit = 10, kReqTeleport = 11, kReqNativeAgain = 12, kReqRetired13 = 13, kReqRetired14 = 14, kReqRetired15 = 15, kReqRetired16 = 16, kReqRetired17 = 17, kReqCount };

// what other files may read
uint64_t RequestEpoch();
uint32_t RequestWord();
bool StaleBossMode();
uint32_t RequestPending();
const float* PosAtLoad();
bool PosAtLoadOk();
ULONGLONG LoadRiseAt();

// what other files may call
bool Post(uint32_t kind, int row, const char* via);
void StaleBossModeOver();
void Tick();
}  // namespace rematch
}  // namespace addon
