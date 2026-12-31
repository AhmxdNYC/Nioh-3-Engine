// session_abi.h - the Trips tool's service "session": is a mode of ours on right now? C and C++. Types only.
// A mode (a practice session, a trial, a boss match, a run) says so with hold(); whoever would add something to the open world asks on() and stays out.
// The answer names no mod: the reader learns that a mode is on, never which one. The tool adds what it knows itself: a trip and a run it holds.
// A service of its own and not a field of "trips", so an older or newer "trips" has nothing to do with it.
#ifndef N3_SESSION_ABI_H
#define N3_SESSION_ABI_H
#include "n3svc.h"

#define N3_SESSION_SVC "session"
#define N3_SESSION_VERSION 1
#define N3_SESSION_LEASE_MS 3000  // of the game's own running time: a load or a paused game does not use it up

// on(): 0 = nothing of ours, else why
#define N3SESSION_MODE 0x1  // a mode holds it
#define N3SESSION_TRIP 0x2  // an arena trip or a boss mission we started, from its request until the player is back
#define N3SESSION_RUN 0x4   // a run whose saves the tool holds

typedef struct N3SessionApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3SessionApi, N3_SESSION_VERSION)
    // Any thread. on 1: the mode of `owner` runs; say it again every second (N3_SESSION_LEASE_MS). on 0: it is over. 1 = taken, 0 = no name or no room.
    int (*hold)(const char* owner, int on);
    int (*on)(void);  // any thread: N3SESSION_*
} N3SessionApi;
N3_SVC_ASSERT_HDR(N3SessionApi);
#endif
