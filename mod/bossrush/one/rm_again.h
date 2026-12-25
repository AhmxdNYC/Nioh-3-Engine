// rm_again.h - starting the same fight again: the end of a match, the direct reload, the practice session and the self test.
// Owns: the retry that waits for its return, the retired gate, the fresh-mission reset, the self test.
#pragma once
#include "rm_base.h"
#include "rm_attempt.h"

namespace addon {
namespace rematch {
// #100232 (RE notes/retry-home-leg-100093.md): native gate 'Fight again' = MissionRequestReturn (home stage, 45-61 s of a 77-124 s
// retry on PC2, file #7507) and then a fresh Fight now. The loader has no same-mission guard and the game's own reload
// (MissionStartFromSave 0x2237244) re-requests the running mission by id, so the Fight now request can go out at once from the arena.
// Opt-in ([Rematch] FightAgainDirect = 1). Waves rows keep the scroll path. kFadStarted: the direct request started.
// kFadFallback: nothing was changed beyond a normal idle restore, and the caller takes the old Return-then-Fight-now path.
// kFadRefused: stopped with exactly one message already posted; the caller must not fall back (review #101032 notes 1 and 2).
enum FadResult { kFadFallback, kFadStarted, kFadRefused };
// The gate page has two rows: 'directly' and 'after visiting the shrine'. The row picks the route; the pipe keeps the ini choice.
enum AgainRoute { kAgainIni, kAgainDirect, kAgainShrine };

// what other files may read
int NativeAgainRow();
bool FreshDone();
int AgainRouteNow();

// what other files may call
void FreshMissionReset();
int PracticeRow();
const char* PracticeReturnGate(const Snap& s);
void ExecPractice(int row, const Snap& s, ULONGLONG t);
void SelfTestTick(const Snap& s, ULONGLONG t);
uint32_t NativeGateMission();
bool WavesGateNow();
void RetiredGateEnd();
void RetireWonAttempt();
int NativeGateRow();
void NativeAgainWait(int row, ULONGLONG t);
bool NativeAgainOwned(int row, const Snap& s);
void AgainRouteSet(int route);
bool AgainAskTrips(int row, const char* why);  // Fight again through the Trips tool: true = AgainTripsTick posts it when the tool says so
void AgainTripsTick();
void FreshMissionTick(const Snap& s);
FadResult FightAgainDirect(int row, const Snap& s, ULONGLONG t);
void NativeGateRetryTick(const Snap& s, ULONGLONG t);
void PrepareSelfTest(const wchar_t* stw, const wchar_t* ini);
}  // namespace rematch
}  // namespace addon
