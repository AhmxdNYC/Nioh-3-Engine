// rm_attempt.h - one native start as a transaction: the snapshot of the game state, the gates before a start or an exit, the attempt's phases and
// the trip's resume hold (no trip mission is saved as the place to resume).
// Owns: the attempt, its phase and sequence, the resume hold.
#pragma once
#include "rm_base.h"

namespace addon {
namespace rematch {
// ---- snapshot (memory reads only; any thread) ----
struct Snap {
    bool gm = false, player = false, msOk = false, queueBusy = false, emaki = false, online = false, guest = false;
    bool queueOk = false, emakiOk = false, onlineOk = false, guestOk = false;
    int32_t playMode = 0;  // meaningful only with onlineOk; only native mode 0 is proven solo
    uint64_t qHash = 0;
    uint8_t st[6] = {};
    uint32_t ms14 = 0;  // mission state +14h: the retry point = the start point the mission was (re)loaded at
    uint32_t ms28 = 0;  // mission state +28h: the running mission id (MissionStartFromSave 22372C3 passes it to MissionRequestById)
};
// Game-thread-owned admission evidence survives UI Idle and every cleanup path.
// Only the phase is published to UI readers. No reset API clears quarantine.
enum AttemptPhase : int { aNone, aAwaitLoad, aActive, aReturning, aQuarantined };
enum Admission : int { aNoEvidence, aPossible, aMatched };
struct NativeAttempt {
    uint64_t sequence = 0;
    Admission evidence = aNoEvidence;
    uint32_t mission = 0, requestedStart = 0, observedStart = 0;
    uint32_t sourceMission = 0, sourceRetry = 0, returnMission = 0, returnRetry = 0;
    uint8_t journey = 0;
    int row = -1, queueSlot = -1;
    bool scroll = false, callAttempted = false, callCompleted = false;
    bool afterValid = false, loadSeen = false, loadDown = false;
    bool returnAttempted = false, returnCompleted = false, standaloneReturn = false, standaloneDone = false;
    bool returnLoadSeen = false, returnDeparted = false;
    uint32_t exitMission = 0, exitRetry = 0;
    ULONGLONG requestedAt = 0, settledAt = 0;
    uint8_t before[3 * kMaxQueueSlotSize] = {}, after[3 * kMaxQueueSlotSize] = {};
    const char* reason = nullptr;
};
// #75648: while a trip we requested is the resume mission, the game's save writer is told it succeeded
// and the file is left untouched. Story flags are not written or cleared. The hold ends when that resume
// mission is no longer the trip, and the game's own AutosaveRequest then writes home.
struct ResumeHoldState {
    std::atomic<int> armed{0}, inPlace{0}, session{0}, entered{0}, skipped{0}, deferMap{0};
    std::atomic<uint32_t> trip{0}, source{0};
    ULONGLONG armedAt = 0, homeSince = 0, deferAt = 0;
};

// what other files may read
ULONGLONG LastTick();
const NativeAttempt& Attempt();
uint64_t AttemptSeq();
int PhaseNow();
const ResumeHoldState& ResumeHold();

// what other files may call
int ReturnInfo();
void TickSeen(ULONGLONG t);
void QueueChanged(ULONGLONG t);
uint32_t PlayerTabSlot0Off();
Snap ReadSnap();
void AttemptClear();
void AttemptReturned(bool ok);
bool AttemptWonTake();
const char* AttemptStartGate();
void AttemptQuarantine(const char* why);
void ResumeDeferMap();
bool ReadLiveMission(uint32_t& live);
void ResumeArm(uint32_t trip, uint32_t source, ULONGLONG t, bool inPlace);
void AttemptBegin(uint32_t mission, uint32_t start, uint8_t journey, int row, int slot, ULONGLONG t, const Snap& s, const uint8_t* before, bool scroll = false);
bool AttemptMatch(const uint8_t* after, bool valid, bool completed, uint64_t carrier = 0, const uint8_t* key = nullptr);
const char* SessionGate(const Snap& s);
const char* NativeGate(const Snap& s);
const char* ExitGate(const Snap& s);
void AttemptObserve(const Snap& s, ULONGLONG t);
bool AttemptEffectsAllowed();
const char* AttemptReturnGate();
void AttemptReturning(const Snap& s);
bool SessionHoldsFight();
const char* Gates(const Snap& s, bool uiSide);
enum SaveAnswer : int { kSaveRefused = -1, kSaveGo = 0, kSaveWait = 1 };
int SaveFirst(uint32_t kind, ULONGLONG request, ULONGLONG t);  // request: when it was asked for. kSaveRefused: told
void ResumeTitleTick(const Snap& s, ULONGLONG t);  // any thread
void TickResume(const Snap& s, ULONGLONG t);
void PrepareResumeHold();
}  // namespace rematch
}  // namespace addon
