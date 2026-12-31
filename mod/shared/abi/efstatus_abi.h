// efstatus_abi.h - what Engine Fix did at this start, for whoever shows it to the player (the overlay's startup popup). C and C++.
// Engine Fix hands it over once, after its patches are written ("overlay" service v4, ef_status): from then on nothing in the table changes
// (what game_note answers may). No table = Engine Fix is off, missing, or not done yet: show nothing about it.
// Information only, never a reason to do or not do something.
#ifndef N3_EFSTATUS_ABI_H
#define N3_EFSTATUS_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_EFSTATUS_VERSION 2  // v2: game_note
#define N3EFST_NOTE_MAX 160    // bytes with the end 0

typedef struct N3EfStatus {
    N3SvcHeader hdr;            // N3_SVC_HDR(N3EfStatus, N3_EFSTATUS_VERSION)
    const char* mod_version;    // "2.0.28", never NULL
    const char* skipped_names;  // the groups that could not be applied, by a space ("W2c L1"), "" = none, never NULL
    int32_t applied, skipped;   // patch groups
    int32_t vrr;                // 1 = the VRR group is applied
    int32_t reserved;
    // v2: the note about the game's version, for the menu's corner. Copied and cut to cap; 1 = there is one, 0 = none (out is ""). Any thread;
    // it may change some time after the start. Never NULL in v2.
    int32_t (*game_note)(char* out, int32_t cap);
    // ---- append below, bump N3_EFSTATUS_VERSION ----
} N3EfStatus;
N3_SVC_ASSERT_HDR(N3EfStatus);

#endif
