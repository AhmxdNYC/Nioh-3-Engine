// rm_level.h - the Journey (difficulty) of a Boss Match and Level Sync: read, pick, write before the mission load.
// Owns: the picked Journey and the Level Sync store.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {

// what other files may read
int JourneyPicked();
int JourneyCur();
int JourneyMax();

// what other files may call
void JourneyPick(int v);
bool CallClearedJ(uint64_t db, uint32_t id, uint8_t j, uint8_t& out);
void JourneyScan(uint64_t db);
bool LvSyncSupported();
int LvSyncWant();
bool LvSyncNeedsLoad();
void LvSyncToggle(int dir);
void LvSyncBegin(const char* why);
const char* ExecDirectJourney(const Row& r, uint8_t& use);
void LvSyncWriteLive(int v, const char* why);
void LvSyncTick(const Snap& s, ULONGLONG t);
}  // namespace rematch
}  // namespace addon
