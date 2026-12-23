// rm_scroll.h - Picture Scrolls: the scrolls in the bag, a scroll start, its map patch, the walk through the wave positions, the scroll's records.
// Owns: the scroll track, the map patch and the developer scroll settings.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {
struct WavePlace {
    int step = -1;
    int seenFight = 0;
    int cleared = 0;
    int exhausted = 0;
    int loggedWait = 0;
    int loggedStop = 0;
    int offset = -1;
    ULONGLONG at = 0;
    float base[4] = {};
    bool have = false;
};

// what other files may read
const rcore::MapPatch& EmakiMap();
const rcore::ETrack& EmakiTrack();
const WavePlace& WavePlaceNow();
int EmakiRow();
bool ScrollNoWaves();

// what other files may call
void ScrollIdle();
// Defined with the scroll state. True only before the scroll flag is set, while the load flag is on.
bool ScrollLoadStuck(const Snap& s);
bool WrGuard(void* dst, const void* src, size_t n);
bool MapRestoreNow(const char* why);
void ScrollNoWavesOff();
void ScrollGiveTick();
void ScrollCoverOn(const char* name, ULONGLONG t);
void ExecEmaki(int row, ULONGLONG t, bool noWaves = false);
void LogEmakiWave();
void TrackEmaki(const Snap& s, ULONGLONG t);
void ScrollCoverTick(const Snap& s, ULONGLONG t);
void PrepareScrollBag();
void CmdScrollCtl(const char* line, char* reply, size_t n);
}  // namespace rematch
}  // namespace addon
