// rm_warp.h - where the player is put: the player's position, the game's warp, the spawn point override of one start.
// Owns: the spawn override and the warp step.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {
struct Spawn {
    int st = 0;            // 0 off, 1 wanted, 2 applied, 3 recovery pending, 4 conflict latched
    uint64_t rec = 0;      // the patched warp-point record
    uint32_t point = 0;    // its id = the Fight now start point
    float orig[4] = {}, mine[4] = {};
    uint32_t origFlags = 0, mineFlags = 0;
    int reapplied = 0;
    bool landCheck = false;  // log where the first frame after a load put the player
    ULONGLONG nextCheck = 0;
    char last[12] = "-";     // status 'spawn': - / pending / applied / arena / start / failed
};

// what other files may read
bool SpawnOk();
const char* SpawnWhy();
int WarpStep();
const Spawn& SpawnNow();

// what other files may call
uint64_t PlayerChar();
bool PlayerPos(float out[4]);
int CallWarp(float x, float y, float z, float yawDeg);
bool ResolveWarp(const char** why);
void SpawnReady();
bool SpawnRestore(const char* why);
void EdSpawnArm(const Row& r, uint32_t start, bool warp);
void SpawnTick(const Snap& s, ULONGLONG t, bool loadEnded);
}  // namespace rematch
}  // namespace addon
