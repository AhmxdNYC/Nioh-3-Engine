// rm_scroll.h - Picture Scrolls: the scrolls in the bag, a scroll start (through the Trips tool), the walk through the wave positions, the scroll's records.
// Owns: the scroll track and the developer scroll settings.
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
bool EmakiMapRedirected();  // the scroll map still points at one record (scrollctl noseedpick)
const rcore::ETrack& EmakiTrack();
const WavePlace& WavePlaceNow();
int EmakiRow();
bool ScrollWaveOn();  // a wave of the scroll fights

// what other files may call
void ScrollIdle();
// Defined with the scroll state. True only before the scroll flag is set, while the load flag is on.
bool ScrollLoadStuck(const Snap& s);
bool WrGuard(void* dst, const void* src, size_t n);
bool MapRestoreNow(const char* why);
void ScrollGiveTick();
void ScrollCoverOn(const char* name, ULONGLONG t);
void ExecEmaki(int row, ULONGLONG t);
void LogEmakiWave();
void TrackEmaki(const Snap& s, ULONGLONG t);
void ScrollCoverTick(const Snap& s, ULONGLONG t);
void PrepareScrollBag();
void CmdScrollCtl(const char* line, char* reply, size_t n);
}  // namespace rematch
}  // namespace addon
