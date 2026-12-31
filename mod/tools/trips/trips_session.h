// trips_session.h - the service "session" (shared/abi/session_abi.h): is a mode of ours on? What the modes say, a trip of the tool, a run it holds.
// Included by trips_svc.h after the trip and run state.
#pragma once
#include "trips_session_calc.h"
static SsState g_ss; static SRWLOCK g_ss_lk = SRWLOCK_INIT;
static int SsSvcHold(const char* owner, int on) {
    AcquireSRWLockExclusive(&g_ss_lk); const int was = SsAny(&g_ss), r = SsHold(&g_ss, owner, on), now = SsAny(&g_ss); ReleaseSRWLockExclusive(&g_ss_lk);
    if (was != now) Log("SESSION %s (%s)", now ? "on" : "over", owner ? owner : "?");
    return r;
}
static int SsSvcOn(void) {
    AcquireSRWLockShared(&g_ss_lk); const int mode = SsAny(&g_ss); ReleaseSRWLockShared(&g_ss_lk);
    const KgState k = KgGet();   // also a start at the mission's own shrine, which trip.keepgear leaves out
    return SsAnswer(mode, (k.cur.mission && !KgAway(&k)) || TpBusy(g_tp_state) || TpRunning(), RnState(0, 0) != N3RUN_NONE);
}
static void SsTick(void) {   // every frame of the game
    static DWORD last; const DWORD now = GetTickCount(), dt = last ? now - last : 0; last = now;
    AcquireSRWLockExclusive(&g_ss_lk); const int was = SsAny(&g_ss); SsStep(&g_ss, dt); const int is = SsAny(&g_ss); ReleaseSRWLockExclusive(&g_ss_lk);
    if (was && !is) Log("SESSION over (nobody says so any more)");
}
static const N3SessionApi g_ss_api = {N3_SVC_HDR(N3SessionApi, N3_SESSION_VERSION), SsSvcHold, SsSvcOn};
