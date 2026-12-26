// tour.h - Tour mode ([Debug] Tour = 0 by default): TestKit tours the game's stages by itself for the stability /
// performance test. No input is injected: it loads each TourList mission through
// the game's own mission-request queue (MissionRequestById 2239600, the Mission Replay path) and moves the player with the
// game's own fast-travel sequencer (FastTravelRequestPost 22395AC, request filled by FillWarpPoint 3B2528 from the game's
// warp-point table) to a few points per stage, dwells TourDwellSec at each and logs one "Tour P ..." line per point
// (frame-time p50/p99, fps, CPU, memory, handles, VRAM, load / warp seconds). With Diagnostics loaded and its [Profiler] GPUProf = 2 / SP = 1 the profiler
// windows follow the dwells ("GP window tour ...", "SP window tour ...").
//   Tour = 1: only missions the save has unlocked or cleared.   Tour = 2: the whole list (saves blocked, wrapper restores).
// SAVE SAFETY (both modes, whole process lifetime): the user-save writer call 5B6F37 (SaveFileWriteAtomic 5B7BB4) and the
// BACKUP.BIN writer calls 1FDF2D0 / 1FDF62A (1FD9A48) are retargeted to thunks that report success without writing
// (sites SB1-SB3), on 3.00.x also the calls of the rolling backup and of the restore menu (common/writer_calls.h);
// the game's CreateFileW / MoveFileExW / MoveFileW / DeleteFileW / CopyFileW / SetFileAttributesW
// imports deny any write-type call into ...\KoeiTecmo\NIOH3\Savedata (count logged, expected 0). Refuses to run online.
// Game-thread tick: Core's (n3engine core_api.h tick_add). "The player stands in the field" comes from the GameState tool.
// Resume: Nioh3TestKit_tour\progress.txt beside the ini (delete it for a fresh run).
#pragma once
#include <cstdint>

#include "../../n3engine/src/core_api.h"

namespace tour {

struct StartInfo {
    void (*log)(const char* fmt, ...) = nullptr;
    const wchar_t* iniPath = nullptr;  // [Debug] Tour, TourDwellSec, TourPointsPerStage, TourList, TourPasses, ...
    uintptr_t base = 0;                // Nioh3.exe image base
    bool knownBuild = false;
    const Nioh3CoreApi* core = nullptr;  // v4: tick_state, hook_claim
};

// [Debug] Tour from the ini (0 off, 1 unlocked missions, 2 all)
int Mode(const wchar_t* iniPath);
// Installs the save block and the IAT guard and starts the worker (Tour != 0 only). true = everything is in: let Tick run.
// Must run before the player can reach a save point.
bool Start(const StartInfo& info);
void Tick(void* ctx);  // Core tick callback: one step of the tour, on the game thread

// tests\tour_harness.cpp: builds the save thunks on `page` (RWX, 4 KB) around arbitrary callees.
struct TestThunkSet {
    void *sb1 = nullptr, *sb2 = nullptr, *rolling = nullptr, *restore = nullptr;
    volatile uint8_t* block = nullptr;
    volatile long *sb1Count = nullptr, *sb2Count = nullptr;
};
bool TestBuildThunks(uint8_t* page, void* sb1Callee, void* backupCallee, void* rollingCallee, void* restoreCallee, TestThunkSet* out);

}  // namespace tour
